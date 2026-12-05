#include "portal.h"
#include <string.h>
#include <stdlib.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_app_desc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "settings.h"
#include "wifi_mgr.h"
#include "mqtt_ha.h"

static const char *TAG = "portal";
extern const char portal_html_start[] asm("_binary_portal_html_start");
extern const char portal_html_end[] asm("_binary_portal_html_end");

static esp_err_t send_json(httpd_req_t *req, cJSON *o)
{
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t r = httpd_resp_sendstr(req, s ? s : "{}");
    free(s);
    return r;
}

static esp_err_t h_index(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, portal_html_start, portal_html_end - portal_html_start - 1);
}

static esp_err_t h_status(httpd_req_t *req)
{
    sg_settings_t *c = settings_get();
    cJSON *o = cJSON_CreateObject();
    char ip[16];
    wifi_mgr_ip(ip, sizeof(ip));
    settings_lock();
    cJSON_AddStringToObject(o, "version", esp_app_get_description()->version);
    cJSON_AddStringToObject(o, "name", c->name);
    cJSON_AddStringToObject(o, "ssid", c->wifi_ssid);
    cJSON_AddBoolToObject(o, "has_wifi_pass", c->wifi_pass[0] != 0);
    cJSON_AddStringToObject(o, "mqtt_host", c->mqtt_host);
    cJSON_AddNumberToObject(o, "mqtt_port", c->mqtt_port);
    cJSON_AddStringToObject(o, "mqtt_user", c->mqtt_user);
    cJSON_AddBoolToObject(o, "has_mqtt_pass", c->mqtt_pass[0] != 0);
    cJSON_AddStringToObject(o, "disc_prefix", c->disc_prefix);
    cJSON_AddStringToObject(o, "tz", c->tz);
    settings_unlock();
    cJSON_AddBoolToObject(o, "wifi_connected", wifi_mgr_connected());
    cJSON_AddBoolToObject(o, "mqtt_connected", mqtt_ha_connected());
    cJSON_AddStringToObject(o, "ip", ip);
    cJSON_AddStringToObject(o, "mac", wifi_mgr_mac_id());
    return send_json(req, o);
}

static esp_err_t h_scan(httpd_req_t *req)
{
    char *s = wifi_mgr_scan_json();
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_sendstr(req, s ? s : "[]");
    free(s);
    return r;
}

static void reboot_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

static void copy_str(cJSON *o, const char *key, char *dst, size_t len, bool keep_if_empty)
{
    cJSON *it = cJSON_GetObjectItem(o, key);
    if (!cJSON_IsString(it)) return;
    if (keep_if_empty && it->valuestring[0] == '\0') return;
    strlcpy(dst, it->valuestring, len);
}

static esp_err_t h_save(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > 2048) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad length");
        return ESP_FAIL;
    }
    char *body = calloc(1, req->content_len + 1);
    int got = 0;
    while (got < req->content_len) {
        int r = httpd_req_recv(req, body + got, req->content_len - got);
        if (r <= 0) { free(body); return ESP_FAIL; }
        got += r;
    }
    cJSON *o = cJSON_Parse(body);
    free(body);
    if (!o) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid json");
        return ESP_FAIL;
    }
    cJSON *ssid = cJSON_GetObjectItem(o, "ssid");
    cJSON *host = cJSON_GetObjectItem(o, "mqtt_host");
    if (!cJSON_IsString(ssid) || !ssid->valuestring[0] || !cJSON_IsString(host) || !host->valuestring[0]) {
        cJSON_Delete(o);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "ssid and mqtt_host required");
        return ESP_FAIL;
    }
    sg_settings_t *c = settings_get();
    settings_lock();
    bool ssid_changed = strcmp(c->wifi_ssid, ssid->valuestring) != 0;
    copy_str(o, "ssid", c->wifi_ssid, sizeof(c->wifi_ssid), false);
    /* An empty password keeps the stored one unless the network changed. */
    copy_str(o, "wifi_pass", c->wifi_pass, sizeof(c->wifi_pass), !ssid_changed);
    copy_str(o, "mqtt_host", c->mqtt_host, sizeof(c->mqtt_host), false);
    copy_str(o, "mqtt_user", c->mqtt_user, sizeof(c->mqtt_user), false);
    copy_str(o, "mqtt_pass", c->mqtt_pass, sizeof(c->mqtt_pass), true);
    if (cJSON_IsTrue(cJSON_GetObjectItem(o, "mqtt_pass_clear"))) c->mqtt_pass[0] = 0;
    copy_str(o, "disc_prefix", c->disc_prefix, sizeof(c->disc_prefix), true);
    copy_str(o, "tz", c->tz, sizeof(c->tz), true);
    cJSON *port = cJSON_GetObjectItem(o, "mqtt_port");
    if (cJSON_IsNumber(port) && port->valueint > 0 && port->valueint < 65536) c->mqtt_port = port->valueint;
    cJSON *name = cJSON_GetObjectItem(o, "name");
    if (cJSON_IsString(name) && name->valuestring[0]) {
        settings_sanitize_name(name->valuestring, c->name, sizeof(c->name));
    }
    settings_unlock();
    cJSON_Delete(o);
    esp_err_t err = settings_save();
    ESP_LOGI(TAG, "settings saved (%s), rebooting", esp_err_to_name(err));
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", err == ESP_OK);
    send_json(req, r);
    xTaskCreate(reboot_task, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

/* Captive portal: send everything unknown to the setup page while the AP is up. */
static esp_err_t h_404(httpd_req_t *req, httpd_err_code_t err)
{
    if (wifi_mgr_ap_active()) {
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
        return httpd_resp_send(req, "Redirect", HTTPD_RESP_USE_STRLEN);
    }
    httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Not found");
    return ESP_FAIL;
}

void portal_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_open_sockets = 7;
    cfg.lru_purge_enable = true;
    cfg.stack_size = 6144;
    httpd_handle_t srv;
    if (httpd_start(&srv, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "httpd start failed");
        return;
    }
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_index},
        {.uri = "/api/status", .method = HTTP_GET, .handler = h_status},
        {.uri = "/api/scan", .method = HTTP_GET, .handler = h_scan},
        {.uri = "/api/save", .method = HTTP_POST, .handler = h_save},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) httpd_register_uri_handler(srv, &uris[i]);
    httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, h_404);
    ESP_LOGI(TAG, "web UI running");
}
