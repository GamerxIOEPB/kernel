# Freestanding x86-64 kernel build.
#
# Common targets:
#   make                 build the self-test kernel ELF
#   make iso             build the BIOS/UEFI hybrid ISO
#   make test            boot under BIOS and UEFI with QEMU TCG
#   make test-kvm        boot under BIOS and UEFI with QEMU KVM (if available)
#   make inspect         print ELF headers, program headers, and symbols
#   make clean           remove all generated artifacts
#
# SELFTEST=0 builds a kernel that reports diagnostics and idles instead of
# running the M0 self-tests and exiting QEMU.

.SUFFIXES:
.DELETE_ON_ERROR:
SHELL := /bin/bash

CC       ?= gcc
LD       ?= ld
NASM     ?= nasm
XORRISO  ?= xorriso
LIMINE   ?= limine
LIMINE_DIR ?= /usr/share/limine

SELFTEST ?= 1
KERNEL_BUILD_KIND := $(if $(filter 1,$(SELFTEST)),selftest,release)
BUILD_DIR := build/$(KERNEL_BUILD_KIND)
KERNEL    := $(BUILD_DIR)/kernel.elf
ISO       := $(BUILD_DIR)/kernel.iso

CFLAGS := \
    -std=gnu17 -O2 -g \
    -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
    -fno-omit-frame-pointer -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fcf-protection=none \
    -mcmodel=kernel -mno-red-zone -mno-sse -mno-mmx -mno-80387 \
    -Wall -Wextra -Werror -Wformat=2 -Wmissing-prototypes \
    -Wstrict-prototypes -Wold-style-definition -Wvla -Wpointer-arith \
    -Wwrite-strings -Wshadow -Wundef \
    -Iinclude -Ithird_party/limine \
    -DCONFIG_SELFTEST=$(SELFTEST)

LDFLAGS := \
    -m elf_x86_64 -nostdlib -static -no-pie \
    -z noexecstack -z max-page-size=0x1000 --build-id=none \
    -T kernel/linker.lds \
    -Map $(BUILD_DIR)/kernel.map

ASMFLAGS := -f elf64 -g -F dwarf

C_SOURCES   := $(sort $(shell find kernel -type f -name '*.c' ! -path 'kernel/tests/*'))
ASM_SOURCES := $(sort $(shell find kernel -type f -name '*.asm'))
ifeq ($(SELFTEST),1)
C_SOURCES += $(sort $(shell find kernel/tests -type f -name '*.c'))
endif
OBJECTS     := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SOURCES)) \
               $(patsubst %.asm,$(BUILD_DIR)/%.o,$(ASM_SOURCES))
DEPS        := $(OBJECTS:.o=.d)

.PHONY: all iso test test-bios test-uefi test-kvm inspect clean FORCE

all: $(KERNEL)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/%.o: %.asm
	@mkdir -p $(dir $@)
	$(NASM) $(ASMFLAGS) $< -o $@

# Build metadata must reflect the current link, not whenever this file last
# happened to be compiled. Rebuilding this one object is cheap and forces a
# relink so the boot banner and panic reports use the same timestamp.
$(BUILD_DIR)/kernel/build_info.o: kernel/build_info.c FORCE
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP \
	    -DKERNEL_BUILD_DATE='"$(shell date -u +%Y-%m-%dT%H:%M:%SZ)"' \
	    -c $< -o $@

$(KERNEL): $(OBJECTS) kernel/linker.lds
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)
	@echo "built $@"

iso: $(ISO)

$(ISO): $(KERNEL) limine.conf tools/make-iso.sh
	BUILD_DIR=$(BUILD_DIR) LIMINE=$(LIMINE) LIMINE_DIR=$(LIMINE_DIR) \
	    tools/make-iso.sh $(KERNEL) $@

test: test-bios test-uefi

test-bios: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) tools/test-qemu.sh bios tcg

test-uefi: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) tools/test-qemu.sh uefi tcg

test-kvm: test-bios-kvm test-uefi-kvm

test-bios-kvm: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) tools/test-qemu.sh bios kvm

test-uefi-kvm: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) tools/test-qemu.sh uefi kvm

inspect: $(KERNEL)
	@echo "== ELF header =="
	readelf -h $(KERNEL)
	@echo "== Program headers =="
	readelf -lW $(KERNEL)
	@echo "== Limine request section =="
	readelf -x .limine_requests $(KERNEL)
	@echo "== Kernel symbols =="
	nm -n $(KERNEL) | grep -E '__kernel_(start|end)|kernel_stack_top|_start|kmain'
	@echo "== Size =="
	size $(KERNEL)

clean:
	rm -rf build

FORCE:

-include $(DEPS)
