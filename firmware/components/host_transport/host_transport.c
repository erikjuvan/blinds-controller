#include "host_transport.h"
#include "driver/usb_serial_jtag.h"

static char output[HOST_MESSAGE_CAPACITY];
static size_t output_length, output_offset;

esp_err_t host_transport_init(void)
{
    usb_serial_jtag_driver_config_t config = {.rx_buffer_size = 256, .tx_buffer_size = 4096};
    return usb_serial_jtag_driver_install(&config);
}

bool host_transport_ready(void)
{
    if (output_offset < output_length) {
        int sent = usb_serial_jtag_write_bytes(output + output_offset,
                                              output_length - output_offset, 0);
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
        if (usb_serial_jtag_read_bytes(&byte, 1, 0) != 1) {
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
