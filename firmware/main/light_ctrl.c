#include "light_ctrl.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "settings.h"
#include "clock.h"
#include "led.h"

static const char *TAG = "light";

typedef enum { OVR_NONE, OVR_ON, OVR_OFF } override_t;

static SemaphoreHandle_t s_mtx;
static light_change_cb_t s_cb;
static override_t s_override = OVR_NONE;
static int s_last_sched = -1;      /* last schedule decision, -1 unknown */
static bool s_out_on;
static uint8_t s_out_pct = 255;
static int s_last_pause_min = -1;

static bool schedule_active(const sg_settings_t *c)
{
    return c->schedule_enabled && clock_valid() && c->on_minute != c->off_minute;
}

static bool schedule_wants_on(const sg_settings_t *c, time_t now)
{
    struct tm lt;
    localtime_r(&now, &lt);
    int m = lt.tm_hour * 60 + lt.tm_min;
    if (c->on_minute < c->off_minute) return m >= c->on_minute && m < c->off_minute;
    return m >= c->on_minute || m < c->off_minute; /* across midnight */
}

/* Must hold s_mtx. Returns true if something visible changed. */
static bool evaluate(void)
{
    sg_settings_t *c = settings_get();
    time_t now = time(NULL);
    bool changed = false;

    settings_lock();
    if (c->pause_until && now >= c->pause_until) {
        ESP_LOGI(TAG, "pause finished");
        c->pause_until = 0;
        settings_save();
        changed = true;
    }
    bool active = schedule_active(c);
    int sched = active ? schedule_wants_on(c, now) : -1;
    if (sched != s_last_sched) {
        if (s_last_sched != -1 && s_override != OVR_NONE) {
            ESP_LOGI(TAG, "schedule edge, manual override cleared");
        }
        s_override = OVR_NONE;
        s_last_sched = sched;
    }
    bool want;
    if (c->pause_until) want = false;
    else if (s_override != OVR_NONE) want = (s_override == OVR_ON);
    else if (active) want = sched;
    else want = c->light_on;
    uint8_t pct = want ? c->brightness : 0;
    int pause_min = c->pause_until ? (int)((c->pause_until - now + 59) / 60) : 0;
    settings_unlock();

    if (pct != s_out_pct) {
        led_set(pct);
        s_out_pct = pct;
        changed = true;
    }
    if (want != s_out_on) {
        s_out_on = want;
        changed = true;
    }
    if (pause_min != s_last_pause_min) {
        s_last_pause_min = pause_min;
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
    if (brightness == 0) on = false;
    if (brightness > 0) c->brightness = brightness > 100 ? 100 : brightness;
    if (on) c->pause_until = 0;
    if (schedule_active(c)) s_override = on ? OVR_ON : OVR_OFF;
    c->light_on = on;
    settings_save();
    settings_unlock();
    ESP_LOGI(TAG, "manual %s, brightness %u", on ? "ON" : "OFF", c->brightness);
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
    settings_get()->brightness = b > 100 ? 100 : b;
    settings_save();
    settings_unlock();
    run();
}

void light_ctrl_pause(int minutes)
{
    if (minutes < 0) minutes = 0;
    if (minutes > 24 * 60) minutes = 24 * 60;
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
    s_last_sched = -2; /* force re-evaluation without override */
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

int light_parse_time(const char *s)
{
    int h, m, sec = 0;
    if (!s) return -1;
    /* Accept a full ISO datetime too: use the part after 'T'. */
    const char *t = strchr(s, 'T');
    if (t) s = t + 1;
    if (sscanf(s, "%d:%d:%d", &h, &m, &sec) < 2) return -1;
    if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return h * 60 + m;
}
