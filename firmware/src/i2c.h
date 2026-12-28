#ifndef I2C_H
#define I2C_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    I2C_OK,
    I2C_NACK,        /* nobody answered, or the device refused a byte */
    I2C_TIMEOUT,     /* bus stuck, or clock stretched for too long */
    I2C_BUS_ERROR,   /* misplaced start or stop, or arbitration lost */
    I2C_BAD_ARGUMENT
} i2c_status_t;

/* Master mode with 7-bit addresses. All calls block, but never longer than a
   few timeouts of I2C_TIMEOUT_MS each. */
void i2c_init(uint32_t pclk_hz, uint32_t speed_hz);

i2c_status_t i2c_write(uint8_t address, const uint8_t *data, size_t length);
i2c_status_t i2c_read(uint8_t address, uint8_t *data, size_t length);

/* Writes, then reads after a repeated start: the usual register access. */
i2c_status_t i2c_write_read(uint8_t address, const uint8_t *out, size_t out_length, uint8_t *in,
                            size_t in_length);

/* Checks whether a device answers at this address. */
i2c_status_t i2c_probe(uint8_t address);

const char *i2c_status_name(i2c_status_t status);

#endif
