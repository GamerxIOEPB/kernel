#ifndef KERNEL_SYMBOLS_H
#define KERNEL_SYMBOLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct kernel_symbol {
    uint64_t address;
    const char *name;
};

bool symbols_init(void);
size_t symbols_count(void);
bool symbols_lookup(uint64_t address, const char **name, uint64_t *offset,
                    uint64_t *symbol_address);
bool symbols_find(const char *name, uint64_t *address);
int symbols_format(uint64_t address, char *buffer, size_t size);

#endif /* KERNEL_SYMBOLS_H */
