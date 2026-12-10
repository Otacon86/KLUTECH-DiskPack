#ifndef KDP_FORMAT_H
#define KDP_FORMAT_H

#include <string.h>
#include <stdint.h>

// Magic number for KDP format
#define KDP_MAGIC "KDP1"
#define KDP_VERSION 0x0001

// Container header
typedef struct {
    char magic[4];
    uint16_t version;
    uint32_t chunk_size;
    uint32_t total_size;
    uint32_t total_crc;
    uint32_t entry_count;
} kdp_header_t;

// Entry structure
typedef struct {
    uint32_t crc32;
    uint16_t flags;
    uint16_t name_len;
    char name[256];
} kdp_entry_t;

// Helper functions
void draw_progress_bar(double percent);
void convert_to_8_3(const char *input, char *output);

#endif // KDP_FORMAT_H