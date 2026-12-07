#include "sg_climate.h"
#include "sg_mock.h"
#include "esp_log.h"

static esp_err_t init(void)
{
    ESP_LOGW("mock", "climate sensor is simulated");
    return ESP_OK;
}

static esp_err_t read(float *temp_c, float *rh)
{
    float t, h;
    sg_mock_day_curve(time(NULL), &t, &h);
    if (!sg_mock_get(SG_MOCK_TEMPERATURE, t, temp_c) || !sg_mock_get(SG_MOCK_HUMIDITY, h, rh)) {
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

const sg_climate_sensor_t sg_climate = {
    .name = "mock climate",
    .init = init,
    .read = read,
};
