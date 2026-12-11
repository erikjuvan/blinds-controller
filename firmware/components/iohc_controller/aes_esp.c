#include "iohc_controller.h"

#include "mbedtls/aes.h"

bool iohc_esp_encrypt_block(const uint8_t key[16], const uint8_t input[16], uint8_t output[16])
{
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    const bool success = mbedtls_aes_setkey_enc(&aes, key, 128) == 0 &&
                         mbedtls_aes_crypt_ecb(&aes, MBEDTLS_AES_ENCRYPT, input, output) == 0;
    mbedtls_aes_free(&aes);
    return success;
}
