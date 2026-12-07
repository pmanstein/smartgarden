#include "wsen_hids_calc.h"

uint8_t wsen_hids_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
    return crc;
}

bool wsen_hids_decode(const uint8_t b[6], float *temp_c, float *rh)
{
    if (wsen_hids_crc8(&b[0], 2) != b[2] || wsen_hids_crc8(&b[3], 2) != b[5]) return false;
    uint16_t st = (uint16_t)(b[0] << 8 | b[1]);
    uint16_t srh = (uint16_t)(b[3] << 8 | b[4]);
    float h = -6.0f + 125.0f * (float)srh / 65535.0f;
    *temp_c = -45.0f + 175.0f * (float)st / 65535.0f;
    *rh = h < 0.0f ? 0.0f : h > 100.0f ? 100.0f : h;
    return true;
}
