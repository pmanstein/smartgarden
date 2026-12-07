#pragma once
#include <stdbool.h>
#include <time.h>
#include "esp_err.h"

esp_err_t mcp7940_init(void);
/* Read the RTC as UTC unix time. Returns ESP_ERR_INVALID_STATE if the clock was never set. */
esp_err_t mcp7940_get(time_t *t);
esp_err_t mcp7940_set(time_t t);
