#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/printf.h>
#include <kernel/symbols.h>

extern char __ksymtab_start[];
extern char __ksymtab_end[];

_Static_assert(sizeof(struct kernel_symbol) == 16,
               "runtime symbol records must be two 64-bit words");

static const struct kernel_symbol *symbol_table;
static size_t symbol_count;
static bool symbols_ready;

bool symbols_init(void)
{
    uintptr_t start = (uintptr_t)__ksymtab_start;
    uintptr_t end = (uintptr_t)__ksymtab_end;

    symbols_ready = false;
    symbol_table = (const struct kernel_symbol *)start;
    symbol_count = 0;

    if (end <= start) {
        return false;
    }

    size_t capacity = (size_t)((end - start) / sizeof(struct kernel_symbol));
    uint64_t previous = 0;

    for (size_t i = 0; i < capacity; i++) {
        const struct kernel_symbol *entry = &symbol_table[i];

        if (entry->address == 0) {
            if (i == 0) {
                return false;
            }
            symbol_count = i;
            symbols_ready = true;
            return true;
        }
        if (entry->name == NULL) {
            return false;
        }
        if (i != 0 && entry->address < previous) {
            return false;
        }
        previous = entry->address;
    }

    return false;
}

size_t symbols_count(void)
{
    return symbol_count;
}

bool symbols_lookup(uint64_t address, const char **name, uint64_t *offset,
                    uint64_t *symbol_address)
{
    if (!symbols_ready || symbol_count == 0) {
        return false;
    }

    size_t low = 0;
    size_t high = symbol_count;

    while (low < high) {
        size_t middle = low + (high - low) / 2;

        if (symbol_table[middle].address <= address) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }

    if (low == 0) {
        return false;
    }

    const struct kernel_symbol *entry = &symbol_table[low - 1];
    if (name != NULL) {
        *name = entry->name;
    }
    if (offset != NULL) {
        *offset = address - entry->address;
    }
    if (symbol_address != NULL) {
        *symbol_address = entry->address;
    }
    return true;
}

int symbols_format(uint64_t address, char *buffer, size_t size)
{
    const char *name = NULL;
    uint64_t offset = 0;

    if (buffer == NULL || size == 0) {
        return 0;
    }

    if (!symbols_lookup(address, &name, &offset, NULL)) {
        return ksnprintf(buffer, size, "0x%llx", (unsigned long long)address);
    }

    if (offset == 0) {
        return ksnprintf(buffer, size, "%s", name);
    }

    return ksnprintf(buffer, size, "%s+0x%llx", name,
                     (unsigned long long)offset);
}
