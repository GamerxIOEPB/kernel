#ifndef KERNEL_DRIVER_H
#define KERNEL_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

bool driver_init(void);
void driver_report(void);
uint32_t driver_bound_count(void);

#endif /* KERNEL_DRIVER_H */
