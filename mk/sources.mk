# Source discovery, compiler/linker flags, and object/dependency lists.

USER_SOURCES := $(shell find $(USER_DIR) -type f \
    \( -name '*.c' -o -name '*.h' -o -name '*.asm' -o -name '*.lds' \
       -o -name 'Makefile' \) | sort) uapi/syscall.h uapi/trace.h \
    uapi/specprobe.h uapi/attest.h uapi/revocation.h uapi/fuzz.h
INITRAMFS_SOURCES := $(shell find $(INITRAMFS_STAGE) -type f | sort) \
    tools/make-initramfs.sh

COVERAGE_CFLAGS :=
COVERAGE_MODULE_DEBUG := -g0
ifeq ($(COVERAGE),1)
COVERAGE_CFLAGS := -fsanitize-coverage=trace-pc
COVERAGE_MODULE_DEBUG := -g
endif

CFLAGS := \
    -std=gnu17 -O2 -g \
    -ffreestanding -fstack-protector-all \
    -mstack-protector-guard=tls \
    -mstack-protector-guard-reg=fs \
    -mstack-protector-guard-offset=0x28 \
    -finstrument-functions \
    -fPIE \
    -fno-omit-frame-pointer -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fno-optimize-sibling-calls -fno-partial-inlining \
    -fcf-protection=branch \
    -mindirect-branch=thunk-extern -mindirect-branch-register \
    -mcmodel=small -mno-red-zone -mno-sse -mno-mmx -mno-80387 \
    -Wall -Wextra -Werror -Wformat=2 -Wmissing-prototypes \
    -Wstrict-prototypes -Wold-style-definition -Wvla -Wpointer-arith \
    -Wwrite-strings -Wshadow -Wundef \
    -I. -Iinclude -Ithird_party -Ithird_party/limine \
    -I$(BUILD_DIR)/generated \
    -DCONFIG_SELFTEST=$(SELFTEST) -DCONFIG_PANIC_TEST=$(PANIC_TEST) \
    -DCONFIG_CANARY_TEST=$(CANARY_TEST) -DCONFIG_COVERAGE=$(COVERAGE) \
    -DCONFIG_FUZZ=$(FUZZ) \
    $(COVERAGE_CFLAGS)

LDFLAGS_COMMON := \
    -m elf_x86_64 -nostdlib -static -pie \
    -z noexecstack -z max-page-size=0x1000 --build-id=none \
    -T kernel/linker.lds

LDFLAGS := $(LDFLAGS_COMMON) -Map $(BUILD_DIR)/kernel.map

ASMFLAGS := -f elf64 -g -F dwarf

BASE_C_SOURCES   := $(sort $(shell find kernel -type f -name '*.c' ! -path 'kernel/tests/*'))
BASE_ASM_SOURCES := $(sort $(shell find kernel -type f -name '*.asm' ! -path 'kernel/tests/*'))
ifeq ($(SELFTEST),1)
BASE_C_SOURCES += $(sort $(shell find kernel/tests -type f -name '*.c'))
BASE_ASM_SOURCES += $(sort $(shell find kernel/tests -type f -name '*.asm'))
endif

BASE_OBJECTS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(BASE_C_SOURCES)) \
                $(patsubst %.asm,$(BUILD_DIR)/%.o,$(BASE_ASM_SOURCES))

SYMBOLS_ASM   := $(BUILD_DIR)/generated/symbols.asm
SYMBOLS_OBJECT := $(BUILD_DIR)/generated/symbols.o
FUNCTIONS_ASM := $(BUILD_DIR)/generated/functions.asm
FUNCTIONS_OBJECT := $(BUILD_DIR)/generated/functions.o
SYMBOLS_STAGE := $(BUILD_DIR)/generated/kernel.pre-symbols.elf
OBJECTS       := $(BASE_OBJECTS) $(SYMBOLS_OBJECT) $(FUNCTIONS_OBJECT)
DEPS          := $(BASE_OBJECTS:.o=.d)
