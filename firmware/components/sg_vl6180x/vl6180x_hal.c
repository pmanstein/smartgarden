#include "sg_water.h"
#include "vl6180x.h"

static esp_err_t read_mm(uint16_t *mm) { return vl6180x_range_median(5, mm); }

const sg_water_sensor_t sg_water = {
    .name = "VL6180X",
    .init = vl6180x_init,
    .read_mm = read_mm,
};
