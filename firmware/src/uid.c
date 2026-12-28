#include "uid.h"

#include <stdint.h>

#include "board.h"

void uid_string(char out[UID_STRING_SIZE])
{
    static const char digits[] = "0123456789ABCDEF";
    const uint8_t *uid = (const uint8_t *)UID_BASE;

    for (uint32_t i = 0u; i < 12u; i++) {
        out[2u * i] = digits[uid[i] >> 4];
        out[(2u * i) + 1u] = digits[uid[i] & 0xFu];
    }
    out[24] = '\0';
}
