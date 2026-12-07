#include "sensirion.h"

uint8_t sensirion_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
    return crc;
}

bool sht3x_decode(const uint8_t b[6], float *temp_c, float *rh)
{
    if (sensirion_crc8(&b[0], 2) != b[2] || sensirion_crc8(&b[3], 2) != b[5]) return false;
    uint16_t rt = (uint16_t)(b[0] << 8 | b[1]);
    uint16_t rhum = (uint16_t)(b[3] << 8 | b[4]);
    *temp_c = -45.0f + 175.0f * (float)rt / 65535.0f;
    *rh = 100.0f * (float)rhum / 65535.0f;
    return true;
}
