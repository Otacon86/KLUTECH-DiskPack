#include "kdp_comp.h"
#include "kdp_format.h"
#include <stddef.h>

#define KDP_LZ_HASH_BITS  10U
#define KDP_LZ_HASH_SIZE  (1U << KDP_LZ_HASH_BITS)
#define KDP_LZ_HASH_MASK  (KDP_LZ_HASH_SIZE - 1U)
#define KDP_LZ_MIN_MATCH  3U
#define KDP_LZ_MAX_MATCH  18U
#define KDP_LZ_MAX_CHAIN  16U

#ifndef KDP_DECOMPRESS_ONLY
static uint16_t kdp_lz_hash3(const uint8_t *p) {
    uint16_t h = (uint16_t)p[0];
    h = (uint16_t)(((h * 251U) ^ (uint16_t)p[1]) & KDP_LZ_HASH_MASK);
    h = (uint16_t)(((h * 251U) ^ (uint16_t)p[2]) & KDP_LZ_HASH_MASK);
    return h;
}

uint16_t kdp_comp_compress_block(const uint8_t *in, uint16_t in_len,
                                 uint8_t *out, uint16_t out_cap) {
    int16_t head[KDP_LZ_HASH_SIZE];
    int16_t prev[KDP_COMP_BLOCK_SIZE];
    uint16_t in_pos = 0U;
    uint16_t out_pos = 0U;
    uint16_t i;

    if (in == NULL || out == NULL || in_len == 0U || in_len > KDP_COMP_BLOCK_SIZE || out_cap == 0U) {
        return 0U;
    }

    for (i = 0U; i < KDP_LZ_HASH_SIZE; i++) {
        head[i] = -1;
    }
    for (i = 0U; i < in_len; i++) {
        prev[i] = -1;
    }

    while (in_pos < in_len) {
        uint16_t flag_pos;
        uint8_t flags = 0U;
        uint8_t bit;

        if (out_pos >= out_cap) {
            return 0U;
        }
        flag_pos = out_pos++;

        for (bit = 0U; bit < 8U && in_pos < in_len; bit++) {
            uint16_t best_len = 0U;
            uint16_t best_dist = 0U;

            if (in_pos + KDP_LZ_MIN_MATCH <= in_len) {
                uint16_t h = kdp_lz_hash3(in + in_pos);
                int16_t cand = head[h];
                uint16_t steps = 0U;
                uint16_t max_len = (uint16_t)(in_len - in_pos);
                if (max_len > KDP_LZ_MAX_MATCH) {
                    max_len = KDP_LZ_MAX_MATCH;
                }

                /* RLE-Schnellpruefung: Wiederholung des vorherigen Bytes (dist = 1) */
                if (in_pos > 0U && in[in_pos] == in[in_pos - 1U]) {
                    uint16_t rle_len = 0U;
                    while (rle_len < max_len && in[in_pos + rle_len] == in[in_pos - 1U]) {
                        rle_len++;
                    }
                    if (rle_len >= KDP_LZ_MIN_MATCH) {
                        best_len = rle_len;
                        best_dist = 1U;
                    }
                }

                while (cand >= 0 && steps < KDP_LZ_MAX_CHAIN && best_len < max_len) {
                    uint16_t cpos = (uint16_t)cand;
                    uint16_t dist = (uint16_t)(in_pos - cpos);
                    if (dist >= 1U && dist <= KDP_COMP_BLOCK_SIZE) {
                        if (in[cpos] == in[in_pos] &&
                            in[cpos + 1U] == in[in_pos + 1U] &&
                            in[cpos + 2U] == in[in_pos + 2U]) {
                            uint16_t mlen = 3U;
                            while (mlen < max_len && in[cpos + mlen] == in[in_pos + mlen]) {
                                mlen++;
                            }
                            if (mlen > best_len) {
                                best_len = mlen;
                                best_dist = dist;
                            }
                        }
                    }
                    cand = prev[cpos];
                    steps++;
                }

                prev[in_pos] = head[h];
                head[h] = (int16_t)in_pos;
            }

            if (best_len >= KDP_LZ_MIN_MATCH) {
                uint16_t d = (uint16_t)(best_dist - 1U);
                uint16_t l = (uint16_t)(best_len - KDP_LZ_MIN_MATCH);
                uint16_t k;

                if (out_pos + 2U > out_cap) {
                    return 0U;
                }
                flags |= (uint8_t)(1U << bit);
                out[out_pos++] = (uint8_t)(d & 0xFFU);
                out[out_pos++] = (uint8_t)(((d >> 8) & 0x0FU) | ((l & 0x0FU) << 4));

                for (k = 1U; k < best_len; k++) {
                    uint16_t p = (uint16_t)(in_pos + k);
                    if (p + KDP_LZ_MIN_MATCH <= in_len) {
                        uint16_t hk = kdp_lz_hash3(in + p);
                        prev[p] = head[hk];
                        head[hk] = (int16_t)p;
                    }
                }
                in_pos = (uint16_t)(in_pos + best_len);
            } else {
                if (out_pos + 1U > out_cap) {
                    return 0U;
                }
                out[out_pos++] = in[in_pos++];
            }
        }

        out[flag_pos] = flags;
    }

    if (out_pos >= in_len) {
        return 0U;
    }
    return out_pos;
}
#endif

int kdp_comp_decompress_block(const uint8_t *in, uint16_t comp_len,
                              uint8_t *out, uint16_t raw_len) {
    uint16_t in_pos = 0U;
    uint16_t out_pos = 0U;

    if (in == NULL || out == NULL || raw_len == 0U || raw_len > KDP_COMP_BLOCK_SIZE) {
        return 0;
    }
    if (comp_len == 0U || comp_len > raw_len) {
        return 0;
    }

    while (out_pos < raw_len) {
        uint8_t flags;
        uint8_t bit;

        if (in_pos >= comp_len) {
            return 0;
        }
        flags = in[in_pos++];

        for (bit = 0U; bit < 8U && out_pos < raw_len; bit++) {
            if (flags & (uint8_t)(1U << bit)) {
                uint8_t b0, b1;
                uint16_t dist, mlen, k;

                if (in_pos + 2U > comp_len) {
                    return 0;
                }
                b0 = in[in_pos++];
                b1 = in[in_pos++];
                dist = (uint16_t)(((uint16_t)b0 | (((uint16_t)(b1 & 0x0FU)) << 8)) + 1U);
                mlen = (uint16_t)(((b1 >> 4) & 0x0FU) + KDP_LZ_MIN_MATCH);

                if (dist == 0U || dist > out_pos || out_pos + mlen > raw_len) {
                    return 0;
                }
                for (k = 0U; k < mlen; k++) {
                    out[out_pos] = out[out_pos - dist];
                    out_pos++;
                }
            } else {
                if (in_pos >= comp_len) {
                    return 0;
                }
                out[out_pos++] = in[in_pos++];
            }
        }
    }

    if (in_pos != comp_len || out_pos != raw_len) {
        return 0;
    }
    return 1;
}

