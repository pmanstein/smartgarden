#pragma once
#include "esp_err.h"

esp_err_t tds_init(int gpio);
/* Average probe voltage in volts. */
esp_err_t tds_read_voltage(float *volts);
