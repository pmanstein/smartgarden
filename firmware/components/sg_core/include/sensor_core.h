#pragma once
/* Sensor aggregation without RTOS: reads the HAL drivers and derives TDS/EC. */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "sg_climate.h"
#include "sg_water.h"
#include "sg_tds.h"

#ifdef __cplusplus
extern "C" {
#endif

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

/* The drivers in use. NULL = not fitted. */
typedef struct {
    const sg_climate_sensor_t *climate;
    const sg_water_sensor_t *water;
    const sg_tds_probe_t *tds;
} sg_sensor_set_t;

/* Initialise every driver in s; a driver whose init fails is set to NULL. */
void sensor_core_init(sg_sensor_set_t *s);

/* One measurement round. v holds the previous values on entry: values of a
 * sensor that is not fitted stay untouched, a failed read clears its valid flag
 * but keeps the last value. */
void sensor_core_measure(const sg_sensor_set_t *s, sensor_values_t *v, float tds_factor);

/* Water temperature for TDS compensation: air temperature if valid, else 25 °C. */
float sensor_core_water_temp(const sensor_values_t *v);

/* Calibration factor from a probe voltage measured in a reference solution.
 * ESP_ERR_INVALID_RESPONSE: probe reads < 10 ppm (not in the solution),
 * ESP_ERR_INVALID_ARG: factor outside 0.5..2. */
esp_err_t sensor_core_tds_factor(float volts, float water_temp_c, uint16_t ref_ppm, float *factor);

#ifdef __cplusplus
}
#endif
