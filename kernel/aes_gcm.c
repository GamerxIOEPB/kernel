#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/aes_gcm.h>
#include <kernel/string.h>

static const uint8_t aes_sbox[256] = {
    0x63u, 0x7cu, 0x77u, 0x7bu, 0xf2u, 0x6bu, 0x6fu, 0xc5u,
    0x30u, 0x01u, 0x67u, 0x2bu, 0xfeu, 0xd7u, 0xabu, 0x76u,
    0xcau, 0x82u, 0xc9u, 0x7du, 0xfau, 0x59u, 0x47u, 0xf0u,
    0xadu, 0xd4u, 0xa2u, 0xafu, 0x9cu, 0xa4u, 0x72u, 0xc0u,
    0xb7u, 0xfdu, 0x93u, 0x26u, 0x36u, 0x3fu, 0xf7u, 0xccu,
    0x34u, 0xa5u, 0xe5u, 0xf1u, 0x71u, 0xd8u, 0x31u, 0x15u,
    0x04u, 0xc7u, 0x23u, 0xc3u, 0x18u, 0x96u, 0x05u, 0x9au,
    0x07u, 0x12u, 0x80u, 0xe2u, 0xebu, 0x27u, 0xb2u, 0x75u,
    0x09u, 0x83u, 0x2cu, 0x1au, 0x1bu, 0x6eu, 0x5au, 0xa0u,
    0x52u, 0x3bu, 0xd6u, 0xb3u, 0x29u, 0xe3u, 0x2fu, 0x84u,
    0x53u, 0xd1u, 0x00u, 0xedu, 0x20u, 0xfcu, 0xb1u, 0x5bu,
    0x6au, 0xcbu, 0xbeu, 0x39u, 0x4au, 0x4cu, 0x58u, 0xcfu,
    0xd0u, 0xefu, 0xaau, 0xfbu, 0x43u, 0x4du, 0x33u, 0x85u,
    0x45u, 0xf9u, 0x02u, 0x7fu, 0x50u, 0x3cu, 0x9fu, 0xa8u,
    0x51u, 0xa3u, 0x40u, 0x8fu, 0x92u, 0x9du, 0x38u, 0xf5u,
    0xbcu, 0xb6u, 0xdau, 0x21u, 0x10u, 0xffu, 0xf3u, 0xd2u,
    0xcdu, 0x0cu, 0x13u, 0xecu, 0x5fu, 0x97u, 0x44u, 0x17u,
    0xc4u, 0xa7u, 0x7eu, 0x3du, 0x64u, 0x5du, 0x19u, 0x73u,
    0x60u, 0x81u, 0x4fu, 0xdcu, 0x22u, 0x2au, 0x90u, 0x88u,
    0x46u, 0xeeu, 0xb8u, 0x14u, 0xdeu, 0x5eu, 0x0bu, 0xdbu,
    0xe0u, 0x32u, 0x3au, 0x0au, 0x49u, 0x06u, 0x24u, 0x5cu,
    0xc2u, 0xd3u, 0xacu, 0x62u, 0x91u, 0x95u, 0xe4u, 0x79u,
    0xe7u, 0xc8u, 0x37u, 0x6du, 0x8du, 0xd5u, 0x4eu, 0xa9u,
    0x6cu, 0x56u, 0xf4u, 0xeau, 0x65u, 0x7au, 0xaeu, 0x08u,
    0xbau, 0x78u, 0x25u, 0x2eu, 0x1cu, 0xa6u, 0xb4u, 0xc6u,
    0xe8u, 0xddu, 0x74u, 0x1fu, 0x4bu, 0xbdu, 0x8bu, 0x8au,
    0x70u, 0x3eu, 0xb5u, 0x66u, 0x48u, 0x03u, 0xf6u, 0x0eu,
    0x61u, 0x35u, 0x57u, 0xb9u, 0x86u, 0xc1u, 0x1du, 0x9eu,
    0xe1u, 0xf8u, 0x98u, 0x11u, 0x69u, 0xd9u, 0x8eu, 0x94u,
    0x9bu, 0x1eu, 0x87u, 0xe9u, 0xceu, 0x55u, 0x28u, 0xdfu,
    0x8cu, 0xa1u, 0x89u, 0x0du, 0xbfu, 0xe6u, 0x42u, 0x68u,
    0x41u, 0x99u, 0x2du, 0x0fu, 0xb0u, 0x54u, 0xbbu, 0x16u,
};

static const uint8_t aes_rcon[10] = {
    0x01u, 0x02u, 0x04u, 0x08u, 0x10u, 0x20u, 0x40u, 0x80u, 0x1bu, 0x36u,
};

static uint32_t aes_be32(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | bytes[3];
}

static uint32_t aes_sub_word(uint32_t word)
{
    return ((uint32_t)aes_sbox[(word >> 24) & 0xffu] << 24) |
           ((uint32_t)aes_sbox[(word >> 16) & 0xffu] << 16) |
           ((uint32_t)aes_sbox[(word >> 8) & 0xffu] << 8) |
           aes_sbox[word & 0xffu];
}

static uint32_t aes_rot_word(uint32_t word)
{
    return (word << 8) | (word >> 24);
}

static uint8_t aes_xtime(uint8_t value)
{
    return (uint8_t)((value << 1) ^ ((value & 0x80u) != 0u ? 0x1bu : 0u));
}

void aes256_key_init(struct aes256_key *key, const uint8_t raw[AES256_KEY_SIZE])
{
    uint32_t temp;

    for (uint32_t i = 0; i < 8u; i++) {
        key->round_key[i] = aes_be32(raw + 4u * i);
    }
    for (uint32_t i = 8u; i < 60u; i++) {
        temp = key->round_key[i - 1u];
        if (i % 8u == 0u) {
            temp = aes_sub_word(aes_rot_word(temp)) ^
                   ((uint32_t)aes_rcon[i / 8u - 1u] << 24);
        } else if (i % 8u == 4u) {
            temp = aes_sub_word(temp);
        }
        key->round_key[i] = key->round_key[i - 8u] ^ temp;
    }
}

static void aes_add_round_key(uint8_t state[16], const uint32_t *round_key)
{
    for (uint32_t column = 0; column < 4u; column++) {
        uint32_t word = round_key[column];

        state[column * 4u] ^= (uint8_t)(word >> 24);
        state[column * 4u + 1u] ^= (uint8_t)(word >> 16);
        state[column * 4u + 2u] ^= (uint8_t)(word >> 8);
        state[column * 4u + 3u] ^= (uint8_t)word;
    }
}

static void aes_sub_bytes(uint8_t state[16])
{
    for (uint32_t i = 0; i < 16u; i++) {
        state[i] = aes_sbox[state[i]];
    }
}

static void aes_shift_rows(uint8_t state[16])
{
    uint8_t save;

    save = state[1];
    state[1] = state[5];
    state[5] = state[9];
    state[9] = state[13];
    state[13] = save;

    save = state[2];
    state[2] = state[10];
    state[10] = save;
    save = state[6];
    state[6] = state[14];
    state[14] = save;

    save = state[15];
    state[15] = state[11];
    state[11] = state[7];
    state[7] = state[3];
    state[3] = save;
}

static void aes_mix_columns(uint8_t state[16])
{
    for (uint32_t column = 0; column < 4u; column++) {
        uint8_t *a = &state[column * 4u];
        uint8_t total = a[0] ^ a[1] ^ a[2] ^ a[3];
        uint8_t first = a[0];

        a[0] ^= total ^ aes_xtime(a[0] ^ a[1]);
        a[1] ^= total ^ aes_xtime(a[1] ^ a[2]);
        a[2] ^= total ^ aes_xtime(a[2] ^ a[3]);
        a[3] ^= total ^ aes_xtime(a[3] ^ first);
    }
}

void aes256_encrypt_block(const struct aes256_key *key,
                          const uint8_t input[AES_GCM_BLOCK_SIZE],
                          uint8_t output[AES_GCM_BLOCK_SIZE])
{
    uint8_t state[16];

    memcpy(state, input, sizeof(state));
    aes_add_round_key(state, key->round_key);
    for (uint32_t round = 1u; round < 14u; round++) {
        aes_sub_bytes(state);
        aes_shift_rows(state);
        aes_mix_columns(state);
        aes_add_round_key(state, key->round_key + round * 4u);
    }
    aes_sub_bytes(state);
    aes_shift_rows(state);
    aes_add_round_key(state, key->round_key + 56u);
    memcpy(output, state, sizeof(state));
}

static void aes_gcm_xor(uint8_t *dest, const uint8_t *lhs, const uint8_t *rhs,
                        size_t size)
{
    for (size_t i = 0; i < size; i++) {
        dest[i] = lhs[i] ^ rhs[i];
    }
}

static uint8_t aes_gcm_shift_right(uint8_t value[16])
{
    uint8_t carry = 0u;

    for (uint32_t index = 0; index < 16u; index++) {
        uint8_t next = (uint8_t)(value[index] & 1u);

        value[index] = (uint8_t)((value[index] >> 1) | (carry << 7));
        carry = next;
    }
    return carry;
}

static void aes_gcm_multiply(const uint8_t left[16], const uint8_t right[16],
                             uint8_t product[16])
{
    uint8_t value[16];
    uint8_t result[16];

    memset(result, 0, sizeof(result));
    memcpy(value, right, sizeof(value));
    for (uint32_t bit = 0; bit < 128u; bit++) {
        if ((left[bit / 8u] & (uint8_t)(0x80u >> (bit % 8u))) != 0u) {
            aes_gcm_xor(result, result, value, sizeof(result));
        }
        if (aes_gcm_shift_right(value) != 0u) {
            value[0] ^= 0xe1u;
        }
    }
    memcpy(product, result, sizeof(result));
}

static void aes_gcm_ghash_block(const uint8_t h[16], uint8_t state[16],
                                const uint8_t block[16])
{
    uint8_t combined[16];

    aes_gcm_xor(combined, state, block, sizeof(combined));
    aes_gcm_multiply(combined, h, state);
}

static void aes_gcm_ghash(const uint8_t h[16], const uint8_t *data,
                          size_t size, uint8_t state[16])
{
    while (size >= 16u) {
        aes_gcm_ghash_block(h, state, data);
        data += 16u;
        size -= 16u;
    }
    if (size != 0u) {
        uint8_t block[16];

        memset(block, 0, sizeof(block));
        memcpy(block, data, size);
        aes_gcm_ghash_block(h, state, block);
    }
}

static void aes_gcm_lengths(uint8_t block[16], uint64_t aad_bits,
                            uint64_t ciphertext_bits)
{
    for (uint32_t i = 0; i < 8u; i++) {
        block[i] = (uint8_t)(aad_bits >> (56u - 8u * i));
        block[8u + i] = (uint8_t)(ciphertext_bits >> (56u - 8u * i));
    }
}

static void aes_gcm_derive_j0(const uint8_t h[16], const uint8_t *nonce,
                              size_t nonce_size, uint8_t j0[16])
{
    if (nonce_size == 12u) {
        memcpy(j0, nonce, 12u);
        j0[12] = 0u;
        j0[13] = 0u;
        j0[14] = 0u;
        j0[15] = 1u;
        return;
    }

    memset(j0, 0, 16u);
    aes_gcm_ghash(h, nonce, nonce_size, j0);
    {
        uint8_t lengths[16];

        aes_gcm_lengths(lengths, (uint64_t)nonce_size * 8u, 0u);
        aes_gcm_ghash_block(h, j0, lengths);
    }
}

static void aes_gcm_increment(uint8_t counter[16])
{
    for (int index = 15; index >= 12; index--) {
        counter[index]++;
        if (counter[index] != 0u) {
            break;
        }
    }
}

static void aes_gcm_ctr(const struct aes256_key *key, const uint8_t j0[16],
                        const uint8_t *input, size_t size, uint8_t *output)
{
    uint8_t counter[16];
    uint8_t stream[16];

    memcpy(counter, j0, sizeof(counter));
    while (size != 0u) {
        size_t chunk = size < 16u ? size : 16u;

        aes_gcm_increment(counter);
        aes256_encrypt_block(key, counter, stream);
        for (size_t i = 0; i < chunk; i++) {
            output[i] = input[i] ^ stream[i];
        }
        input += chunk;
        output += chunk;
        size -= chunk;
    }
}

static void aes_gcm_tag(const struct aes256_key *key, const uint8_t h[16],
                        const uint8_t j0[16], const uint8_t *aad,
                        size_t aad_size, const uint8_t *ciphertext,
                        size_t ciphertext_size, uint8_t tag[16])
{
    uint8_t state[16];
    uint8_t lengths[16];
    uint8_t mask[16];

    memset(state, 0, sizeof(state));
    aes_gcm_ghash(h, aad, aad_size, state);
    aes_gcm_ghash(h, ciphertext, ciphertext_size, state);
    aes_gcm_lengths(lengths, (uint64_t)aad_size * 8u,
                    (uint64_t)ciphertext_size * 8u);
    aes_gcm_ghash_block(h, state, lengths);
    aes256_encrypt_block(key, j0, mask);
    aes_gcm_xor(tag, mask, state, 16u);
}

bool aes256_gcm_encrypt(const uint8_t raw_key[AES256_KEY_SIZE],
                        const uint8_t *nonce, size_t nonce_size,
                        const uint8_t *aad, size_t aad_size,
                        const uint8_t *plaintext, size_t plaintext_size,
                        uint8_t *ciphertext,
                        uint8_t tag[AES_GCM_TAG_SIZE])
{
    struct aes256_key key;
    uint8_t h[16];
    uint8_t j0[16];
    uint8_t zero[16];

    if (raw_key == NULL || nonce == NULL || nonce_size == 0u ||
        nonce_size > AES_GCM_NONCE_MAX ||
        (plaintext_size != 0u && (plaintext == NULL || ciphertext == NULL)) ||
        (aad_size != 0u && aad == NULL) || tag == NULL) {
        return false;
    }

    aes256_key_init(&key, raw_key);
    memset(zero, 0, sizeof(zero));
    aes256_encrypt_block(&key, zero, h);
    aes_gcm_derive_j0(h, nonce, nonce_size, j0);
    aes_gcm_ctr(&key, j0, plaintext, plaintext_size, ciphertext);
    aes_gcm_tag(&key, h, j0, aad, aad_size, ciphertext, plaintext_size, tag);
    return true;
}

bool aes256_tag_equal(const uint8_t *lhs, const uint8_t *rhs, size_t size)
{
    volatile uint8_t difference = 0u;

    for (size_t i = 0; i < size; i++) {
        difference |= (uint8_t)(lhs[i] ^ rhs[i]);
    }
    return difference == 0u;
}

bool aes256_gcm_decrypt(const uint8_t raw_key[AES256_KEY_SIZE],
                        const uint8_t *nonce, size_t nonce_size,
                        const uint8_t *aad, size_t aad_size,
                        const uint8_t *ciphertext, size_t ciphertext_size,
                        const uint8_t tag[AES_GCM_TAG_SIZE],
                        uint8_t *plaintext)
{
    struct aes256_key key;
    uint8_t h[16];
    uint8_t j0[16];
    uint8_t zero[16];
    uint8_t computed[AES_GCM_TAG_SIZE];

    if (raw_key == NULL || nonce == NULL || nonce_size == 0u ||
        nonce_size > AES_GCM_NONCE_MAX || tag == NULL ||
        (ciphertext_size != 0u && (ciphertext == NULL || plaintext == NULL)) ||
        (aad_size != 0u && aad == NULL)) {
        return false;
    }

    aes256_key_init(&key, raw_key);
    memset(zero, 0, sizeof(zero));
    aes256_encrypt_block(&key, zero, h);
    aes_gcm_derive_j0(h, nonce, nonce_size, j0);
    aes_gcm_tag(&key, h, j0, aad, aad_size, ciphertext, ciphertext_size,
                computed);
    if (!aes256_tag_equal(computed, tag, sizeof(computed))) {
        return false;
    }
    aes_gcm_ctr(&key, j0, ciphertext, ciphertext_size, plaintext);
    return true;
}
