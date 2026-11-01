#ifndef KERNEL_E1000_H
#define KERNEL_E1000_H

#include <stdbool.h>
#include <stdint.h>

bool e1000_init(void);
uint32_t e1000_device_count(void);
uint32_t e1000_irq_count(void);

#endif /* KERNEL_E1000_H */
