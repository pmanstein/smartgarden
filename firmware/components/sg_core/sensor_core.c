#include "sensor_core.h"
#include "tds_calc.h"
#include "esp_log.h"

static const char *TAG = "sensors";

void sensor_core_init(sg_sensor_set_t *s)
{
    if (s->climate && s->climate->init() != ESP_OK) s->climate = NULL;
    if (s->water && s->water->init() != ESP_OK) s->water = NULL;
    if (s->tds && s->tds->init() != ESP_OK) s->tds = NULL;
}

float sensor_core_water_temp(const sensor_values_t *v)
{
    return v->th_valid ? v->temperature : 25.0f;
}

void sensor_core_measure(const sg_sensor_set_t *s, sensor_values_t *v, float tds_factor)
{
    if (s->climate) {
        float t, h;
        esp_err_t err = s->climate->read(&t, &h);
        v->th_valid = (err == ESP_OK);
        if (v->th_valid) { v->temperature = t; v->humidity = h; }
        else ESP_LOGW(TAG, "%s: %s", s->climate->name, esp_err_to_name(err));
    }
    if (s->water) {
        uint16_t mm;
        v->water_valid = s->water->read_mm(&mm) == ESP_OK;
        if (v->water_valid) v->water_mm = mm;
    }
    if (s->tds) {
        float volts;
        if (s->tds->read_voltage(&volts) == ESP_OK) {
            v->tds_volts = volts;
            v->tds_ppm = tds_from_voltage(volts, sensor_core_water_temp(v), tds_factor);
            v->ec_ms = v->tds_ppm / 500.0f;
            v->tds_valid = true;
        } else {
            v->tds_valid = false;
        }
    }
    ESP_LOGI(TAG, "T=%.1f H=%.1f water=%umm tds=%.0fppm (%.3fV)",
             v->temperature, v->humidity, v->water_mm, v->tds_ppm, v->tds_volts);
}

esp_err_t sensor_core_tds_factor(float volts, float water_temp_c, uint16_t ref, float *factor)
{
    float raw = tds_from_voltage(volts, water_temp_c, 1.0f);
    if (raw < 10.0f) {
        ESP_LOGW(TAG, "TDS calibration: probe reads %.1f ppm, is it in the solution?", raw);
        return ESP_ERR_INVALID_RESPONSE;
    }
    float f = ref / raw;
    if (f < 0.5f || f > 2.0f) {
        ESP_LOGW(TAG, "TDS calibration factor %.2f out of range", f);
        return ESP_ERR_INVALID_ARG;
    }
    *factor = f;
    return ESP_OK;
}
