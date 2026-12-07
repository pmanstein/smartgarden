#pragma once
#include "esp_err.h"
#include <stdint.h>

esp_err_t vl6180x_init(void);
/* Single range measurement in mm. Returns ESP_FAIL on range error. */
esp_err_t vl6180x_range(uint16_t *mm);
/* Median of n measurements (n <= 9). */
esp_err_t vl6180x_range_median(int n, uint16_t *mm);
