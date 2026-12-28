#ifndef IMAGE_H
#define IMAGE_H

#include <stdbool.h>
#include <stdint.h>

#define IMAGE_MAGIC 0x31474D49u /* "IMG1" */

/* Located at 0x08000100. Size and CRC are written after linking by
   tools/finalize_image.py; the CRC covers the image with this field as zero. */
typedef struct {
    uint32_t magic;
    uint32_t version; /* major << 16 | minor << 8 | patch */
    uint32_t size;
    uint32_t crc;
    char revision[16]; /* source revision, "+" at the end: modified files */
} image_header_t;

typedef enum { IMAGE_OK, IMAGE_NOT_FINALIZED, IMAGE_CORRUPT } image_status_t;

const image_header_t *image_header(void);

/* Compares the program memory with its checksum; about 25 ms for 128 KB. */
image_status_t image_check(void);

#endif
