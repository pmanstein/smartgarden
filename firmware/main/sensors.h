#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    bool th_valid;
    float temperature;   /* °C */
    float humidity;      /* % */
    bool water_valid;
    uint16_t water_mm;   /* distance sensor -> water surface */
    bool tds_valid;
    float tds_ppm;       /* 25 °C compensated, 500 scale */
    float ec_ms;         /* mS/cm */
    float tds_volts;
} sensor_values_t;

typedef void (*sensors_cb_t)(void);

/* Initialise all sensors (missing ones are logged and skipped) and start the poll task. */
void sensors_start(sensors_cb_t on_update);
void sensors_get(sensor_values_t *out);
/* Trigger an immediate measurement. */
void sensors_request(void);
/* Calibrate the TDS factor with a reference solution of ref_ppm (500 scale). */
esp_err_t sensors_tds_calibrate(uint16_t ref_ppm);
