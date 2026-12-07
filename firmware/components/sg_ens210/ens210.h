#pragma once
#include "esp_err.h"

esp_err_t ens210_init(void);
/* Single-shot measurement, blocks ~130 ms. */
esp_err_t ens210_read(float *temp_c, float *rh);
