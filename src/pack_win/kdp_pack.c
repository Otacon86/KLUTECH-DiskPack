#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "kdp_format.h"
#include "kdp_comp.h"
#include "crc32.h"

#define IDC_SRC_EDIT        101
#define IDC_SRC_BTN         102
#define IDC_DST_EDIT        103
#define IDC_DST_BTN         104
#define IDC_RADIO_1440      105
#define IDC_RADIO_720       106
#define IDC_RADIO_1200      107
#define IDC_RADIO_CUSTOM    108
#define IDC_CUSTOM_EDIT     109
#define IDC_ESTIMATE_LBL    110
#define IDC_PROGRESS_BAR    111
#define IDC_STATUS_LBL      112
#define IDC_START_BTN       113
#define IDC_RADIO_RAW       114
#define IDC_RADIO_COMP      115

typedef struct {
    char     rel_path[KDP_MAX_PATH_83];
    char     full_path[MAX_PATH];
    uint32_t size;
    uint32_t crc32;
    uint16_t flags;
} PackFileEntry;

typedef struct {
    PackFileEntry *items;
    unsigned long  count;
    unsigned long  capacity;
    uint32_t       total_data_bytes;
} EntryList;

typedef struct {
    char          prefix[MAX_PATH];
    uint32_t      chunk_size;
    unsigned long current_chunk_idx;
    unsigned long current_chunk_written;
    FILE         *fp;
} ChunkWriter;

static void cw_build_filename(const char *prefix, unsigned long idx, char *out, size_t cap) {
    char ext[16];
    sprintf(ext, ".%03lu", idx % 1000UL);
    if (strlen(prefix) + strlen(ext) < cap) {
        sprintf(out, "%s%s", prefix, ext);
    } else {
        out[0] = '\0';
    }
}

static int cw_open_next_chunk(ChunkWriter *cw) {
    char path[MAX_PATH + 16];
    if (cw->fp != NULL) {
        fclose(cw->fp);
        cw->fp = NULL;
    }
    cw_build_filename(cw->prefix, cw->current_chunk_idx, path, sizeof(path));
    cw->fp = fopen(path, "wb");
    if (cw->fp == NULL) {
        return 0;
    }
    cw->current_chunk_written = 0UL;
    return 1;
}

static int cw_init(ChunkWriter *cw, const char *prefix, uint32_t chunk_size) {
    memset(cw, 0, sizeof(*cw));
    strncpy(cw->prefix, prefix, sizeof(cw->prefix) - 1);
    cw->chunk_size = chunk_size;
    cw->current_chunk_idx = 0UL;
    return cw_open_next_chunk(cw);
}

static int cw_write_bytes(ChunkWriter *cw, const void *buf, size_t len) {
    const unsigned char *p = (const unsigned char *)buf;
    size_t rem = len;

    while (rem > 0) {
        size_t avail = (size_t)(cw->chunk_size - cw->current_chunk_written);
        size_t to_write;
        size_t written;

        if (avail == 0) {
            cw->current_chunk_idx++;
            if (!cw_open_next_chunk(cw)) {
                return 0;
            }
            avail = (size_t)cw->chunk_size;
        }

        to_write = rem;
        if (to_write > avail) {
            to_write = avail;
        }

        written = fwrite(p, 1, to_write, cw->fp);
        if (written != to_write) {
            return 0;
        }

        cw->current_chunk_written += (unsigned long)written;
        p += written;
        rem -= written;
    }
    return 1;
}

static void cw_close(ChunkWriter *cw) {
    if (cw->fp != NULL) {
        fclose(cw->fp);
        cw->fp = NULL;
    }
}


static int entry_list_add(EntryList *list, const char *rel, const char *full, uint32_t size, uint32_t crc, uint16_t flags) {
    if (list->count >= list->capacity) {
        unsigned long ncap = list->capacity == 0 ? 64 : list->capacity * 2;
        PackFileEntry *nitems = (PackFileEntry *)realloc(list->items, ncap * sizeof(PackFileEntry));
        if (nitems == NULL) return 0;
        list->items = nitems;
        list->capacity = ncap;
    }
    strncpy(list->items[list->count].rel_path, rel, KDP_MAX_PATH_83 - 1);
    list->items[list->count].rel_path[KDP_MAX_PATH_83 - 1] = '\0';
    strncpy(list->items[list->count].full_path, full, MAX_PATH - 1);
    list->items[list->count].full_path[MAX_PATH - 1] = '\0';
    list->items[list->count].size = size;
    list->items[list->count].crc32 = crc;
    list->items[list->count].flags = flags;
    list->count++;
    if (!(flags & KDP_FLAG_DIR)) {
        list->total_data_bytes += size;
    }
    return 1;
}

static uint32_t compute_file_crc(const char *path) {
    FILE *fp = fopen(path, "rb");
    uint32_t crc = kdp_crc32_init();
    unsigned char buf[KDP_IO_BUF_SIZE];
    size_t n;
    if (fp == NULL) return 0;
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        crc = kdp_crc32_update(crc, buf, n);
    }
    fclose(fp);
    return kdp_crc32_final(crc);
}

static int scan_directory_recursive(const char *root, const char *rel, EntryList *list) {
    char search_pattern[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE hFind;

    if (rel[0] == '\0') {
        sprintf(search_pattern, "%s\\*.*", root);
    } else {
        sprintf(search_pattern, "%s\\%s\\*.*", root, rel);
    }

    hFind = FindFirstFileA(search_pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) {
        return 1;
    }

    do {
        char item_rel[KDP_MAX_PATH_83];
        char item_full[MAX_PATH];

        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) {
            continue;
        }

        if (rel[0] == '\0') {
            strncpy(item_rel, fd.cFileName, sizeof(item_rel) - 1);
            sprintf(item_full, "%s\\%s", root, fd.cFileName);
        } else {
            snprintf(item_rel, sizeof(item_rel) - 1, "%s\\%s", rel, fd.cFileName);
            snprintf(item_full, sizeof(item_full) - 1, "%s\\%s\\%s", root, rel, fd.cFileName);
        }
        item_rel[sizeof(item_rel) - 1] = '\0';
        item_full[sizeof(item_full) - 1] = '\0';

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            entry_list_add(list, item_rel, item_full, 0, 0, KDP_FLAG_DIR);
            scan_directory_recursive(root, item_rel, list);
        } else {
            uint32_t fsize = (uint32_t)fd.nFileSizeLow;
            uint32_t fcrc = compute_file_crc(item_full);
            entry_list_add(list, item_rel, item_full, fsize, fcrc, 0);
        }
    } while (FindNextFileA(hFind, &fd));

    FindClose(hFind);
    return 1;
}


static unsigned long calculate_chunks_estimate(uint32_t total_data_bytes, unsigned long entry_count, uint32_t chunk_size) {
    uint32_t total_stream;
    if (chunk_size == 0) return 1UL;
    total_stream = (uint32_t)sizeof(kdp_header_t) +
                   (uint32_t)(entry_count * sizeof(kdp_entry_t)) +
                   total_data_bytes;
    return (unsigned long)((total_stream + chunk_size - 1UL) / chunk_size);
}

static void pump_ui_messages(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static int pack_archive_process(const char *src_dir, const char *dst_prefix, uint32_t chunk_size,
                                uint16_t mode, HWND hwnd_progress, HWND hwnd_status) {
    EntryList list;
    ChunkWriter cw;
    kdp_header_t hdr;
    uint32_t running_total_crc;
    unsigned long i;
    unsigned long done_bytes = 0UL;
    unsigned long compressed_bytes = 0UL;
    char first_chunk_path[MAX_PATH + 16];
    char clean_prefix[MAX_PATH];
    FILE *fp_hdr;
    int last_pct = -1;

    if (mode != KDP_MODE_RAW && mode != KDP_MODE_COMPRESSED) {
        mode = KDP_MODE_RAW;
    }

    memset(&list, 0, sizeof(list));

    if (hwnd_status) {
        SetWindowTextA(hwnd_status, "Scanne Quellordner...");
        pump_ui_messages();
    }

    if (!scan_directory_recursive(src_dir, "", &list)) {
        if (hwnd_status) SetWindowTextA(hwnd_status, "Fehler beim Scannen!");
        return 0;
    }

    if (list.count == 0) {
        if (hwnd_status) SetWindowTextA(hwnd_status, "Keine Dateien im Quellordner!");
        return 0;
    }

    strncpy(clean_prefix, dst_prefix, sizeof(clean_prefix) - 1);
    clean_prefix[sizeof(clean_prefix) - 1] = '\0';
    {
        size_t plen = strlen(clean_prefix);
        if (plen > 4 && strcmp(clean_prefix + plen - 4, ".000") == 0) {
            clean_prefix[plen - 4] = '\0';
        }
    }

    if (hwnd_status) {
        SetWindowTextA(hwnd_status,
            (mode == KDP_MODE_COMPRESSED) ? "Erstelle komprimierte Archiv-Chunks..." : "Erstelle Archiv-Chunks (RAW)...");
        pump_ui_messages();
    }

    if (!cw_init(&cw, clean_prefix, chunk_size)) {
        if (hwnd_status) SetWindowTextA(hwnd_status, "Fehler: Kann Zieldatei nicht anlegen!");
        free(list.items);
        return 0;
    }

    memset(&hdr, 0, sizeof(hdr));
    memcpy(hdr.magic, KDP_MAGIC, 4);
    hdr.version = (uint16_t)KDP_VERSION;
    hdr.mode = mode;
    hdr.chunk_size = chunk_size;
    hdr.total_size = list.total_data_bytes;
    hdr.total_crc = 0UL;
    hdr.entry_count = (uint32_t)list.count;

    if (!cw_write_bytes(&cw, &hdr, sizeof(hdr))) {
        cw_close(&cw);
        free(list.items);
        return 0;
    }

    running_total_crc = kdp_crc32_init();

    for (i = 0UL; i < list.count; i++) {
        kdp_entry_t ent;
        memset(&ent, 0, sizeof(ent));
        ent.crc32 = list.items[i].crc32;
        ent.flags = list.items[i].flags;
        ent.name_len = (uint16_t)strlen(list.items[i].rel_path);
        strncpy(ent.name, list.items[i].rel_path, sizeof(ent.name) - 1);
        ent.data_size = list.items[i].size;

        if (!cw_write_bytes(&cw, &ent, sizeof(ent))) {
            cw_close(&cw);
            free(list.items);
            return 0;
        }

        if (!(list.items[i].flags & KDP_FLAG_DIR) && list.items[i].size > 0) {
            FILE *in_fp = fopen(list.items[i].full_path, "rb");
            unsigned char buf[KDP_COMP_BLOCK_SIZE];
            unsigned char comp_buf[KDP_COMP_BLOCK_SIZE];
            size_t n;

            if (in_fp == NULL) {
                cw_close(&cw);
                free(list.items);
                return 0;
            }

            while ((n = fread(buf, 1, sizeof(buf), in_fp)) > 0) {
                /* CRC32 immer ueber die originalen unkomprimierten Nutzdaten */
                running_total_crc = kdp_crc32_update(running_total_crc, buf, n);

                if (mode == KDP_MODE_COMPRESSED) {
                    kdp_comp_block_t blk;
                    uint16_t clen = kdp_comp_compress_block(buf, (uint16_t)n, comp_buf, (uint16_t)n);
                    blk.raw_len = (uint16_t)n;
                    if (clen > 0U && clen < (uint16_t)n) {
                        blk.comp_len = clen;
                        if (!cw_write_bytes(&cw, &blk, sizeof(blk)) ||
                            !cw_write_bytes(&cw, comp_buf, (size_t)clen)) {
                            fclose(in_fp);
                            cw_close(&cw);
                            free(list.items);
                            return 0;
                        }
                        compressed_bytes += (unsigned long)sizeof(blk) + (unsigned long)clen;
                    } else {
                        blk.comp_len = (uint16_t)n;
                        if (!cw_write_bytes(&cw, &blk, sizeof(blk)) ||
                            !cw_write_bytes(&cw, buf, n)) {
                            fclose(in_fp);
                            cw_close(&cw);
                            free(list.items);
                            return 0;
                        }
                        compressed_bytes += (unsigned long)sizeof(blk) + (unsigned long)n;
                    }
                } else {
                    if (!cw_write_bytes(&cw, buf, n)) {
                        fclose(in_fp);
                        cw_close(&cw);
                        free(list.items);
                        return 0;
                    }
                    compressed_bytes += (unsigned long)n;
                }

                done_bytes += (unsigned long)n;
                if (list.total_data_bytes > 0) {
                    unsigned long pct_ul;
                    int pct;
                    if (done_bytes >= list.total_data_bytes) {
                        pct_ul = 100UL;
                    } else if (list.total_data_bytes <= 42949672UL) {
                        pct_ul = (done_bytes * 100UL) / list.total_data_bytes;
                    } else {
                        pct_ul = ((done_bytes / 1024UL) * 100UL) / (list.total_data_bytes / 1024UL);
                        if (pct_ul > 100UL) pct_ul = 100UL;
                    }
                    pct = (int)pct_ul;
                    if (pct != last_pct) {
                        last_pct = pct;
                        if (hwnd_progress) {
                            SendMessageA(hwnd_progress, PBM_SETPOS, (WPARAM)pct, 0);
                        }
                        if (hwnd_status) {
                            char smsg[160];
                            sprintf(smsg, "Verpacke: %s (%d%%)", list.items[i].rel_path, pct);
                            SetWindowTextA(hwnd_status, smsg);
                        }
                        pump_ui_messages();
                    }
                }
            }
            fclose(in_fp);
        }
    }

    cw_close(&cw);

    hdr.total_crc = kdp_crc32_final(running_total_crc);

    cw_build_filename(clean_prefix, 0UL, first_chunk_path, sizeof(first_chunk_path));
    fp_hdr = fopen(first_chunk_path, "r+b");
    if (fp_hdr != NULL) {
        fseek(fp_hdr, 0L, SEEK_SET);
        fwrite(&hdr, 1, sizeof(hdr), fp_hdr);
        fclose(fp_hdr);
    }

    if (hwnd_progress) {
        SendMessageA(hwnd_progress, PBM_SETPOS, 100, 0);
    }
    if (hwnd_status) {
        char smsg[180];
        unsigned long total_parts = cw.current_chunk_idx + 1UL;
        if (mode == KDP_MODE_COMPRESSED && list.total_data_bytes > 0UL) {
            unsigned long ratio = (compressed_bytes * 100UL) / list.total_data_bytes;
            if (list.total_data_bytes > 42949672UL) {
                ratio = ((compressed_bytes / 1024UL) * 100UL) / (list.total_data_bytes / 1024UL);
            }
            sprintf(smsg, "Fertig! %lu Teil(e) (.000 bis .%03lu) | Komprimiert: %lu%%",
                    total_parts, cw.current_chunk_idx, ratio);
        } else {
            sprintf(smsg, "Fertig! %lu Teil(e) (.000 bis .%03lu) | Modus: RAW.",
                    total_parts, cw.current_chunk_idx);
        }
        SetWindowTextA(hwnd_status, smsg);
        pump_ui_messages();
    }

    free(list.items);
    return 1;
}


static void browse_folder(HWND hwnd_owner, HWND hwnd_edit) {
    BROWSEINFOA bi;
    LPITEMIDLIST pidl;
    char path[MAX_PATH];

    memset(&bi, 0, sizeof(bi));
    bi.hwndOwner = hwnd_owner;
    bi.lpszTitle = "Startordner zum Verpacken auswaehlen:";
    bi.ulFlags = BIF_RETURNONLYFSDIRS;

    pidl = SHBrowseForFolderA(&bi);
    if (pidl != NULL) {
        if (SHGetPathFromIDListA(pidl, path)) {
            SetWindowTextA(hwnd_edit, path);
        }
        CoTaskMemFree(pidl);
    }
}

static void browse_save_target(HWND hwnd_owner, HWND hwnd_edit) {
    OPENFILENAMEA ofn;
    char path[MAX_PATH];
    path[0] = '\0';

    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_owner;
    ofn.lpstrFilter = "DiskPack Chunks (*.000)\0*.000\0Alle Dateien (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = sizeof(path);
    ofn.lpstrTitle = "Zielarchiv (Basisname) auswaehlen";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (GetSaveFileNameA(&ofn)) {
        size_t len = strlen(path);
        if (len > 4 && strcmp(path + len - 4, ".000") == 0) {
            path[len - 4] = '\0';
        }
        SetWindowTextA(hwnd_edit, path);
    }
}

static uint16_t get_selected_mode(HWND hwnd) {
    if (IsDlgButtonChecked(hwnd, IDC_RADIO_COMP) == BST_CHECKED) {
        return KDP_MODE_COMPRESSED;
    }
    return KDP_MODE_RAW;
}

static uint32_t get_selected_chunk_size(HWND hwnd) {
    if (IsDlgButtonChecked(hwnd, IDC_RADIO_720) == BST_CHECKED) {
        return KDP_CHUNK_720K;
    } else if (IsDlgButtonChecked(hwnd, IDC_RADIO_1200) == BST_CHECKED) {
        return KDP_CHUNK_1200K;
    } else if (IsDlgButtonChecked(hwnd, IDC_RADIO_CUSTOM) == BST_CHECKED) {
        char buf[32];
        unsigned long kib = 1440UL;
        GetWindowTextA(GetDlgItem(hwnd, IDC_CUSTOM_EDIT), buf, sizeof(buf));
        kib = strtoul(buf, NULL, 10);
        if (kib < 1UL) kib = 1440UL;
        return (uint32_t)(kib * 1024UL);
    }
    return KDP_CHUNK_1440K;
}

static void update_estimate_display(HWND hwnd) {
    char src[MAX_PATH];
    DWORD attr;
    EntryList list;
    uint32_t chunk_size;
    unsigned long est_chunks;
    char text[160];

    GetWindowTextA(GetDlgItem(hwnd, IDC_SRC_EDIT), src, sizeof(src));
    if (src[0] == '\0') {
        SetWindowTextA(GetDlgItem(hwnd, IDC_ESTIMATE_LBL), "Geschaetzte Teile: -");
        return;
    }

    attr = GetFileAttributesA(src);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        SetWindowTextA(GetDlgItem(hwnd, IDC_ESTIMATE_LBL), "Ungueltiger Quellordner");
        return;
    }

    memset(&list, 0, sizeof(list));
    scan_directory_recursive(src, "", &list);
    chunk_size = get_selected_chunk_size(hwnd);
    est_chunks = calculate_chunks_estimate(list.total_data_bytes, list.count, chunk_size);

    if (est_chunks > 0) {
        unsigned long last_idx = est_chunks - 1UL;
        if (get_selected_mode(hwnd) == KDP_MODE_COMPRESSED) {
            sprintf(text, "Max. Teile (unkompr.): %lu (.000 bis .%03lu) | %lu Eintr., %.2f MB (Kompr. aktiv)",
                    est_chunks, last_idx, list.count, (double)list.total_data_bytes / (1024.0 * 1024.0));
        } else {
            sprintf(text, "Geschaetzte Teile: %lu (.000 bis .%03lu) | %lu Eintraege, %.2f MB",
                    est_chunks, last_idx, list.count, (double)list.total_data_bytes / (1024.0 * 1024.0));
        }
    } else {
        strcpy(text, "Geschaetzte Teile: 0");
    }

    SetWindowTextA(GetDlgItem(hwnd, IDC_ESTIMATE_LBL), text);
    if (list.items) free(list.items);
}


static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static HFONT hFont = NULL;

    switch (msg) {
        case WM_CREATE: {
            HWND hCtrl;
            hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

            hCtrl = CreateWindowExA(0, "STATIC", "Startordner (Quellordner):", WS_CHILD | WS_VISIBLE,
                                    16, 16, 220, 18, hwnd, NULL, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                    16, 36, 380, 24, hwnd, (HMENU)IDC_SRC_EDIT, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "Durchsuchen...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                    404, 36, 92, 24, hwnd, (HMENU)IDC_SRC_BTN, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "STATIC", "Zielarchiv (Pfad + Basisname ohne .000):", WS_CHILD | WS_VISIBLE,
                                    16, 72, 300, 18, hwnd, NULL, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                    16, 92, 380, 24, hwnd, (HMENU)IDC_DST_EDIT, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "Durchsuchen...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                    404, 92, 92, 24, hwnd, (HMENU)IDC_DST_BTN, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "Pack-Modus / Kompression", WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                                    16, 128, 480, 52, hwnd, NULL, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "RAW (unkomprimiert)", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP,
                                    28, 148, 200, 20, hwnd, (HMENU)IDC_RADIO_RAW, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);
            CheckDlgButton(hwnd, IDC_RADIO_RAW, BST_CHECKED);

            hCtrl = CreateWindowExA(0, "BUTTON", "Datenkompression", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
                                    260, 148, 200, 20, hwnd, (HMENU)IDC_RADIO_COMP, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "Diskettenformat / Chunk-Groesse", WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                                    16, 188, 480, 118, hwnd, NULL, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "1440 KiB (3,5\" HD, Standard)", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP,
                                    28, 210, 220, 20, hwnd, (HMENU)IDC_RADIO_1440, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);
            CheckDlgButton(hwnd, IDC_RADIO_1440, BST_CHECKED);

            hCtrl = CreateWindowExA(0, "BUTTON", "720 KiB (3,5\" DD)", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
                                    28, 234, 220, 20, hwnd, (HMENU)IDC_RADIO_720, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "1200 KiB (5,25\" HD)", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
                                    260, 210, 220, 20, hwnd, (HMENU)IDC_RADIO_1200, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "Eigene Groesse (KiB):", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
                                    260, 234, 140, 20, hwnd, (HMENU)IDC_RADIO_CUSTOM, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "1440", WS_CHILD | WS_VISIBLE | ES_NUMBER,
                                    404, 232, 76, 22, hwnd, (HMENU)IDC_CUSTOM_EDIT, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "STATIC", "Geschaetzte Teile: -", WS_CHILD | WS_VISIBLE,
                                    28, 272, 456, 20, hwnd, (HMENU)IDC_ESTIMATE_LBL, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, PROGRESS_CLASSA, NULL, WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
                                    16, 320, 480, 24, hwnd, (HMENU)IDC_PROGRESS_BAR, NULL, NULL);
            SendMessageA(hCtrl, PBM_SETRANGE32, 0, 100);
            SendMessageA(hCtrl, PBM_SETPOS, 0, 0);

            hCtrl = CreateWindowExA(0, "STATIC", "Bereit.", WS_CHILD | WS_VISIBLE,
                                    16, 354, 480, 20, hwnd, (HMENU)IDC_STATUS_LBL, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);

            hCtrl = CreateWindowExA(0, "BUTTON", "Packen starten", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                    180, 386, 150, 32, hwnd, (HMENU)IDC_START_BTN, NULL, NULL);
            SendMessageA(hCtrl, WM_SETFONT, (WPARAM)hFont, TRUE);
            return 0;
        }

        case WM_COMMAND: {
            int wmId = LOWORD(wParam);
            int wmEvent = HIWORD(wParam);

            if (wmId == IDC_SRC_BTN && wmEvent == BN_CLICKED) {
                browse_folder(hwnd, GetDlgItem(hwnd, IDC_SRC_EDIT));
                update_estimate_display(hwnd);
            } else if (wmId == IDC_DST_BTN && wmEvent == BN_CLICKED) {
                browse_save_target(hwnd, GetDlgItem(hwnd, IDC_DST_EDIT));
            } else if ((wmId == IDC_SRC_EDIT || wmId == IDC_CUSTOM_EDIT) && wmEvent == EN_CHANGE) {
                update_estimate_display(hwnd);
            } else if ((wmId == IDC_RADIO_1440 || wmId == IDC_RADIO_720 ||
                        wmId == IDC_RADIO_1200 || wmId == IDC_RADIO_CUSTOM ||
                        wmId == IDC_RADIO_RAW || wmId == IDC_RADIO_COMP) && wmEvent == BN_CLICKED) {
                update_estimate_display(hwnd);
            } else if (wmId == IDC_START_BTN && wmEvent == BN_CLICKED) {
                char src[MAX_PATH];
                char dst[MAX_PATH];
                uint32_t csize;
                uint16_t mode;

                GetWindowTextA(GetDlgItem(hwnd, IDC_SRC_EDIT), src, sizeof(src));
                GetWindowTextA(GetDlgItem(hwnd, IDC_DST_EDIT), dst, sizeof(dst));
                csize = get_selected_chunk_size(hwnd);
                mode = get_selected_mode(hwnd);

                if (src[0] == '\0' || dst[0] == '\0') {
                    MessageBoxA(hwnd, "Bitte Startordner und Zielarchiv angeben!", "KLUTECH-DiskPack", MB_ICONWARNING);
                    return 0;
                }

                EnableWindow(GetDlgItem(hwnd, IDC_START_BTN), FALSE);
                SendMessageA(GetDlgItem(hwnd, IDC_PROGRESS_BAR), PBM_SETPOS, 0, 0);

                if (pack_archive_process(src, dst, csize, mode,
                                         GetDlgItem(hwnd, IDC_PROGRESS_BAR),
                                         GetDlgItem(hwnd, IDC_STATUS_LBL))) {
                    MessageBoxA(hwnd, "Archiv erfolgreich gepackt!", "KLUTECH-DiskPack", MB_ICONINFORMATION);
                } else {
                    MessageBoxA(hwnd, "Fehler beim Packen aufgetreten!", "KLUTECH-DiskPack", MB_ICONERROR);
                }
                EnableWindow(GetDlgItem(hwnd, IDC_START_BTN), TRUE);
            }
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static int parse_cli_args(const char *cmd, char args[][MAX_PATH], int max_args) {
    int count = 0;
    const char *p = cmd;
    while (*p && count < max_args) {
        int idx = 0;
        int in_quotes = 0;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (*p == '"') {
            in_quotes = 1;
            p++;
        }
        while (*p && idx < MAX_PATH - 1) {
            if (in_quotes) {
                if (*p == '"') {
                    p++;
                    break;
                }
            } else {
                if (*p == ' ' || *p == '\t') break;
            }
            args[count][idx++] = *p++;
        }
        args[count][idx] = '\0';
        count++;
    }
    return count;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    WNDCLASSEXA wc;
    HWND hwnd;
    MSG msg;
    char cli_args[4][MAX_PATH];
    int argc_cli;

    (void)hPrevInstance;

    argc_cli = parse_cli_args(lpCmdLine, cli_args, 4);
    if (argc_cli >= 2) {
        uint32_t csize = KDP_CHUNK_1440K;
        uint16_t mode = KDP_MODE_RAW;
        int a;

        for (a = 2; a < argc_cli; a++) {
            if (_stricmp(cli_args[a], "comp") == 0 ||
                _stricmp(cli_args[a], "-comp") == 0 ||
                _stricmp(cli_args[a], "/comp") == 0 ||
                _stricmp(cli_args[a], "1") == 0) {
                mode = KDP_MODE_COMPRESSED;
            } else if (_stricmp(cli_args[a], "raw") == 0 ||
                       _stricmp(cli_args[a], "-raw") == 0 ||
                       _stricmp(cli_args[a], "/raw") == 0 ||
                       _stricmp(cli_args[a], "0") == 0) {
                mode = KDP_MODE_RAW;
            } else {
                unsigned long kib = strtoul(cli_args[a], NULL, 10);
                if (kib >= 1UL) {
                    csize = (uint32_t)(kib * 1024UL);
                }
            }
        }

        if (pack_archive_process(cli_args[0], cli_args[1], csize, mode, NULL, NULL)) {
            return 0;
        }
        return 1;
    }

    InitCommonControls();

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "KDPACKWIN_CLASS";
    wc.hIcon = LoadIconA(NULL, IDI_APPLICATION);
    wc.hIconSm = LoadIconA(NULL, IDI_APPLICATION);

    if (!RegisterClassExA(&wc)) {
        return 1;
    }

    hwnd = CreateWindowExA(0, "KDPACKWIN_CLASS", "KLUTECH-DiskPack Packer (Win32)",
                           WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                           CW_USEDEFAULT, CW_USEDEFAULT, 526, 470,
                           NULL, NULL, hInstance, NULL);
    if (hwnd == NULL) {
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    return (int)msg.wParam;
}

