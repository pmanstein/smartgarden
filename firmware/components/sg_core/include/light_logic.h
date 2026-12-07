#pragma once
/* Light decision logic (schedule, manual override, pause) without any
 * hardware, RTOS or NVS dependency. light_ctrl.c wraps it for the firmware. */
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { LIGHT_OVR_NONE, LIGHT_OVR_ON, LIGHT_OVR_OFF } light_override_t;

/* Runtime state that is not persisted. */
typedef struct {
    light_override_t override;   /* manual switch while the schedule is active */
    int last_sched;              /* last schedule decision: 1 on, 0 off, -1 inactive, -2 forced re-evaluation */
} light_logic_t;

#define LIGHT_LOGIC_INIT {LIGHT_OVR_NONE, -1}

/* Persisted settings the logic reads (and partly writes). */
typedef struct {
    bool light_on;            /* last commanded state, used without schedule */
    uint8_t brightness;       /* 1..100 */
    bool schedule_enabled;
    uint16_t on_minute;       /* minute of day, local time */
    uint16_t off_minute;
    int64_t pause_until;      /* unix time, 0 = no pause */
} light_cfg_t;

typedef struct {
    bool on;                  /* output on */
    uint8_t pct;              /* output brightness 0..100 */
    int pause_min;            /* remaining pause in minutes (rounded up), 0 = none */
    bool pause_expired;       /* pause_until was cleared: persist cfg */
    bool override_cleared;    /* a schedule edge dropped a manual override */
} light_out_t;

/* Schedule is used: enabled, clock valid and on != off. */
bool light_logic_schedule_active(const light_cfg_t *c, bool clock_valid);
/* Schedule wants the light on at local minute of day m (handles windows across midnight). */
bool light_logic_schedule_wants_on(const light_cfg_t *c, int minute_of_day);

/* Evaluate at unix time now (local time via TZ). May clear c->pause_until. */
void light_logic_eval(light_logic_t *l, light_cfg_t *c, time_t now, bool clock_valid, light_out_t *out);

/* Manual on/off. brightness < 0 keeps the stored value, 0 switches off.
 * Switching on ends a pause; with an active schedule the command overrides
 * it until the next schedule edge. */
void light_logic_manual(light_logic_t *l, light_cfg_t *c, bool on, int brightness, bool clock_valid);

/* Clamp to 1..100; returns the stored value. */
uint8_t light_logic_clamp_brightness(int brightness);

/* Clamp a pause duration to 0..1440 minutes. */
int light_logic_clamp_pause(int minutes);

/* Schedule settings changed: re-evaluate and drop a manual override. */
void light_logic_schedule_changed(light_logic_t *l);

/* Parse "HH:MM", "HH:MM:SS" or an ISO datetime into minute of day; -1 on error. */
int light_parse_time(const char *s);

#ifdef __cplusplus
}
#endif
