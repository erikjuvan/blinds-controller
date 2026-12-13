#include "iohc_controller_store.h"

#include <string.h>

#include "bootloader_random.h"
#include "esp_random.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"
#include "nvs_flash.h"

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
        // Activate the internal entropy source briefly. This profile uses no ADC or RF stack.
        bootloader_random_enable();
        esp_fill_random(record + KEY_OFFSET, IOHC_KEY_SIZE);
        bootloader_random_disable();
        if (iohc_controller_init(controller, own, target, record + KEY_OFFSET, false, false,
                                 iohc_esp_encrypt_block)) {
            result = write_record(handle, pending_name, controller);
        } else {
            result = ESP_ERR_INVALID_ARG;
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
