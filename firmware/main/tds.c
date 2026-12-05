/* Analog TDS probe (Gravity-TDS compatible transfer function). */
#include "tds.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "tds";
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static adc_channel_t s_ch;

esp_err_t tds_init(int gpio)
{
    adc_unit_t unit;
    esp_err_t err = adc_oneshot_io_to_channel(gpio, &unit, &s_ch);
    if (err != ESP_OK) return err;
    adc_oneshot_unit_init_cfg_t ucfg = {.unit_id = unit};
    err = adc_oneshot_new_unit(&ucfg, &s_adc);
    if (err != ESP_OK) return err;
    adc_oneshot_chan_cfg_t ccfg = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    err = adc_oneshot_config_channel(s_adc, s_ch, &ccfg);
    if (err != ESP_OK) return err;
#if ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t cc = {
        .unit_id = unit, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_line_fitting(&cc, &s_cali) != ESP_OK) {
        ESP_LOGW(TAG, "no ADC calibration, using raw scaling");
        s_cali = NULL;
    }
#endif
    ESP_LOGI(TAG, "ready on GPIO%d", gpio);
    return ESP_OK;
}

esp_err_t tds_read_voltage(float *volts)
{
    const int n = 32;
    int buf[32];
    for (int i = 0; i < n; i++) {
        int raw;
        esp_err_t err = adc_oneshot_read(s_adc, s_ch, &raw);
        if (err != ESP_OK) return err;
        int mv = raw * 3300 / 4095;
        if (s_cali) adc_cali_raw_to_voltage(s_cali, raw, &mv);
        buf[i] = mv;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    /* trimmed mean: drop 8 lowest and 8 highest */
    for (int i = 1; i < n; i++) {
        int x = buf[i], j = i - 1;
        while (j >= 0 && buf[j] > x) { buf[j + 1] = buf[j]; j--; }
        buf[j + 1] = x;
    }
    long sum = 0;
    for (int i = 8; i < n - 8; i++) sum += buf[i];
    *volts = (float)sum / (n - 16) / 1000.0f;
    return ESP_OK;
}

float tds_from_voltage(float v, float temp_c, float factor)
{
    float comp = 1.0f + 0.02f * (temp_c - 25.0f);
    float cv = v / comp;
    float ec_us = 133.42f * cv * cv * cv - 255.86f * cv * cv + 857.39f * cv; /* µS/cm */
    float tds = ec_us * 0.5f * factor;
    return tds < 0 ? 0 : tds;
}
