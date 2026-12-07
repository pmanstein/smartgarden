/* Firmware updates: GitHub Releases and direct URLs (MQTT command <base>/ota/set). */
#include "ota_github.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_system.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "cJSON.h"
#include "sdkconfig.h"
#include "wifi_mgr.h"

#define CHECK_INTERVAL_MS  (6UL * 3600 * 1000)
#define MAX_JSON           (64 * 1024)
#define NOTIFY_CHECK       (1 << 0)
#define NOTIFY_INSTALL     (1 << 1)
#define NOTIFY_URL         (1 << 2)
#define VALIDATE_AFTER_US  (60LL * 1000000)
#define ROLLBACK_AFTER_US  (10LL * 60 * 1000000)

static const char *TAG = "ota";
static const char *API_URL = "https://api.github.com/repos/" CONFIG_SG_GITHUB_REPO "/releases/latest";

static ota_state_t s_st;
static char s_asset_url[512];
static char s_url[400];       /* URL requested via MQTT */
static volatile bool s_busy;  /* download queued or running */
static SemaphoreHandle_t s_mtx;
static TaskHandle_t s_task;
static ota_cb_t s_cb;

static void notify_change(void) { if (s_cb) s_cb(); }

/* Parse "v1.2.3..." into numbers; returns number of parts parsed. */
static int parse_ver(const char *s, int v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (*s == 'v' || *s == 'V') s++;
    return sscanf(s, "%d.%d.%d", &v[0], &v[1], &v[2]);
}

static bool is_newer(const char *latest, const char *installed)
{
    int a[3], b[3];
    if (parse_ver(latest, a) < 2) return false;
    if (parse_ver(installed, b) < 2) return true; /* dev build: any release is an update */
    for (int i = 0; i < 3; i++) {
        if (a[i] != b[i]) return a[i] > b[i];
    }
    return false;
}

static esp_err_t check(void)
{
    if (!wifi_mgr_connected()) return ESP_ERR_INVALID_STATE;
    char *buf = heap_caps_malloc(MAX_JSON + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) buf = malloc(MAX_JSON + 1);
    if (!buf) return ESP_ERR_NO_MEM;

    esp_http_client_config_t cfg = {
        .url = API_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .buffer_size = 2048,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_http_client_set_header(c, "User-Agent", "smartgarden-firmware");
    esp_http_client_set_header(c, "Accept", "application/vnd.github+json");
    esp_err_t err = esp_http_client_open(c, 0);
    int len = 0;
    if (err == ESP_OK) {
        esp_http_client_fetch_headers(c);
        int status = esp_http_client_get_status_code(c);
        if (status != 200) {
            ESP_LOGW(TAG, "GitHub API status %d", status);
            err = ESP_FAIL;
        } else {
            int r;
            while (len < MAX_JSON && (r = esp_http_client_read(c, buf + len, MAX_JSON - len)) > 0) len += r;
        }
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    if (err != ESP_OK) {
        free(buf);
        ESP_LOGW(TAG, "release check failed: %s", esp_err_to_name(err));
        return err;
    }
    buf[len] = 0;
    cJSON *o = cJSON_Parse(buf);
    free(buf);
    if (!o) return ESP_ERR_INVALID_RESPONSE;

    cJSON *tag = cJSON_GetObjectItem(o, "tag_name");
    cJSON *url = cJSON_GetObjectItem(o, "html_url");
    cJSON *body = cJSON_GetObjectItem(o, "body");
    cJSON *assets = cJSON_GetObjectItem(o, "assets");
    const char *asset = NULL;
    cJSON *a;
    cJSON_ArrayForEach(a, assets) {
        cJSON *n = cJSON_GetObjectItem(a, "name");
        cJSON *u = cJSON_GetObjectItem(a, "browser_download_url");
        if (cJSON_IsString(n) && cJSON_IsString(u) && !strcmp(n->valuestring, CONFIG_SG_OTA_ASSET)) {
            asset = u->valuestring;
        }
    }
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    if (cJSON_IsString(tag)) {
        const char *t = tag->valuestring;
        if (*t == 'v' || *t == 'V') t++;
        strlcpy(s_st.latest, t, sizeof(s_st.latest));
    }
    if (cJSON_IsString(url)) strlcpy(s_st.release_url, url->valuestring, sizeof(s_st.release_url));
    s_st.summary[0] = 0;
    if (cJSON_IsString(body)) {
        strlcpy(s_st.summary, body->valuestring, sizeof(s_st.summary));
        if (strlen(body->valuestring) >= sizeof(s_st.summary)) strcpy(s_st.summary + sizeof(s_st.summary) - 4, "...");
    }
    s_asset_url[0] = 0;
    if (asset) strlcpy(s_asset_url, asset, sizeof(s_asset_url));
    s_st.update_available = asset && is_newer(s_st.latest, s_st.installed);
    if (!s_st.update_available) {
        /* Nothing installable that is newer: report the installed version as latest. */
        strlcpy(s_st.latest, s_st.installed, sizeof(s_st.latest));
    }
    xSemaphoreGive(s_mtx);
    cJSON_Delete(o);
    ESP_LOGI(TAG, "latest release %s, installed %s, update %s", s_st.latest, s_st.installed,
             s_st.update_available ? "available" : "not needed");
    return ESP_OK;
}

const char *ota_phase_name(ota_phase_t p)
{
    switch (p) {
    case OTA_PENDING: return "pending";
    case OTA_DOWNLOADING: return "downloading";
    case OTA_REBOOTING: return "rebooting";
    case OTA_FAILED: return "failed";
    default: return "idle";
    }
}

/* Download an app image from url and switch to it. Only returns on failure.
 * check_project: reject images of other projects (URL updates come from anywhere). */
static esp_err_t install_from(const char *url, const char *source, const char *version, bool check_project)
{
    ESP_LOGI(TAG, "installing %s from %s", version ? version : "image", url);
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    s_st.in_progress = true;
    s_st.percent = 0;
    s_st.phase = OTA_DOWNLOADING;
    s_st.error[0] = 0;
    strlcpy(s_st.source, source, sizeof(s_st.source));
    strlcpy(s_st.target, version ? version : "", sizeof(s_st.target));
    xSemaphoreGive(s_mtx);
    notify_change();

    char why[96] = "";
    esp_http_client_config_t http = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,  /* only used for https:// */
        .timeout_ms = 30000,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,   /* redirect URLs from GitHub are long */
        .keep_alive_enable = true,
        .max_redirection_count = 5,
    };
    esp_https_ota_config_t oc = {.http_config = &http};
    esp_https_ota_handle_t h = NULL;
    esp_err_t err = esp_https_ota_begin(&oc, &h);
    if (err != ESP_OK) {
        snprintf(why, sizeof(why), "download failed (%s)", esp_err_to_name(err));
    } else {
        esp_app_desc_t desc;
        err = esp_https_ota_get_img_desc(h, &desc);
        if (err != ESP_OK) {
            snprintf(why, sizeof(why), "not an app image (%s)", esp_err_to_name(err));
        } else if (check_project && strncmp(desc.project_name, esp_app_get_description()->project_name,
                                            sizeof(desc.project_name))) {
            snprintf(why, sizeof(why), "wrong project '%.32s'", desc.project_name);
            err = ESP_ERR_INVALID_VERSION;
        } else {
            const char *v = desc.version;
            if (*v == 'v' || *v == 'V') v++;
            xSemaphoreTake(s_mtx, portMAX_DELAY);
            strlcpy(s_st.target, v, sizeof(s_st.target));
            xSemaphoreGive(s_mtx);
            ESP_LOGI(TAG, "image version %s", v);
        }
        if (err == ESP_OK) {
            int total = esp_https_ota_get_image_size(h);
            int last = -1;
            while ((err = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
                int done = esp_https_ota_get_image_len_read(h);
                int pct = total > 0 ? (int)((int64_t)done * 100 / total) : 0;
                if (pct / 5 != last / 5) {
                    last = pct;
                    xSemaphoreTake(s_mtx, portMAX_DELAY);
                    s_st.percent = pct;
                    xSemaphoreGive(s_mtx);
                    notify_change();
                }
            }
            if (err == ESP_OK && !esp_https_ota_is_complete_data_received(h)) {
                err = ESP_FAIL;
                strlcpy(why, "download incomplete", sizeof(why));
            } else if (err != ESP_OK) {
                snprintf(why, sizeof(why), "download failed (%s)", esp_err_to_name(err));
            }
        }
        if (err == ESP_OK) {
            err = esp_https_ota_finish(h);
            if (err != ESP_OK) snprintf(why, sizeof(why), "image invalid (%s)", esp_err_to_name(err));
        } else {
            esp_https_ota_abort(h);
        }
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "update written, restarting");
        xSemaphoreTake(s_mtx, portMAX_DELAY);
        s_st.percent = 100;
        s_st.phase = OTA_REBOOTING;
        xSemaphoreGive(s_mtx);
        notify_change();
        vTaskDelay(pdMS_TO_TICKS(1500));
        esp_restart();
    }
    ESP_LOGE(TAG, "update failed: %s", why);
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    s_st.in_progress = false;
    s_st.percent = -1;
    s_st.phase = OTA_FAILED;
    strlcpy(s_st.error, why, sizeof(s_st.error));
    xSemaphoreGive(s_mtx);
    notify_change();
    return err;
}

static esp_err_t install(void)
{
    if (!s_asset_url[0] || !s_st.update_available) {
        ESP_LOGW(TAG, "no update to install");
        return ESP_ERR_INVALID_STATE;
    }
    return install_from(s_asset_url, "github", s_st.latest, false);
}

static void task(void *arg)
{
    uint32_t bits = NOTIFY_CHECK;
    for (;;) {
        if (bits & NOTIFY_URL) {
#if CONFIG_SG_OTA_MQTT_CHECK_PROJECT
            install_from(s_url, "url", NULL, true);
#else
            install_from(s_url, "url", NULL, false);
#endif
            s_busy = false;
        } else if (bits & NOTIFY_INSTALL) {
            if (!s_asset_url[0]) check();
            install();
            s_busy = false;
        } else if (wifi_mgr_connected()) {
            check();
            notify_change();
        }
        bits = 0;
        if (xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(CHECK_INTERVAL_MS)) == pdFALSE) {
            bits = NOTIFY_CHECK;
        }
    }
}

void ota_github_start(ota_cb_t cb)
{
    s_cb = cb;
    s_mtx = xSemaphoreCreateMutex();
    const char *v = esp_app_get_description()->version;
    if (*v == 'v' || *v == 'V') v++;
    strlcpy(s_st.installed, v, sizeof(s_st.installed));
    s_st.percent = -1;
    char sha[65];
    esp_app_get_elf_sha256(sha, sizeof(sha));
    strlcpy(s_st.elf_sha256, sha, sizeof(s_st.elf_sha256));
    esp_ota_img_states_t ost;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &ost) == ESP_OK &&
        ost == ESP_OTA_IMG_PENDING_VERIFY) {
        s_st.phase = OTA_PENDING;
    }
    /* TLS + JSON parsing needs a generous stack. */
    xTaskCreate(task, "ota", 8192, NULL, 3, &s_task);
}

void ota_github_check(void)
{
    if (s_task) xTaskNotify(s_task, NOTIFY_CHECK, eSetBits);
}

/* Mark the running firmware valid (cancels a pending bootloader rollback). */
static void mark_valid(const char *why)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "new firmware is valid (%s), cancelling rollback", why);
        esp_ota_mark_app_valid_cancel_rollback();
    }
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    bool changed = s_st.phase == OTA_PENDING;
    if (changed) s_st.phase = OTA_IDLE;
    xSemaphoreGive(s_mtx);
    if (changed) notify_change();
}

void ota_github_install(void)
{
    if (!s_task || s_busy) return;
    mark_valid("update requested");  /* esp_ota_begin() refuses while unconfirmed */
    s_busy = true;
    xTaskNotify(s_task, NOTIFY_INSTALL, eSetBits);
}

bool ota_install_url(const char *url, char *err, size_t err_len)
{
    bool http = !strncmp(url, "http://", 7);
    if (!http && strncmp(url, "https://", 8)) {
        strlcpy(err, "url must start with http:// or https://", err_len);
        return false;
    }
#if !CONFIG_SG_OTA_MQTT
    strlcpy(err, "OTA via MQTT is disabled in this build", err_len);
    return false;
#endif
#if !CONFIG_ESP_HTTPS_OTA_ALLOW_HTTP
    if (http) {
        strlcpy(err, "http:// not allowed in this build (CONFIG_ESP_HTTPS_OTA_ALLOW_HTTP)", err_len);
        return false;
    }
#endif
    if (strlen(url) >= sizeof(s_url)) {
        strlcpy(err, "url too long", err_len);
        return false;
    }
    if (!s_task || s_busy) {
        strlcpy(err, "update already running", err_len);
        return false;
    }
    /* A firmware that receives this command over MQTT works well enough to be kept;
     * also esp_ota_begin() refuses to write while the running app is unconfirmed. */
    mark_valid("update requested");
    s_busy = true;
    strlcpy(s_url, url, sizeof(s_url));
    xTaskNotify(s_task, NOTIFY_URL, eSetBits);
    return true;
}

bool ota_validation_tick(int64_t uptime_us, bool mqtt_ok, bool mqtt_configured)
{
    static bool s_valid;
    if (s_valid) return true;
    if (uptime_us < VALIDATE_AFTER_US) return false;
    if (mqtt_ok || !mqtt_configured) {
        mark_valid(mqtt_ok ? "60 s stable, MQTT connected" : "60 s stable");
        s_valid = true;
        return true;
    }
    if (uptime_us > ROLLBACK_AFTER_US) {
        esp_ota_img_states_t st;
        if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
            st == ESP_OTA_IMG_PENDING_VERIFY) {
            ESP_LOGE(TAG, "new firmware did not reach MQTT within 10 min, rolling back");
            esp_ota_mark_app_invalid_rollback_and_reboot();
        }
        /* not pending (no rollback possible/needed): just count it as healthy */
        s_valid = true;
        return true;
    }
    return false;
}

void ota_github_get(ota_state_t *out)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    *out = s_st;
    xSemaphoreGive(s_mtx);
}
