#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "esp_netif.h"
#include "esp_wifi_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *ssid;
    const char *password;
    uint32_t timeout_ms;
    uint32_t max_retries;
} p4_wifi_config_t;

/**
 * @brief Scan for nearby 2.4 GHz access points.
 *
 * The scan is blocking. The initialized station is retained so a subsequent
 * p4_wifi_connect() can reuse the same ESP-Hosted session.
 *
 * @param[out] records Destination array for scan results.
 * @param[in,out] number Input array capacity; output number of records copied.
 */
esp_err_t p4_wifi_scan(wifi_ap_record_t *records, uint16_t *number);

/**
 * @brief Connect with a 30-second timeout and five retries.
 *
 * @param ssid Wi-Fi network name.
 * @param password Wi-Fi password, or NULL/empty for an open network.
 */
esp_err_t p4_wifi_connect(const char *ssid, const char *password);

/**
 * @brief Connect through the onboard ESP32-C6 and wait for DHCP.
 *
 * Credentials are copied to the C6's RAM and are not persisted by this
 * component. The caller owns credential storage and may source them from a UI,
 * provisioning service, or encrypted NVS.
 *
 * @param config Connection settings. SSID is required; password may be empty.
 *        A zero timeout waits indefinitely.
 * @param[out] ip_info Optional destination for the acquired IPv4 configuration.
 * @return ESP_OK after receiving an IP address, ESP_ERR_TIMEOUT on timeout,
 *         ESP_FAIL after exhausting retries, or an initialization error.
 */
esp_err_t p4_wifi_connect_with_config(
    const p4_wifi_config_t *config, esp_netif_ip_info_t *ip_info);

/**
 * @brief Leave the current access point or cancel a pending connection.
 *
 * The Wi-Fi driver stays initialized and started, so scanning or connecting
 * again is immediate. It is not deinitialized because the ESP32-C6 behind
 * ESP-Hosted does not reliably recover from esp_wifi_deinit() followed by
 * esp_wifi_init().
 *
 * @return ESP_OK, or ESP_ERR_INVALID_STATE if Wi-Fi was never initialized.
 */
esp_err_t p4_wifi_disconnect(void);

#ifdef __cplusplus
}
#endif
