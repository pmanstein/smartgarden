#include "mqtt_ha.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "mqtt_client.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_app_desc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "sdkconfig.h"
#include "settings.h"
#include "sensors.h"
#include "light_ctrl.h"
#include "clock.h"
#include "wifi_mgr.h"
#include "ota_github.h"
#include "sg_mock.h"

static const char *TAG = "mqtt";
static esp_mqtt_client_handle_t s_client;
static bool s_connected;
static char s_base[64];      /* smartgarden/<name> */
static char s_avail[80];

/* ---------- helpers ---------- */

static void topic(char *buf, size_t len, const char *suffix)
{
    snprintf(buf, len, "%s/%s", s_base, suffix);
}

static void publish_str(const char *t, const char *payload, bool retain)
{
    if (!s_client || !s_connected) return;
    esp_mqtt_client_publish(s_client, t, payload, 0, 1, retain);
}

static void publish_json(const char *t, cJSON *o, bool retain)
{
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (s) {
        publish_str(t, s, retain);
        free(s);
    }
}

static void fmt_hms(uint16_t minute, char *buf, size_t len)
{
    snprintf(buf, len, "%02u:%02u:00", minute / 60, minute % 60);
}

/* ---------- discovery ---------- */

static cJSON *device_obj(void)
{
    sg_settings_t *c = settings_get();
    cJSON *d = cJSON_CreateObject();
    cJSON *ids = cJSON_AddArrayToObject(d, "identifiers");
    char id[32];
    snprintf(id, sizeof(id), "smartgarden_%s", wifi_mgr_mac_id());
    cJSON_AddItemToArray(ids, cJSON_CreateString(id));
    char name[64];
    if (strcmp(c->name, "smartgarden") == 0) strcpy(name, "Smart Garden");
    else snprintf(name, sizeof(name), "Smart Garden %s", c->name);
    cJSON_AddStringToObject(d, "name", name);
    cJSON_AddStringToObject(d, "manufacturer", "simplePlant (Community-Firmware)");
    cJSON_AddStringToObject(d, "model", "Smart Garden");
    cJSON_AddStringToObject(d, "sw_version", esp_app_get_description()->version);
    char ip[16], url[40];
    wifi_mgr_ip(ip, sizeof(ip));
    snprintf(url, sizeof(url), "http://%s/", ip);
    cJSON_AddStringToObject(d, "configuration_url", url);
    return d;
}

/* Create the common part of a discovery payload. */
static cJSON *entity(const char *domain, const char *key, const char *name)
{
    sg_settings_t *c = settings_get();
    cJSON *o = cJSON_CreateObject();
    char buf[96];
    cJSON_AddStringToObject(o, "name", name);
    snprintf(buf, sizeof(buf), "%s_%s", wifi_mgr_mac_id(), key);
    cJSON_AddStringToObject(o, "unique_id", buf);
    snprintf(buf, sizeof(buf), "%s.%s_%s", domain, c->name, key);
    cJSON_AddStringToObject(o, "default_entity_id", buf);
    cJSON_AddStringToObject(o, "availability_topic", s_avail);
    cJSON_AddItemToObject(o, "device", device_obj());
    cJSON *orig = cJSON_AddObjectToObject(o, "origin");
    cJSON_AddStringToObject(orig, "name", "smartgarden-firmware");
    cJSON_AddStringToObject(orig, "sw_version", esp_app_get_description()->version);
    cJSON_AddStringToObject(orig, "support_url", "https://github.com/" CONFIG_SG_GITHUB_REPO);
    return o;
}

static void state_value(cJSON *o, const char *tpl)
{
    char t[96];
    topic(t, sizeof(t), "state");
    cJSON_AddStringToObject(o, "state_topic", t);
    cJSON_AddStringToObject(o, "value_template", tpl);
}

static void cmd(cJSON *o, const char *key)
{
    char t[96], k[48];
    snprintf(k, sizeof(k), "%s/set", key);
    topic(t, sizeof(t), k);
    cJSON_AddStringToObject(o, "command_topic", t);
}

static void announce(const char *domain, const char *key, cJSON *o)
{
    char t[160];
    snprintf(t, sizeof(t), "%s/%s/%s/%s/config", settings_get()->disc_prefix, domain,
             settings_get()->name, key);
    publish_json(t, o, true);
}

static void sensor(const char *key, const char *name, const char *field, const char *unit,
                   const char *dev_class, const char *state_class, int precision, bool diag)
{
    cJSON *o = entity("sensor", key, name);
    char tpl[96];
    snprintf(tpl, sizeof(tpl), "{{ value_json.%s if value_json.%s is not none else none }}", field, field);
    state_value(o, tpl);
    if (unit) cJSON_AddStringToObject(o, "unit_of_measurement", unit);
    if (dev_class) cJSON_AddStringToObject(o, "device_class", dev_class);
    if (state_class) cJSON_AddStringToObject(o, "state_class", state_class);
    if (precision >= 0) cJSON_AddNumberToObject(o, "suggested_display_precision", precision);
    if (diag) cJSON_AddStringToObject(o, "entity_category", "diagnostic");
    announce("sensor", key, o);
}

static void button(const char *key, const char *name, const char *dev_class, bool diag, const char *icon)
{
    cJSON *o = entity("button", key, name);
    cmd(o, key);
    cJSON_AddStringToObject(o, "payload_press", "PRESS");
    if (dev_class) cJSON_AddStringToObject(o, "device_class", dev_class);
    if (diag) cJSON_AddStringToObject(o, "entity_category", "diagnostic");
    if (icon) cJSON_AddStringToObject(o, "icon", icon);
    announce("button", key, o);
}

static void number(const char *key, const char *name, const char *field, double min, double max,
                   double step, const char *unit, const char *mode, bool config, const char *icon)
{
    cJSON *o = entity("number", key, name);
    char tpl[64];
    snprintf(tpl, sizeof(tpl), "{{ value_json.%s }}", field);
    state_value(o, tpl);
    cmd(o, key);
    cJSON_AddNumberToObject(o, "min", min);
    cJSON_AddNumberToObject(o, "max", max);
    cJSON_AddNumberToObject(o, "step", step);
    if (unit) cJSON_AddStringToObject(o, "unit_of_measurement", unit);
    cJSON_AddStringToObject(o, "mode", mode);
    if (config) cJSON_AddStringToObject(o, "entity_category", "config");
    if (icon) cJSON_AddStringToObject(o, "icon", icon);
    announce("number", key, o);
}

static void time_entity(const char *key, const char *name, const char *field, const char *icon)
{
    cJSON *o = entity("time", key, name);
    char tpl[64];
    snprintf(tpl, sizeof(tpl), "{{ value_json.%s }}", field);
    state_value(o, tpl);
    cmd(o, key);
    cJSON_AddStringToObject(o, "icon", icon);
    announce("time", key, o);
}

static void publish_discovery(void)
{
    char t[96];

    sensor("temperature", "Temperatur", "temperature", "°C", "temperature", "measurement", 1, false);
    sensor("humidity", "Luftfeuchtigkeit", "humidity", "%", "humidity", "measurement", 0, false);
    sensor("water_distance", "Wasserabstand", "water_distance", "mm", "distance", "measurement", 0, false);
    sensor("tds", "TDS", "tds", "ppm", NULL, "measurement", 0, false);
    sensor("ec", "Leitfähigkeit (EC)", "ec", "mS/cm", NULL, "measurement", 2, false);
    sensor("light_pause_until", "Lichtpause bis", "light_pause_until", NULL, "timestamp", NULL, -1, false);
    sensor("device_time", "Gerätezeit", "device_time", NULL, "timestamp", NULL, -1, true);
    sensor("wifi_signal", "WLAN-Signal", "rssi", "dBm", "signal_strength", "measurement", 0, true);
    sensor("ip", "IP-Adresse", "ip", NULL, NULL, NULL, -1, true);

    /* light, JSON schema */
    cJSON *l = entity("light", "light", "Licht");
    cJSON_AddStringToObject(l, "schema", "json");
    topic(t, sizeof(t), "light/state");
    cJSON_AddStringToObject(l, "state_topic", t);
    topic(t, sizeof(t), "light/set");
    cJSON_AddStringToObject(l, "command_topic", t);
    cJSON_AddBoolToObject(l, "brightness", true);
    cJSON_AddNumberToObject(l, "brightness_scale", 100);
    cJSON *modes = cJSON_AddArrayToObject(l, "supported_color_modes");
    cJSON_AddItemToArray(modes, cJSON_CreateString("brightness"));
    cJSON_AddStringToObject(l, "icon", "mdi:grow-light");
    announce("light", "light", l);

    time_entity("light_on", "Licht an um", "light_on", "mdi:weather-sunset-up");
    time_entity("light_off", "Licht aus um", "light_off", "mdi:weather-sunset-down");

    cJSON *sw = entity("switch", "schedule", "Zeitplan");
    state_value(sw, "{{ value_json.schedule }}");
    cmd(sw, "schedule");
    cJSON_AddStringToObject(sw, "icon", "mdi:calendar-clock");
    announce("switch", "schedule", sw);

    number("light_pause", "Lichtpause", "light_pause", 0, 720, 1, "min", "box", false, "mdi:timer-pause");
    number("tds_factor", "TDS-Kalibrierfaktor", "tds_factor", 0.5, 2.0, 0.01, NULL, "box", true, "mdi:tune");
    number("tds_calibrate", "TDS kalibrieren (Referenz)", "tds_ref", 0, 3000, 1, "ppm", "box", true, "mdi:beaker-check");

    button("sync_time", "Zeit synchronisieren", NULL, false, "mdi:clock-check");
    button("check_update", "Nach Updates suchen", NULL, true, "mdi:cloud-search");
    button("restart", "Neustart", "restart", true, NULL);

    cJSON *u = entity("update", "firmware", "Firmware");
    topic(t, sizeof(t), "firmware/state");
    cJSON_AddStringToObject(u, "state_topic", t);
    topic(t, sizeof(t), "firmware/set");
    cJSON_AddStringToObject(u, "command_topic", t);
    cJSON_AddStringToObject(u, "payload_install", "install");
    cJSON_AddStringToObject(u, "device_class", "firmware");
    announce("update", "firmware", u);
}

/* ---------- state ---------- */

void mqtt_ha_publish_state(void)
{
    if (!s_connected) return;
    sensor_values_t v;
    light_state_t ls;
    sensors_get(&v);
    light_ctrl_get(&ls);
    sg_settings_t *c = settings_get();
    char buf[40], t[96];

    cJSON *o = cJSON_CreateObject();
    if (v.th_valid) {
        cJSON_AddNumberToObject(o, "temperature", ((int)(v.temperature * 10 + (v.temperature >= 0 ? 0.5f : -0.5f))) / 10.0);
        cJSON_AddNumberToObject(o, "humidity", ((int)(v.humidity * 10 + 0.5f)) / 10.0);
    } else {
        cJSON_AddNullToObject(o, "temperature");
        cJSON_AddNullToObject(o, "humidity");
    }
    if (v.water_valid) cJSON_AddNumberToObject(o, "water_distance", v.water_mm);
    else cJSON_AddNullToObject(o, "water_distance");
    if (v.tds_valid) {
        cJSON_AddNumberToObject(o, "tds", (int)(v.tds_ppm + 0.5f));
        cJSON_AddNumberToObject(o, "ec", ((int)(v.ec_ms * 100 + 0.5f)) / 100.0);
    } else {
        cJSON_AddNullToObject(o, "tds");
        cJSON_AddNullToObject(o, "ec");
    }
    cJSON_AddNumberToObject(o, "tds_factor", ((int)(c->tds_factor * 1000 + 0.5f)) / 1000.0);
    cJSON_AddNumberToObject(o, "tds_ref", c->tds_ref);
    fmt_hms(ls.on_minute, buf, sizeof(buf));
    cJSON_AddStringToObject(o, "light_on", buf);
    fmt_hms(ls.off_minute, buf, sizeof(buf));
    cJSON_AddStringToObject(o, "light_off", buf);
    cJSON_AddStringToObject(o, "schedule", ls.schedule_enabled ? "ON" : "OFF");
    cJSON_AddNumberToObject(o, "light_pause", ls.pause_remaining);
    if (ls.paused && clock_valid()) {
        clock_iso8601(ls.pause_until, buf, sizeof(buf));
        cJSON_AddStringToObject(o, "light_pause_until", buf);
    } else {
        cJSON_AddNullToObject(o, "light_pause_until");
    }
    if (clock_valid()) {
        clock_iso8601(time(NULL), buf, sizeof(buf));
        cJSON_AddStringToObject(o, "device_time", buf);
    } else {
        cJSON_AddNullToObject(o, "device_time");
    }
    cJSON_AddBoolToObject(o, "time_valid", clock_valid());
    cJSON_AddNumberToObject(o, "rssi", wifi_mgr_rssi());
    wifi_mgr_ip(buf, sizeof(buf));
    cJSON_AddStringToObject(o, "ip", buf);
    cJSON_AddNumberToObject(o, "uptime", (double)(esp_timer_get_time() / 1000000));
    topic(t, sizeof(t), "state");
    publish_json(t, o, true);

    cJSON *l = cJSON_CreateObject();
    cJSON_AddStringToObject(l, "state", ls.on ? "ON" : "OFF");
    cJSON_AddNumberToObject(l, "brightness", ls.brightness);
    cJSON_AddStringToObject(l, "color_mode", "brightness");
    topic(t, sizeof(t), "light/state");
    publish_json(t, l, true);
}

void mqtt_ha_publish_update(void)
{
    if (!s_connected) return;
    ota_state_t st;
    ota_github_get(&st);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "installed_version", st.installed);
    cJSON_AddStringToObject(o, "latest_version", st.latest[0] ? st.latest : st.installed);
    cJSON_AddStringToObject(o, "title", "Smart Garden Firmware");
    if (st.release_url[0]) cJSON_AddStringToObject(o, "release_url", st.release_url);
    if (st.summary[0]) cJSON_AddStringToObject(o, "release_summary", st.summary);
    cJSON_AddBoolToObject(o, "in_progress", st.in_progress);
    if (st.in_progress && st.percent >= 0) cJSON_AddNumberToObject(o, "update_percentage", st.percent);
    else cJSON_AddNullToObject(o, "update_percentage");
    char t[96];
    topic(t, sizeof(t), "firmware/state");
    publish_json(t, o, true);

    /* detailed status for OTA via <base>/ota/set (and GitHub updates) */
    o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "state", ota_phase_name(st.phase));
    if (st.in_progress && st.percent >= 0) cJSON_AddNumberToObject(o, "progress", st.percent);
    else cJSON_AddNullToObject(o, "progress");
    cJSON_AddStringToObject(o, "version", st.installed);
    cJSON_AddStringToObject(o, "elf_sha256", st.elf_sha256);
    if (st.source[0]) cJSON_AddStringToObject(o, "source", st.source);
    else cJSON_AddNullToObject(o, "source");
    if (st.target[0]) cJSON_AddStringToObject(o, "target_version", st.target);
    else cJSON_AddNullToObject(o, "target_version");
    if (st.phase == OTA_FAILED && st.error[0]) cJSON_AddStringToObject(o, "error", st.error);
    else cJSON_AddNullToObject(o, "error");
    topic(t, sizeof(t), "ota/state");
    publish_json(t, o, true);
}

/* <base>/ota/set: plain URL or {"url": "..."} */
static void handle_ota(const char *p)
{
    char url[400], err[96] = "";
    cJSON *o = cJSON_Parse(p);
    if (o) {
        cJSON *u = cJSON_GetObjectItem(o, "url");
        strlcpy(url, cJSON_IsString(u) ? u->valuestring : "", sizeof(url));
        cJSON_Delete(o);
    } else {
        strlcpy(url, p, sizeof(url));
    }
    /* trim whitespace (e.g. trailing newline from echo | mosquitto_pub -s) */
    char *s = url;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = 0;
    if (ota_install_url(s, err, sizeof(err))) return;
    ESP_LOGW(TAG, "OTA rejected: %s", err);
    ota_state_t st;
    ota_github_get(&st);
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "state", "failed");
    cJSON_AddNullToObject(r, "progress");
    cJSON_AddStringToObject(r, "version", st.installed);
    cJSON_AddStringToObject(r, "elf_sha256", st.elf_sha256);
    cJSON_AddStringToObject(r, "source", "url");
    cJSON_AddNullToObject(r, "target_version");
    cJSON_AddStringToObject(r, "error", err);
    char t[96];
    topic(t, sizeof(t), "ota/state");
    publish_json(t, r, false);
}

/* <base>/mock/set (mock builds only): {"temperature": 30, "water_mm": null, "humidity": "auto"}
 * number = fixed value, null = simulated read error, "auto" = simulation; "reset" = all auto. */
static void handle_mock(const char *p)
{
    if (!strcmp(p, "reset")) {
        sg_mock_reset();
        ESP_LOGI(TAG, "mock values reset");
        return;
    }
    cJSON *o = cJSON_Parse(p);
    if (!cJSON_IsObject(o)) {
        ESP_LOGW(TAG, "mock: expected JSON object or \"reset\"");
        cJSON_Delete(o);
        return;
    }
    for (int f = 0; f < SG_MOCK_FIELD_COUNT; f++) {
        cJSON *v = cJSON_GetObjectItem(o, sg_mock_field_name(f));
        if (!v) continue;
        if (cJSON_IsNumber(v)) sg_mock_set(f, SG_MOCK_FIXED, (float)v->valuedouble);
        else if (cJSON_IsNull(v)) sg_mock_set(f, SG_MOCK_ERROR, 0);
        else sg_mock_set(f, SG_MOCK_AUTO, 0);
    }
    cJSON_Delete(o);
}

/* ---------- commands ---------- */

static void restart_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
}

static bool is_on(const char *p) { return !strcasecmp(p, "ON") || !strcmp(p, "1") || !strcasecmp(p, "true"); }

static void handle(const char *key, const char *p)
{
    ESP_LOGI(TAG, "cmd %s = %s", key, p);
    if (!strcmp(key, "light")) {
        cJSON *o = cJSON_Parse(p);
        if (!o) {
            light_ctrl_set(is_on(p), -1);
            return;
        }
        cJSON *st = cJSON_GetObjectItem(o, "state");
        cJSON *br = cJSON_GetObjectItem(o, "brightness");
        int b = cJSON_IsNumber(br) ? br->valueint : -1;
        if (cJSON_IsString(st)) light_ctrl_set(is_on(st->valuestring), b);
        else if (b >= 0) light_ctrl_set_brightness(b);
        cJSON_Delete(o);
    } else if (!strcmp(key, "light_on") || !strcmp(key, "light_off")) {
        int m = light_parse_time(p);
        if (m < 0) { ESP_LOGW(TAG, "bad time '%s'", p); return; }
        if (key[6] == 'n') light_ctrl_set_on_time(m);
        else light_ctrl_set_off_time(m);
    } else if (!strcmp(key, "schedule")) {
        light_ctrl_set_schedule(is_on(p));
    } else if (!strcmp(key, "light_pause")) {
        light_ctrl_pause((int)strtol(p, NULL, 10));
    } else if (!strcmp(key, "brightness")) {
        light_ctrl_set_brightness((int)strtol(p, NULL, 10));
    } else if (!strcmp(key, "sync_time")) {
        clock_sync_now();
    } else if (!strcmp(key, "restart")) {
        xTaskCreate(restart_task, "restart", 2048, NULL, 5, NULL);
    } else if (!strcmp(key, "check_update")) {
        ota_github_check();
    } else if (!strcmp(key, "firmware")) {
        if (!strcmp(p, "install")) ota_github_install();
    } else if (!strcmp(key, "ota")) {
        handle_ota(p);
        return;
    } else if (!strcmp(key, "tds_factor")) {
        float f = strtof(p, NULL);
        if (f >= 0.5f && f <= 2.0f) {
            settings_lock();
            settings_get()->tds_factor = f;
            settings_save();
            settings_unlock();
            sensors_request();
        }
    } else if (!strcmp(key, "mock") && sg_mock_active()) {
        handle_mock(p);
        sensors_request();
        return;   /* the measurement triggers the state update */
    } else if (!strcmp(key, "tds_calibrate")) {
        esp_err_t err = sensors_tds_calibrate((uint16_t)strtol(p, NULL, 10));
        if (err != ESP_OK) ESP_LOGW(TAG, "TDS calibration failed: %s", esp_err_to_name(err));
    } else {
        ESP_LOGW(TAG, "unknown command %s", key);
        return;
    }
    mqtt_ha_publish_state();
}

static void on_data(esp_mqtt_event_handle_t e)
{
    if (e->current_data_offset != 0 || e->data_len != e->total_data_len) return; /* ignore fragmented */
    char tp[160], p[512];  /* p: OTA URLs can be long */
    int tl = e->topic_len < (int)sizeof(tp) - 1 ? e->topic_len : (int)sizeof(tp) - 1;
    memcpy(tp, e->topic, tl);
    tp[tl] = 0;
    int pl = e->data_len < (int)sizeof(p) - 1 ? e->data_len : (int)sizeof(p) - 1;
    memcpy(p, e->data, pl);
    p[pl] = 0;

    char ha_status[48];
    snprintf(ha_status, sizeof(ha_status), "%s/status", settings_get()->disc_prefix);
    if (!strcmp(tp, ha_status)) {
        if (!strcmp(p, "online")) {
            ESP_LOGI(TAG, "Home Assistant restarted, re-announcing");
            publish_discovery();
            mqtt_ha_publish_state();
            mqtt_ha_publish_update();
        }
        return;
    }
    size_t bl = strlen(s_base);
    if (strncmp(tp, s_base, bl) || tp[bl] != '/') return;
    char *key = tp + bl + 1;
    char *slash = strrchr(key, '/');
    if (!slash || strcmp(slash, "/set")) return;
    *slash = 0;
    handle(key, p);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    esp_mqtt_event_handle_t e = data;
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED: {
        ESP_LOGI(TAG, "connected");
        s_connected = true;
        publish_str(s_avail, "online", true);
        char t[96];
        snprintf(t, sizeof(t), "%s/+/set", s_base);
        esp_mqtt_client_subscribe(s_client, t, 1);
        snprintf(t, sizeof(t), "%s/status", settings_get()->disc_prefix);
        esp_mqtt_client_subscribe(s_client, t, 1);
        publish_discovery();
        mqtt_ha_publish_state();
        mqtt_ha_publish_update();
        break;
    }
    case MQTT_EVENT_DISCONNECTED:
        if (s_connected) ESP_LOGW(TAG, "disconnected");
        s_connected = false;
        break;
    case MQTT_EVENT_DATA:
        on_data(e);
        break;
    case MQTT_EVENT_ERROR:
        if (e->error_handle && e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
            ESP_LOGE(TAG, "broker refused connection (code %d), check user/password",
                     e->error_handle->connect_return_code);
        }
        break;
    default:
        break;
    }
}

void mqtt_ha_start(void)
{
    if (s_client) return;
    sg_settings_t *c = settings_get();
    snprintf(s_base, sizeof(s_base), "smartgarden/%s", c->name);
    snprintf(s_avail, sizeof(s_avail), "%s/status", s_base);
    char uri[128];
    snprintf(uri, sizeof(uri), "mqtt://%s:%u", c->mqtt_host, c->mqtt_port);
    char cid[40];
    snprintf(cid, sizeof(cid), "smartgarden-%s", wifi_mgr_mac_id());

    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = uri,
        .credentials.client_id = cid,
        .credentials.username = c->mqtt_user[0] ? c->mqtt_user : NULL,
        .credentials.authentication.password = c->mqtt_pass[0] ? c->mqtt_pass : NULL,
        .session.last_will.topic = s_avail,
        .session.last_will.msg = "offline",
        .session.last_will.qos = 1,
        .session.last_will.retain = 1,
        .session.keepalive = 60,
        .network.reconnect_timeout_ms = 10000,
        .buffer.size = 2048,
        .buffer.out_size = 2048,
        .task.stack_size = 6144,
    };
    s_client = esp_mqtt_client_init(&cfg);
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_mqtt_client_start(s_client);
    ESP_LOGI(TAG, "connecting to %s as %s", uri, s_base);
}

bool mqtt_ha_connected(void) { return s_connected; }
