#ifndef KDP_PACK_CORE_H
#define KDP_PACK_CORE_H

/*
 * kdp_pack_core.h
 * Gemeinsame Kern-Typen und -Funktionen des KLUTECH-DiskPack Packers (Win32).
 * Enthaelt Ordner-Scan, Archiv-/Chunk-Erstellung (NAME.000 bis NAME.00x),
 * CRC32-Pruefsummen und streifenweises Lesen/Schreiben mit kleinen Puffern.
 * Enthaelt keinerlei Win32-UI-Elemente (Fenster, Steuerelemente, Messageboxen).
 */

#include <windows.h>
#include <stddef.h>
#include <stdint.h>

#include "kdp_format.h"

#define KDP_PACK_DEFAULT_CHUNK_SIZE KDP_CHUNK_1440K /* 1474560 Bytes = 1440 * 1024 */
#define KDP_PACK_IO_BUF_SIZE        4096U           /* Lese-/Schreibpuffer-Groesse */

/* Ein Datei-/Ordnereintrag im Archiv. */
typedef struct {
    char     rel_path[KDP_MAX_PATH_83]; /* Relativer Pfad im Archiv (8.3-kompatibel) */
    char     full_path[MAX_PATH];       /* Vollstaendiger Quell-Pfad am Dateisystem */
    uint32_t size;                      /* Unkomprimierte Dateigroesse in Bytes */
    uint32_t crc32;                     /* CRC32 der unkomprimierten Datei */
    uint16_t flags;                     /* Siehe KDP_FLAG_DIR in kdp_format.h */
} PackFileEntry;

/* Dynamische Liste aller zu packenden Eintraege. */
typedef struct {
    PackFileEntry *items;
    unsigned long  count;
    unsigned long  capacity;
    uint32_t       total_data_bytes; /* Summe aller Datei-Groessen (ohne Ordner) */
} EntryList;

/*
 * Fortschritts-Rueckmeldung waehrend des Packvorgangs.
 * done_bytes / total_bytes : verarbeitete / gesamte unkomprimierte Nutzdaten-Bytes
 * pct                      : Prozentwert (0 .. 100)
 * status_msg               : aktueller Status- oder Fehlertext (kann NULL sein)
 * Rueckgabe 0 bricht den Packvorgang ab, 1 fuehrt ihn fort.
 */
typedef int (*kdp_pack_progress_cb)(unsigned long done_bytes, unsigned long total_bytes,
                                    int pct, const char *status_msg, void *user_data);

/*
 * Scannt root_dir rekursiv und fuegt alle Dateien/Ordner zu list hinzu.
 * Rueckgabe 1 bei Erfolg, 0 bei Fehler.
 * list muss anschliessend mit kdp_pack_entry_list_free() freigegeben werden.
 */
int kdp_pack_scan_directory(const char *root_dir, EntryList *list);

/* Gibt alle Ressourcen von list frei (intern alloziertes items-Array). */
void kdp_pack_entry_list_free(EntryList *list);

/*
 * Schaetzt die Anzahl der Archiv-Teile (NAME.000 ... NAME.00x)
 * fuer total_data_bytes Nutzdaten bei entry_count Eintraegen.
 */
unsigned long kdp_pack_estimate_chunks(uint32_t total_data_bytes, unsigned long entry_count,
                                       uint32_t chunk_size);

/*
 * Erstellt das Archiv in Chunks (NAME.000 bis NAME.00x).
 * mode: KDP_MODE_RAW (0) oder KDP_MODE_COMPRESSED (1, ueber kdp_comp.h).
 * Rueckgabe 1 bei Erfolg, 0 bei Fehler.
 */
int kdp_pack_create_archive(const char *src_dir, const char *dst_prefix,
                            uint32_t chunk_size, uint16_t mode,
                            kdp_pack_progress_cb progress_cb, void *user_data);

#endif /* KDP_PACK_CORE_H */
