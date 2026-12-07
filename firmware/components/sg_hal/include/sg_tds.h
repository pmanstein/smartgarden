#pragma once
/* TDS / EC probe interface. The driver only delivers the probe voltage,
 * conversion and temperature compensation live in sg_core (tds_calc.h). */
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;
    esp_err_t (*init)(void);
    /* Filtered probe voltage in volts. */
    esp_err_t (*read_voltage)(float *volts);
} sg_tds_probe_t;

/* The driver chosen in menuconfig → Smart Garden → Hardware drivers. */
extern const sg_tds_probe_t sg_tds;

#ifdef __cplusplus
}
#endif
