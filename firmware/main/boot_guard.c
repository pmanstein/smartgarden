#include "boot_guard.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "nvs.h"

static const char *TAG = "boot_guard";

static bool is_crash(esp_reset_reason_t r)
{
    return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
}

void boot_guard_check(void)
{
    nvs_handle_t h;
    if (nvs_open("sg_boot", NVS_READWRITE, &h) != ESP_OK) return;
    uint8_t cnt = 0;
    nvs_get_u8(h, "crash", &cnt);
    esp_reset_reason_t reason = esp_reset_reason();
    if (is_crash(reason)) cnt++;
    else cnt = 0;  /* power-on or deliberate restart breaks the chain */
    nvs_set_u8(h, "crash", cnt);
    nvs_commit(h);
    ESP_LOGI(TAG, "reset reason %d, consecutive crashes %u", reason, cnt);

    if (cnt >= BOOT_GUARD_MAX) {
        const esp_partition_t *other = esp_ota_get_next_update_partition(NULL);
        esp_app_desc_t desc;
        if (other && esp_ota_get_partition_description(other, &desc) == ESP_OK) {
            ESP_LOGE(TAG, "%u crashes in a row, switching to %s (%s)", cnt, other->label, desc.version);
            nvs_set_u8(h, "crash", 0);
            nvs_commit(h);
            nvs_close(h);
            if (esp_ota_set_boot_partition(other) == ESP_OK) esp_restart();
            ESP_LOGE(TAG, "switching failed, staying on this firmware");
            return;
        }
        ESP_LOGE(TAG, "no valid firmware in the other slot, staying");
    }
    nvs_close(h);
}

void boot_guard_healthy(void)
{
    nvs_handle_t h;
    if (nvs_open("sg_boot", NVS_READWRITE, &h) != ESP_OK) return;
    uint8_t cnt = 0;
    nvs_get_u8(h, "crash", &cnt);
    if (cnt) {
        nvs_set_u8(h, "crash", 0);
        nvs_commit(h);
    }
    nvs_close(h);
}
