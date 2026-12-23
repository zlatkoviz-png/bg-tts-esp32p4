#include "p4_ethernet.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "esp_eth.h"
#include "esp_eth_mac_esp.h"
#include "esp_eth_netif_glue.h"
#include "esp_eth_phy_ip101.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_defaults.h"
#include "freertos/FreeRTOS.h"
#include "lwip/ip4_addr.h"
#include "lwip/ip_addr.h"
#include "ping/ping_sock.h"
#include "sdkconfig.h"

#if !CONFIG_IDF_TARGET_ESP32P4
#error "p4_ethernet supports only ESP32-P4"
#endif

#if !CONFIG_ETH_USE_ESP32_EMAC
#error "p4_ethernet requires CONFIG_ETH_USE_ESP32_EMAC=y"
#endif

#define P4_ETH_PHY_ADDRESS          1
#define P4_ETH_PHY_RESET_GPIO       51
#define P4_ETH_PHY_RESET_ASSERT_US  10000
#define P4_ETH_PHY_RESET_DELAY_MS   30

#define P4_ETH_MDC_GPIO             31
#define P4_ETH_MDIO_GPIO            52
#define P4_ETH_RMII_CLOCK_GPIO      50
#define P4_ETH_RMII_TX_EN_GPIO      49
#define P4_ETH_RMII_TXD0_GPIO       34
#define P4_ETH_RMII_TXD1_GPIO       35
#define P4_ETH_RMII_CRS_DV_GPIO     28
#define P4_ETH_RMII_RXD0_GPIO       29
#define P4_ETH_RMII_RXD1_GPIO       30

static const char *TAG = "p4_eth";
static bool s_starting;
static bool s_started;
static esp_eth_handle_t s_eth_handle;
static esp_netif_t *s_netif;
static uint32_t s_ping_generation;
static p4_ethernet_status_t s_status;
static portMUX_TYPE s_status_lock = portMUX_INITIALIZER_UNLOCKED;

typedef struct {
    uint32_t generation;
} ping_context_t;

static void clear_ip_status(void)
{
    s_ping_generation++;
    s_status.dhcp_has_address = false;
    s_status.ip_address = 0;
    s_status.netmask = 0;
    s_status.gateway = 0;
    s_status.gateway_ping_sent = 0;
    s_status.gateway_ping_received = 0;
    s_status.gateway_ping_completed = false;
}

static void finish_start(bool success)
{
    portENTER_CRITICAL(&s_status_lock);
    s_starting = false;
    s_started = success;
    s_status.started = success;
    portEXIT_CRITICAL(&s_status_lock);
}

esp_err_t p4_ethernet_get_status(p4_ethernet_status_t *status)
{
    if (status == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    portENTER_CRITICAL(&s_status_lock);
    *status = s_status;
    portEXIT_CRITICAL(&s_status_lock);
    return ESP_OK;
}

static void ping_success_handler(esp_ping_handle_t ping, void *context)
{
    const ping_context_t *ping_context = (const ping_context_t *)context;
    uint16_t sequence = 0;
    uint32_t elapsed_ms = 0;
    uint32_t received_bytes = 0;
    ip_addr_t target = {0};

    esp_ping_get_profile(ping, ESP_PING_PROF_SEQNO, &sequence, sizeof(sequence));
    esp_ping_get_profile(ping, ESP_PING_PROF_IPADDR, &target, sizeof(target));
    esp_ping_get_profile(ping, ESP_PING_PROF_SIZE, &received_bytes, sizeof(received_bytes));
    esp_ping_get_profile(ping, ESP_PING_PROF_TIMEGAP, &elapsed_ms, sizeof(elapsed_ms));
    portENTER_CRITICAL(&s_status_lock);
    if (ping_context->generation == s_ping_generation) {
        s_status.gateway_ping_sent++;
        s_status.gateway_ping_received++;
    }
    portEXIT_CRITICAL(&s_status_lock);
    ESP_LOGI(TAG, "gateway ping: %" PRIu32 " bytes from %s, seq=%" PRIu16 ", time=%" PRIu32 " ms",
             received_bytes, ipaddr_ntoa(&target), sequence, elapsed_ms);
}

static void ping_timeout_handler(esp_ping_handle_t ping, void *context)
{
    const ping_context_t *ping_context = (const ping_context_t *)context;
    uint16_t sequence = 0;
    ip_addr_t target = {0};

    esp_ping_get_profile(ping, ESP_PING_PROF_SEQNO, &sequence, sizeof(sequence));
    esp_ping_get_profile(ping, ESP_PING_PROF_IPADDR, &target, sizeof(target));
    portENTER_CRITICAL(&s_status_lock);
    if (ping_context->generation == s_ping_generation) {
        s_status.gateway_ping_sent++;
    }
    portEXIT_CRITICAL(&s_status_lock);
    ESP_LOGW(TAG, "gateway ping timeout: %s, seq=%" PRIu16, ipaddr_ntoa(&target), sequence);
}

static void ping_end_handler(esp_ping_handle_t ping, void *context)
{
    ping_context_t *ping_context = (ping_context_t *)context;
    uint32_t transmitted = 0;
    uint32_t received = 0;
    uint32_t duration_ms = 0;

    esp_ping_get_profile(ping, ESP_PING_PROF_REQUEST, &transmitted, sizeof(transmitted));
    esp_ping_get_profile(ping, ESP_PING_PROF_REPLY, &received, sizeof(received));
    esp_ping_get_profile(ping, ESP_PING_PROF_DURATION, &duration_ms, sizeof(duration_ms));
    portENTER_CRITICAL(&s_status_lock);
    if (ping_context->generation == s_ping_generation) {
        s_status.gateway_ping_sent = transmitted;
        s_status.gateway_ping_received = received;
        s_status.gateway_ping_completed = true;
    }
    portEXIT_CRITICAL(&s_status_lock);
    ESP_LOGI(TAG, "gateway ping complete: sent=%" PRIu32 ", received=%" PRIu32 ", time=%" PRIu32 " ms",
             transmitted, received, duration_ms);
    esp_ping_delete_session(ping);
    free(ping_context);
}

static void start_gateway_ping(const ip_event_got_ip_t *event)
{
    uint32_t generation;
    portENTER_CRITICAL(&s_status_lock);
    generation = ++s_ping_generation;
    s_status.gateway_ping_sent = 0;
    s_status.gateway_ping_received = 0;
    s_status.gateway_ping_completed = false;
    portEXIT_CRITICAL(&s_status_lock);

    ping_context_t *ping_context = calloc(1, sizeof(*ping_context));
    if (ping_context == NULL) {
        portENTER_CRITICAL(&s_status_lock);
        s_status.gateway_ping_completed = true;
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGE(TAG, "could not allocate gateway ping context");
        return;
    }
    ping_context->generation = generation;

    if (ip4_addr_isany_val(event->ip_info.gw)) {
        portENTER_CRITICAL(&s_status_lock);
        s_status.gateway_ping_completed = true;
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGW(TAG, "DHCP did not provide a default gateway; skipping ping test");
        free(ping_context);
        return;
    }

    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    ip_addr_set_ip4_u32(&config.target_addr, event->ip_info.gw.addr);
    config.count = 5;
    config.interval_ms = 1000;
    config.timeout_ms = 1000;

    int netif_index = esp_netif_get_netif_impl_index(event->esp_netif);
    if (netif_index > 0) {
        config.interface = (uint32_t)netif_index;
    }

    esp_ping_callbacks_t callbacks = {
        .cb_args = ping_context,
        .on_ping_success = ping_success_handler,
        .on_ping_timeout = ping_timeout_handler,
        .on_ping_end = ping_end_handler,
    };
    esp_ping_handle_t ping = NULL;
    esp_err_t err = esp_ping_new_session(&config, &callbacks, &ping);
    if (err != ESP_OK) {
        portENTER_CRITICAL(&s_status_lock);
        s_status.gateway_ping_completed = true;
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGE(TAG, "create gateway ping session failed: %s", esp_err_to_name(err));
        free(ping_context);
        return;
    }

    err = esp_ping_start(ping);
    if (err != ESP_OK) {
        portENTER_CRITICAL(&s_status_lock);
        s_status.gateway_ping_completed = true;
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGE(TAG, "start gateway ping failed: %s", esp_err_to_name(err));
        esp_ping_delete_session(ping);
        free(ping_context);
    }
}

static void ethernet_event_handler(void *arg, esp_event_base_t event_base,
                                   int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;
    if (event_data == NULL) {
        return;
    }
    esp_eth_handle_t eth_handle = *(esp_eth_handle_t *)event_data;
    if (eth_handle != s_eth_handle) {
        return;
    }

    switch (event_id) {
    case ETHERNET_EVENT_CONNECTED: {
        uint8_t mac_address[6] = {0};
        eth_speed_t speed = ETH_SPEED_10M;
        eth_duplex_t duplex = ETH_DUPLEX_HALF;

        esp_err_t mac_err = esp_eth_ioctl(eth_handle, ETH_CMD_G_MAC_ADDR, mac_address);
        esp_err_t speed_err = esp_eth_ioctl(eth_handle, ETH_CMD_G_SPEED, &speed);
        esp_err_t duplex_err = esp_eth_ioctl(eth_handle, ETH_CMD_G_DUPLEX_MODE, &duplex);
        portENTER_CRITICAL(&s_status_lock);
        s_status.link_up = true;
        if (speed_err == ESP_OK) {
            s_status.speed_mbps = speed == ETH_SPEED_10M ? 10 : 100;
        }
        if (duplex_err == ESP_OK) {
            s_status.full_duplex = duplex == ETH_DUPLEX_FULL;
        }
        if (mac_err == ESP_OK) {
            for (size_t i = 0; i < sizeof(s_status.mac); i++) {
                s_status.mac[i] = mac_address[i];
            }
        }
        portEXIT_CRITICAL(&s_status_lock);
        if (mac_err != ESP_OK || speed_err != ESP_OK || duplex_err != ESP_OK) {
            ESP_LOGW(TAG, "could not read all link properties: MAC=%s speed=%s duplex=%s",
                     esp_err_to_name(mac_err), esp_err_to_name(speed_err),
                     esp_err_to_name(duplex_err));
        }
        ESP_LOGI(TAG, "link up: %d Mbps, %s duplex, MAC %02x:%02x:%02x:%02x:%02x:%02x",
                 speed == ETH_SPEED_10M ? 10 : 100,
                 duplex == ETH_DUPLEX_FULL ? "full" : "half",
                 mac_address[0], mac_address[1], mac_address[2],
                 mac_address[3], mac_address[4], mac_address[5]);
        break;
    }
    case ETHERNET_EVENT_DISCONNECTED:
        portENTER_CRITICAL(&s_status_lock);
        s_status.link_up = false;
        clear_ip_status();
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGW(TAG, "link down");
        break;
    case ETHERNET_EVENT_START:
        portENTER_CRITICAL(&s_status_lock);
        s_status.started = true;
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGI(TAG, "driver started; waiting for link and DHCP");
        break;
    case ETHERNET_EVENT_STOP:
        portENTER_CRITICAL(&s_status_lock);
        s_status.started = false;
        s_status.link_up = false;
        clear_ip_status();
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGI(TAG, "driver stopped");
        break;
    default:
        break;
    }
}

static void got_ip_event_handler(void *arg, esp_event_base_t event_base,
                                  int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;
    const ip_event_got_ip_t *event = (const ip_event_got_ip_t *)event_data;
    if (event == NULL || event->esp_netif != s_netif) {
        return;
    }

    if (event_id == IP_EVENT_ETH_LOST_IP) {
        portENTER_CRITICAL(&s_status_lock);
        clear_ip_status();
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGW(TAG, "IPv4 address lost");
        return;
    }

    const esp_netif_ip_info_t *ip = &event->ip_info;

    portENTER_CRITICAL(&s_status_lock);
    s_status.dhcp_has_address = true;
    s_status.ip_address = ip->ip.addr;
    s_status.netmask = ip->netmask.addr;
    s_status.gateway = ip->gw.addr;
    portEXIT_CRITICAL(&s_status_lock);
    ESP_LOGI(TAG, "DHCP ready: IP=" IPSTR ", netmask=" IPSTR ", gateway=" IPSTR,
             IP2STR(&ip->ip), IP2STR(&ip->netmask), IP2STR(&ip->gw));
    start_gateway_ping(event);
}

esp_err_t p4_ethernet_start(void)
{
    portENTER_CRITICAL(&s_status_lock);
    if (s_started || s_starting) {
        portEXIT_CRITICAL(&s_status_lock);
        return ESP_ERR_INVALID_STATE;
    }
    s_starting = true;
    portEXIT_CRITICAL(&s_status_lock);

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        finish_start(false);
        return err;
    }

    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        finish_start(false);
        return err;
    }

    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_esp32_emac_config_t emac_config = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    emac_config.smi_gpio.mdc_num = P4_ETH_MDC_GPIO;
    emac_config.smi_gpio.mdio_num = P4_ETH_MDIO_GPIO;
    emac_config.interface = EMAC_DATA_INTERFACE_RMII;
    emac_config.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
    emac_config.clock_config.rmii.clock_gpio = P4_ETH_RMII_CLOCK_GPIO;
    emac_config.emac_dataif_gpio.rmii.tx_en_num = P4_ETH_RMII_TX_EN_GPIO;
    emac_config.emac_dataif_gpio.rmii.txd0_num = P4_ETH_RMII_TXD0_GPIO;
    emac_config.emac_dataif_gpio.rmii.txd1_num = P4_ETH_RMII_TXD1_GPIO;
    emac_config.emac_dataif_gpio.rmii.crs_dv_num = P4_ETH_RMII_CRS_DV_GPIO;
    emac_config.emac_dataif_gpio.rmii.rxd0_num = P4_ETH_RMII_RXD0_GPIO;
    emac_config.emac_dataif_gpio.rmii.rxd1_num = P4_ETH_RMII_RXD1_GPIO;

    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emac_config, &mac_config);
    if (mac == NULL) {
        finish_start(false);
        ESP_LOGE(TAG, "could not create ESP32-P4 EMAC");
        return ESP_FAIL;
    }

    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.phy_addr = P4_ETH_PHY_ADDRESS;
    phy_config.reset_gpio_num = P4_ETH_PHY_RESET_GPIO;
    phy_config.hw_reset_assert_time_us = P4_ETH_PHY_RESET_ASSERT_US;
    phy_config.post_hw_reset_delay_ms = P4_ETH_PHY_RESET_DELAY_MS;
    esp_eth_phy_t *phy = esp_eth_phy_new_ip101(&phy_config);
    if (phy == NULL) {
        mac->del(mac);
        finish_start(false);
        ESP_LOGE(TAG, "could not create IP101 PHY");
        return ESP_FAIL;
    }

    esp_eth_handle_t eth_handle = NULL;
    esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(mac, phy);
    err = esp_eth_driver_install(&eth_config, &eth_handle);
    if (err != ESP_OK) {
        phy->del(phy);
        mac->del(mac);
        finish_start(false);
        return err;
    }

    esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *netif = esp_netif_new(&netif_config);
    if (netif == NULL) {
        err = ESP_ERR_NO_MEM;
        goto uninstall_driver;
    }

    esp_eth_netif_glue_handle_t glue = esp_eth_new_netif_glue(eth_handle);
    if (glue == NULL) {
        err = ESP_ERR_NO_MEM;
        goto destroy_netif;
    }

    err = esp_netif_attach(netif, glue);
    if (err != ESP_OK) {
        goto delete_glue;
    }

    s_eth_handle = eth_handle;
    s_netif = netif;

    err = esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, ethernet_event_handler, NULL);
    if (err != ESP_OK) {
        goto delete_glue;
    }

    err = esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, got_ip_event_handler, NULL);
    if (err != ESP_OK) {
        esp_event_handler_unregister(ETH_EVENT, ESP_EVENT_ANY_ID, ethernet_event_handler);
        goto delete_glue;
    }

    err = esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_LOST_IP, got_ip_event_handler, NULL);
    if (err != ESP_OK) {
        esp_event_handler_unregister(IP_EVENT, IP_EVENT_ETH_GOT_IP, got_ip_event_handler);
        esp_event_handler_unregister(ETH_EVENT, ESP_EVENT_ANY_ID, ethernet_event_handler);
        goto delete_glue;
    }

    err = esp_eth_start(eth_handle);
    if (err != ESP_OK) {
        esp_eth_stop(eth_handle);
        esp_event_handler_unregister(IP_EVENT, IP_EVENT_ETH_LOST_IP, got_ip_event_handler);
        esp_event_handler_unregister(IP_EVENT, IP_EVENT_ETH_GOT_IP, got_ip_event_handler);
        esp_event_handler_unregister(ETH_EVENT, ESP_EVENT_ANY_ID, ethernet_event_handler);
        goto delete_glue;
    }

    finish_start(true);
    ESP_LOGI(TAG, "IP101GRI RMII initialized: PHY address %d, reset GPIO%d, REF_CLK input GPIO%d",
             P4_ETH_PHY_ADDRESS, P4_ETH_PHY_RESET_GPIO, P4_ETH_RMII_CLOCK_GPIO);
    return ESP_OK;

delete_glue:
    s_netif = NULL;
    s_eth_handle = NULL;
    esp_eth_del_netif_glue(glue);
destroy_netif:
    esp_netif_destroy(netif);
uninstall_driver:
    {
        esp_err_t uninstall_err = esp_eth_driver_uninstall(eth_handle);
        if (uninstall_err == ESP_OK) {
            phy->del(phy);
            mac->del(mac);
            finish_start(false);
        } else {
            ESP_LOGE(TAG, "Ethernet cleanup failed; preserving driver resources: %s",
                     esp_err_to_name(uninstall_err));
        }
    }
    return err;
}
