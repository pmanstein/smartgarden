#pragma once
/* Battery backed real time clock interface. Times are UTC. */
#include <time.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;
    esp_err_t (*init)(void);
    /* ESP_ERR_INVALID_STATE if the clock was never set or lost its time. */
    esp_err_t (*get)(time_t *utc);
    esp_err_t (*set)(time_t utc);
} sg_rtc_t;

/* The driver chosen in menuconfig → Smart Garden → Hardware drivers. */
extern const sg_rtc_t sg_rtc;

#ifdef __cplusplus
}
#endif
