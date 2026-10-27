#ifndef KERNEL_UNWIND_H
#define KERNEL_UNWIND_H

#include <stddef.h>
#include <stdint.h>

struct stack_frame {
    uint64_t address;
    uint64_t symbol_address;
    const char *symbol;
    uint64_t offset;
};

size_t unwind_capture(uint64_t frame_pointer, uint64_t instruction_pointer,
                      struct stack_frame *frames, size_t capacity);
void unwind_print(uint64_t frame_pointer, uint64_t instruction_pointer,
                  const char *label);

#endif /* KERNEL_UNWIND_H */
