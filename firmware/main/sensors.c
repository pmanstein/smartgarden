/* Poll task around sensor_core (sg_core): locking, settings and callbacks. */
#include "sensors.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "settings.h"

#define POLL_MS 30000

static const char *TAG = "sensors";
static sensor_values_t s_val;
static SemaphoreHandle_t s_mtx;
static TaskHandle_t s_task;
static sensors_cb_t s_cb;
static sg_sensor_set_t s_hw;

static void measure(void)
{
    sensor_values_t v;
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    v = s_val;
    xSemaphoreGive(s_mtx);

    sensor_core_measure(&s_hw, &v, settings_get()->tds_factor);

    xSemaphoreTake(s_mtx, portMAX_DELAY);
    s_val = v;
    xSemaphoreGive(s_mtx);
}

static void task(void *arg)
{
    for (;;) {
        measure();
        if (s_cb) s_cb();
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(POLL_MS));
    }
}

void sensors_start(const sg_sensor_set_t *hw, sensors_cb_t cb)
{
    s_mtx = xSemaphoreCreateMutex();
    s_cb = cb;
    s_hw = *hw;
    sensor_core_init(&s_hw);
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
    if (!s_hw.tds || ref == 0) return ESP_ERR_INVALID_STATE;
    float volts;
    esp_err_t err = s_hw.tds->read_voltage(&volts);
    if (err != ESP_OK) return err;
    sensor_values_t v;
    sensors_get(&v);
    float f;
    err = sensor_core_tds_factor(volts, sensor_core_water_temp(&v), ref, &f);
    if (err != ESP_OK) return err;
    settings_lock();
    settings_get()->tds_factor = f;
    settings_get()->tds_ref = ref;
    settings_save();
    settings_unlock();
    ESP_LOGI(TAG, "TDS factor -> %.3f", f);
    sensors_request();
    return ESP_OK;
}
