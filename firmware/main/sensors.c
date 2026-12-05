#include "sensors.h"
#include <string.h>
#include <math.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"
#include "settings.h"
#include "ens210.h"
#include "vl6180x.h"
#include "tds.h"

#define POLL_MS 30000

static const char *TAG = "sensors";
static sensor_values_t s_val;
static SemaphoreHandle_t s_mtx;
static TaskHandle_t s_task;
static sensors_cb_t s_cb;
static bool s_has_ens, s_has_vl, s_has_tds;

static void measure(void)
{
    sensor_values_t v;
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    v = s_val;
    xSemaphoreGive(s_mtx);

    if (s_has_ens) {
        float t, h;
        esp_err_t err = ens210_read(&t, &h);
        v.th_valid = (err == ESP_OK);
        if (v.th_valid) { v.temperature = t; v.humidity = h; }
        else ESP_LOGW(TAG, "ENS210: %s", esp_err_to_name(err));
    }
    if (s_has_vl) {
        uint16_t mm;
        v.water_valid = vl6180x_range_median(5, &mm) == ESP_OK;
        if (v.water_valid) v.water_mm = mm;
    }
    if (s_has_tds) {
        float volts;
        if (tds_read_voltage(&volts) == ESP_OK) {
            float wt = v.th_valid ? v.temperature : 25.0f;
            v.tds_volts = volts;
            v.tds_ppm = tds_from_voltage(volts, wt, settings_get()->tds_factor);
            v.ec_ms = v.tds_ppm / 500.0f;
            v.tds_valid = true;
        } else {
            v.tds_valid = false;
        }
    }
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    s_val = v;
    xSemaphoreGive(s_mtx);
    ESP_LOGI(TAG, "T=%.1f H=%.1f water=%umm tds=%.0fppm (%.3fV)",
             v.temperature, v.humidity, v.water_mm, v.tds_ppm, v.tds_volts);
}

static void task(void *arg)
{
    for (;;) {
        measure();
        if (s_cb) s_cb();
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(POLL_MS));
    }
}

void sensors_start(sensors_cb_t cb)
{
    s_mtx = xSemaphoreCreateMutex();
    s_cb = cb;
    s_has_ens = ens210_init() == ESP_OK;
    s_has_vl = vl6180x_init() == ESP_OK;
    s_has_tds = tds_init(CONFIG_SG_PIN_TDS) == ESP_OK;
    xTaskCreate(task, "sensors", 4096, NULL, 4, &s_task);
}

void sensors_get(sensor_values_t *out)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    *out = s_val;
    xSemaphoreGive(s_mtx);
}

void sensors_request(void)
{
    if (s_task) xTaskNotifyGive(s_task);
}

esp_err_t sensors_tds_calibrate(uint16_t ref)
{
    if (!s_has_tds || ref == 0) return ESP_ERR_INVALID_STATE;
    float volts;
    esp_err_t err = tds_read_voltage(&volts);
    if (err != ESP_OK) return err;
    sensor_values_t v;
    sensors_get(&v);
    float wt = v.th_valid ? v.temperature : 25.0f;
    float raw = tds_from_voltage(volts, wt, 1.0f);
    if (raw < 10.0f) {
        ESP_LOGW(TAG, "TDS calibration: probe reads %.1f ppm, is it in the solution?", raw);
        return ESP_ERR_INVALID_RESPONSE;
    }
    float f = ref / raw;
    if (f < 0.5f || f > 2.0f) {
        ESP_LOGW(TAG, "TDS calibration factor %.2f out of range", f);
        return ESP_ERR_INVALID_ARG;
    }
    settings_lock();
    settings_get()->tds_factor = f;
    settings_get()->tds_ref = ref;
    settings_save();
    settings_unlock();
    ESP_LOGI(TAG, "TDS factor -> %.3f", f);
    sensors_request();
    return ESP_OK;
}
