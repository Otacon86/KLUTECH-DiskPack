#ifndef KDP_FORMAT_H
#define KDP_FORMAT_H

#include <stdint.h>

#define KDP_MAGIC         "KDP1"
#define KDP_VERSION       1U
#define KDP_CHUNK_720K    737280UL  /* 720 * 1024 Bytes */
#define KDP_CHUNK_1200K   1228800UL /* 1200 * 1024 Bytes */
#define KDP_CHUNK_1440K   1474560UL /* 1440 * 1024 Bytes */
#define KDP_IO_BUF_SIZE   4096U
#define KDP_MAX_PATH_83   108

#define KDP_FLAG_DIR      0x0001U

#if defined(_MSC_VER) || defined(__WATCOMC__) || defined(__GNUC__)
#pragma pack(push, 1)
#endif

typedef struct {
    char     magic[4];
    uint16_t version;
    uint32_t chunk_size;
    uint32_t total_size;
    uint32_t total_crc;
    uint32_t entry_count;
} kdp_header_t;

typedef struct {
    uint32_t crc32;
    uint16_t flags;
    uint16_t name_len;
    char     name[KDP_MAX_PATH_83];
    uint32_t data_size;
} kdp_entry_t;

#if defined(_MSC_VER) || defined(__WATCOMC__) || defined(__GNUC__)
#pragma pack(pop)
#endif

#endif