#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/printf.h>
#include <kernel/string.h>
#include <kernel/symbols.h>

extern char __kernel_start[];
extern char __ksymtab_start[];
extern char __ksymtab_end[];

_Static_assert(sizeof(struct kernel_symbol) == 16,
               "runtime symbol records must be two 64-bit words");

static const struct kernel_symbol *symbol_table;
static size_t symbol_count;
static uint64_t symbols_bias;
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
    uint64_t link_base = 0;
    bool link_base_found = false;

    for (size_t i = 0; i < capacity; i++) {
        const struct kernel_symbol *entry = &symbol_table[i];

        if (entry->name == NULL) {
            if (i == 0 || !link_base_found) {
                return false;
            }
            /*
             * The generated table stores link-time addresses. A PIE kernel is
             * loaded at a different runtime base, so translate once here and
             * use the bias for every lookup.
             */
            symbols_bias = (uint64_t)(uintptr_t)__kernel_start - link_base;
            symbol_count = i;
            symbols_ready = true;
            return true;
        }
        if (i != 0 && entry->address < previous) {
            return false;
        }
        if (!link_base_found && strcmp(entry->name, "__kernel_start") == 0) {
            link_base = entry->address;
            link_base_found = true;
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

    if (address < symbols_bias) {
        return false;
    }

    uint64_t biased_address = address - symbols_bias;
    size_t low = 0;
    size_t high = symbol_count;

    while (low < high) {
        size_t middle = low + (high - low) / 2;

        if (symbol_table[middle].address <= biased_address) {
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
        *offset = biased_address - entry->address;
    }
    if (symbol_address != NULL) {
        *symbol_address = entry->address + symbols_bias;
    }
    return true;
}

bool symbols_find(const char *name, uint64_t *address)
{
    if (name == NULL || !symbols_ready) {
        return false;
    }
    for (size_t i = 0; i < symbol_count; i++) {
        if (strcmp(symbol_table[i].name, name) == 0) {
            if (address != NULL) {
                *address = symbol_table[i].address + symbols_bias;
            }
            return true;
        }
    }
    return false;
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
