#ifndef KERNEL_AES_GCM_H
#define KERNEL_AES_GCM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Compact AES-256-GCM used by the M43 sealed key store.
 *
 * Encryption writes ciphertext and a 16-byte authentication tag. Decryption
 * authenticates the ciphertext, associated data, and nonce before writing any
 * plaintext, so a failed open cannot leave a partially decrypted buffer that
 * looks usable. Tags are compared in constant time.
 */
#define AES256_KEY_SIZE 32u
#define AES_GCM_BLOCK_SIZE 16u
#define AES_GCM_TAG_SIZE 16u
#define AES_GCM_NONCE_MAX 64u

struct aes256_key {
    uint32_t round_key[60];
};

void aes256_key_init(struct aes256_key *key, const uint8_t raw[AES256_KEY_SIZE]);
void aes256_encrypt_block(const struct aes256_key *key,
                          const uint8_t input[AES_GCM_BLOCK_SIZE],
                          uint8_t output[AES_GCM_BLOCK_SIZE]);

bool aes256_gcm_encrypt(const uint8_t raw_key[AES256_KEY_SIZE],
                        const uint8_t *nonce, size_t nonce_size,
                        const uint8_t *aad, size_t aad_size,
                        const uint8_t *plaintext, size_t plaintext_size,
                        uint8_t *ciphertext,
                        uint8_t tag[AES_GCM_TAG_SIZE]);

/*
 * Verify the tag and decrypt. Returns false without modifying the output
 * buffer when authentication fails. Nonces shorter than 12 bytes are accepted
 * for test vectors; callers in the kernel use 12 bytes.
 */
bool aes256_gcm_decrypt(const uint8_t raw_key[AES256_KEY_SIZE],
                        const uint8_t *nonce, size_t nonce_size,
                        const uint8_t *aad, size_t aad_size,
                        const uint8_t *ciphertext, size_t ciphertext_size,
                        const uint8_t tag[AES_GCM_TAG_SIZE],
                        uint8_t *plaintext);

bool aes256_tag_equal(const uint8_t *lhs, const uint8_t *rhs, size_t size);

#endif /* KERNEL_AES_GCM_H */
