#ifndef KERNEL_VIRTIO_INPUT_H
#define KERNEL_VIRTIO_INPUT_H

#include <stdbool.h>
#include <stdint.h>

#define VIRTIO_INPUT_EV_SYN 0u
#define VIRTIO_INPUT_EV_KEY 1u
#define VIRTIO_INPUT_KEY_A  30u
#define VIRTIO_INPUT_CFG_EV_BITS 0x11u

struct virtio_input_event {
    uint16_t type;
    uint16_t code;
    uint32_t value;
} __attribute__((packed));

bool virtio_input_init(void);
uint32_t virtio_input_count(void);
uint64_t virtio_input_irq_count(void);
bool virtio_input_key_a_supported(uint32_t index);
bool virtio_input_poll(uint32_t index, struct virtio_input_event *event);

#endif /* KERNEL_VIRTIO_INPUT_H */
