/* Smart Garden community firmware. */
#include <stdio.h>
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "settings.h"
#include "i2c_bus.h"
#include "mcp7940.h"
#include "clock.h"
#include "led.h"
#include "light_ctrl.h"
#include "sensors.h"
#include "wifi_mgr.h"
#include "portal.h"
#include "mqtt_ha.h"
#include "ota_github.h"
#include "boot_guard.h"

static const char *TAG = "main";
static volatile bool s_state_dirty;

static void on_light_change(void) { s_state_dirty = true; }
static void on_sensors(void) { s_state_dirty = true; }
static void on_ota(void) { mqtt_ha_publish_update(); }

static void on_wifi(bool connected)
{
    if (!connected) return;
    clock_start_sntp();
    if (settings_is_provisioned()) mqtt_ha_start();
    ota_github_check();
}

static void mark_app_valid_if_pending(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "new firmware runs fine, cancelling rollback");
        esp_ota_mark_app_valid_cancel_rollback();
    }
}

void app_main(void)
{
    const esp_app_desc_t *app = esp_app_get_description();
    ESP_LOGI(TAG, "Smart Garden firmware %s (IDF %s)", app->version, app->idf_ver);

    settings_init();
    boot_guard_check();
    sg_settings_t *cfg = settings_get();

    ESP_ERROR_CHECK(i2c_bus_init(CONFIG_SG_PIN_SDA, CONFIG_SG_PIN_SCL));
    mcp7940_init();
    clock_init(cfg->tz);

    ESP_ERROR_CHECK(led_init(CONFIG_SG_PIN_LED));
    light_ctrl_init(on_light_change);   /* light comes up with stored brightness right away */

    sensors_start(on_sensors);
    wifi_mgr_start(on_wifi);
    portal_start();
    ota_github_start(on_ota);

    bool valid_marked = false;
    int64_t last_pub = 0;
    for (;;) {
        light_ctrl_tick();
        int64_t now = esp_timer_get_time();
        /* Publish at most every 2 s, at least every 60 s (device time, pause countdown). */
        if ((s_state_dirty && now - last_pub > 2000000) || now - last_pub > 60000000) {
            s_state_dirty = false;
            last_pub = now;
            mqtt_ha_publish_state();
        }
        if (!valid_marked && now > 60000000) {
            mark_app_valid_if_pending();
            boot_guard_healthy();
            valid_marked = true;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
