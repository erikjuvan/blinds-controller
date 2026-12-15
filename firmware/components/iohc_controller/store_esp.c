#include "iohc_controller_store.h"

#include <string.h>

#include "bootloader_random.h"
#include "esp_random.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"
#include "nvs_flash.h"
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if defined(CONFIG_IOHC_WIFI_MIN_MODEM_SLEEP) || defined(CONFIG_IOHC_WIFI_MAX_MODEM_SLEEP)
#include "mbedtls/hmac_drbg.h"
#endif

enum {
    RECORD_VERSION = 1,
    VERSION_OFFSET = 0,
    POWER_OFFSET = 1,
    OWN_OFFSET = 2,
    TARGET_OFFSET = OWN_OFFSET + IOHC_NODE_SIZE,
    KEY_OFFSET = TARGET_OFFSET + IOHC_NODE_SIZE,
    RECORD_SIZE = KEY_OFFSET + IOHC_KEY_SIZE,
};

static const char record_namespace[] = "iohc_ctrl";
static const char record_name[] = "enrollment";
static bool rf_entropy_available;
#if defined(CONFIG_IOHC_WIFI_MIN_MODEM_SLEEP) || defined(CONFIG_IOHC_WIFI_MAX_MODEM_SLEEP)
static mbedtls_hmac_drbg_context identity_rng;
static bool identity_rng_ready;

esp_err_t iohc_store_seed_identity_rng(void)
{
    uint8_t seed[48];
    bootloader_random_enable();
    esp_fill_random(seed, sizeof(seed));
    bootloader_random_disable();
    mbedtls_hmac_drbg_init(&identity_rng);
    const int result = mbedtls_hmac_drbg_seed_buf(
        &identity_rng, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), seed, sizeof(seed));
    mbedtls_platform_zeroize(seed, sizeof(seed));
    identity_rng_ready = result == 0;
    if (!identity_rng_ready) mbedtls_hmac_drbg_free(&identity_rng);
    return identity_rng_ready ? ESP_OK : ESP_FAIL;
}
#endif

void iohc_store_use_rf_entropy(void)
{
    rf_entropy_available = true;
}

static esp_err_t fill_identity_random(void *data, size_t size)
{
#if defined(CONFIG_IOHC_WIFI_MIN_MODEM_SLEEP) || defined(CONFIG_IOHC_WIFI_MAX_MODEM_SLEEP)
    if (!identity_rng_ready) return ESP_ERR_INVALID_STATE;
    return mbedtls_hmac_drbg_random(&identity_rng, data, size) == 0 ? ESP_OK : ESP_FAIL;
#else
    if (!rf_entropy_available) bootloader_random_enable();
    esp_fill_random(data, size);
    if (!rf_entropy_available) bootloader_random_disable();
    return ESP_OK;
#endif
}

enum {
    ONEWAY_ADDRESS = 1,
    ONEWAY_KEY = ONEWAY_ADDRESS + IOHC_NODE_SIZE,
    ONEWAY_SEQUENCE = ONEWAY_KEY + IOHC_KEY_SIZE,
    ONEWAY_RECORD_SIZE = ONEWAY_SEQUENCE + 2,
};
/* CH5 keeps the legacy key and record format. This avoids copying a live
 * counter into a second record and preserves CH5 across older app images. */
static const char *const oneway_names[] = {
    "oneway1", "oneway2", "oneway3", "oneway4", "oneway",
};

static const char *oneway_name(unsigned channel)
{
    if (channel < IOHC_ONEWAY_FIRST_CHANNEL || channel > IOHC_ONEWAY_LAST_CHANNEL) return NULL;
    return oneway_names[channel - IOHC_ONEWAY_FIRST_CHANNEL];
}

esp_err_t iohc_load_enrollment(iohc_controller_t *controller)
{
    nvs_handle_t handle;
    esp_err_t result = nvs_open(record_namespace, NVS_READONLY, &handle);
    if (result != ESP_OK) {
        return result;
    }

    uint8_t record[RECORD_SIZE];
    size_t size = sizeof(record);
    result = nvs_get_blob(handle, record_name, record, &size);
    nvs_close(handle);
    if (result == ESP_OK &&
        (size != sizeof(record) || record[VERSION_OFFSET] != RECORD_VERSION ||
         record[POWER_OFFSET] > 1 ||
         !iohc_controller_init(controller, record + OWN_OFFSET, record + TARGET_OFFSET,
                               record + KEY_OFFSET, true, record[POWER_OFFSET] == 1,
                               iohc_esp_encrypt_block))) {
        result = ESP_ERR_INVALID_STATE;
    }
    mbedtls_platform_zeroize(record, sizeof(record));
    return result;
}

static esp_err_t write_record(nvs_handle_t handle, const char *name,
                              const iohc_controller_t *controller)
{
    uint8_t record[RECORD_SIZE];
    record[VERSION_OFFSET] = RECORD_VERSION;
    record[POWER_OFFSET] = controller->low_power ? 1 : 0;
    memcpy(record + OWN_OFFSET, controller->own, IOHC_NODE_SIZE);
    memcpy(record + TARGET_OFFSET, controller->target, IOHC_NODE_SIZE);
    memcpy(record + KEY_OFFSET, controller->key, IOHC_KEY_SIZE);
    esp_err_t result = nvs_set_blob(handle, name, record, sizeof(record));
    if (result == ESP_OK) result = nvs_commit(handle);
    mbedtls_platform_zeroize(record, sizeof(record));
    return result;
}

esp_err_t iohc_save_enrollment(const iohc_controller_t *controller)
{
    if (!controller->enrolled || controller->phase != IOHC_EXCHANGE_IDLE) {
        return ESP_ERR_INVALID_STATE;
    }
    nvs_handle_t handle;
    esp_err_t result = nvs_open(record_namespace, NVS_READWRITE, &handle);
    if (result == ESP_OK) {
        result = write_record(handle, record_name, controller);
        nvs_close(handle);
    }
    return result;
}

esp_err_t iohc_prepare_enrollment(iohc_controller_t *controller, const uint8_t own[3],
                                  const uint8_t target[3])
{
    static const char pending_name[] = "pending";
    esp_err_t result = nvs_flash_init();
    if (result != ESP_OK) return result;
    result = iohc_load_enrollment(controller);
    if (result != ESP_ERR_NVS_NOT_FOUND) return result == ESP_OK ? ESP_ERR_INVALID_STATE : result;
    nvs_handle_t handle;
    result = nvs_open(record_namespace, NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;

    uint8_t record[RECORD_SIZE] = {0};
    size_t size = sizeof(record);
    result = nvs_get_blob(handle, pending_name, record, &size);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
        result = fill_identity_random(record + KEY_OFFSET, IOHC_KEY_SIZE);
        if (result == ESP_OK) {
            if (iohc_controller_init(controller, own, target, record + KEY_OFFSET, false, false,
                                     iohc_esp_encrypt_block)) {
                result = write_record(handle, pending_name, controller);
            } else {
                result = ESP_ERR_INVALID_ARG;
            }
        }
    } else if (result == ESP_OK &&
               (size != sizeof(record) || record[VERSION_OFFSET] != RECORD_VERSION ||
                record[POWER_OFFSET] > 1 || memcmp(record + OWN_OFFSET, own, IOHC_NODE_SIZE) ||
                memcmp(record + TARGET_OFFSET, target, IOHC_NODE_SIZE) ||
                !iohc_controller_init(controller, own, target, record + KEY_OFFSET, false,
                                      record[POWER_OFFSET] == 1, iohc_esp_encrypt_block))) {
        result = ESP_ERR_INVALID_STATE;
    }
    mbedtls_platform_zeroize(record, sizeof(record));
    nvs_close(handle);
    return result;
}

static esp_err_t read_oneway_record(nvs_handle_t handle, const char *name,
                                     uint8_t record[ONEWAY_RECORD_SIZE])
{
    size_t size = ONEWAY_RECORD_SIZE;
    esp_err_t result = nvs_get_blob(handle, name, record, &size);
    if (result == ESP_OK && (size != ONEWAY_RECORD_SIZE || record[0] != RECORD_VERSION)) {
        return ESP_ERR_INVALID_STATE;
    }
    return result;
}

static void read_identity(const uint8_t record[ONEWAY_RECORD_SIZE], iohc_oneway_identity_t *identity)
{
    memcpy(identity->own, record + ONEWAY_ADDRESS, IOHC_NODE_SIZE);
    memcpy(identity->key, record + ONEWAY_KEY, IOHC_KEY_SIZE);
    identity->sequence = (uint16_t)record[ONEWAY_SEQUENCE] << 8 | record[ONEWAY_SEQUENCE + 1];
}

esp_err_t iohc_load_oneway(unsigned channel, iohc_oneway_identity_t *identity)
{
    const char *name = oneway_name(channel);
    if (!name) return ESP_ERR_INVALID_ARG;
    esp_err_t result = nvs_flash_init();
    if (result != ESP_OK) return result;
    nvs_handle_t handle;
    result = nvs_open(record_namespace, NVS_READONLY, &handle);
    if (result != ESP_OK) return result == ESP_ERR_NVS_NOT_FOUND ? ESP_ERR_NOT_FOUND : result;

    uint8_t record[ONEWAY_RECORD_SIZE];
    result = read_oneway_record(handle, name, record);
    if (result == ESP_OK) read_identity(record, identity);
    mbedtls_platform_zeroize(record, sizeof(record));
    nvs_close(handle);
    return result == ESP_ERR_NVS_NOT_FOUND ? ESP_ERR_NOT_FOUND : result;
}

static esp_err_t check_new_address(nvs_handle_t handle, unsigned channel,
                                   const uint8_t address[IOHC_NODE_SIZE])
{
    uint8_t record[ONEWAY_RECORD_SIZE];
    esp_err_t result = ESP_OK;
    for (unsigned other = IOHC_ONEWAY_FIRST_CHANNEL; other <= IOHC_ONEWAY_LAST_CHANNEL; ++other) {
        if (other == channel) continue;
        result = read_oneway_record(handle, oneway_name(other), record);
        if (result == ESP_ERR_NVS_NOT_FOUND) {
            result = ESP_OK;
        } else if (result != ESP_OK) {
            break;
        } else if (!memcmp(address, record + ONEWAY_ADDRESS, IOHC_NODE_SIZE)) {
            result = ESP_ERR_INVALID_STATE;
            break;
        }
    }
    mbedtls_platform_zeroize(record, sizeof(record));
    return result;
}

esp_err_t iohc_reserve_oneway(unsigned channel, bool programming, iohc_oneway_identity_t *identity)
{
    const char *name = oneway_name(channel);
    if (!name) return ESP_ERR_INVALID_ARG;
    esp_err_t result = nvs_flash_init();
    if (result != ESP_OK) return result;

    nvs_handle_t handle;
    result = nvs_open(record_namespace, NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;

    uint8_t record[ONEWAY_RECORD_SIZE] = {0};
    result = read_oneway_record(handle, name, record);
    if (result == ESP_ERR_NVS_NOT_FOUND && programming) {
        record[0] = RECORD_VERSION;
        result = fill_identity_random(record + ONEWAY_ADDRESS, IOHC_NODE_SIZE + IOHC_KEY_SIZE);
        if (result == ESP_OK) {
            /* Keep the locally generated address outside the known Situo group range. */
            record[ONEWAY_ADDRESS] = (record[ONEWAY_ADDRESS] & 0x3f) | 0x40;
            result = check_new_address(handle, channel, record + ONEWAY_ADDRESS);
        }
    }

    if (result == ESP_OK) {
        const unsigned previous = (unsigned)record[ONEWAY_SEQUENCE] << 8 | record[ONEWAY_SEQUENCE + 1];
        const unsigned last = previous + (programming ? 2 : 1);
        if (last > UINT16_MAX) {
            result = ESP_ERR_INVALID_STATE;
        } else {
            record[ONEWAY_SEQUENCE] = (uint8_t)(last >> 8);
            record[ONEWAY_SEQUENCE + 1] = (uint8_t)last;
            result = nvs_set_blob(handle, name, record, sizeof(record));
            if (result == ESP_OK) result = nvs_commit(handle);
            if (result == ESP_OK) {
                read_identity(record, identity);
                identity->sequence = (uint16_t)(previous + 1);
            }
        }
    }
    mbedtls_platform_zeroize(record, sizeof(record));
    nvs_close(handle);
    return result;
}
