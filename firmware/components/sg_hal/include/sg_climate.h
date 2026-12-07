#pragma once
/* Air temperature / humidity sensor interface. */
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;
    /* Probe and configure the sensor. An error means "not fitted". */
    esp_err_t (*init)(void);
    /* One measurement in °C and %RH. May block for a few hundred ms. */
    esp_err_t (*read)(float *temp_c, float *rh);
} sg_climate_sensor_t;

/* The driver chosen in menuconfig → Smart Garden → Hardware drivers. */
extern const sg_climate_sensor_t sg_climate;

#ifdef __cplusplus
}
#endif
