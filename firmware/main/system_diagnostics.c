#include "system_diagnostics.h"

#include <inttypes.h>
#include <stdio.h>

#include "esp_system.h"
#include "esp_timer.h"
#ifdef IOHC_ENABLE_WIFI
#include "wifi_station.h"
#endif

static const char *reset_name(esp_reset_reason_t reason)
{
    switch (reason) {
    case ESP_RST_POWERON: return "Power on";
    case ESP_RST_EXT: return "External reset";
    case ESP_RST_SW: return "Software reset";
    case ESP_RST_PANIC: return "Panic";
    case ESP_RST_INT_WDT: return "Interrupt watchdog";
    case ESP_RST_TASK_WDT: return "Task watchdog";
    case ESP_RST_WDT: return "Watchdog";
    case ESP_RST_DEEPSLEEP: return "Deep sleep wake";
    case ESP_RST_BROWNOUT: return "Brownout";
    case ESP_RST_SDIO: return "SDIO reset";
    case ESP_RST_USB: return "USB reset";
    case ESP_RST_JTAG: return "JTAG reset";
    case ESP_RST_EFUSE: return "eFuse error";
    case ESP_RST_PWR_GLITCH: return "Power glitch";
    case ESP_RST_CPU_LOCKUP: return "CPU lockup";
    default: return "Unknown";
    }
}

static const char *action_name(iohc_oneway_action_t action)
{
    switch (action) {
    case IOHC_1W_UP: return "UP";
    case IOHC_1W_DOWN: return "DOWN";
    case IOHC_1W_STOP: return "STOP";
    case IOHC_1W_TILT_OPEN: return "Tilt Up";
    case IOHC_1W_TILT_CLOSE: return "Tilt Down";
    case IOHC_1W_OPEN_WINDOW: return "Open programming";
    case IOHC_1W_PROGRAM: return "PROG";
    default: return "Unknown";
    }
}

bool iohc_system_diagnostics_json(char *buffer, size_t size, const iohc_command_timing_t *timing)
{
    char wifi[160] = "null";
#ifdef IOHC_ENABLE_WIFI
    const iohc_wifi_diagnostics_t station = iohc_wifi_station_diagnostics();
    char connected[24] = "null";
    char rssi[16] = "null";
    char reason[16] = "null";
    if (station.connected_us >= 0) snprintf(connected, sizeof(connected), "%" PRId64, station.connected_us / 1000);
    if (station.rssi_available) snprintf(rssi, sizeof(rssi), "%d", station.rssi_dbm);
    if (station.disconnect_count) snprintf(reason, sizeof(reason), "%u", station.last_disconnect_reason);
    snprintf(wifi, sizeof(wifi),
             "{\"power_save\":\"%s\",\"rssi_dbm\":%s,\"connected_ms\":%s,"
             "\"disconnect_count\":%" PRIu32 ",\"last_disconnect_reason\":%s}",
             station.power_save, rssi, connected, station.disconnect_count, reason);
#endif
    char command[160] = "null";
    if (timing->channel) {
        char duration[24] = "null";
        if (timing->rf_send_us >= 0) snprintf(duration, sizeof(duration), "%" PRId64, timing->rf_send_us);
        char wake[40] = "";
        if (timing->radio_wake_us > 0) {
            snprintf(wake, sizeof(wake), ",\"radio_wake_us\":%" PRId64, timing->radio_wake_us);
        }
        snprintf(command, sizeof(command),
                 "{\"channel\":%u,\"action\":\"%s\",\"queue_wait_us\":%" PRId64 ",\"rf_send_us\":%s%s}",
                 timing->channel, action_name(timing->action), timing->queue_wait_us, duration, wake);
    }
    const int length = snprintf(buffer, size,
                                "{\"uptime_ms\":%" PRId64 ",\"reset_reason\":\"%s\","
                                "\"free_heap_bytes\":%" PRIu32 ",\"minimum_free_heap_bytes\":%" PRIu32
                                ",\"wifi\":%s,\"last_command\":%s}",
                                esp_timer_get_time() / 1000, reset_name(esp_reset_reason()),
                                esp_get_free_heap_size(), esp_get_minimum_free_heap_size(), wifi, command);
    return length >= 0 && (size_t)length < size;
}
