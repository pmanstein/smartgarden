#pragma once
#include <stdbool.h>
#include "esp_err.h"

typedef void (*wifi_mgr_cb_t)(bool connected);

/* Starts STA (if provisioned) and/or the setup access point. */
void wifi_mgr_start(wifi_mgr_cb_t cb);
bool wifi_mgr_connected(void);
bool wifi_mgr_ap_active(void);
const char *wifi_mgr_ap_ssid(void);
void wifi_mgr_ip(char *buf, size_t len);
int wifi_mgr_rssi(void);
/* Scan for networks, returns a malloc'd JSON array string (caller frees). */
char *wifi_mgr_scan_json(void);
/* Device id derived from the MAC, e.g. "a1b2c3d4e5f6". */
const char *wifi_mgr_mac_id(void);
