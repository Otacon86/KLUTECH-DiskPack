#include "crc32.h"

static uint32_t kdp_crc_table[256];
static int kdp_crc_table_ready = 0;

static void kdp_build_crc_table(void) {
    uint32_t i, j, c;
    for (i = 0U; i < 256U; i++) {
        c = i;
        for (j = 0U; j < 8U; j++) {
            if (c & 1U) {
                c = 0xEDB88320UL ^ (c >> 1);
            } else {
                c = c >> 1;
            }
        }
        kdp_crc_table[i] = c;
    }
    kdp_crc_table_ready = 1;
}

uint32_t kdp_crc32_init(void) {
    if (!kdp_crc_table_ready) {
        kdp_build_crc_table();
    }
    return 0xFFFFFFFFUL;
}

uint32_t kdp_crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    size_t i;
    uint32_t c = crc;
    if (!kdp_crc_table_ready) {
        kdp_build_crc_table();
    }
    for (i = 0; i < len; i++) {
        c = kdp_crc_table[(c ^ (uint32_t)data[i]) & 0xFFU] ^ (c >> 8);
    }
    return c;
}

uint32_t kdp_crc32_final(uint32_t crc) {
    return crc ^ 0xFFFFFFFFUL;
}

