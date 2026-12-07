#include "sg_water.h"
#include "sg_mock.h"
#include "esp_log.h"
#include "sdkconfig.h"

static esp_err_t init(void)
{
    ESP_LOGW("mock", "water level sensor is simulated");
    return ESP_OK;
}

static esp_err_t read_mm(uint16_t *mm)
{
    float v;
    if (!sg_mock_get(SG_MOCK_WATER_MM, CONFIG_SG_MOCK_WATER_MM, &v)) return ESP_FAIL;
    *mm = v < 0 ? 0 : v > 65535 ? 65535 : (uint16_t)(v + 0.5f);
    return ESP_OK;
}

const sg_water_sensor_t sg_water = {
    .name = "mock water",
    .init = init,
    .read_mm = read_mm,
};
