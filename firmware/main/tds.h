#pragma once
#include "esp_err.h"

esp_err_t tds_init(int gpio);
/* Average probe voltage in volts. */
esp_err_t tds_read_voltage(float *volts);
/* Convert probe voltage to TDS (ppm, 500 scale) at 25 °C.
 * temp_c: water temperature for compensation, factor: calibration factor. */
float tds_from_voltage(float volts, float temp_c, float factor);
