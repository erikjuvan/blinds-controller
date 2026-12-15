#pragma once

#include "sdkconfig.h"

#ifndef IOHC_PROFILE
#if CONFIG_IDF_TARGET_ESP32
#define IOHC_PROFILE "devkit-usb-rx"
#elif defined(IOHC_ENABLE_WIFI)
#define IOHC_PROFILE "c3-supermini-usb-wifi-rx-tx"
#elif defined(IOHC_ENABLE_BENCH)
#define IOHC_PROFILE "c3-supermini-usb-rx-tx"
#else
#define IOHC_PROFILE "c3-supermini-usb-rx"
#endif
#endif
