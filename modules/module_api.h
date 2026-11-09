#ifndef M12_MODULE_API_H
#define M12_MODULE_API_H

#include <stdint.h>

int kmod_init(void);
void kmod_exit(void);

uint64_t kmod_add(uint64_t left, uint64_t right);
uint64_t kmod_globals(void);
const char *kmod_greeting(void);
uint64_t kmod_init_ticks(void);
uint64_t kmod_init_syscalls(void);
uint64_t kmod_exit_called(void);
uint64_t kmod_alloc_roundtrip(void);

uint64_t kmod_stack_probe(uint64_t seed);
uint64_t kmod_stack_guard(void);
uint64_t kmod_canary_overflow(void);

#endif /* M12_MODULE_API_H */
