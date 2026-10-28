# Separate Stage 3 userland build. The kernel build invokes this Makefile and
# only consumes the resulting ELF as a Limine module; no user object is linked
# into the kernel.

BUILD_DIR ?= ../build/user
CC        ?= gcc
LD        ?= ld
NASM      ?= nasm

CFLAGS := \
    -std=gnu17 -O2 -g \
    -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
    -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fno-optimize-sibling-calls -fcf-protection=none \
    -mno-red-zone -mno-sse -mno-mmx -mno-80387 \
    -Wall -Wextra -Werror -Wmissing-prototypes -Wstrict-prototypes \
    -Wold-style-definition -Wvla -Wpointer-arith -Wwrite-strings -Wshadow \
    -Wundef -I.. -Iinclude

LDFLAGS := \
    -m elf_x86_64 -nostdlib -static -no-pie \
    -z noexecstack --build-id=none -T user.lds

ASMFLAGS := -f elf64 -g -F dwarf

C_SOURCES   := init.c start.c
ASM_SOURCES := entry.asm
C_OBJECTS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SOURCES))
ASM_OBJECTS := $(patsubst %.asm,$(BUILD_DIR)/%.o,$(ASM_SOURCES))
OBJECTS     := $(C_OBJECTS) $(ASM_OBJECTS)
ELF         := $(BUILD_DIR)/init.elf

.PHONY: all clean

all: $(ELF)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/%.o: %.asm
	@mkdir -p $(dir $@)
	$(NASM) $(ASMFLAGS) $< -o $@

$(ELF): $(OBJECTS) user.lds
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)
	@echo "built $@"

clean:
	rm -rf "$(BUILD_DIR)"

-include $(C_OBJECTS:.o=.d)
