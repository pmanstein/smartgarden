/* PWM output to the Mean Well LDD-1000H DIM input. */
#include "led.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "sdkconfig.h"

#define LED_MODE   LEDC_HIGH_SPEED_MODE
#define LED_CH     LEDC_CHANNEL_0
#define LED_RES    LEDC_TIMER_13_BIT
#define LED_MAX    ((1 << 13) - 1)
#define FADE_MS    800

static const char *TAG = "led";
static uint8_t s_pct;

esp_err_t led_init(int gpio)
{
    ledc_timer_config_t t = {
        .speed_mode = LED_MODE,
        .duty_resolution = LED_RES,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = CONFIG_SG_LED_PWM_FREQ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&t);
    if (err != ESP_OK) return err;
    ledc_channel_config_t c = {
        .gpio_num = gpio,
        .speed_mode = LED_MODE,
        .channel = LED_CH,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
#if CONFIG_SG_LED_INVERT
        .flags.output_invert = 1,
#endif
    };
    err = ledc_channel_config(&c);
    if (err != ESP_OK) return err;
    ledc_fade_func_install(0);
    ESP_LOGI(TAG, "ready on GPIO%d @ %d Hz", gpio, CONFIG_SG_LED_PWM_FREQ);
    return ESP_OK;
}

void led_set(uint8_t pct)
{
    if (pct > 100) pct = 100;
    if (pct == s_pct) return;
    /* Mild gamma so that low percentages are distinguishable. */
    float x = pct / 100.0f;
    uint32_t duty = (uint32_t)(x * x * 0.5f * LED_MAX + x * 0.5f * LED_MAX + 0.5f);
    if (pct > 0 && duty == 0) duty = 1;
    ledc_set_fade_with_time(LED_MODE, LED_CH, duty, FADE_MS);
    ledc_fade_start(LED_MODE, LED_CH, LEDC_FADE_NO_WAIT);
    s_pct = pct;
    ESP_LOGI(TAG, "-> %u%% (duty %lu)", pct, (unsigned long)duty);
}

uint8_t led_get(void) { return s_pct; }
