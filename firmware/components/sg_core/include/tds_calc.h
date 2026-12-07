#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Convert probe voltage to TDS (ppm, 500 scale) at 25 °C (Gravity-TDS transfer
 * function). temp_c: water temperature for compensation, factor: calibration factor. */
float tds_from_voltage(float volts, float temp_c, float factor);

#ifdef __cplusplus
}
#endif
