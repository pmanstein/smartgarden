#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    /* provisioning */
    char wifi_ssid[33];
    char wifi_pass[65];
    char mqtt_host[96];
    uint16_t mqtt_port;
    char mqtt_user[64];
    char mqtt_pass[64];
    char name[32];          /* entity prefix / topic node, [a-z0-9_] */
    char disc_prefix[32];   /* HA discovery prefix */
    char tz[64];            /* POSIX TZ */

    /* light */
    uint8_t brightness;     /* 1..100, applied when the light turns on */
    bool light_on;          /* last commanded state (used when no schedule) */
    bool schedule_enabled;
    uint16_t on_minute;     /* minute of day, local time */
    uint16_t off_minute;
    int64_t pause_until;    /* unix time, 0 = no pause */

    /* TDS */
    float tds_factor;
    uint16_t tds_ref;
} sg_settings_t;

esp_err_t settings_init(void);
/* Pointer to the live settings; take settings_lock() around multi-field access. */
sg_settings_t *settings_get(void);
void settings_lock(void);
void settings_unlock(void);
/* Persist the whole structure to NVS. */
esp_err_t settings_save(void);
bool settings_is_provisioned(void);
/* Erase WiFi/MQTT credentials (keeps light settings). */
esp_err_t settings_clear_provisioning(void);
/* Sanitise a user string into a valid entity prefix. */
void settings_sanitize_name(const char *in, char *out, size_t out_len);
