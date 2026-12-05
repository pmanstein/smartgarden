#include "wifi_mgr.h"
#include <string.h>
#include <stdio.h>
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "sdkconfig.h"
#include "settings.h"
#include "dns_server.h"

#define AP_FALLBACK_US   (3LL * 60 * 1000000)  /* open setup AP after 3 min without WiFi */

static const char *TAG = "wifi";
static wifi_mgr_cb_t s_cb;
static esp_netif_t *s_sta, *s_ap;
static bool s_connected, s_ap_on, s_provisioned;
static char s_ap_ssid[33];
static char s_mac_id[13];
static int s_retry;
static esp_timer_handle_t s_retry_timer, s_fallback_timer;

static void ap_enable(bool on)
{
    if (on == s_ap_on) return;
    if (on) {
        ESP_LOGI(TAG, "starting setup AP \"%s\"", s_ap_ssid);
        esp_wifi_set_mode(WIFI_MODE_APSTA);
        wifi_config_t ap = {0};
        strlcpy((char *)ap.ap.ssid, s_ap_ssid, sizeof(ap.ap.ssid));
        ap.ap.ssid_len = strlen(s_ap_ssid);
        ap.ap.channel = 1;
        ap.ap.max_connection = 4;
        ap.ap.authmode = WIFI_AUTH_OPEN;
        esp_wifi_set_config(WIFI_IF_AP, &ap);
        dns_server_start();
    } else {
        ESP_LOGI(TAG, "stopping setup AP");
        dns_server_stop();
        esp_wifi_set_mode(WIFI_MODE_STA);
    }
    s_ap_on = on;
}

static void retry_cb(void *arg)
{
    if (!s_connected && s_provisioned) esp_wifi_connect();
}

static void fallback_cb(void *arg)
{
    if (!s_connected) ap_enable(true);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_provisioned) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *d = data;
        bool was = s_connected;
        s_connected = false;
        if (was && s_cb) s_cb(false);
        if (!s_provisioned) return;
        int delay_s = s_retry < 5 ? 2 : (s_retry < 20 ? 10 : 30);
        s_retry++;
        ESP_LOGW(TAG, "disconnected (reason %d), retry %d in %ds", d->reason, s_retry, delay_s);
        esp_timer_stop(s_retry_timer);
        esp_timer_start_once(s_retry_timer, (uint64_t)delay_s * 1000000);
        if (!esp_timer_is_active(s_fallback_timer) && !s_ap_on) {
            esp_timer_start_once(s_fallback_timer, AP_FALLBACK_US);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = data;
        ESP_LOGI(TAG, "connected, IP " IPSTR, IP2STR(&e->ip_info.ip));
        s_connected = true;
        s_retry = 0;
        esp_timer_stop(s_fallback_timer);
        ap_enable(false);
        if (s_cb) s_cb(true);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        ESP_LOGI(TAG, "client joined setup AP");
    }
}

void wifi_mgr_start(wifi_mgr_cb_t cb)
{
    s_cb = cb;
    sg_settings_t *c = settings_get();
    s_provisioned = settings_is_provisioned();

    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_mac_id, sizeof(s_mac_id), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    snprintf(s_ap_ssid, sizeof(s_ap_ssid), "%s%02X%02X", CONFIG_SG_AP_PREFIX, mac[4], mac[5]);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_sta = esp_netif_create_default_wifi_sta();
    s_ap = esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(s_sta, c->name);

    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);

    const esp_timer_create_args_t rt = {.callback = retry_cb, .name = "wifi_retry"};
    esp_timer_create(&rt, &s_retry_timer);
    const esp_timer_create_args_t ft = {.callback = fallback_cb, .name = "wifi_fallback"};
    esp_timer_create(&ft, &s_fallback_timer);

    esp_wifi_set_mode(WIFI_MODE_STA);
    if (s_provisioned) {
        wifi_config_t sta = {0};
        strlcpy((char *)sta.sta.ssid, c->wifi_ssid, sizeof(sta.sta.ssid));
        strlcpy((char *)sta.sta.password, c->wifi_pass, sizeof(sta.sta.password));
        sta.sta.threshold.authmode = c->wifi_pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
        sta.sta.pmf_cfg.capable = true;
        esp_wifi_set_config(WIFI_IF_STA, &sta);
        esp_timer_start_once(s_fallback_timer, AP_FALLBACK_US);
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    if (!s_provisioned) ap_enable(true);
}

bool wifi_mgr_connected(void) { return s_connected; }
bool wifi_mgr_ap_active(void) { return s_ap_on; }
const char *wifi_mgr_ap_ssid(void) { return s_ap_ssid; }
const char *wifi_mgr_mac_id(void) { return s_mac_id; }

void wifi_mgr_ip(char *buf, size_t len)
{
    esp_netif_ip_info_t ip = {0};
    if (s_connected) esp_netif_get_ip_info(s_sta, &ip);
    snprintf(buf, len, IPSTR, IP2STR(&ip.ip));
}

int wifi_mgr_rssi(void)
{
    wifi_ap_record_t ap;
    if (s_connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) return ap.rssi;
    return 0;
}

char *wifi_mgr_scan_json(void)
{
    cJSON *arr = cJSON_CreateArray();
    wifi_scan_config_t sc = {.show_hidden = false};
    if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
        uint16_t n = 20;
        wifi_ap_record_t *recs = calloc(n, sizeof(*recs));
        if (recs && esp_wifi_scan_get_ap_records(&n, recs) == ESP_OK) {
            for (int i = 0; i < n; i++) {
                if (!recs[i].ssid[0]) continue;
                bool dup = false;
                cJSON *it;
                cJSON_ArrayForEach(it, arr) {
                    if (!strcmp(cJSON_GetObjectItem(it, "ssid")->valuestring, (char *)recs[i].ssid)) dup = true;
                }
                if (dup) continue;
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "ssid", (char *)recs[i].ssid);
                cJSON_AddNumberToObject(o, "rssi", recs[i].rssi);
                cJSON_AddBoolToObject(o, "secure", recs[i].authmode != WIFI_AUTH_OPEN);
                cJSON_AddItemToArray(arr, o);
            }
        }
        free(recs);
    }
    char *s = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    return s;
}
