#include "p4_wifi.h"

#include <inttypes.h>
#include <stdbool.h>
#include <string.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"

#define WIFI_CONNECTED_BIT    BIT0
#define WIFI_FAILED_BIT       BIT1
#define WIFI_DISCONNECTED_BIT BIT2

#define WIFI_DISCONNECT_TIMEOUT_MS 3000

static const char *TAG = "p4_wifi";

static EventGroupHandle_t s_event_group;
static esp_netif_t *s_netif;
static esp_event_handler_instance_t s_wifi_handler;
static esp_event_handler_instance_t s_ip_handler;
static esp_netif_ip_info_t s_ip_info;
static uint32_t s_retry_count;
static uint32_t s_max_retries;
static uint8_t s_last_disconnect_reason;
static bool s_wifi_initialized;
static bool s_wifi_handler_registered;
static bool s_ip_handler_registered;
static bool s_wifi_started;
static bool s_connect_on_start;
static bool s_stopping;
static volatile bool s_connected;

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    (void)arg;

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START &&
        s_connect_on_start) {
        esp_wifi_connect();
        return;
    }

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event =
            (const wifi_event_sta_disconnected_t *)event_data;

        s_connected = false;
        xEventGroupSetBits(s_event_group, WIFI_DISCONNECTED_BIT);
        if (s_stopping || !s_connect_on_start) {
            return;
        }
        s_last_disconnect_reason = event->reason;
        if (s_retry_count < s_max_retries) {
            ++s_retry_count;
            ESP_LOGW(TAG,
                     "Disconnected (reason=%u, RSSI=%d); retrying (%" PRIu32
                     "/%" PRIu32 ")",
                     (unsigned)event->reason, event->rssi, s_retry_count,
                     s_max_retries);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_event_group, WIFI_FAILED_BIT);
        }
        return;
    }

    if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = (const ip_event_got_ip_t *)event_data;

        s_retry_count = 0;
        s_ip_info = event->ip_info;
        s_connected = true;
        ESP_LOGI(TAG, "DHCP ready: IP=" IPSTR ", netmask=" IPSTR ", gateway=" IPSTR,
                 IP2STR(&s_ip_info.ip), IP2STR(&s_ip_info.netmask),
                 IP2STR(&s_ip_info.gw));
        xEventGroupSetBits(s_event_group, WIFI_CONNECTED_BIT);
    }
}

static esp_err_t init_nvs(void)
{
    return nvs_flash_init();
}

static esp_err_t cleanup_wifi(void)
{
    esp_err_t first_error = ESP_OK;
    s_stopping = true;

    if (s_wifi_started) {
        esp_err_t err = esp_wifi_stop();
        if (err != ESP_OK && first_error == ESP_OK) {
            first_error = err;
        }
        s_wifi_started = false;
    }
    if (s_ip_handler_registered) {
        esp_err_t err = esp_event_handler_instance_unregister(
            IP_EVENT, IP_EVENT_STA_GOT_IP, s_ip_handler);
        if (err != ESP_OK && first_error == ESP_OK) {
            first_error = err;
        }
        s_ip_handler_registered = false;
    }
    if (s_wifi_handler_registered) {
        esp_err_t err = esp_event_handler_instance_unregister(
            WIFI_EVENT, ESP_EVENT_ANY_ID, s_wifi_handler);
        if (err != ESP_OK && first_error == ESP_OK) {
            first_error = err;
        }
        s_wifi_handler_registered = false;
    }
    if (s_wifi_initialized) {
        esp_err_t err = esp_wifi_deinit();
        if (err != ESP_OK && first_error == ESP_OK) {
            first_error = err;
        }
        s_wifi_initialized = false;
    }
    if (s_netif != NULL) {
        esp_netif_destroy_default_wifi(s_netif);
        s_netif = NULL;
    }
    if (s_event_group != NULL) {
        vEventGroupDelete(s_event_group);
        s_event_group = NULL;
    }

    memset(&s_ip_info, 0, sizeof(s_ip_info));
    s_retry_count = 0;
    s_max_retries = 0;
    s_last_disconnect_reason = 0;
    s_connect_on_start = false;
    s_connected = false;
    s_stopping = false;
    return first_error;
}

static esp_err_t initialize_wifi(void)
{
    if (s_wifi_initialized) {
        return ESP_OK;
    }
    ESP_RETURN_ON_FALSE(s_event_group == NULL, ESP_ERR_INVALID_STATE, TAG,
                        "Wi-Fi state is inconsistent");
    ESP_RETURN_ON_ERROR(init_nvs(), TAG, "Failed to initialize NVS");
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "Failed to initialize esp-netif");

    esp_err_t ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_RETURN_ON_ERROR(ret, TAG, "Failed to create the default event loop");
    }

    s_event_group = xEventGroupCreate();
    if (s_event_group == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_netif = esp_netif_create_default_wifi_sta();
    if (s_netif == NULL) {
        ret = ESP_ERR_NO_MEM;
        goto fail;
    }

    wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_GOTO_ON_ERROR(esp_wifi_init(&wifi_init_config), fail, TAG,
                      "Failed to initialize Wi-Fi");
    s_wifi_initialized = true;

    ESP_GOTO_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), fail, TAG,
                      "Failed to select volatile Wi-Fi storage");
    ESP_GOTO_ON_ERROR(esp_event_handler_instance_register(
                          WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler,
                          NULL, &s_wifi_handler),
                      fail, TAG, "Failed to register Wi-Fi event handler");
    s_wifi_handler_registered = true;
    ESP_GOTO_ON_ERROR(esp_event_handler_instance_register(
                          IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler,
                          NULL, &s_ip_handler),
                      fail, TAG, "Failed to register IP event handler");
    s_ip_handler_registered = true;

    ESP_GOTO_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), fail, TAG,
                      "Failed to set station mode");
    return ESP_OK;

fail:
    cleanup_wifi();
    return ret;
}

/*
 * Leave the current AP (or stop a pending attempt) but keep the Wi-Fi driver
 * initialized and started. The ESP32-C6 behind ESP-Hosted does not reliably
 * come back after esp_wifi_deinit() followed by esp_wifi_init() (set_mode then
 * fails with ESP_ERR_WIFI_NOT_INIT), so this component never tears Wi-Fi down
 * after a successful initialization.
 */
static void disconnect_station(void)
{
    s_connect_on_start = false;
    bool was_connected = s_connected;
    xEventGroupClearBits(s_event_group, WIFI_DISCONNECTED_BIT);
    esp_err_t err = esp_wifi_disconnect();
    if (err != ESP_OK && err != ESP_ERR_WIFI_NOT_CONNECT &&
        err != ESP_ERR_WIFI_NOT_STARTED) {
        ESP_LOGW(TAG, "Failed to disconnect station: %s", esp_err_to_name(err));
    } else if (err == ESP_OK && was_connected) {
        // Wait for the disconnect event so it is not mistaken for a failure of
        // the next connection attempt.
        xEventGroupWaitBits(s_event_group, WIFI_DISCONNECTED_BIT, pdTRUE, pdFALSE,
                            pdMS_TO_TICKS(WIFI_DISCONNECT_TIMEOUT_MS));
    }
    s_connected = false;
    xEventGroupClearBits(s_event_group,
                         WIFI_CONNECTED_BIT | WIFI_FAILED_BIT | WIFI_DISCONNECTED_BIT);
    s_retry_count = 0;
    s_max_retries = 0;
    s_last_disconnect_reason = 0;
}

esp_err_t p4_wifi_scan(wifi_ap_record_t *records, uint16_t *number)
{
    ESP_RETURN_ON_FALSE(records != NULL && number != NULL && *number > 0,
                        ESP_ERR_INVALID_ARG, TAG, "Missing scan result buffer");

    esp_err_t ret = initialize_wifi();
    if (ret != ESP_OK) {
        return ret;
    }

    if (!s_wifi_started) {
        ESP_GOTO_ON_ERROR(esp_wifi_start(), fail, TAG, "Failed to start Wi-Fi");
        s_wifi_started = true;
    }

    const wifi_scan_config_t scan_config = {
        .show_hidden = true,
    };
    ESP_LOGI(TAG, "Scanning for 2.4 GHz access points through ESP32-C6");
    ESP_GOTO_ON_ERROR(esp_wifi_scan_start(&scan_config, true), fail, TAG,
                      "Access point scan failed");
    ESP_GOTO_ON_ERROR(esp_wifi_scan_get_ap_records(number, records), fail, TAG,
                      "Failed to read scan results");
    ESP_LOGI(TAG, "Scan complete: %u access point records", (unsigned)*number);

    return ESP_OK;

fail:
    // Keep Wi-Fi initialized; see disconnect_station().
    return ret;
}

esp_err_t p4_wifi_connect_with_config(
    const p4_wifi_config_t *config, esp_netif_ip_info_t *ip_info)
{
    ESP_RETURN_ON_FALSE(config != NULL && config->ssid != NULL,
                        ESP_ERR_INVALID_ARG, TAG, "Missing Wi-Fi configuration");
    const char *password = config->password != NULL ? config->password : "";
    const size_t ssid_length = strlen(config->ssid);
    const size_t password_length = strlen(password);
    ESP_RETURN_ON_FALSE(ssid_length > 0, ESP_ERR_INVALID_ARG, TAG,
                        "Wi-Fi SSID is empty");

    wifi_config_t wifi_config = { 0 };
    ESP_RETURN_ON_FALSE(ssid_length <= sizeof(wifi_config.sta.ssid) &&
                            password_length <= sizeof(wifi_config.sta.password),
                        ESP_ERR_INVALID_SIZE, TAG,
                        "SSID or password exceeds the ESP Wi-Fi limit");
    memcpy(wifi_config.sta.ssid, config->ssid, ssid_length);
    memcpy(wifi_config.sta.password, password, password_length);
    wifi_config.sta.threshold.authmode = password_length == 0
                                             ? WIFI_AUTH_OPEN
                                             : WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

    esp_err_t ret = initialize_wifi();
    if (ret != ESP_OK) {
        memset(&wifi_config, 0, sizeof(wifi_config));
        return ret;
    }
    if (s_wifi_started) {
        // Already connected or a previous attempt is still active: leave that
        // AP first, otherwise esp_wifi_connect() produces no new GOT_IP event.
        disconnect_station();
    }
    s_max_retries = config->max_retries;
    s_retry_count = 0;
    s_last_disconnect_reason = 0;
    xEventGroupClearBits(s_event_group, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT);
    ret = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    memset(&wifi_config, 0, sizeof(wifi_config));
    ESP_GOTO_ON_ERROR(ret, fail, TAG, "Failed to configure station");
    s_connect_on_start = true;
    if (!s_wifi_started) {
        ESP_GOTO_ON_ERROR(esp_wifi_start(), fail, TAG, "Failed to start Wi-Fi");
        s_wifi_started = true;
    } else {
        ESP_GOTO_ON_ERROR(esp_wifi_connect(), fail, TAG,
                          "Failed to start station connection");
    }

    ESP_LOGI(TAG, "Connecting to SSID \"%s\" through ESP32-C6", config->ssid);
    TickType_t wait_ticks = portMAX_DELAY;
    if (config->timeout_ms != 0) {
        wait_ticks = pdMS_TO_TICKS(config->timeout_ms);
        if (wait_ticks == 0) {
            wait_ticks = 1;
        }
    }
    const EventBits_t bits = xEventGroupWaitBits(
        s_event_group, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT,
        pdFALSE, pdFALSE, wait_ticks);
    if (bits & WIFI_CONNECTED_BIT) {
        if (ip_info != NULL) {
            *ip_info = s_ip_info;
        }
        return ESP_OK;
    }

    ret = (bits & WIFI_FAILED_BIT) ? ESP_FAIL : ESP_ERR_TIMEOUT;
    if (s_last_disconnect_reason == WIFI_REASON_NO_AP_FOUND) {
        ESP_LOGE(TAG,
                 "AP not found; verify the SSID and use a 2.4 GHz network "
                 "(ESP32-C6 does not support 5 GHz)");
    } else if (s_last_disconnect_reason == WIFI_REASON_AUTH_FAIL ||
               s_last_disconnect_reason == WIFI_REASON_HANDSHAKE_TIMEOUT) {
        ESP_LOGE(TAG, "Authentication failed; verify the Wi-Fi password");
    } else {
        ESP_LOGE(TAG, "%s", ret == ESP_FAIL ? "Connection retry limit reached"
                                              : "Connection timed out");
    }
    disconnect_station();
    return ret;

fail:
    disconnect_station();
    return ret;
}

esp_err_t p4_wifi_connect(const char *ssid, const char *password)
{
    const p4_wifi_config_t config = {
        .ssid = ssid,
        .password = password,
        .timeout_ms = 30000,
        .max_retries = 5,
    };
    return p4_wifi_connect_with_config(&config, NULL);
}

esp_err_t p4_wifi_disconnect(void)
{
    if (!s_wifi_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    disconnect_station();
    return ESP_OK;
}
