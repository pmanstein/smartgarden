idf_component_register(
    SRCS "main.c" "settings.c" "i2c_bus.c" "ens210.c" "vl6180x.c" "mcp7940.c"
         "tds.c" "led.c" "clock.c" "light_ctrl.c" "sensors.c" "wifi_mgr.c"
         "dns_server.c" "portal.c" "mqtt_ha.c" "ota_github.c" "boot_guard.c"
    INCLUDE_DIRS "."
    EMBED_TXTFILES "portal.html"
    REQUIRES nvs_flash esp_wifi esp_netif esp_event esp_http_server esp_http_client
             esp_https_ota esp_adc esp_driver_i2c esp_driver_ledc esp_driver_gpio mqtt cjson
             mbedtls app_update lwip esp_timer
)
