#include "wifi_station.h"

#include <stdatomic.h>
#include <string.h>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static atomic_uint_least32_t station_ipv4;
static portMUX_TYPE station_lock = portMUX_INITIALIZER_UNLOCKED;
static int64_t connected_at_us = -1;
static uint32_t disconnect_count;
static unsigned last_disconnect_reason;

static void station_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        const int64_t connected = esp_timer_get_time();
        portENTER_CRITICAL(&station_lock);
        connected_at_us = connected;
        portEXIT_CRITICAL(&station_lock);
    } else if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        atomic_store(&station_ipv4, 0);
        if (id == WIFI_EVENT_STA_DISCONNECTED) {
            const wifi_event_sta_disconnected_t *event = data;
            portENTER_CRITICAL(&station_lock);
            connected_at_us = -1;
            ++disconnect_count;
            last_disconnect_reason = event->reason;
            portEXIT_CRITICAL(&station_lock);
        }
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        atomic_store(&station_ipv4, event->ip_info.ip.addr);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        atomic_store(&station_ipv4, 0);
    }
}

esp_ip4_addr_t iohc_wifi_station_ipv4(void)
{
    return (esp_ip4_addr_t){.addr = atomic_load(&station_ipv4)};
}

const char *iohc_wifi_station_power_save(void)
{
    wifi_ps_type_t mode;
    if (esp_wifi_get_ps(&mode) != ESP_OK) return "unavailable";
    switch (mode) {
    case WIFI_PS_NONE: return "none";
    case WIFI_PS_MIN_MODEM: return "min_modem";
    case WIFI_PS_MAX_MODEM: return "max_modem";
    default: return "unknown";
    }
}

iohc_wifi_diagnostics_t iohc_wifi_station_diagnostics(void)
{
    iohc_wifi_diagnostics_t status = {.power_save = iohc_wifi_station_power_save()};
    portENTER_CRITICAL(&station_lock);
    const int64_t connected = connected_at_us;
    status.disconnect_count = disconnect_count;
    status.last_disconnect_reason = last_disconnect_reason;
    portEXIT_CRITICAL(&station_lock);

    status.connected_us = connected < 0 ? -1 : esp_timer_get_time() - connected;
    status.rssi_available = connected >= 0 && esp_wifi_sta_get_rssi(&status.rssi_dbm) == ESP_OK;
    return status;
}

esp_err_t iohc_wifi_station_start(const char *ssid, const char *password)
{
    wifi_config_t config = {0};
    const size_t ssid_len = strlen(ssid);
    const size_t password_len = strlen(password);
    if (!ssid_len && !password_len) return ESP_ERR_NOT_FOUND;
    if (!ssid_len || ssid_len > sizeof(config.sta.ssid) ||
        password_len < 8 || password_len >= sizeof(config.sta.password)) {
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(config.sta.ssid, ssid, ssid_len);
    memcpy(config.sta.password, password, password_len);
    config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    esp_err_t result = nvs_flash_init();
    if (result != ESP_OK) return result;
    result = esp_netif_init();
    if (result != ESP_OK) return result;
    result = esp_event_loop_create_default();
    if (result != ESP_OK) return result;

    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    const wifi_init_config_t wifi_init = WIFI_INIT_CONFIG_DEFAULT();
    result = esp_wifi_init(&wifi_init);
    if (result != ESP_OK) goto destroy_netif;
#if defined(CONFIG_IOHC_WIFI_MAX_MODEM_SLEEP)
    const wifi_ps_type_t power_save = WIFI_PS_MAX_MODEM;
    config.sta.listen_interval = 3;
#elif defined(CONFIG_IOHC_WIFI_MIN_MODEM_SLEEP)
    const wifi_ps_type_t power_save = WIFI_PS_MIN_MODEM;
#else
    const wifi_ps_type_t power_save = WIFI_PS_NONE;
#endif
    if ((result = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK ||
        (result = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK ||
        (result = esp_wifi_set_config(WIFI_IF_STA, &config)) != ESP_OK ||
        (result = esp_wifi_set_ps(power_save)) != ESP_OK) {
        goto deinit_wifi;
    }
    result = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, station_event, NULL);
    if (result != ESP_OK) goto deinit_wifi;
    result = esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, station_event, NULL);
    if (result != ESP_OK) goto unregister_wifi_event;
    result = esp_wifi_start();
    if (result == ESP_OK) return ESP_OK;

    esp_event_handler_unregister(IP_EVENT, ESP_EVENT_ANY_ID, station_event);
unregister_wifi_event:
    esp_event_handler_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, station_event);
deinit_wifi:
    esp_wifi_deinit();
destroy_netif:
    esp_netif_destroy_default_wifi(netif);
    esp_event_loop_delete_default();
    return result;
}
