#include "dns_server.h"
#include <string.h>
#include "lwip/sockets.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "dns";
static TaskHandle_t s_task;
static volatile bool s_run;

#define AP_IP 0xC0A80401  /* 192.168.4.1 */

static void dns_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (sock < 0 || bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "bind failed");
        if (sock >= 0) close(sock);
        s_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    struct timeval tv = {.tv_sec = 1};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    uint8_t buf[512];
    while (s_run) {
        struct sockaddr_in src;
        socklen_t sl = sizeof(src);
        int len = recvfrom(sock, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&src, &sl);
        if (len < 12) continue;
        uint16_t qd = (buf[4] << 8) | buf[5];
        if ((buf[2] & 0x80) || qd != 1) continue;   /* only plain queries with one question */
        /* find end of question: name + type + class */
        int p = 12;
        while (p < len && buf[p]) p += buf[p] + 1;
        p += 5;
        if (p > len) continue;
        uint16_t qtype = (buf[p - 4] << 8) | buf[p - 3];
        buf[2] = 0x84 | (buf[2] & 0x01);  /* response, authoritative, keep RD */
        buf[3] = 0x00;
        buf[6] = 0; buf[7] = (qtype == 1) ? 1 : 0;  /* answers */
        buf[8] = buf[9] = buf[10] = buf[11] = 0;
        int out = p;
        if (qtype == 1) {
            const uint8_t ans[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4,
                                   (AP_IP >> 24) & 0xFF, (AP_IP >> 16) & 0xFF, (AP_IP >> 8) & 0xFF, AP_IP & 0xFF};
            memcpy(buf + p, ans, sizeof(ans));
            out += sizeof(ans);
        }
        sendto(sock, buf, out, 0, (struct sockaddr *)&src, sl);
    }
    close(sock);
    s_task = NULL;
    vTaskDelete(NULL);
}

void dns_server_start(void)
{
    s_run = true;
    if (s_task) return;
    xTaskCreate(dns_task, "dns", 3072, NULL, 3, &s_task);
}

void dns_server_stop(void)
{
    s_run = false;
}
