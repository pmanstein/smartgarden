#pragma once
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* UTC broken-down time to unix time (timegm is not available in newlib).
 * Uses tm_year, tm_mon, tm_mday, tm_hour, tm_min, tm_sec only. */
time_t sg_timegm(const struct tm *tm);

static inline uint8_t sg_bcd2bin(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static inline uint8_t sg_bin2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

#ifdef __cplusplus
}
#endif
