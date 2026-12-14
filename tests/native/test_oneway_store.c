#include "iohc_controller_store.h"

#include <assert.h>
#include <string.h>

#include "bootloader_random.h"
#include "esp_random.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"
#include "nvs_flash.h"

enum { RECORD_SIZE = 22 };

static struct {
    const char *key;
    size_t size;
    uint8_t bytes[RECORD_SIZE];
} entries[] = {
    {.key = "oneway1"}, {.key = "oneway2"}, {.key = "oneway3"},
    {.key = "oneway4"}, {.key = "oneway", .size = RECORD_SIZE, .bytes = {
        1, 0x51, 0x23, 0x45, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16,
        0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f, 0, 48,
    }},
};
static const size_t entry_count = sizeof(entries) / sizeof(entries[0]);
static size_t pending;
static uint8_t pending_record[RECORD_SIZE];
static bool fail_commit, duplicate_address;
static unsigned commit_count, random_calls, entropy_enables, entropy_disables;
static uint8_t random_byte = 0x62;

static size_t find_entry(const char *key)
{
    for (size_t i = 0; i < entry_count; ++i) {
        if (!strcmp(entries[i].key, key)) return i;
    }
    assert(!"unexpected NVS key");
    return 0;
}

esp_err_t nvs_flash_init(void) { return ESP_OK; }

esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *handle)
{
    assert(!strcmp(name, "iohc_ctrl"));
    *handle = mode;
    pending = entry_count;
    return ESP_OK;
}

void nvs_close(nvs_handle_t handle)
{
    (void)handle;
    pending = entry_count;
}

esp_err_t nvs_get_blob(nvs_handle_t handle, const char *name, void *data, size_t *size)
{
    (void)handle;
    const size_t index = find_entry(name);
    if (!entries[index].size) return ESP_ERR_NVS_NOT_FOUND;
    if (*size < entries[index].size) return ESP_ERR_NVS_INVALID_LENGTH;
    *size = entries[index].size;
    memcpy(data, entries[index].bytes, *size);
    return ESP_OK;
}

esp_err_t nvs_set_blob(nvs_handle_t handle, const char *name, const void *data, size_t size)
{
    assert(handle == NVS_READWRITE && size == sizeof(pending_record));
    pending = find_entry(name);
    memcpy(pending_record, data, size);
    return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t handle)
{
    assert(handle == NVS_READWRITE && pending < entry_count);
    if (fail_commit) return ESP_FAIL;
    memcpy(entries[pending].bytes, pending_record, sizeof(pending_record));
    entries[pending].size = sizeof(pending_record);
    ++commit_count;
    return ESP_OK;
}

void bootloader_random_enable(void) { ++entropy_enables; }
void bootloader_random_disable(void) { ++entropy_disables; }

void esp_fill_random(void *data, size_t size)
{
    ++random_calls;
    memset(data, random_byte, size);
    if (duplicate_address) memcpy(data, entries[4].bytes + 1, IOHC_NODE_SIZE);
}

void mbedtls_platform_zeroize(void *data, size_t size) { memset(data, 0, size); }

bool iohc_esp_encrypt_block(const uint8_t key[16], const uint8_t input[16], uint8_t output[16])
{
    (void)key;
    (void)input;
    (void)output;
    return false;
}

int main(void)
{
    iohc_oneway_identity_t identity, legacy, added;
    assert(iohc_load_oneway(5, &legacy) == ESP_OK && legacy.sequence == 48);
    assert(!memcmp(legacy.own, entries[4].bytes + 1, IOHC_NODE_SIZE));
    assert(!memcmp(legacy.key, entries[4].bytes + 4, IOHC_KEY_SIZE));
    assert(commit_count == 0 && random_calls == 0);
    assert(iohc_reserve_oneway(0, true, &identity) == ESP_ERR_INVALID_ARG);
    assert(iohc_reserve_oneway(6, true, &identity) == ESP_ERR_INVALID_ARG);
    assert(iohc_reserve_oneway(1, false, &identity) == ESP_ERR_NVS_NOT_FOUND);
    assert(commit_count == 0 && random_calls == 0);

    duplicate_address = true;
    assert(iohc_reserve_oneway(1, true, &identity) == ESP_ERR_INVALID_STATE);
    assert(iohc_load_oneway(1, &identity) == ESP_ERR_NOT_FOUND);
    duplicate_address = false;

    fail_commit = true;
    assert(iohc_reserve_oneway(5, false, &identity) == ESP_FAIL);
    assert(iohc_load_oneway(5, &identity) == ESP_OK && identity.sequence == 48);
    assert(commit_count == 0);
    fail_commit = false;
    assert(iohc_reserve_oneway(5, false, &identity) == ESP_OK && identity.sequence == 49);
    assert(!memcmp(identity.own, legacy.own, IOHC_NODE_SIZE));
    assert(!memcmp(identity.key, legacy.key, IOHC_KEY_SIZE));

    assert(iohc_reserve_oneway(1, true, &added) == ESP_OK && added.sequence == 1);
    assert(memcmp(added.own, legacy.own, IOHC_NODE_SIZE));
    assert(iohc_load_oneway(1, &identity) == ESP_OK && identity.sequence == 2);
    assert(iohc_reserve_oneway(1, false, &identity) == ESP_OK && identity.sequence == 3);
    assert(!memcmp(identity.own, added.own, IOHC_NODE_SIZE));
    assert(!memcmp(identity.key, added.key, IOHC_KEY_SIZE));
    assert(iohc_reserve_oneway(1, true, &identity) == ESP_OK && identity.sequence == 4);
    assert(iohc_load_oneway(1, &identity) == ESP_OK && identity.sequence == 5);
    assert(!memcmp(identity.own, added.own, IOHC_NODE_SIZE));
    assert(iohc_load_oneway(5, &identity) == ESP_OK && identity.sequence == 49);
    assert(commit_count == 4 && random_calls == 2);

    entries[4].bytes[20] = 0xff;
    entries[4].bytes[21] = 0xfe;
    assert(iohc_reserve_oneway(5, true, &identity) == ESP_ERR_INVALID_STATE);
    assert(iohc_reserve_oneway(5, false, &identity) == ESP_OK && identity.sequence == UINT16_MAX);
    assert(iohc_reserve_oneway(5, false, &identity) == ESP_ERR_INVALID_STATE);
    entries[4].bytes[0] = 2;
    assert(iohc_reserve_oneway(5, true, &identity) == ESP_ERR_INVALID_STATE);
    assert(random_calls == 2);
    assert(entropy_enables == 2 && entropy_disables == 2);

    entries[4].bytes[0] = 1;
    iohc_store_use_rf_entropy();
    random_byte = 0x63;
    assert(iohc_reserve_oneway(2, true, &identity) == ESP_OK && identity.sequence == 1);
    assert(random_calls == 3 && entropy_enables == 2 && entropy_disables == 2);
}
