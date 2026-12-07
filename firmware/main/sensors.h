#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "sensor_core.h"   /* sensor_values_t, sg_sensor_set_t */

typedef void (*sensors_cb_t)(void);

/* Initialise the given drivers (missing ones are logged and skipped) and start the poll task. */
void sensors_start(const sg_sensor_set_t *hw, sensors_cb_t on_update);
void sensors_get(sensor_values_t *out);
/* Trigger an immediate measurement. */
void sensors_request(void);
/* Calibrate the TDS factor with a reference solution of ref_ppm (500 scale). */
esp_err_t sensors_tds_calibrate(uint16_t ref_ppm);
