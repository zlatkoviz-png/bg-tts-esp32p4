/* Мрежа: кабел (винаги) и Wi-Fi през ESP32-C6, ако дисплеят го има. Името в мрежата е govori.local. */
#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "govori.h"
#include "mdns.h"
#include "nvs.h"
#include "ping/ping_sock.h"
#include "p4_ethernet.h"
#include "p4_wifi.h"
static const char *TAG = "mrezha"; static volatile uint32_t ip_kabel, ip_wifi, pauza, shlyuz; static volatile int sila_w, ping_w = -1, vryshtaniq; static SemaphoreHandle_t wm;
static void sabitie(void *x, esp_event_base_t b, int32_t id, void *d) { if (b == WIFI_EVENT) { if (id == WIFI_EVENT_STA_DISCONNECTED) { if (ip_wifi) ++vryshtaniq; ip_wifi = 0; } return; } if (id == IP_EVENT_ETH_GOT_IP) ip_kabel = ((ip_event_got_ip_t *)d)->ip_info.ip.addr; else if (id == IP_EVENT_ETH_LOST_IP) ip_kabel = 0; else if (id == IP_EVENT_STA_GOT_IP) { ip_wifi = ((ip_event_got_ip_t *)d)->ip_info.ip.addr; shlyuz = ((ip_event_got_ip_t *)d)->ip_info.gw.addr; } else if (id == IP_EVENT_STA_LOST_IP) ip_wifi = 0; }
void mrezha_adres(char *o, size_t n) { p4_ethernet_status_t s; esp_ip4_addr_t a = {ip_wifi}; if (p4_ethernet_get_status(&s) == ESP_OK && s.link_up && ip_kabel) a.addr = ip_kabel; if (a.addr) snprintf(o, n, "http://" IPSTR, IP2STR(&a)); else o[0] = 0; }
int mrezha_skan(mr_mrezha *o, int max) { static wifi_ap_record_t r[24]; uint16_t n = 24; pauza = 8; xSemaphoreTake(wm, portMAX_DELAY); esp_err_t er = p4_wifi_scan(r, &n); xSemaphoreGive(wm); if (er != ESP_OK) return -1; int k = 0; for (int i = 0; i < n && k < max; ++i) { if (!r[i].ssid[0]) continue; int e = 0; for (int j = 0; j < k; ++j) e |= !strcmp(o[j].ime, (char *)r[i].ssid); if (e) continue; strlcpy(o[k].ime, (char *)r[i].ssid, sizeof o[k].ime); o[k].sila = r[i].rssi; o[k++].zaklyuchena = r[i].authmode != WIFI_AUTH_OPEN; } return k; }
int mrezha_wifi(const char *ime, const char *par, int zap) {
    const p4_wifi_config_t c = {.ssid = ime, .password = par, .timeout_ms = 25000, .max_retries = 5}; esp_netif_ip_info_t ip; xSemaphoreTake(wm, portMAX_DELAY); esp_err_t e = p4_wifi_connect_with_config(&c, &ip); if (e == ESP_OK) esp_wifi_set_ps(WIFI_PS_NONE); xSemaphoreGive(wm); if (e != ESP_OK) { ESP_LOGW(TAG, "Wi-Fi: %s", esp_err_to_name(e)); return -1; } ip_wifi = ip.ip.addr;
    nvs_handle_t h; if (zap && nvs_open("govori", NVS_READWRITE, &h) == ESP_OK) { nvs_set_str(h, "wifi", ime); nvs_set_str(h, "parola", par); nvs_commit(h); nvs_close(h); } return 0;
}
/* Жива ли е мрежата: пинг до рутера. Ако е отговарял и после мълчи 2 минути, връзката с Wi-Fi модула е умряла и помага само рестарт. */
static SemaphoreHandle_t pk; static volatile int potg; static void pong(esp_ping_handle_t h, void *x) { ++potg; } static void pkraj(esp_ping_handle_t h, void *x) { xSemaphoreGive(pk); }
static int zhiva(void) {
    esp_ping_config_t c = ESP_PING_DEFAULT_CONFIG(); c.count = 3; c.interval_ms = 500; c.timeout_ms = 1000; c.task_stack_size = 3072; ip_addr_t a = IPADDR4_INIT(shlyuz); c.target_addr = a; const esp_ping_callbacks_t cb = {.on_ping_success = pong, .on_ping_end = pkraj}; esp_ping_handle_t h; potg = 0;
    if (esp_ping_new_session(&c, &cb, &h) != ESP_OK) return -1; esp_ping_start(h); xSemaphoreTake(pk, pdMS_TO_TICKS(8000)); esp_ping_stop(h); esp_ping_delete_session(h); return potg > 0;
}
int mrezha_sila(void) { return ip_wifi ? sila_w : 0; }
int mrezha_ping(void) { return ip_wifi ? ping_w : -1; } int mrezha_vryshtaniq(void) { return vryshtaniq; }
#ifndef PROBA_MREZHA
#define PROBA_MREZHA
#endif
/* Модулът на Chipsee се отказва след 5 опита; без кабел дисплеят трябва сам да се върне, щом мрежата се появи. */
static void pazi(void *x) {
    int otgovaryal = 0, malchi = 0; pk = xSemaphoreCreateBinary();
    for (;; vTaskDelay(pdMS_TO_TICKS(15000))) {
        if (pauza) { --pauza; continue; }
        if (ip_wifi) {
            int r; if (esp_wifi_sta_get_rssi(&r) == ESP_OK) sila_w = r;                                 /* esp_wifi_sta_get_ap_info през модула не попълва rssi */
            PROBA_MREZHA int z = ping_w = zhiva(); if (z == 1) { otgovaryal = 1; malchi = 0; } else if (++malchi >= 8 && otgovaryal && !ip_kabel) { ESP_LOGE(TAG, "мрежата мълчи 2 минути; рестарт"); esp_restart(); } continue;
        } char i[33] = "", p[65] = ""; size_t a = sizeof i, b = sizeof p; nvs_handle_t h;
        if (nvs_open("govori", NVS_READONLY, &h) == ESP_OK) { nvs_get_str(h, "wifi", i, &a); nvs_get_str(h, "parola", p, &b); nvs_close(h); } if (i[0]) mrezha_wifi(i, p, 0);
    }
}
void mrezha_start(void) {
    ESP_ERROR_CHECK(esp_netif_init()); esp_err_t e = esp_event_loop_create_default(); if (e != ESP_ERR_INVALID_STATE) ESP_ERROR_CHECK(e); wm = xSemaphoreCreateMutex(); ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, sabitie, 0)); ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, sabitie, 0));
    if ((e = p4_ethernet_start()) != ESP_OK) ESP_LOGW(TAG, "кабел: %s", esp_err_to_name(e)); if (mdns_init() == ESP_OK) { mdns_hostname_set("govori"); mdns_instance_name_set("Български глас"); mdns_service_add(0, "_http", "_tcp", 80, 0, 0); }
    xTaskCreate(pazi, "wifi", 6144, 0, 4, 0);
}
