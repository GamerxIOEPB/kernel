#ifndef KERNEL_NET_PBUF_H
#define KERNEL_NET_PBUF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Fixed-size packet buffers with a headroom area and reference counting.
 *
 * The network stack deliberately uses a bounded pool: receive paths must not
 * allocate from the general heap while a driver is draining a ring, and a
 * malformed-packet flood must not be able to grow kernel memory without a
 * limit. A buffer carries one linear packet. The headroom lets protocol layers
 * prepend Ethernet, IP, UDP, and TCP headers without copying the payload.
 */
#define NET_PBUF_SIZE 2048u
#define NET_PBUF_HEADROOM 160u
#define NET_PBUF_COUNT 64u

struct net_pbuf {
    bool used;
    uint16_t refs;
    uint16_t head;
    uint16_t len;
    uint8_t data[NET_PBUF_SIZE];
};

void net_pbuf_init(void);
struct net_pbuf *net_pbuf_alloc(void);
void net_pbuf_ref(struct net_pbuf *buffer);
void net_pbuf_unref(struct net_pbuf *buffer);
void *net_pbuf_data(struct net_pbuf *buffer);
const void *net_pbuf_const_data(const struct net_pbuf *buffer);
size_t net_pbuf_length(const struct net_pbuf *buffer);
size_t net_pbuf_headroom(const struct net_pbuf *buffer);
bool net_pbuf_reserve(struct net_pbuf *buffer, size_t length);
bool net_pbuf_put(struct net_pbuf *buffer, const void *data, size_t length);
bool net_pbuf_push(struct net_pbuf *buffer, const void *data, size_t length);
void *net_pbuf_pull(struct net_pbuf *buffer, size_t length);
uint32_t net_pbuf_allocated(void);
uint32_t net_pbuf_high_watermark(void);

#endif /* KERNEL_NET_PBUF_H */
