#include "light_logic.h"
#include <stdio.h>
#include <string.h>

bool light_logic_schedule_active(const light_cfg_t *c, bool clock_valid)
{
    return c->schedule_enabled && clock_valid && c->on_minute != c->off_minute;
}

bool light_logic_schedule_wants_on(const light_cfg_t *c, int m)
{
    if (c->on_minute < c->off_minute) return m >= c->on_minute && m < c->off_minute;
    return m >= c->on_minute || m < c->off_minute; /* across midnight */
}

void light_logic_eval(light_logic_t *l, light_cfg_t *c, time_t now, bool clock_valid, light_out_t *o)
{
    o->pause_expired = false;
    o->override_cleared = false;
    if (c->pause_until && now >= c->pause_until) {
        c->pause_until = 0;
        o->pause_expired = true;
    }
    bool active = light_logic_schedule_active(c, clock_valid);
    int sched = -1;
    if (active) {
        struct tm lt;
        localtime_r(&now, &lt);
        sched = light_logic_schedule_wants_on(c, lt.tm_hour * 60 + lt.tm_min);
    }
    if (sched != l->last_sched) {
        o->override_cleared = l->last_sched != -1 && l->override != LIGHT_OVR_NONE;
        l->override = LIGHT_OVR_NONE;
        l->last_sched = sched;
    }
    bool want;
    if (c->pause_until) want = false;
    else if (l->override != LIGHT_OVR_NONE) want = (l->override == LIGHT_OVR_ON);
    else if (active) want = sched;
    else want = c->light_on;
    o->on = want;
    o->pct = want ? c->brightness : 0;
    o->pause_min = c->pause_until ? (int)((c->pause_until - now + 59) / 60) : 0;
}

void light_logic_manual(light_logic_t *l, light_cfg_t *c, bool on, int brightness, bool clock_valid)
{
    if (brightness == 0) on = false;
    if (brightness > 0) c->brightness = light_logic_clamp_brightness(brightness);
    if (on) c->pause_until = 0;
    if (light_logic_schedule_active(c, clock_valid)) l->override = on ? LIGHT_OVR_ON : LIGHT_OVR_OFF;
    c->light_on = on;
}

uint8_t light_logic_clamp_brightness(int b)
{
    if (b < 1) return 1;
    return b > 100 ? 100 : (uint8_t)b;
}

int light_logic_clamp_pause(int minutes)
{
    if (minutes < 0) return 0;
    return minutes > 24 * 60 ? 24 * 60 : minutes;
}

void light_logic_schedule_changed(light_logic_t *l)
{
    l->last_sched = -2;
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
