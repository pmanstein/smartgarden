#pragma once
#include <stdbool.h>

/* Start the MQTT client (idempotent). */
void mqtt_ha_start(void);
bool mqtt_ha_connected(void);
/* Publish sensor + light state. Safe to call from any task. */
void mqtt_ha_publish_state(void);
/* Publish the firmware update entity state. */
void mqtt_ha_publish_update(void);
