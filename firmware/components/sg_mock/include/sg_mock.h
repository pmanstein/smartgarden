#pragma once
/* Values of the mock drivers. Each value is simulated (AUTO) until it is set
 * to a fixed value or to ERROR (the mock driver then reports a read error). */
#include <stdbool.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SG_MOCK_TEMPERATURE,   /* °C */
    SG_MOCK_HUMIDITY,      /* %RH */
    SG_MOCK_WATER_MM,      /* mm */
    SG_MOCK_TDS_VOLTS,     /* V */
    SG_MOCK_FIELD_COUNT
} sg_mock_field_t;

typedef enum { SG_MOCK_AUTO, SG_MOCK_FIXED, SG_MOCK_ERROR } sg_mock_mode_t;

/* True if at least one mock driver is built in. */
bool sg_mock_active(void);
/* Field name as used in the MQTT command ("temperature", "humidity", "water_mm", "tds_volts"). */
const char *sg_mock_field_name(sg_mock_field_t f);
void sg_mock_set(sg_mock_field_t f, sg_mock_mode_t mode, float value);
/* All fields back to AUTO. */
void sg_mock_reset(void);
/* Current value: auto_value in AUTO mode, the fixed value in FIXED mode.
 * Returns false in ERROR mode. */
bool sg_mock_get(sg_mock_field_t f, float auto_value, float *out);

/* Simulated day curve: warmest (25 °C, 50 %RH) at 15:00 local time,
 * coolest (19 °C, 70 %RH) at 03:00. */
void sg_mock_day_curve(time_t now, float *temp_c, float *rh);

#ifdef __cplusplus
}
#endif
