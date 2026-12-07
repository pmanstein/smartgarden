#pragma once
/* Water level sensor interface: distance sensor → water surface. */
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;
    esp_err_t (*init)(void);
    /* Filtered distance in mm (the driver averages/medians internally). */
    esp_err_t (*read_mm)(uint16_t *mm);
} sg_water_sensor_t;

/* The driver chosen in menuconfig → Smart Garden → Hardware drivers. */
extern const sg_water_sensor_t sg_water;

#ifdef __cplusplus
}
#endif
