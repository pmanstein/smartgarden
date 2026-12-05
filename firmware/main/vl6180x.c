/* ST VL6180X time-of-flight proximity sensor (range only). */
#include "vl6180x.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define VL_ADDR                         0x29
#define SYSTEM_FRESH_OUT_OF_RESET       0x016
#define SYSTEM_INTERRUPT_CLEAR          0x015
#define SYSRANGE_START                  0x018
#define RESULT_RANGE_STATUS             0x04D
#define RESULT_INTERRUPT_STATUS_GPIO    0x04F
#define RESULT_RANGE_VAL                0x062
#define IDENTIFICATION_MODEL_ID         0x000

static const char *TAG = "vl6180x";
static i2c_master_dev_handle_t s_dev;
static bool s_ok;

static esp_err_t wr8(uint16_t reg, uint8_t v)
{
    uint8_t b[3] = {reg >> 8, reg & 0xFF, v};
    return i2c_master_transmit(s_dev, b, 3, 100);
}

static esp_err_t rd8(uint16_t reg, uint8_t *v)
{
    uint8_t a[2] = {reg >> 8, reg & 0xFF};
    return i2c_master_transmit_receive(s_dev, a, 2, v, 1, 100);
}

/* Mandatory private settings from ST application note AN4545,
 * followed by the recommended public settings. */
static const uint16_t k_init[][2] = {
    {0x0207, 0x01}, {0x0208, 0x01}, {0x0096, 0x00}, {0x0097, 0xfd},
    {0x00e3, 0x00}, {0x00e4, 0x04}, {0x00e5, 0x02}, {0x00e6, 0x01},
    {0x00e7, 0x03}, {0x00f5, 0x02}, {0x00d9, 0x05}, {0x00db, 0xce},
    {0x00dc, 0x03}, {0x00dd, 0xf8}, {0x009f, 0x00}, {0x00a3, 0x3c},
    {0x00b7, 0x00}, {0x00bb, 0x3c}, {0x00b2, 0x09}, {0x00ca, 0x09},
    {0x0198, 0x01}, {0x01b0, 0x17}, {0x01ad, 0x00}, {0x00ff, 0x05},
    {0x0100, 0x05}, {0x0199, 0x05}, {0x01a6, 0x1b}, {0x01ac, 0x3e},
    {0x01a7, 0x1f}, {0x0030, 0x00},
    /* recommended */
    {0x0011, 0x10}, /* GPIO1 interrupt output, active low */
    {0x010a, 0x30}, /* averaging period 48 */
    {0x003f, 0x46}, /* ALS analogue gain */
    {0x0031, 0xFF}, /* auto calibration period */
    {0x0040, 0x63}, /* ALS integration 100 ms */
    {0x002e, 0x01}, /* temperature calibration */
    {0x001b, 0x09}, /* ranging inter-measurement 100 ms */
    {0x003e, 0x31}, /* ALS inter-measurement 500 ms */
    {0x0014, 0x24}, /* new sample ready interrupt */
};

esp_err_t vl6180x_init(void)
{
    esp_err_t err = i2c_bus_add(VL_ADDR, &s_dev);
    if (err != ESP_OK) return err;
    uint8_t id = 0, fresh = 0;
    err = rd8(IDENTIFICATION_MODEL_ID, &id);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "not responding: %s", esp_err_to_name(err));
        return err;
    }
    if (id != 0xB4) ESP_LOGW(TAG, "unexpected model id 0x%02x", id);
    rd8(SYSTEM_FRESH_OUT_OF_RESET, &fresh);
    if (fresh == 1) {
        for (size_t i = 0; i < sizeof(k_init) / sizeof(k_init[0]); i++) {
            err = wr8(k_init[i][0], (uint8_t)k_init[i][1]);
            if (err != ESP_OK) return err;
        }
        wr8(SYSTEM_FRESH_OUT_OF_RESET, 0x00);
    }
    s_ok = true;
    ESP_LOGI(TAG, "ready");
    return ESP_OK;
}

esp_err_t vl6180x_range(uint16_t *mm)
{
    if (!s_ok) return ESP_ERR_INVALID_STATE;
    esp_err_t err = wr8(SYSRANGE_START, 0x01);
    if (err != ESP_OK) return err;
    uint8_t st = 0;
    for (int i = 0; i < 50; i++) {
        vTaskDelay(pdMS_TO_TICKS(5));
        if (rd8(RESULT_INTERRUPT_STATUS_GPIO, &st) == ESP_OK && (st & 0x07) == 0x04) break;
    }
    if ((st & 0x07) != 0x04) return ESP_ERR_TIMEOUT;
    uint8_t v = 0, rs = 0;
    err = rd8(RESULT_RANGE_VAL, &v);
    rd8(RESULT_RANGE_STATUS, &rs);
    wr8(SYSTEM_INTERRUPT_CLEAR, 0x07);
    if (err != ESP_OK) return err;
    if ((rs >> 4) != 0) {
        ESP_LOGD(TAG, "range error code %d", rs >> 4);
        return ESP_FAIL;
    }
    *mm = v;
    return ESP_OK;
}

esp_err_t vl6180x_range_median(int n, uint16_t *mm)
{
    uint16_t v[9];
    int got = 0;
    if (n > 9) n = 9;
    for (int i = 0; i < n; i++) {
        uint16_t r;
        if (vl6180x_range(&r) == ESP_OK) v[got++] = r;
    }
    if (got == 0) return ESP_FAIL;
    for (int i = 1; i < got; i++) {
        uint16_t x = v[i];
        int j = i - 1;
        while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }
        v[j + 1] = x;
    }
    *mm = v[got / 2];
    return ESP_OK;
}
