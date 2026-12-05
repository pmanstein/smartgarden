/* Microchip MCP7940N/M real time clock. Stores UTC, 24h mode. */
#include "mcp7940.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define RTC_ADDR   0x6F
#define REG_SEC    0x00
#define REG_WKDAY  0x03
#define ST_BIT     0x80
#define OSCRUN     0x20
#define VBATEN     0x08

static const char *TAG = "mcp7940";
static i2c_master_dev_handle_t s_dev;
static bool s_ok;

static uint8_t bcd2bin(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t bin2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

static esp_err_t rd(uint8_t reg, uint8_t *buf, size_t n)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, buf, n, 100);
}

static esp_err_t wr(uint8_t reg, const uint8_t *buf, size_t n)
{
    uint8_t b[9];
    b[0] = reg;
    for (size_t i = 0; i < n; i++) b[i + 1] = buf[i];
    return i2c_master_transmit(s_dev, b, n + 1, 100);
}

esp_err_t mcp7940_init(void)
{
    esp_err_t err = i2c_bus_add(RTC_ADDR, &s_dev);
    if (err != ESP_OK) return err;
    uint8_t r[7];
    err = rd(REG_SEC, r, 7);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "not responding: %s", esp_err_to_name(err));
        return err;
    }
    s_ok = true;
    /* Make sure the battery backup is enabled. */
    if (!(r[3] & VBATEN)) {
        uint8_t wd = r[3] | VBATEN;
        wr(REG_WKDAY, &wd, 1);
    }
    ESP_LOGI(TAG, "ready, oscillator %s", (r[0] & ST_BIT) ? "running" : "stopped");
    return ESP_OK;
}

esp_err_t mcp7940_get(time_t *t)
{
    if (!s_ok) return ESP_ERR_INVALID_STATE;
    uint8_t r[7];
    esp_err_t err = rd(REG_SEC, r, 7);
    if (err != ESP_OK) return err;
    if (!(r[0] & ST_BIT)) return ESP_ERR_INVALID_STATE;
    struct tm tm = {
        .tm_sec = bcd2bin(r[0] & 0x7F),
        .tm_min = bcd2bin(r[1] & 0x7F),
        .tm_hour = bcd2bin(r[2] & 0x3F),
        .tm_mday = bcd2bin(r[4] & 0x3F),
        .tm_mon = bcd2bin(r[5] & 0x1F) - 1,
        .tm_year = bcd2bin(r[6]) + 100,
    };
    if (tm.tm_year < 124) return ESP_ERR_INVALID_STATE; /* before 2024: never set */
    /* timegm is not available in newlib: compute UTC manually. */
    int y = tm.tm_year + 1900, m = tm.tm_mon + 1;
    if (m <= 2) { y--; m += 12; }
    int64_t days = 365LL * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + tm.tm_mday - 719469;
    *t = (time_t)(days * 86400 + tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec);
    return ESP_OK;
}

esp_err_t mcp7940_set(time_t t)
{
    if (!s_ok) return ESP_ERR_INVALID_STATE;
    struct tm tm;
    gmtime_r(&t, &tm);
    /* Stop oscillator and wait until it reports stopped before writing. */
    uint8_t zero = 0;
    esp_err_t err = wr(REG_SEC, &zero, 1);
    if (err != ESP_OK) return err;
    for (int i = 0; i < 20; i++) {
        uint8_t wd;
        if (rd(REG_WKDAY, &wd, 1) == ESP_OK && !(wd & OSCRUN)) break;
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    uint8_t r[7] = {
        bin2bcd(tm.tm_sec),
        bin2bcd(tm.tm_min),
        bin2bcd(tm.tm_hour),                       /* bit6 = 0 -> 24h */
        (uint8_t)(VBATEN | ((tm.tm_wday == 0) ? 7 : tm.tm_wday)),
        bin2bcd(tm.tm_mday),
        bin2bcd(tm.tm_mon + 1),
        bin2bcd(tm.tm_year % 100),
    };
    err = wr(REG_SEC, r, 7);
    if (err != ESP_OK) return err;
    uint8_t sec = r[0] | ST_BIT;
    return wr(REG_SEC, &sec, 1);
}
