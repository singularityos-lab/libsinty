#define _GNU_SOURCE

#include "transport.h"

#include <limits.h>
#include <openssl/bn.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <stdlib.h>
#include <string.h>

#define PRIME_SIZE 128
#define KEY_SIZE 16

typedef struct {
    int references;
    int agreed;
    BIGNUM *prime;
    BIGNUM *secret;
    unsigned char key[KEY_SIZE];
} transfer;

typedef struct {
    size_t size;
    unsigned char data[];
} result;

static transfer *
transfer_of(uint64_t handle)
{
    return (transfer *) (uintptr_t) handle;
}

static result *
result_new(size_t size)
{
    result *made = calloc(1, sizeof *made + size + 1);
    if (made)
        made->size = size;
    return made;
}

const uint8_t *
sinty_transfer_result_data(uint64_t handle)
{
    return ((result *) (uintptr_t) handle)->data;
}

uint64_t
sinty_transfer_result_size(uint64_t handle)
{
    return ((result *) (uintptr_t) handle)->size;
}

void
sinty_transfer_result_free(uint64_t handle)
{
    result *made = (result *) (uintptr_t) handle;
    if (!made)
        return;
    OPENSSL_cleanse(made->data, made->size);
    free(made);
}

uint8_t *
sinty_transfer_buffer(uint64_t size)
{
    return calloc(1, size + 1);
}

uint8_t *
sinty_transfer_buffer_at(uint8_t *data, uint64_t offset)
{
    return data + offset;
}

void
sinty_transfer_buffer_free(uint8_t *data, uint64_t size)
{
    if (!data)
        return;
    OPENSSL_cleanse(data, size);
    free(data);
}

uint64_t
sinty_transfer_new(void)
{
    transfer *made = calloc(1, sizeof *made);
    if (!made)
        return 0;
    made->references = 1;
    made->prime = BN_get_rfc2409_prime_1024(NULL);
    made->secret = BN_secure_new();
    if (!made->prime || !made->secret || !BN_priv_rand_ex(made->secret, 1023, BN_RAND_TOP_ANY, BN_RAND_BOTTOM_ANY, 0, NULL)) {
        sinty_transfer_free((uint64_t) (uintptr_t) made);
        return 0;
    }
    BN_set_flags(made->secret, BN_FLG_CONSTTIME);
    return (uint64_t) (uintptr_t) made;
}

uint64_t
sinty_transfer_copy(uint64_t handle)
{
    if (handle)
        transfer_of(handle)->references++;
    return handle;
}

void
sinty_transfer_free(uint64_t handle)
{
    transfer *held = transfer_of(handle);
    if (!held || --held->references > 0)
        return;
    BN_free(held->prime);
    BN_clear_free(held->secret);
    OPENSSL_cleanse(held, sizeof *held);
    free(held);
}

uint64_t
sinty_transfer_public(uint64_t handle)
{
    transfer *held = transfer_of(handle);
    result *made = result_new(PRIME_SIZE);
    BN_CTX *context = BN_CTX_new();
    BIGNUM *base = BN_new();
    BIGNUM *value = BN_new();
    int done = made && context && base && value && BN_set_word(base, 2) &&
        BN_mod_exp(value, base, held->secret, held->prime, context) &&
        BN_bn2binpad(value, made->data, PRIME_SIZE) == PRIME_SIZE;
    BN_free(value);
    BN_free(base);
    BN_CTX_free(context);
    if (!done) {
        sinty_transfer_result_free((uint64_t) (uintptr_t) made);
        return 0;
    }
    return (uint64_t) (uintptr_t) made;
}

static int
derive(const unsigned char *shared, size_t size, unsigned char *key)
{
    static const unsigned char salt[32] = {0};
    unsigned char middle[EVP_MAX_MD_SIZE];
    unsigned char last[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    const unsigned char counter = 1;
    int done = HMAC(EVP_sha256(), salt, sizeof salt, shared, size, middle, &length) && length == 32 &&
        HMAC(EVP_sha256(), middle, 32, &counter, 1, last, &length) && length == 32;
    if (done)
        memcpy(key, last, KEY_SIZE);
    OPENSSL_cleanse(middle, sizeof middle);
    OPENSSL_cleanse(last, sizeof last);
    return done;
}

int32_t
sinty_transfer_agree(uint64_t handle, const uint8_t *peer, uint64_t size)
{
    transfer *held = transfer_of(handle);
    unsigned char shared[PRIME_SIZE] = {0};
    int done = 0;
    if (!held || size == 0 || size > PRIME_SIZE)
        return 0;
    BN_CTX *context = BN_CTX_secure_new();
    BIGNUM *other = BN_bin2bn(peer, (int) size, NULL);
    BIGNUM *limit = BN_dup(held->prime);
    BIGNUM *value = BN_secure_new();
    if (context && other && limit && value && BN_sub_word(limit, 1) && BN_cmp(other, BN_value_one()) > 0 &&
        BN_cmp(other, limit) < 0 && BN_mod_exp(value, other, held->secret, held->prime, context) &&
        BN_bn2binpad(value, shared, PRIME_SIZE) == PRIME_SIZE)
        done = derive(shared, sizeof shared, held->key);
    OPENSSL_cleanse(shared, sizeof shared);
    BN_clear_free(value);
    BN_free(limit);
    BN_free(other);
    BN_CTX_free(context);
    held->agreed = done;
    return done;
}

uint64_t
sinty_transfer_seal(uint64_t handle, const uint8_t *data, uint64_t size)
{
    transfer *held = transfer_of(handle);
    int first = 0;
    int last = 0;
    if (!held || !held->agreed || size > INT_MAX - 64)
        return 0;
    result *made = result_new(KEY_SIZE + size + KEY_SIZE);
    EVP_CIPHER_CTX *cipher = EVP_CIPHER_CTX_new();
    int done = made && cipher && RAND_bytes(made->data, KEY_SIZE) == 1 &&
        EVP_EncryptInit_ex(cipher, EVP_aes_128_cbc(), NULL, held->key, made->data) &&
        EVP_EncryptUpdate(cipher, made->data + KEY_SIZE, &first, data, (int) size) &&
        EVP_EncryptFinal_ex(cipher, made->data + KEY_SIZE + first, &last);
    EVP_CIPHER_CTX_free(cipher);
    if (!done) {
        sinty_transfer_result_free((uint64_t) (uintptr_t) made);
        return 0;
    }
    made->size = (size_t) (KEY_SIZE + first + last);
    return (uint64_t) (uintptr_t) made;
}

uint64_t
sinty_transfer_open(uint64_t handle, const uint8_t *data, uint64_t size)
{
    transfer *held = transfer_of(handle);
    int first = 0;
    int last = 0;
    if (!held || !held->agreed || size < 2 * KEY_SIZE || size % KEY_SIZE != 0 || size > INT_MAX)
        return 0;
    result *made = result_new(size);
    EVP_CIPHER_CTX *cipher = EVP_CIPHER_CTX_new();
    int done = made && cipher && EVP_DecryptInit_ex(cipher, EVP_aes_128_cbc(), NULL, held->key, data) &&
        EVP_DecryptUpdate(cipher, made->data, &first, data + KEY_SIZE, (int) size - KEY_SIZE) &&
        EVP_DecryptFinal_ex(cipher, made->data + first, &last);
    EVP_CIPHER_CTX_free(cipher);
    if (!done) {
        sinty_transfer_result_free((uint64_t) (uintptr_t) made);
        return 0;
    }
    made->size = (size_t) (first + last);
    return (uint64_t) (uintptr_t) made;
}
