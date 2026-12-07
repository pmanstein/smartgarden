#include "sg_tds.h"
#include "sdkconfig.h"
#include "tds.h"

static esp_err_t init(void) { return tds_init(CONFIG_SG_PIN_TDS); }

const sg_tds_probe_t sg_tds = {
    .name = "TDS (ADC)",
    .init = init,
    .read_voltage = tds_read_voltage,
};
