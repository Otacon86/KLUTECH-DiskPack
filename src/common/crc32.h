#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>

// CRC32 table
extern const uint32_t crc32_table[256];

// CRC32 functions
uint32_t crc32_init(void);
uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len);
uint32_t crc32_final(uint32_t crc);

#endif // CRC32_H