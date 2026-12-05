#include "settings.h"
#include <string.h>
#include <ctype.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "settings";
static const char *NS = "sg";

static sg_settings_t s_cfg;
static SemaphoreHandle_t s_mtx;

static void set_defaults(sg_settings_t *c)
{
    memset(c, 0, sizeof(*c));
    c->mqtt_port = 1883;
    strcpy(c->name, "smartgarden");
    strcpy(c->disc_prefix, "homeassistant");
    strcpy(c->tz, "CET-1CEST,M3.5.0,M10.5.0/3");
    c->brightness = 80;
    c->light_on = true;
    c->schedule_enabled = true;
    c->on_minute = 6 * 60;
    c->off_minute = 22 * 60;
    c->tds_factor = 1.0f;
}

static void get_str(nvs_handle_t h, const char *key, char *buf, size_t len)
{
    size_t l = len;
    if (nvs_get_str(h, key, buf, &l) != ESP_OK) {
        /* keep default */
    }
}

esp_err_t settings_init(void)
{
    s_mtx = xSemaphoreCreateRecursiveMutex();
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS needs erase");
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    set_defaults(&s_cfg);
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "no stored settings, using defaults");
        return ESP_OK;
    }
    get_str(h, "ssid", s_cfg.wifi_ssid, sizeof(s_cfg.wifi_ssid));
    get_str(h, "wpass", s_cfg.wifi_pass, sizeof(s_cfg.wifi_pass));
    get_str(h, "mhost", s_cfg.mqtt_host, sizeof(s_cfg.mqtt_host));
    get_str(h, "muser", s_cfg.mqtt_user, sizeof(s_cfg.mqtt_user));
    get_str(h, "mpass", s_cfg.mqtt_pass, sizeof(s_cfg.mqtt_pass));
    get_str(h, "name", s_cfg.name, sizeof(s_cfg.name));
    get_str(h, "dpfx", s_cfg.disc_prefix, sizeof(s_cfg.disc_prefix));
    get_str(h, "tz", s_cfg.tz, sizeof(s_cfg.tz));
    nvs_get_u16(h, "mport", &s_cfg.mqtt_port);
    nvs_get_u8(h, "bright", &s_cfg.brightness);
    uint8_t b;
    if (nvs_get_u8(h, "lon", &b) == ESP_OK) s_cfg.light_on = b;
    if (nvs_get_u8(h, "sched", &b) == ESP_OK) s_cfg.schedule_enabled = b;
    nvs_get_u16(h, "onmin", &s_cfg.on_minute);
    nvs_get_u16(h, "offmin", &s_cfg.off_minute);
    nvs_get_i64(h, "pause", &s_cfg.pause_until);
    uint32_t f;
    if (nvs_get_u32(h, "tdsf", &f) == ESP_OK) memcpy(&s_cfg.tds_factor, &f, sizeof(f));
    nvs_get_u16(h, "tdsref", &s_cfg.tds_ref);
    nvs_close(h);

    if (s_cfg.brightness < 1 || s_cfg.brightness > 100) s_cfg.brightness = 80;
    if (!(s_cfg.tds_factor >= 0.2f && s_cfg.tds_factor <= 5.0f)) s_cfg.tds_factor = 1.0f;
    if (s_cfg.on_minute >= 1440) s_cfg.on_minute = 360;
    if (s_cfg.off_minute >= 1440) s_cfg.off_minute = 1320;
    ESP_LOGI(TAG, "loaded: name=%s ssid=%s mqtt=%s:%u", s_cfg.name, s_cfg.wifi_ssid,
             s_cfg.mqtt_host, s_cfg.mqtt_port);
    return ESP_OK;
}

sg_settings_t *settings_get(void) { return &s_cfg; }
void settings_lock(void) { xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY); }
void settings_unlock(void) { xSemaphoreGiveRecursive(s_mtx); }

esp_err_t settings_save(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    settings_lock();
    nvs_set_str(h, "ssid", s_cfg.wifi_ssid);
    nvs_set_str(h, "wpass", s_cfg.wifi_pass);
    nvs_set_str(h, "mhost", s_cfg.mqtt_host);
    nvs_set_str(h, "muser", s_cfg.mqtt_user);
    nvs_set_str(h, "mpass", s_cfg.mqtt_pass);
    nvs_set_str(h, "name", s_cfg.name);
    nvs_set_str(h, "dpfx", s_cfg.disc_prefix);
    nvs_set_str(h, "tz", s_cfg.tz);
    nvs_set_u16(h, "mport", s_cfg.mqtt_port);
    nvs_set_u8(h, "bright", s_cfg.brightness);
    nvs_set_u8(h, "lon", s_cfg.light_on);
    nvs_set_u8(h, "sched", s_cfg.schedule_enabled);
    nvs_set_u16(h, "onmin", s_cfg.on_minute);
    nvs_set_u16(h, "offmin", s_cfg.off_minute);
    nvs_set_i64(h, "pause", s_cfg.pause_until);
    uint32_t f;
    memcpy(&f, &s_cfg.tds_factor, sizeof(f));
    nvs_set_u32(h, "tdsf", f);
    nvs_set_u16(h, "tdsref", s_cfg.tds_ref);
    settings_unlock();
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}

bool settings_is_provisioned(void)
{
    return s_cfg.wifi_ssid[0] != '\0' && s_cfg.mqtt_host[0] != '\0';
}

esp_err_t settings_clear_provisioning(void)
{
    settings_lock();
    s_cfg.wifi_ssid[0] = s_cfg.wifi_pass[0] = '\0';
    s_cfg.mqtt_host[0] = s_cfg.mqtt_user[0] = s_cfg.mqtt_pass[0] = '\0';
    settings_unlock();
    return settings_save();
}

void settings_sanitize_name(const char *in, char *out, size_t out_len)
{
    size_t o = 0;
    for (const char *p = in; *p && o + 1 < out_len; p++) {
        char c = (char)tolower((unsigned char)*p);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
            out[o++] = c;
        } else if ((c == ' ' || c == '-') && o > 0 && out[o - 1] != '_') {
            out[o++] = '_';
        }
    }
    while (o > 0 && out[o - 1] == '_') o--;
    out[o] = '\0';
    if (o == 0) strlcpy(out, "smartgarden", out_len);
}
