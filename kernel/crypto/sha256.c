#include <stddef.h>
#include <stdint.h>

#include <kernel/sha256.h>
#include <kernel/string.h>

static const uint32_t sha256_round_constants[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

static uint32_t sha256_rotate_right(uint32_t value, uint32_t count)
{
    return (value >> count) | (value << (32u - count));
}

static void sha256_transform(struct sha256_context *context,
                             const uint8_t block[SHA256_BLOCK_SIZE])
{
    uint32_t words[64];
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;
    uint32_t e;
    uint32_t f;
    uint32_t g;
    uint32_t h;

    for (uint32_t i = 0; i < 16u; i++) {
        words[i] = ((uint32_t)block[i * 4u] << 24) |
                   ((uint32_t)block[i * 4u + 1u] << 16) |
                   ((uint32_t)block[i * 4u + 2u] << 8) |
                   (uint32_t)block[i * 4u + 3u];
    }
    for (uint32_t i = 16u; i < 64u; i++) {
        uint32_t s0 = sha256_rotate_right(words[i - 15u], 7u) ^
                      sha256_rotate_right(words[i - 15u], 18u) ^
                      (words[i - 15u] >> 3);
        uint32_t s1 = sha256_rotate_right(words[i - 2u], 17u) ^
                      sha256_rotate_right(words[i - 2u], 19u) ^
                      (words[i - 2u] >> 10);
        words[i] = words[i - 16u] + s0 + words[i - 7u] + s1;
    }

    a = context->state[0];
    b = context->state[1];
    c = context->state[2];
    d = context->state[3];
    e = context->state[4];
    f = context->state[5];
    g = context->state[6];
    h = context->state[7];

    for (uint32_t i = 0; i < 64u; i++) {
        uint32_t s1 = sha256_rotate_right(e, 6u) ^
                      sha256_rotate_right(e, 11u) ^
                      sha256_rotate_right(e, 25u);
        uint32_t choose = (e & f) ^ (~e & g);
        uint32_t temporary1 = h + s1 + choose + sha256_round_constants[i] +
                              words[i];
        uint32_t s0 = sha256_rotate_right(a, 2u) ^
                      sha256_rotate_right(a, 13u) ^
                      sha256_rotate_right(a, 22u);
        uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temporary2 = s0 + majority;

        h = g;
        g = f;
        f = e;
        e = d + temporary1;
        d = c;
        c = b;
        b = a;
        a = temporary1 + temporary2;
    }

    context->state[0] += a;
    context->state[1] += b;
    context->state[2] += c;
    context->state[3] += d;
    context->state[4] += e;
    context->state[5] += f;
    context->state[6] += g;
    context->state[7] += h;
}

void sha256_init(struct sha256_context *context)
{
    context->state[0] = 0x6a09e667u;
    context->state[1] = 0xbb67ae85u;
    context->state[2] = 0x3c6ef372u;
    context->state[3] = 0xa54ff53au;
    context->state[4] = 0x510e527fu;
    context->state[5] = 0x9b05688cu;
    context->state[6] = 0x1f83d9abu;
    context->state[7] = 0x5be0cd19u;
    context->length = 0;
    context->used = 0;
}

void sha256_update(struct sha256_context *context, const void *data,
                   size_t size)
{
    const uint8_t *bytes = (const uint8_t *)data;

    context->length += (uint64_t)size;

    while (size > 0) {
        size_t available = SHA256_BLOCK_SIZE - context->used;
        size_t take = size < available ? size : available;

        memcpy(&context->block[context->used], bytes, take);
        context->used += take;
        bytes += take;
        size -= take;

        if (context->used == SHA256_BLOCK_SIZE) {
            sha256_transform(context, context->block);
            context->used = 0;
        }
    }
}

void sha256_final(struct sha256_context *context,
                  uint8_t digest[SHA256_DIGEST_SIZE])
{
    uint64_t bit_length = context->length * 8u;

    context->block[context->used++] = 0x80u;
    if (context->used > 56u) {
        memset(&context->block[context->used], 0,
               SHA256_BLOCK_SIZE - context->used);
        sha256_transform(context, context->block);
        context->used = 0;
    }
    memset(&context->block[context->used], 0, 56u - context->used);
    for (uint32_t i = 0; i < 8u; i++) {
        context->block[56u + i] =
            (uint8_t)(bit_length >> (56u - i * 8u));
    }
    sha256_transform(context, context->block);

    for (uint32_t i = 0; i < 8u; i++) {
        digest[i * 4u] = (uint8_t)(context->state[i] >> 24);
        digest[i * 4u + 1u] = (uint8_t)(context->state[i] >> 16);
        digest[i * 4u + 2u] = (uint8_t)(context->state[i] >> 8);
        digest[i * 4u + 3u] = (uint8_t)context->state[i];
    }
}

void sha256_hash(const void *data, size_t size,
                 uint8_t digest[SHA256_DIGEST_SIZE])
{
    struct sha256_context context;

    sha256_init(&context);
    sha256_update(&context, data, size);
    sha256_final(&context, digest);
}
