#ifndef KERNEL_PIC_H
#define KERNEL_PIC_H

#include <stdint.h>

#define PIC1_COMMAND 0x20u
#define PIC1_DATA    0x21u
#define PIC2_COMMAND 0xA0u
#define PIC2_DATA    0xA1u

#define PIC_IRQ_BASE_MASTER 0x20u
#define PIC_IRQ_BASE_SLAVE  0x28u

void pic_init(void);
void pic_mask_all(void);
uint16_t pic_read_masks(void);

#endif /* KERNEL_PIC_H */
