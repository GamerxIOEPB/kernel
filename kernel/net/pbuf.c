#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/net_pbuf.h>
#include <kernel/string.h>

static struct net_pbuf pool[NET_PBUF_COUNT];
static uint32_t allocated;
static uint32_t high_watermark;

void net_pbuf_init(void)
{
    memset(pool, 0, sizeof(pool));
    allocated = 0;
    high_watermark = 0;
}

struct net_pbuf *net_pbuf_alloc(void)
{
    for (uint32_t i = 0; i < NET_PBUF_COUNT; i++) {
        struct net_pbuf *buffer = &pool[i];

        if (buffer->used) {
            continue;
        }
        memset(buffer, 0, sizeof(*buffer));
        buffer->used = true;
        buffer->refs = 1;
        buffer->head = NET_PBUF_HEADROOM;
        buffer->len = 0;
        allocated++;
        if (allocated > high_watermark) {
            high_watermark = allocated;
        }
        return buffer;
    }
    return NULL;
}

void net_pbuf_ref(struct net_pbuf *buffer)
{
    if (buffer != NULL && buffer->used && buffer->refs < UINT16_MAX) {
        buffer->refs++;
    }
}

void net_pbuf_unref(struct net_pbuf *buffer)
{
    if (buffer == NULL || !buffer->used) {
        return;
    }
    if (buffer->refs > 1u) {
        buffer->refs--;
        return;
    }
    memset(buffer, 0, sizeof(*buffer));
    if (allocated > 0) {
        allocated--;
    }
}

void *net_pbuf_data(struct net_pbuf *buffer)
{
    if (buffer == NULL || !buffer->used) {
        return NULL;
    }
    return &buffer->data[buffer->head];
}

const void *net_pbuf_const_data(const struct net_pbuf *buffer)
{
    if (buffer == NULL || !buffer->used) {
        return NULL;
    }
    return &buffer->data[buffer->head];
}

size_t net_pbuf_length(const struct net_pbuf *buffer)
{
    return buffer != NULL && buffer->used ? buffer->len : 0;
}

size_t net_pbuf_headroom(const struct net_pbuf *buffer)
{
    return buffer != NULL && buffer->used ? buffer->head : 0;
}

bool net_pbuf_reserve(struct net_pbuf *buffer, size_t length)
{
    if (buffer == NULL || !buffer->used || length > buffer->head) {
        return false;
    }
    buffer->head = (uint16_t)(buffer->head - length);
    return true;
}

bool net_pbuf_put(struct net_pbuf *buffer, const void *data, size_t length)
{
    if (buffer == NULL || !buffer->used || data == NULL ||
        length > NET_PBUF_SIZE - buffer->head - buffer->len) {
        return false;
    }
    memcpy(&buffer->data[buffer->head + buffer->len], data, length);
    buffer->len = (uint16_t)(buffer->len + length);
    return true;
}

bool net_pbuf_push(struct net_pbuf *buffer, const void *data, size_t length)
{
    if (buffer == NULL || !buffer->used || data == NULL ||
        length > buffer->head) {
        return false;
    }
    buffer->head = (uint16_t)(buffer->head - length);
    memcpy(&buffer->data[buffer->head], data, length);
    buffer->len = (uint16_t)(buffer->len + length);
    return true;
}

void *net_pbuf_pull(struct net_pbuf *buffer, size_t length)
{
    void *data;

    if (buffer == NULL || !buffer->used || length > buffer->len) {
        return NULL;
    }
    data = &buffer->data[buffer->head];
    buffer->head = (uint16_t)(buffer->head + length);
    buffer->len = (uint16_t)(buffer->len - length);
    return data;
}

uint32_t net_pbuf_allocated(void)
{
    return allocated;
}

uint32_t net_pbuf_high_watermark(void)
{
    return high_watermark;
}
