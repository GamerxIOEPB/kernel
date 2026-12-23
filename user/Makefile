# Separate Stage 3 userland build. The kernel build invokes this Makefile and
# only consumes the resulting ELFs as Limine modules; no user object is linked
# into the kernel.

BUILD_DIR ?= ../build/user
CC        ?= gcc
LD        ?= ld
NASM      ?= nasm
COVERAGE  ?= 0
FUZZ      ?= 0

CFLAGS := \
    -std=gnu17 -O2 -g \
    -ffreestanding -fstack-protector-strong \
    -mstack-protector-guard=global \
    -mstack-protector-guard-symbol=__stack_chk_guard \
    -fno-pic -fno-pie \
    -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fno-optimize-sibling-calls -fcf-protection=none \
    -mno-red-zone -mno-sse -mno-mmx -mno-80387 \
    -Wall -Wextra -Werror -Wmissing-prototypes -Wstrict-prototypes \
    -Wold-style-definition -Wvla -Wpointer-arith -Wwrite-strings -Wshadow \
    -Wundef -DCONFIG_COVERAGE=$(COVERAGE) -DCONFIG_FUZZ=$(FUZZ) -I.. -Iinclude

LDFLAGS := \
    -m elf_x86_64 -nostdlib -static -no-pie \
    -z noexecstack --build-id=none -T user.lds

ASMFLAGS := -f elf64 -g -F dwarf

PROGRAMS    := init m6test m7test m11test m13test m14test m15test m16test m17test m20test m29test m30test m38test specprobe attestprobe revocationctl exectest sigtest threadtest mounttest perfprobe
ifeq ($(FUZZ),1)
PROGRAMS += fuzz
endif
COMMON_C    := start.c
ASM_SOURCES := entry.asm
COMMON_OBJECTS := $(BUILD_DIR)/start.o $(BUILD_DIR)/entry.o

.PHONY: all clean

all: $(addprefix $(BUILD_DIR)/,$(addsuffix .elf,$(PROGRAMS)))

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/%.o: %.asm
	@mkdir -p $(dir $@)
	$(NASM) $(ASMFLAGS) $< -o $@

$(BUILD_DIR)/%.elf: $(BUILD_DIR)/%.o $(COMMON_OBJECTS) user.lds
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) -o $@ $< $(COMMON_OBJECTS)
	@echo "built $@"

clean:
	rm -rf "$(BUILD_DIR)"

-include $(BUILD_DIR)/*.d
