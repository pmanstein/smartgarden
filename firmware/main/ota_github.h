#pragma once
#include <stdbool.h>

typedef struct {
    char installed[32];
    char latest[32];          /* empty if unknown */
    char release_url[160];
    char summary[256];
    bool in_progress;
    int percent;              /* -1 = not downloading */
    bool update_available;
} ota_state_t;

typedef void (*ota_cb_t)(void);

void ota_github_start(ota_cb_t on_change);
void ota_github_check(void);
void ota_github_install(void);
void ota_github_get(ota_state_t *out);
