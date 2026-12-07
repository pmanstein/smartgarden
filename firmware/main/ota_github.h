#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* OTA phase, reported as <base>/ota/state "state". */
typedef enum {
    OTA_IDLE = 0,       /* running firmware is validated (or rollback not in use) */
    OTA_PENDING,        /* new firmware runs, not yet validated: rollback still possible */
    OTA_DOWNLOADING,
    OTA_REBOOTING,      /* image written, restarting into it */
    OTA_FAILED,         /* last update failed, see error */
} ota_phase_t;

typedef struct {
    char installed[32];
    char latest[32];          /* empty if unknown */
    char release_url[160];
    char summary[256];
    bool in_progress;
    int percent;              /* -1 = not downloading */
    bool update_available;
    /* status of the current/last update, GitHub or URL */
    ota_phase_t phase;
    char source[8];           /* "github" or "url", empty before the first update */
    char target[32];          /* version of the image being installed */
    char error[96];
    char elf_sha256[17];      /* running firmware, first 16 hex chars */
} ota_state_t;

typedef void (*ota_cb_t)(void);

void ota_github_start(ota_cb_t on_change);
void ota_github_check(void);
void ota_github_install(void);
void ota_github_get(ota_state_t *out);
const char *ota_phase_name(ota_phase_t p);

/* Install an app image from any http:// or https:// URL (MQTT command <base>/ota/set).
 * Returns false and fills err if the request is rejected right away; download
 * errors are reported asynchronously via the state (phase OTA_FAILED). */
bool ota_install_url(const char *url, char *err, size_t err_len);

/* App validation for bootloader rollback. Call once a second from the main loop.
 * Marks a pending firmware valid after 60 s of uptime once MQTT is connected
 * (or immediately when MQTT is not configured). If MQTT never connects, rolls
 * back after 10 minutes. Returns true once the firmware counts as healthy. */
bool ota_validation_tick(int64_t uptime_us, bool mqtt_ok, bool mqtt_configured);
