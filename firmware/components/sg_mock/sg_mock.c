#include "sg_mock.h"
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "sdkconfig.h"

typedef struct {
    sg_mock_mode_t mode;
    float value;
} field_t;

static field_t s_f[SG_MOCK_FIELD_COUNT];
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

static const char *const k_names[SG_MOCK_FIELD_COUNT] = {
    "temperature", "humidity", "water_mm", "tds_volts",
};

bool sg_mock_active(void)
{
#ifdef CONFIG_SG_MOCK_ANY
    return true;
#else
    return false;
#endif
}

const char *sg_mock_field_name(sg_mock_field_t f)
{
    return f < SG_MOCK_FIELD_COUNT ? k_names[f] : "?";
}

void sg_mock_set(sg_mock_field_t f, sg_mock_mode_t mode, float value)
{
    if (f >= SG_MOCK_FIELD_COUNT) return;
    portENTER_CRITICAL(&s_lock);
    s_f[f].mode = mode;
    s_f[f].value = value;
    portEXIT_CRITICAL(&s_lock);
}

void sg_mock_reset(void)
{
    for (int i = 0; i < SG_MOCK_FIELD_COUNT; i++) sg_mock_set(i, SG_MOCK_AUTO, 0);
}

bool sg_mock_get(sg_mock_field_t f, float auto_value, float *out)
{
    if (f >= SG_MOCK_FIELD_COUNT) return false;
    portENTER_CRITICAL(&s_lock);
    field_t v = s_f[f];
    portEXIT_CRITICAL(&s_lock);
    if (v.mode == SG_MOCK_ERROR) return false;
    *out = v.mode == SG_MOCK_FIXED ? v.value : auto_value;
    return true;
}

void sg_mock_day_curve(time_t now, float *temp_c, float *rh)
{
    struct tm lt;
    localtime_r(&now, &lt);
    float h = lt.tm_hour + lt.tm_min / 60.0f;
    float c = cosf(2.0f * (float)M_PI * (h - 15.0f) / 24.0f);   /* 1 at 15:00, -1 at 03:00 */
    *temp_c = 22.0f + 3.0f * c;
    *rh = 60.0f - 10.0f * c;
}
