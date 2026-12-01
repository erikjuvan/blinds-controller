#ifndef IOHC_HOST_TRANSPORT_H
#define IOHC_HOST_TRANSPORT_H

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

enum { HOST_MESSAGE_CAPACITY = 2048, HOST_COMMAND_CAPACITY = 112 };

esp_err_t host_transport_init(void);
/* Flush at most one nonblocking USB write and report whether the message slot is free. */
bool host_transport_ready(void);
char *host_transport_message(void);
void host_transport_submit(size_t length);
/* Returns a complete command or NULL. An empty string represents an overlong command. */
const char *host_transport_command(void);

#endif
