#ifndef CRC32_H
#define CRC32_H

#include <stddef.h>
#include <stdint.h>

#define CRC32_INIT 0u

/* CRC-32 as used by zip and Ethernet. Pass the previous result to continue. */
uint32_t crc32(uint32_t crc, const void *data, size_t length);

#endif
