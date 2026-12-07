#include "i2c_bus.h"
#include "esp_log.h"

static i2c_master_bus_handle_t s_bus;

esp_err_t i2c_bus_init(int sda, int scl)
{
    i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    return i2c_new_master_bus(&cfg, &s_bus);
}

esp_err_t i2c_bus_add(uint8_t addr, i2c_master_dev_handle_t *out)
{
    i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 100000,
    };
    return i2c_master_bus_add_device(s_bus, &dev, out);
}

bool i2c_bus_probe(uint8_t addr)
{
    return i2c_master_probe(s_bus, addr, 50) == ESP_OK;
}
