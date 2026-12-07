/* RTC stand-in: the ESP32 RTC timer plus an offset in RTC memory. Like a real
 * RTC it keeps the time over software resets (restart, OTA, crash), but not over
 * power loss: then the firmware waits for NTP as with an empty RTC battery. */
#include "sg_rtc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_rtc_time.h"

#define MAGIC 0x5347524Cu   /* "SGRL" */

static RTC_NOINIT_ATTR uint32_t s_magic;
static RTC_NOINIT_ATTR int64_t s_offset;   /* UTC seconds minus RTC timer seconds */

static int64_t rtc_s(void) { return (int64_t)(esp_rtc_get_time_us() / 1000000ULL); }

static esp_err_t init(void)
{
    ESP_LOGW("mock", "RTC is simulated (%s)", s_magic == MAGIC ? "time kept" : "not set");
    return ESP_OK;
}

static esp_err_t get(time_t *utc)
{
    if (s_magic != MAGIC) return ESP_ERR_INVALID_STATE;
    *utc = (time_t)(s_offset + rtc_s());
    return ESP_OK;
}

static esp_err_t set(time_t utc)
{
    s_offset = (int64_t)utc - rtc_s();
    s_magic = MAGIC;
    return ESP_OK;
}

const sg_rtc_t sg_rtc = {
    .name = "mock RTC",
    .init = init,
    .get = get,
    .set = set,
};
