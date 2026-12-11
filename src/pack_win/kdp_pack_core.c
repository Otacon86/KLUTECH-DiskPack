#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kdp_format.h"
#include "kdp_comp.h"
#include "crc32.h"
#include "kdp_pack_core.h"

/*
 * kdp_pack_core.c
 * Kern des KLUTECH-DiskPack Packers (Win32).
 * - Rekursiver Ordner-Scan mit CRC32-Berechnung pro Datei
 * - Archiv- und Chunk-Erstellung: NAME.000 bis NAME.00x
 *   (Standard-Chunk-Groesse: 1474560 Bytes = 1440 * 1024)
 * - Modus aus kdp_format.h: KDP_MODE_RAW (0) vs. KDP_MODE_COMPRESSED (1)
 *   mit Kompression ueber kdp_comp.h
 * - Streifenweises Lesen/Schreiben mit kleinen Puffern (KDP_IO_BUF_SIZE = 4096)
 * - CRC32-Pruefsumme ueber alle unkomprimierten Nutzdaten (crc32.h, unsigned long)
 *
 * Keine Win32-UI-Elemente. Fortschritt/Status wird ueber einen Callback
 * (kdp_pack_progress_cb) zur UI-Schicht zurueckgemeldet.
 */

/* ------------------------------------------------------------------ */
/* Chunk-Schreiber: schreibt streifenweise in NAME.000, NAME.001, ... */
/* ------------------------------------------------------------------ */

typedef struct {
    char          prefix[MAX_PATH];    /* Basisname ohne .000-Endung */
    uint32_t      chunk_size;          /* Max. Bytes pro Chunk */
    unsigned long current_chunk_idx;   /* Aktueller Chunk-Index (0-basiert) */
    unsigned long current_chunk_written; /* Bereits geschriebene Bytes im aktuellen Chunk */
    FILE         *fp;                  /* Geoffnete Chunk-Datei */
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

/* Vorwärtsdeklaration (wird im Ordner-Scan vor der eigentlichen Definition benötigt) */
static uint32_t compute_file_crc(const char *path);

/* ------------------------------------------------------------------ */
/* Eintrags-Liste                                                     */
/* ------------------------------------------------------------------ */

static int entry_list_add(EntryList *list, const char *rel, const char *full,
                          uint32_t size, uint32_t crc, uint16_t flags) {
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

/* ------------------------------------------------------------------ */
/* Rekursiver Ordner-Scan (Win32 FindFirstFileA/FindNextFileA)        */
/* ------------------------------------------------------------------ */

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

int kdp_pack_scan_directory(const char *root_dir, EntryList *list) {
    memset(list, 0, sizeof(*list));
    return scan_directory_recursive(root_dir, "", list);
}

void kdp_pack_entry_list_free(EntryList *list) {
    if (list->items != NULL) {
        free(list->items);
        list->items = NULL;
    }
    list->count = 0;
    list->capacity = 0;
    list->total_data_bytes = 0;
}

/* ------------------------------------------------------------------ */
/* Schätzung der Chunk-Anzahl                                         */
/* ------------------------------------------------------------------ */

unsigned long kdp_pack_estimate_chunks(uint32_t total_data_bytes, unsigned long entry_count,
                                       uint32_t chunk_size) {
    uint32_t total_stream;
    if (chunk_size == 0) return 1UL;
    total_stream = (uint32_t)sizeof(kdp_header_t) +
                   (uint32_t)(entry_count * sizeof(kdp_entry_t)) +
                   total_data_bytes;
    return (unsigned long)((total_stream + chunk_size - 1UL) / chunk_size);
}

/* ------------------------------------------------------------------ */
/* Archiv-Erstellung (Kern, ohne UI)                                  */
/* ------------------------------------------------------------------ */

int kdp_pack_create_archive(const char *src_dir, const char *dst_prefix,
                            uint32_t chunk_size, uint16_t mode,
                            kdp_pack_progress_cb progress_cb, void *user_data) {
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
    int ok = 1;

    if (mode != KDP_MODE_RAW && mode != KDP_MODE_COMPRESSED) {
        mode = KDP_MODE_RAW;
    }

    if (progress_cb != NULL &&
        !progress_cb(0, 0, 0, "Scanne Quellordner...", user_data)) {
        return 0;
    }

    memset(&list, 0, sizeof(list));

    if (!kdp_pack_scan_directory(src_dir, &list)) {
        if (progress_cb != NULL) {
            progress_cb(0, 0, 0, "Fehler beim Scannen!", user_data);
        }
        return 0;
    }

    if (list.count == 0) {
        if (progress_cb != NULL) {
            progress_cb(0, 0, 0, "Keine Dateien im Quellordner!", user_data);
        }
        kdp_pack_entry_list_free(&list);
        return 0;
    }

    /* Optional geforderte .000-Endung vom Basisnamen entfernen */
    strncpy(clean_prefix, dst_prefix, sizeof(clean_prefix) - 1);
    clean_prefix[sizeof(clean_prefix) - 1] = '\0';
    {
        size_t plen = strlen(clean_prefix);
        if (plen > 4 && strcmp(clean_prefix + plen - 4, ".000") == 0) {
            clean_prefix[plen - 4] = '\0';
        }
    }

    if (progress_cb != NULL) {
        char msg[160];
        sprintf(msg, (mode == KDP_MODE_COMPRESSED) ?
                "Erstelle komprimierte Archiv-Chunks..." :
                "Erstelle Archiv-Chunks (RAW)...");
        if (!progress_cb(0, 0, 0, msg, user_data)) {
            kdp_pack_entry_list_free(&list);
            return 0;
        }
    }

    if (!cw_init(&cw, clean_prefix, chunk_size)) {
        if (progress_cb != NULL) {
            progress_cb(0, 0, 0, "Fehler: Kann Zieldatei nicht anlegen!", user_data);
        }
        kdp_pack_entry_list_free(&list);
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
        if (progress_cb != NULL) {
            progress_cb(0, 0, 0, "Fehler beim Schreiben des Archiv-Headers!", user_data);
        }
        cw_close(&cw);
        kdp_pack_entry_list_free(&list);
        return 0;
    }

    for (i = 0UL; i < list.count && ok; i++) {
        kdp_entry_t ent;
        memset(&ent, 0, sizeof(ent));
        ent.crc32 = list.items[i].crc32;
        ent.flags = list.items[i].flags;
        ent.name_len = (uint16_t)strlen(list.items[i].rel_path);
        strncpy(ent.name, list.items[i].rel_path, sizeof(ent.name) - 1);
        ent.data_size = list.items[i].size;

        if (!cw_write_bytes(&cw, &ent, sizeof(ent))) {
            ok = 0;
            break;
        }

        if (!(list.items[i].flags & KDP_FLAG_DIR) && list.items[i].size > 0) {
            FILE *in_fp = fopen(list.items[i].full_path, "rb");
            unsigned char buf[KDP_IO_BUF_SIZE];
            unsigned char comp_buf[KDP_IO_BUF_SIZE];
            size_t n;

            if (in_fp == NULL) {
                ok = 0;
                break;
            }

            while ((n = fread(buf, 1, sizeof(buf), in_fp)) > 0) {

/* ------------------------------------------------------------------ */
                /* CRC32 immer über die originalen unkomprimierten Nutzdaten */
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
                            ok = 0;
                            break;
                        }
                        compressed_bytes += (unsigned long)sizeof(blk) + (unsigned long)clen;
                    } else {
                        blk.comp_len = (uint16_t)n;
                        if (!cw_write_bytes(&cw, &blk, sizeof(blk)) ||
                            !cw_write_bytes(&cw, buf, n)) {
                            fclose(in_fp);
                            ok = 0;
                            break;
                        }
                        compressed_bytes += (unsigned long)sizeof(blk) + (unsigned long)n;
                    }
                } else {
                    if (!cw_write_bytes(&cw, buf, n)) {
                        fclose(in_fp);
                        ok = 0;
                        break;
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
                        if (progress_cb != NULL) {
                            char smsg[160];
                            sprintf(smsg, "Verpacke: %s (%d%%)", list.items[i].rel_path, pct);
                            if (!progress_cb(done_bytes, list.total_data_bytes, pct, smsg, user_data)) {
                                ok = 0;
                            }
                        }
                    }
                }
            }
            fclose(in_fp);
        }
    }

    cw_close(&cw);

    if (!ok) {
        kdp_pack_entry_list_free(&list);
        return 0;
    }

    /* Gesamt-CRC32 in den Header des ersten Chunks zurückschreiben */
    hdr.total_crc = kdp_crc32_final(running_total_crc);

    cw_build_filename(clean_prefix, 0UL, first_chunk_path, sizeof(first_chunk_path));
    fp_hdr = fopen(first_chunk_path, "r+b");
    if (fp_hdr != NULL) {
        fseek(fp_hdr, 0L, SEEK_SET);
        fwrite(&hdr, 1, sizeof(hdr), fp_hdr);
        fclose(fp_hdr);
    }

    if (progress_cb != NULL) {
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
        progress_cb(done_bytes, list.total_data_bytes, 100, smsg, user_data);
    }

    kdp_pack_entry_list_free(&list);
    return 1;
}

/* CRC32 über einzelne Datei (streifenweise, kleiner Puffer)          */
/* ------------------------------------------------------------------ */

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


