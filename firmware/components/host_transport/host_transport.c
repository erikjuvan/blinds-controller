#include "host_transport.h"
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP32
#include "driver/uart.h"
#elif CONFIG_IDF_TARGET_ESP32C3
#include "driver/usb_serial_jtag.h"
#endif

static char output[HOST_MESSAGE_CAPACITY];
static size_t output_length, output_offset;

esp_err_t host_transport_init(void)
{
#if CONFIG_IDF_TARGET_ESP32
    const uart_config_t config = {
        .baud_rate = 921600, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t result = uart_param_config(UART_NUM_0, &config);
    if (result != ESP_OK) {
        return result;
    }
    result = uart_set_pin(UART_NUM_0, 1, 3, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    return result == ESP_OK ? uart_driver_install(UART_NUM_0, 256, 16384, 0, NULL, 0) : result;
#elif CONFIG_IDF_TARGET_ESP32C3
    usb_serial_jtag_driver_config_t config = {.rx_buffer_size = 256, .tx_buffer_size = 4096};
    return usb_serial_jtag_driver_install(&config);
#endif
}

bool host_transport_ready(void)
{
    if (output_offset < output_length) {
#if CONFIG_IDF_TARGET_ESP32
        size_t available = 0;
        size_t pending = output_length - output_offset;
        if (uart_get_tx_buffer_free_size(UART_NUM_0, &available) != ESP_OK || available < pending + 64) {
            return false;
        }
        int sent = uart_write_bytes(UART_NUM_0, output + output_offset, pending);
#elif CONFIG_IDF_TARGET_ESP32C3
        int sent = usb_serial_jtag_write_bytes(output + output_offset,
                                              output_length - output_offset, 0);
#endif
        if (sent > 0) {
            output_offset += (size_t)sent;
        }
    }
    return output_offset == output_length;
}

char *host_transport_message(void)
{
    return output;
}

void host_transport_submit(size_t length)
{
    if (length <= sizeof(output)) {
        output_offset = 0;
        output_length = length;
    }
}

const char *host_transport_command(void)
{
    static char command[HOST_COMMAND_CAPACITY];
    static size_t length;
    static bool invalid;
    char byte;
    for (unsigned i = 0; i < HOST_COMMAND_CAPACITY; ++i) {
#if CONFIG_IDF_TARGET_ESP32
        int received = uart_read_bytes(UART_NUM_0, &byte, 1, 0);
#elif CONFIG_IDF_TARGET_ESP32C3
        int received = usb_serial_jtag_read_bytes(&byte, 1, 0);
#endif
        if (received != 1) {
            break;
        }
        if (byte == '\n') {
            command[invalid ? 0 : length] = '\0';
            length = 0;
            invalid = false;
            return command;
        }
        if (byte == '\r') {
            continue;
        }
        if (byte < ' ' || byte > '~' || length == sizeof(command) - 1) {
            invalid = true;
        } else if (!invalid) {
            command[length++] = byte;
        }
    }
    return NULL;
}
