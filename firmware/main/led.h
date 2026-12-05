#pragma once
#include "esp_err.h"
#include <stdint.h>

esp_err_t led_init(int gpio);
/* Fade to percentage 0..100. */
void led_set(uint8_t percent);
uint8_t led_get(void);
