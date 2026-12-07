#include "clock.h"
#include <stdlib.h>
#include <sys/time.h>
#include "esp_log.h"
#include "esp_sntp.h"
#include "esp_netif_sntp.h"

static const char *TAG = "clock";
static bool s_valid;
static bool s_sntp_started;
static const sg_rtc_t *s_rtc;

static void on_sync(struct timeval *tv)
{
    s_valid = true;
    esp_err_t err = s_rtc->set(tv->tv_sec);
    char buf[32];
    clock_iso8601(tv->tv_sec, buf, sizeof(buf));
    ESP_LOGI(TAG, "NTP sync %s, RTC write %s", buf, esp_err_to_name(err));
}

void clock_set_tz(const char *tz)
{
    setenv("TZ", (tz && tz[0]) ? tz : "UTC0", 1);
    tzset();
}

void clock_init(const sg_rtc_t *rtc, const char *tz)
{
    s_rtc = rtc;
    esp_err_t err = rtc->init();
    if (err != ESP_OK) ESP_LOGW(TAG, "%s not available: %s", rtc->name, esp_err_to_name(err));
    clock_set_tz(tz);
    time_t t;
    if (rtc->get(&t) == ESP_OK) {
        struct timeval tv = {.tv_sec = t};
        settimeofday(&tv, NULL);
        s_valid = true;
        char buf[32];
        clock_iso8601(t, buf, sizeof(buf));
        ESP_LOGI(TAG, "time from RTC: %s", buf);
    } else {
        ESP_LOGW(TAG, "RTC has no valid time, waiting for NTP");
    }
}

bool clock_valid(void) { return s_valid; }

void clock_start_sntp(void)
{
    if (s_sntp_started) return;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(2,
        ESP_SNTP_SERVER_LIST("pool.ntp.org", "time.google.com"));
    cfg.sync_cb = on_sync;
    if (esp_netif_sntp_init(&cfg) == ESP_OK) {
        sntp_set_sync_interval(24 * 3600 * 1000UL);
        s_sntp_started = true;
    }
}

void clock_sync_now(void)
{
    if (!s_sntp_started) {
        clock_start_sntp();
        return;
    }
    esp_sntp_restart();
}

void clock_iso8601(time_t t, char *buf, size_t len)
{
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(buf, len, "%Y-%m-%dT%H:%M:%SZ", &tm);
}
