#pragma once
/* Helpers for the Würth Elektronik WSEN-HIDS 2525020210002 humidity sensor
 * (user manual sections on CRC and conversion). */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* CRC-8, polynomial 0x31, init 0xFF, no reflection, no final XOR. */
uint8_t wsen_hids_crc8(const uint8_t *data, size_t len);

/* Decode a 6 byte measurement (T msb, lsb, crc, RH msb, lsb, crc).
 * RH is clamped to 0..100 % as the manual recommends. Returns false on a CRC error. */
bool wsen_hids_decode(const uint8_t b[6], float *temp_c, float *rh);

#ifdef __cplusplus
}
#endif
