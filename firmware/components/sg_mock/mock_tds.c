#include "sg_tds.h"
#include "sg_mock.h"
#include "esp_log.h"
#include "sdkconfig.h"

static esp_err_t init(void)
{
    ESP_LOGW("mock", "TDS probe is simulated");
    return ESP_OK;
}

static esp_err_t read_voltage(float *volts)
{
    return sg_mock_get(SG_MOCK_TDS_VOLTS, CONFIG_SG_MOCK_TDS_MV / 1000.0f, volts) ? ESP_OK : ESP_FAIL;
}

const sg_tds_probe_t sg_tds = {
    .name = "mock TDS",
    .init = init,
    .read_voltage = read_voltage,
};
