#pragma once
/* Helpers for Sensirion SHT3x sensors (datasheet section 4.12 / 4.13). */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* CRC-8, polynomial 0x31, init 0xFF. */
uint8_t sensirion_crc8(const uint8_t *data, size_t len);

/* Decode a 6 byte measurement (T msb, lsb, crc, RH msb, lsb, crc).
 * Returns false on a CRC error. */
bool sht3x_decode(const uint8_t b[6], float *temp_c, float *rh);

#ifdef __cplusplus
}
#endif
