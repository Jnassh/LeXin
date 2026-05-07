#pragma once

#include "aes/esp_aes.h"

typedef esp_aes_context mbedtls_aes_context;

#define mbedtls_aes_init esp_aes_init
#define mbedtls_aes_free esp_aes_free
#define mbedtls_aes_setkey_enc esp_aes_setkey
#define mbedtls_aes_crypt_ctr esp_aes_crypt_ctr
