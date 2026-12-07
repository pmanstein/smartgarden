/* Light control: light_logic (sg_core) plus settings, LED output and locking. */
#include "light_ctrl.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "settings.h"
#include "clock.h"
#include "led.h"

static const char *TAG = "light";

static SemaphoreHandle_t s_mtx;
static light_change_cb_t s_cb;
static light_logic_t s_logic = LIGHT_LOGIC_INIT;
static bool s_out_on;
static uint8_t s_out_pct = 255;
static int s_last_pause_min = -1;

/* Settings lock must be held. */
static light_cfg_t cfg_load(const sg_settings_t *c)
{
    return (light_cfg_t){
        .light_on = c->light_on,
        .brightness = c->brightness,
        .schedule_enabled = c->schedule_enabled,
        .on_minute = c->on_minute,
        .off_minute = c->off_minute,
        .pause_until = c->pause_until,
    };
}

/* Settings lock must be held. Only fields the logic may change. */
static void cfg_store(sg_settings_t *c, const light_cfg_t *lc)
{
    c->light_on = lc->light_on;
    c->brightness = lc->brightness;
    c->pause_until = lc->pause_until;
}

/* Must hold s_mtx. Returns true if something visible changed. */
static bool evaluate(void)
{
    sg_settings_t *c = settings_get();
    time_t now = time(NULL);
    bool changed = false;
    light_out_t o;

    settings_lock();
    light_cfg_t lc = cfg_load(c);
    light_logic_eval(&s_logic, &lc, now, clock_valid(), &o);
    if (o.pause_expired) {
        ESP_LOGI(TAG, "pause finished");
        cfg_store(c, &lc);
        settings_save();
        changed = true;
    }
    if (o.override_cleared) ESP_LOGI(TAG, "schedule edge, manual override cleared");
    settings_unlock();

    if (o.pct != s_out_pct) {
        led_set(o.pct);
        s_out_pct = o.pct;
        changed = true;
    }
    if (o.on != s_out_on) {
        s_out_on = o.on;
        changed = true;
    }
    if (o.pause_min != s_last_pause_min) {
        s_last_pause_min = o.pause_min;
        changed = true;
    }
    return changed;
}

static void run(void)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    bool changed = evaluate();
    xSemaphoreGive(s_mtx);
    if (changed && s_cb) s_cb();
}

void light_ctrl_init(light_change_cb_t cb)
{
    s_mtx = xSemaphoreCreateMutex();
    s_cb = cb;
    sg_settings_t *c = settings_get();
    /* A stored pause is meaningless without a valid clock. */
    if (!clock_valid() && c->pause_until) c->pause_until = 0;
    run();
}

void light_ctrl_tick(void) { run(); }

void light_ctrl_set(bool on, int brightness)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    sg_settings_t *c = settings_get();
    settings_lock();
    light_cfg_t lc = cfg_load(c);
    light_logic_manual(&s_logic, &lc, on, brightness, clock_valid());
    cfg_store(c, &lc);
    settings_save();
    settings_unlock();
    ESP_LOGI(TAG, "manual %s, brightness %u", lc.light_on ? "ON" : "OFF", c->brightness);
    xSemaphoreGive(s_mtx);
    s_out_pct = 255; /* force re-apply */
    run();
}

void light_ctrl_set_brightness(int b)
{
    if (b <= 0) {
        light_ctrl_set(false, -1);
        return;
    }
    settings_lock();
    settings_get()->brightness = light_logic_clamp_brightness(b);
    settings_save();
    settings_unlock();
    run();
}

void light_ctrl_pause(int minutes)
{
    minutes = light_logic_clamp_pause(minutes);
    settings_lock();
    settings_get()->pause_until = minutes ? time(NULL) + (time_t)minutes * 60 : 0;
    if (!clock_valid() && minutes) {
        ESP_LOGW(TAG, "clock not valid, pause is relative to boot and not kept over restart");
    }
    settings_save();
    settings_unlock();
    ESP_LOGI(TAG, "pause %d min", minutes);
    run();
}

static void sched_changed(void)
{
    settings_save();
    light_logic_schedule_changed(&s_logic); /* force re-evaluation without override */
}

void light_ctrl_set_schedule(bool en)
{
    settings_lock();
    settings_get()->schedule_enabled = en;
    sched_changed();
    settings_unlock();
    run();
}

void light_ctrl_set_on_time(uint16_t m)
{
    settings_lock();
    settings_get()->on_minute = m % 1440;
    sched_changed();
    settings_unlock();
    run();
}

void light_ctrl_set_off_time(uint16_t m)
{
    settings_lock();
    settings_get()->off_minute = m % 1440;
    sched_changed();
    settings_unlock();
    run();
}

void light_ctrl_get(light_state_t *o)
{
    sg_settings_t *c = settings_get();
    settings_lock();
    o->on = s_out_on;
    o->brightness = c->brightness;
    o->paused = c->pause_until != 0;
    o->pause_until = c->pause_until;
    o->pause_remaining = s_last_pause_min < 0 ? 0 : s_last_pause_min;
    o->schedule_enabled = c->schedule_enabled;
    o->on_minute = c->on_minute;
    o->off_minute = c->off_minute;
    settings_unlock();
}
