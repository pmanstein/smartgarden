/* Würth Elektronik WSEN-HIDS 2525020210002 humidity & temperature sensor.
 * Command based, no clock stretching: the sensor NACKs reads while measuring. */
#include "sg_climate.h"
#include "wsen_hids_calc.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define HIDS_ADDR          0x44
#define CMD_MEAS_HIGH      0xFD   /* high repeatability, max. 8.4 ms */
#define CMD_SERIAL         0x89
#define CMD_SOFT_RESET     0x94

static const char *TAG = "wsen_hids";
static i2c_master_dev_handle_t s_dev;
static bool s_ok;

static esp_err_t cmd(uint8_t c)
{
    return i2c_master_transmit(s_dev, &c, 1, 100);
}

static esp_err_t init(void)
{
    esp_err_t err = i2c_bus_add(HIDS_ADDR, &s_dev);
    if (err != ESP_OK) return err;
    err = cmd(CMD_SOFT_RESET);
    vTaskDelay(pdMS_TO_TICKS(5));
    uint8_t sn[6];
    if (err == ESP_OK) err = cmd(CMD_SERIAL);
    vTaskDelay(pdMS_TO_TICKS(2));
    if (err == ESP_OK) err = i2c_master_receive(s_dev, sn, sizeof(sn), 100);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "not responding: %s", esp_err_to_name(err));
        return err;
    }
    if (wsen_hids_crc8(&sn[0], 2) != sn[2] || wsen_hids_crc8(&sn[3], 2) != sn[5]) {
        ESP_LOGE(TAG, "serial number CRC error");
        return ESP_ERR_INVALID_CRC;
    }
    s_ok = true;
    ESP_LOGI(TAG, "ready, serial %02x%02x%02x%02x", sn[0], sn[1], sn[3], sn[4]);
    return ESP_OK;
}

static esp_err_t read(float *temp_c, float *rh)
{
    if (!s_ok) return ESP_ERR_INVALID_STATE;
    esp_err_t err = cmd(CMD_MEAS_HIGH);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(10));
    uint8_t b[6];
    err = i2c_master_receive(s_dev, b, sizeof(b), 100);
    if (err != ESP_OK) return err;
    return wsen_hids_decode(b, temp_c, rh) ? ESP_OK : ESP_ERR_INVALID_CRC;
}

const sg_climate_sensor_t sg_climate = {
    .name = "WSEN-HIDS",
    .init = init,
    .read = read,
};
