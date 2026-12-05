#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

typedef struct {
    bool on;               /* light output currently on */
    uint8_t brightness;    /* stored brightness 1..100 */
    bool paused;
    time_t pause_until;    /* 0 if not paused */
    int pause_remaining;   /* minutes, rounded up */
    bool schedule_enabled;
    uint16_t on_minute, off_minute;
} light_state_t;

typedef void (*light_change_cb_t)(void);

void light_ctrl_init(light_change_cb_t cb);
/* Evaluate schedule/pause; call about once per second. */
void light_ctrl_tick(void);

/* brightness < 0: keep stored value. */
void light_ctrl_set(bool on, int brightness);
void light_ctrl_set_brightness(int brightness);
void light_ctrl_pause(int minutes);
void light_ctrl_set_schedule(bool enabled);
void light_ctrl_set_on_time(uint16_t minute_of_day);
void light_ctrl_set_off_time(uint16_t minute_of_day);
void light_ctrl_get(light_state_t *out);

/* Parse "HH:MM" or "HH:MM:SS" into minute of day; -1 on error. */
int light_parse_time(const char *s);
