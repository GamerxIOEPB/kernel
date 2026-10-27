#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/console.h>
#include <kernel/printf.h>
#include <kernel/string.h>
#include <kernel/symbols.h>
#include <kernel/unwind.h>

#define UNWIND_MAX_FRAMES 24u

extern char kernel_stack_bottom[];
extern char kernel_stack_top[];

static bool stack_pointer_valid(uint64_t pointer)
{
    uint64_t bottom = (uint64_t)(uintptr_t)kernel_stack_bottom;
    uint64_t top = (uint64_t)(uintptr_t)kernel_stack_top;

    return pointer >= bottom && pointer + 16u <= top && (pointer & 7u) == 0;
}

size_t unwind_capture(uint64_t frame_pointer, uint64_t instruction_pointer,
                      struct stack_frame *frames, size_t capacity)
{
    size_t count = 0;

    if (frames == NULL || capacity == 0) {
        return 0;
    }

    if (instruction_pointer != 0 && count < capacity) {
        struct stack_frame *frame = &frames[count++];

        frame->address = instruction_pointer;
        frame->symbol = NULL;
        frame->symbol_address = 0;
        frame->offset = 0;
        symbols_lookup(instruction_pointer, &frame->symbol, &frame->offset,
                       &frame->symbol_address);
    }

    for (unsigned int depth = 0; depth < UNWIND_MAX_FRAMES && count < capacity; depth++) {
        if (!stack_pointer_valid(frame_pointer)) {
            break;
        }

        uint64_t next_frame = *(const uint64_t *)(uintptr_t)frame_pointer;
        uint64_t return_address = *(const uint64_t *)(uintptr_t)(frame_pointer + 8u);

        if (return_address == 0) {
            break;
        }

        struct stack_frame *frame = &frames[count++];
        frame->address = return_address;
        frame->symbol = NULL;
        frame->symbol_address = 0;
        frame->offset = 0;
        symbols_lookup(return_address, &frame->symbol, &frame->offset,
                       &frame->symbol_address);

        if (next_frame <= frame_pointer) {
            break;
        }
        frame_pointer = next_frame;
    }

    return count;
}

void unwind_print(uint64_t frame_pointer, uint64_t instruction_pointer,
                  const char *label)
{
    struct stack_frame frames[UNWIND_MAX_FRAMES];
    size_t count = unwind_capture(frame_pointer, instruction_pointer, frames,
                                  UNWIND_MAX_FRAMES);
    char buffer[256];

    if (label != NULL) {
        ksnprintf(buffer, sizeof(buffer), "[TRACE] %s\n", label);
        console_write(buffer, strlen(buffer));
    }

    if (count == 0) {
        const char *message = "[TRACE] stack trace unavailable\n";
        console_write(message, strlen(message));
        return;
    }

    for (size_t i = 0; i < count; i++) {
        if (frames[i].symbol != NULL) {
            ksnprintf(buffer, sizeof(buffer), "[TRACE] #%u 0x%llx %s+0x%llx\n",
                      (unsigned int)i,
                      (unsigned long long)frames[i].address,
                      frames[i].symbol,
                      (unsigned long long)frames[i].offset);
        } else {
            ksnprintf(buffer, sizeof(buffer), "[TRACE] #%u 0x%llx <unknown>\n",
                      (unsigned int)i,
                      (unsigned long long)frames[i].address);
        }
        console_write(buffer, strlen(buffer));
    }
}
