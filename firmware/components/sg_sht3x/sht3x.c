/* Sensirion SHT30/31/35 humidity & temperature sensor, single shot mode. */
#include "sg_climate.h"
#include "sensirion.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define CMD_MEAS_HIGH     0x2400   /* high repeatability, no clock stretching */
#define CMD_SOFT_RESET    0x30A2
#define CMD_READ_STATUS   0xF32D

static const char *TAG = "sht3x";
static i2c_master_dev_handle_t s_dev;
static bool s_ok;

static esp_err_t cmd(uint16_t c)
{
    uint8_t b[2] = {c >> 8, c & 0xFF};
    return i2c_master_transmit(s_dev, b, 2, 100);
}

static esp_err_t init(void)
{
    esp_err_t err = i2c_bus_add(CONFIG_SG_SHT3X_ADDR, &s_dev);
    if (err != ESP_OK) return err;
    err = cmd(CMD_SOFT_RESET);
    vTaskDelay(pdMS_TO_TICKS(5));
    uint8_t st[3];
    if (err == ESP_OK) err = cmd(CMD_READ_STATUS);
    if (err == ESP_OK) err = i2c_master_receive(s_dev, st, 3, 100);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "not responding at 0x%02x: %s", CONFIG_SG_SHT3X_ADDR, esp_err_to_name(err));
        return err;
    }
    if (sensirion_crc8(st, 2) != st[2]) {
        ESP_LOGE(TAG, "status CRC error");
        return ESP_ERR_INVALID_CRC;
    }
    s_ok = true;
    ESP_LOGI(TAG, "ready at 0x%02x", CONFIG_SG_SHT3X_ADDR);
    return ESP_OK;
}

static esp_err_t read(float *temp_c, float *rh)
{
    if (!s_ok) return ESP_ERR_INVALID_STATE;
    esp_err_t err = cmd(CMD_MEAS_HIGH);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(20));   /* max. 15.5 ms */
    uint8_t b[6];
    err = i2c_master_receive(s_dev, b, 6, 100);
    if (err != ESP_OK) return err;
    if (!sht3x_decode(b, temp_c, rh)) return ESP_ERR_INVALID_CRC;
    if (*rh > 100.0f) *rh = 100.0f;
    return ESP_OK;
}

const sg_climate_sensor_t sg_climate = {
    .name = "SHT3x",
    .init = init,
    .read = read,
};
