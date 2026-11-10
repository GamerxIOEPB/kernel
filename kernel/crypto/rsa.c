#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/rsa.h>
#include <kernel/string.h>

/*
 * The verifier uses little-endian 64-bit limbs with simple shift/add modular
 * arithmetic. The public exponent is 65537, so verification costs seventeen
 * 2048-bit multiplications. The bit-serial multiply is deliberately simple:
 * module verification runs at load time, not in an interrupt handler, and this
 * avoids carrying a large Montgomery/division implementation in the kernel.
 */

static const uint8_t pkcs1_sha256_prefix[19] = {
    0x30u, 0x31u, 0x30u, 0x0du, 0x06u, 0x09u, 0x60u, 0x86u,
    0x48u, 0x01u, 0x65u, 0x03u, 0x04u, 0x02u, 0x01u, 0x05u,
    0x00u, 0x04u, 0x20u,
};

static void rsa_from_bytes(uint64_t value[RSA2048_LIMBS],
                           const uint8_t bytes[RSA2048_BYTES])
{
    for (uint32_t i = 0; i < RSA2048_LIMBS; i++) {
        uint64_t limb = 0;

        for (uint32_t j = 0; j < 8u; j++) {
            limb |= (uint64_t)bytes[RSA2048_BYTES - 1u - i * 8u - j] <<
                    (j * 8u);
        }
        value[i] = limb;
    }
}

static void rsa_to_bytes(uint8_t bytes[RSA2048_BYTES],
                         const uint64_t value[RSA2048_LIMBS])
{
    for (uint32_t i = 0; i < RSA2048_LIMBS; i++) {
        for (uint32_t j = 0; j < 8u; j++) {
            bytes[RSA2048_BYTES - 1u - i * 8u - j] =
                (uint8_t)(value[i] >> (j * 8u));
        }
    }
}

static int rsa_compare(const uint64_t left[RSA2048_LIMBS],
                       const uint64_t right[RSA2048_LIMBS])
{
    for (uint32_t i = RSA2048_LIMBS; i > 0; i--) {
        if (left[i - 1u] < right[i - 1u]) {
            return -1;
        }
        if (left[i - 1u] > right[i - 1u]) {
            return 1;
        }
    }
    return 0;
}

static void rsa_subtract(uint64_t left[RSA2048_LIMBS],
                         const uint64_t right[RSA2048_LIMBS])
{
    uint64_t borrow = 0;

    for (uint32_t i = 0; i < RSA2048_LIMBS; i++) {
        __uint128_t difference = (__uint128_t)left[i] - right[i] - borrow;

        left[i] = (uint64_t)difference;
        borrow = (uint64_t)(difference >> 64) & 1u;
    }
}

static void rsa_double(uint64_t value[RSA2048_LIMBS],
                       const uint64_t modulus[RSA2048_LIMBS])
{
    uint64_t carry = 0;

    for (uint32_t i = 0; i < RSA2048_LIMBS; i++) {
        uint64_t next = value[i] >> 63;

        value[i] = (value[i] << 1) | carry;
        carry = next;
    }
    if (carry != 0 || rsa_compare(value, modulus) >= 0) {
        rsa_subtract(value, modulus);
    }
}

static void rsa_add(uint64_t value[RSA2048_LIMBS],
                    const uint64_t addend[RSA2048_LIMBS],
                    const uint64_t modulus[RSA2048_LIMBS])
{
    uint64_t carry = 0;

    for (uint32_t i = 0; i < RSA2048_LIMBS; i++) {
        __uint128_t sum = (__uint128_t)value[i] + addend[i] + carry;

        value[i] = (uint64_t)sum;
        carry = (uint64_t)(sum >> 64);
    }
    if (carry != 0 || rsa_compare(value, modulus) >= 0) {
        rsa_subtract(value, modulus);
    }
}

static void rsa_multiply(uint64_t result[RSA2048_LIMBS],
                         const uint64_t left[RSA2048_LIMBS],
                         const uint64_t right[RSA2048_LIMBS],
                         const uint64_t modulus[RSA2048_LIMBS])
{
    uint64_t accumulator[RSA2048_LIMBS];

    memset(accumulator, 0, sizeof(accumulator));
    for (int bit = (int)(RSA2048_LIMBS * 64u) - 1; bit >= 0; bit--) {
        rsa_double(accumulator, modulus);
        if (((right[(uint32_t)bit / 64u] >> ((uint32_t)bit % 64u)) & 1u) !=
            0) {
            rsa_add(accumulator, left, modulus);
        }
    }
    memcpy(result, accumulator, sizeof(accumulator));
}

static void rsa_exponentiate(uint64_t result[RSA2048_LIMBS],
                             const uint64_t base[RSA2048_LIMBS],
                             uint32_t exponent,
                             const uint64_t modulus[RSA2048_LIMBS])
{
    uint64_t power[RSA2048_LIMBS];

    memcpy(power, base, sizeof(power));
    memset(result, 0, RSA2048_LIMBS * sizeof(uint64_t));
    result[0] = 1u;

    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            rsa_multiply(result, result, power, modulus);
        }
        exponent >>= 1;
        if (exponent != 0) {
            rsa_multiply(power, power, power, modulus);
        }
    }
}

bool rsa2048_public_op(const struct rsa2048_public_key *key,
                       const uint8_t signature[RSA2048_BYTES],
                       uint8_t output[RSA2048_BYTES])
{
    uint64_t modulus[RSA2048_LIMBS];
    uint64_t input[RSA2048_LIMBS];
    uint64_t result[RSA2048_LIMBS];

    if (key == NULL || key->modulus == NULL || key->exponent == 0 ||
        signature == NULL || output == NULL) {
        return false;
    }
    rsa_from_bytes(modulus, key->modulus);
    rsa_from_bytes(input, signature);
    if (modulus[0] == 0 || rsa_compare(input, modulus) >= 0) {
        return false;
    }
    rsa_exponentiate(result, input, key->exponent, modulus);
    rsa_to_bytes(output, result);
    return true;
}

bool rsa2048_verify_pkcs1_sha256(const struct rsa2048_public_key *key,
                                 const uint8_t digest[32],
                                 const uint8_t signature[RSA2048_BYTES])
{
    uint8_t recovered[RSA2048_BYTES];
    uint8_t expected[RSA2048_BYTES];
    uint32_t payload = (uint32_t)sizeof(pkcs1_sha256_prefix) + 32u;
    uint32_t padding = RSA2048_BYTES - payload - 3u;
    uint8_t difference = 0;

    if (digest == NULL || signature == NULL || padding < 8u) {
        return false;
    }
    if (!rsa2048_public_op(key, signature, recovered)) {
        return false;
    }

    expected[0] = 0x00u;
    expected[1] = 0x01u;
    memset(&expected[2], 0xff, padding);
    expected[2u + padding] = 0x00u;
    memcpy(&expected[3u + padding], pkcs1_sha256_prefix,
           sizeof(pkcs1_sha256_prefix));
    memcpy(&expected[3u + padding + sizeof(pkcs1_sha256_prefix)], digest, 32u);

    for (uint32_t i = 0; i < RSA2048_BYTES; i++) {
        difference |= (uint8_t)(recovered[i] ^ expected[i]);
    }
    return difference == 0;
}
