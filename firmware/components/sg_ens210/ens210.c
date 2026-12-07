/* ScioSense ENS210 relative humidity & temperature sensor. */
#include "ens210.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define ENS210_ADDR      0x43
#define REG_PART_ID      0x00
#define REG_SYS_CTRL     0x10
#define REG_SYS_STAT     0x11
#define REG_SENS_RUN     0x21
#define REG_SENS_START   0x22
#define REG_T_VAL        0x30

static const char *TAG = "ens210";
static i2c_master_dev_handle_t s_dev;
static bool s_ok;

static esp_err_t wr(uint8_t reg, uint8_t val)
{
    uint8_t b[2] = {reg, val};
    return i2c_master_transmit(s_dev, b, 2, 100);
}

static esp_err_t rd(uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, buf, len, 100);
}

/* CRC7 over 17 data bits, polynomial 0x89, init 0x7F (datasheet). */
static uint32_t crc7(uint32_t val)
{
    const uint32_t width = 7, data_width = 17;
    uint32_t pol = 0x89u << (data_width - width - 1);
    uint32_t bit = 1u << (data_width - 1);
    val <<= width;
    bit <<= width;
    pol <<= width;
    val |= 0x7F;
    while (bit & (((1u << data_width) - 1) << width)) {
        if (bit & val) val ^= pol;
        bit >>= 1;
        pol >>= 1;
    }
    return val;
}

static bool decode(const uint8_t *b, uint32_t *out)
{
    uint32_t v = b[0] | (b[1] << 8) | (b[2] << 16);
    uint32_t payload = v & 0x1FFFF;
    bool valid = (v >> 16) & 1;
    uint32_t crc = (v >> 17) & 0x7F;
    if (!valid || crc7(payload) != crc) return false;
    *out = v & 0xFFFF;
    return true;
}

esp_err_t ens210_init(void)
{
    esp_err_t err = i2c_bus_add(ENS210_ADDR, &s_dev);
    if (err != ESP_OK) return err;
    /* Leave low power so registers are accessible. */
    err = wr(REG_SYS_CTRL, 0x00);
    vTaskDelay(pdMS_TO_TICKS(5));
    uint8_t id[2] = {0};
    if (err == ESP_OK) err = rd(REG_PART_ID, id, 2);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "not responding: %s", esp_err_to_name(err));
        return err;
    }
    uint16_t pid = id[0] | (id[1] << 8);
    if (pid != 0x0210) {
        ESP_LOGW(TAG, "unexpected part id 0x%04x", pid);
    }
    /* Allow low power between measurements. */
    wr(REG_SYS_CTRL, 0x01);
    s_ok = true;
    ESP_LOGI(TAG, "ready");
    return ESP_OK;
}

esp_err_t ens210_read(float *temp_c, float *rh)
{
    if (!s_ok) return ESP_ERR_INVALID_STATE;
    esp_err_t err = wr(REG_SENS_RUN, 0x00);              /* single shot T and H */
    if (err == ESP_OK) err = wr(REG_SENS_START, 0x03);   /* start T and H */
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(140));
    uint8_t b[6];
    err = rd(REG_T_VAL, b, 6);
    if (err != ESP_OK) return err;
    uint32_t t, h;
    if (!decode(&b[0], &t) || !decode(&b[3], &h)) return ESP_ERR_INVALID_CRC;
    *temp_c = (float)t / 64.0f - 273.15f;
    *rh = (float)h / 512.0f;
    if (*rh > 100.0f) *rh = 100.0f;
    return ESP_OK;
}
