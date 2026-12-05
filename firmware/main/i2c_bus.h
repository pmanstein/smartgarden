#pragma once
#include "driver/i2c_master.h"

esp_err_t i2c_bus_init(int sda, int scl);
/* Add a 7-bit device at 100 kHz. */
esp_err_t i2c_bus_add(uint8_t addr, i2c_master_dev_handle_t *out);
/* Probe whether an address answers. */
bool i2c_bus_probe(uint8_t addr);
