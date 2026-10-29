#ifndef KERNEL_VIRTIO_NET_H
#define KERNEL_VIRTIO_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool virtio_net_init(void);
uint32_t virtio_net_count(void);
uint64_t virtio_net_irq_count(void);
const uint8_t *virtio_net_mac(uint32_t index);
bool virtio_net_send(uint32_t index, const void *frame, size_t length);
long virtio_net_receive(uint32_t index, void *buffer, size_t capacity,
                        uint32_t timeout_loops);

#endif /* KERNEL_VIRTIO_NET_H */
