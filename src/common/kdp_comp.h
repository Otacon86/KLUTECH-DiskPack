#ifndef KDP_COMP_H
#define KDP_COMP_H

#include <stdint.h>

/*
 * Kompakte streambasierte Block-LZSS-Kompression fuer KLUTECH-DiskPack.
 * - Arbeitet auf Bloecken bis KDP_COMP_BLOCK_SIZE (4096 Bytes).
 * - Benoetigt fuer Dekompression unter 16-Bit MS-DOS 6.00 keinen Zusatz-RAM
 *   ausser Eingabe- und Ausgabepuffer (je 4096 Bytes).
 */

#ifndef KDP_DECOMPRESS_ONLY
/*
 * Komprimiert 'in' (in_len <= 4096) nach 'out' (max out_cap Bytes).
 * Rueckgabewert:
 *   > 0 und < in_len : komprimierte Laenge in 'out'
 *   0                : Daten nicht sinnvoll komprimierbar -> Block RAW speichern
 */
uint16_t kdp_comp_compress_block(const uint8_t *in, uint16_t in_len,
                                 uint8_t *out, uint16_t out_cap);
#endif

/*
 * Dekomprimiert 'in' (comp_len Bytes) nach 'out' (erwartete raw_len Bytes).
 * Rueckgabewert: 1 bei Erfolg, 0 bei beschaedigtem/ungueltigem Block.
 */
int kdp_comp_decompress_block(const uint8_t *in, uint16_t comp_len,
                              uint8_t *out, uint16_t raw_len);

#endif
