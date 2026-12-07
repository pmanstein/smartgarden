#include "sg_climate.h"
#include "ens210.h"

const sg_climate_sensor_t sg_climate = {
    .name = "ENS210",
    .init = ens210_init,
    .read = ens210_read,
};
