# Freestanding x86-64 kernel build.
#
# Common targets:
#   make                 build the self-test kernel ELF
#   make iso             build the BIOS/UEFI hybrid ISO
#   make secureboot-iso  build the M34 Secure Boot test ISO
#   make require-iso     build a secureboot=require fail-closed test ISO
#   make tpm-require-iso build a tpm=require fail-closed test ISO
#   make keyseal-require-iso build a keyseal=require fail-closed test ISO
#   make keyseal-pcr-iso build a PCR-mismatch keyseal test ISO
#   make microcode-require-iso build a microcode=require fail-closed test ISO
#   make test            boot under BIOS and UEFI with QEMU TCG
#   make test-kvm        boot under BIOS and UEFI with QEMU KVM (if available)
#   make test-panic      build and boot the deliberate page-fault panic test
#   FUZZ=1 make iso      build the M53 coverage-guided fuzz self-test image
#   make inspect         print ELF headers, program headers, and symbols
#   make clean           remove all generated artifacts
#
# SELFTEST=0 builds a kernel that reports diagnostics and idles instead of
# running the self-tests and exiting QEMU.

.SUFFIXES:
.DELETE_ON_ERROR:
SHELL := /bin/bash

CC       ?= gcc
LD       ?= ld
NASM     ?= nasm
NM       ?= nm
XORRISO  ?= xorriso
LIMINE   ?= limine
PYTHON   ?= python3
LIMINE_DIR ?= /usr/share/limine
LIMINE_CONF ?= limine.conf
MODULE_SIGN_KEY ?= certs/m25-test-key.json
M31_MODULE_SIGN_KEY ?= certs/m31-test-key.json
MODULE_SIGNER ?= tools/sign-module.py

SELFTEST ?= 1
PANIC_TEST ?= 0
CANARY_TEST ?= 0
COVERAGE ?= 0
FUZZ ?= 0
ifeq ($(FUZZ),1)
# The fuzz image needs the release-only driver plus the M52 collector.
SELFTEST := 1
COVERAGE := 1
endif
ifeq ($(PANIC_TEST),1)
ifeq ($(CANARY_TEST),2)
KERNEL_BUILD_KIND := canary-module-test
else ifeq ($(CANARY_TEST),1)
KERNEL_BUILD_KIND := canary-test
else
KERNEL_BUILD_KIND := panic-test
endif
else ifeq ($(FUZZ),1)
KERNEL_BUILD_KIND := fuzz
else ifeq ($(COVERAGE),1)
KERNEL_BUILD_KIND := coverage
else
KERNEL_BUILD_KIND := $(if $(filter 1,$(SELFTEST)),selftest,release)
endif
BUILD_DIR ?= build/$(KERNEL_BUILD_KIND)
KERNEL    := $(BUILD_DIR)/kernel.elf
ISO       := $(BUILD_DIR)/kernel.iso
SECUREBOOT_ISO := $(BUILD_DIR)/kernel-secureboot.iso
REQUIRE_ISO := $(BUILD_DIR)/kernel-require.iso
TPM_REQUIRE_ISO := $(BUILD_DIR)/kernel-tpm-require.iso
KEYSEAL_REQUIRE_ISO := $(BUILD_DIR)/kernel-keyseal-require.iso
KEYSEAL_PCR_ISO := $(BUILD_DIR)/kernel-keyseal-pcr.iso
KEYSEAL_PCR_REQUIRE_ISO := $(BUILD_DIR)/kernel-keyseal-pcr-require.iso
REVOCATION_SEED_ISO := $(BUILD_DIR)/kernel-revocation-seed.iso
MICROCODE_REQUIRE_ISO := $(BUILD_DIR)/kernel-microcode-require.iso
USER_DIR  := user
USER_BUILD_DIR := $(BUILD_DIR)/user
USER_ELF  := $(USER_BUILD_DIR)/init.elf
USER_M6_ELF := $(USER_BUILD_DIR)/m6test.elf
USER_M7_ELF := $(USER_BUILD_DIR)/m7test.elf
USER_M11_ELF := $(USER_BUILD_DIR)/m11test.elf
USER_M13_ELF := $(USER_BUILD_DIR)/m13test.elf
USER_M14_ELF := $(USER_BUILD_DIR)/m14test.elf
USER_M15_ELF := $(USER_BUILD_DIR)/m15test.elf
USER_M16_ELF := $(USER_BUILD_DIR)/m16test.elf
USER_M17_ELF := $(USER_BUILD_DIR)/m17test.elf
USER_M20_ELF := $(USER_BUILD_DIR)/m20test.elf
USER_M29_ELF := $(USER_BUILD_DIR)/m29test.elf
USER_M30_ELF := $(USER_BUILD_DIR)/m30test.elf
USER_M38_ELF := $(USER_BUILD_DIR)/m38test.elf
USER_M41_ELF := $(USER_BUILD_DIR)/specprobe.elf
USER_M44_ELF := $(USER_BUILD_DIR)/attestprobe.elf
USER_M45_ELF := $(USER_BUILD_DIR)/revocationctl.elf
USER_M47_ELF := $(USER_BUILD_DIR)/exectest.elf
USER_M48_ELF := $(USER_BUILD_DIR)/sigtest.elf
USER_M49_ELF := $(USER_BUILD_DIR)/threadtest.elf
USER_M50_ELF := $(USER_BUILD_DIR)/mounttest.elf
USER_M54_ELF := $(USER_BUILD_DIR)/perfprobe.elf
USER_FUZZ_ELF := $(USER_BUILD_DIR)/fuzz.elf
FUZZ_CORPUS := $(BUILD_DIR)/fuzz-corpus.bin
FUZZ_USER_TARGET := $(if $(filter 1,$(FUZZ)),$(USER_FUZZ_ELF))
MODULE_DIR := modules
MODULE_BUILD_DIR := $(BUILD_DIR)/modules
MODULE_SOURCES := $(sort $(filter-out $(MODULE_DIR)/m31sample.c $(MODULE_DIR)/m36sample.c $(MODULE_DIR)/m45sample.c,$(wildcard $(MODULE_DIR)/*.c)))
MODULE_OBJECTS := $(patsubst $(MODULE_DIR)/%.c,$(MODULE_BUILD_DIR)/%.o,$(MODULE_SOURCES))
MODULE_ELVES := $(patsubst $(MODULE_DIR)/%.c,$(MODULE_BUILD_DIR)/%.elf,$(MODULE_SOURCES))
M31_MODULE_OBJECT := $(MODULE_BUILD_DIR)/m31sample.o
M31_MODULE := $(MODULE_BUILD_DIR)/m31sample.elf
M36_MODULE_OBJECT := $(MODULE_BUILD_DIR)/m36sample.o
M36_MODULE := $(MODULE_BUILD_DIR)/m36sample.elf
M36_CERT_TOOL := tools/make-key-certs.py
M36_LEAF_KEY := $(BUILD_DIR)/generated/m36-leaf-key.json
M36_SHORT_KEY := $(BUILD_DIR)/generated/m36-short-key.json
M36_GRANDCHILD_KEY := $(BUILD_DIR)/generated/m36-grandchild-key.json
M36_KEY_STAMP := $(BUILD_DIR)/generated/m36-keys.stamp
M36_CERT_HEADER := $(BUILD_DIR)/generated/m36_certificates.h
M45_REVOCATION_TOOL := tools/make-revocation-fixtures.py
M45_REVOCATION_KEY := $(BUILD_DIR)/generated/m45-revocation-key.json
M45_MODULE_A_KEY := $(BUILD_DIR)/generated/m45-module-a-key.json
M45_MODULE_B_KEY := $(BUILD_DIR)/generated/m45-module-b-key.json
M45_ALTERNATE_KEY := $(BUILD_DIR)/generated/m45-alternate-key.json
M45_KEY_STAMP := $(BUILD_DIR)/generated/m45-keys.stamp
M45_PUBLIC_KEY_HEADER := $(BUILD_DIR)/generated/m45_revocation_key.h
M45_FIXTURE_HEADER := $(BUILD_DIR)/generated/m45_revocation_fixtures.h
M45_RELEASE_BUNDLE := $(BUILD_DIR)/generated/revocations.bundle
M45_MODULE_OBJECT := $(MODULE_BUILD_DIR)/m45sample.o
M45_MODULE := $(MODULE_BUILD_DIR)/m45sample.elf
PROD_SB ?= 0
SECUREBOOT_KEY_DIR ?= build/prod-keys
SECUREBOOT_ANCHOR_TOOL := tools/make-secureboot-anchor.py
SECUREBOOT_ANCHOR_HEADER := $(BUILD_DIR)/generated/secureboot_anchor.h
SECUREBOOT_TEST_DIR := $(BUILD_DIR)/secureboot/keys
SECUREBOOT_TEST_KEY := $(SECUREBOOT_TEST_DIR)/key.pem
SECUREBOOT_TEST_CERT := $(SECUREBOOT_TEST_DIR)/cert.pem
SECUREBOOT_TEST_STAMP := $(SECUREBOOT_TEST_DIR)/.stamp
SECUREBOOT_CHAIN_TOOL := tools/sign-boot-chain.sh
PROD_SECUREBOOT_ISO := $(BUILD_DIR)/kernel-prod-secureboot.iso
PROD_RELEASE_ISO := $(BUILD_DIR)/kernel-prod-release.iso
PROD_ROTATION_ISO := $(BUILD_DIR)/kernel-prod-rotation.iso
PROD_OLD_REJECT_ISO := $(BUILD_DIR)/kernel-prod-old-reject.iso
PROD_REJECT_ISO := $(BUILD_DIR)/kernel-prod-reject.iso
ifeq ($(PROD_SB),1)
SECUREBOOT_ANCHOR_KIND := production
SECUREBOOT_ANCHOR_CERT ?= $(SECUREBOOT_KEY_DIR)/release.crt
SECUREBOOT_SIGN_KEY ?= $(SECUREBOOT_KEY_DIR)/release.key
SECUREBOOT_SIGN_CERT ?= $(SECUREBOOT_KEY_DIR)/release.crt
SECUREBOOT_BOOTSTRAP_KEY ?= $(SECUREBOOT_SIGN_KEY)
SECUREBOOT_BOOTSTRAP_CERT ?= $(SECUREBOOT_SIGN_CERT)
SECUREBOOT_PK_KEY ?= $(SECUREBOOT_KEY_DIR)/root.key
SECUREBOOT_PK_CERT ?= $(SECUREBOOT_KEY_DIR)/root.crt
SECUREBOOT_KEK_KEY ?= $(SECUREBOOT_KEY_DIR)/intermediate.key
SECUREBOOT_KEK_CERT ?= $(SECUREBOOT_KEY_DIR)/intermediate.crt
SECUREBOOT_CHAIN_DIR ?= $(BUILD_DIR)/prod-chain
# The Limine module fixtures keep their independent M25 key id 1; the UEFI
# release hierarchy never replaces the KMODSIG1 trust path.
SECUREBOOT_MODULE_KEY ?= $(MODULE_SIGN_KEY)
else
SECUREBOOT_ANCHOR_KIND := test
SECUREBOOT_ANCHOR_CERT := $(SECUREBOOT_TEST_CERT)
SECUREBOOT_SIGN_KEY := $(SECUREBOOT_TEST_KEY)
SECUREBOOT_SIGN_CERT := $(SECUREBOOT_TEST_CERT)
SECUREBOOT_BOOTSTRAP_KEY := $(SECUREBOOT_TEST_KEY)
SECUREBOOT_BOOTSTRAP_CERT := $(SECUREBOOT_TEST_CERT)
SECUREBOOT_PK_KEY := $(SECUREBOOT_TEST_KEY)
SECUREBOOT_PK_CERT := $(SECUREBOOT_TEST_CERT)
SECUREBOOT_KEK_KEY := $(SECUREBOOT_TEST_KEY)
SECUREBOOT_KEK_CERT := $(SECUREBOOT_TEST_CERT)
SECUREBOOT_CHAIN_DIR :=
SECUREBOOT_MODULE_KEY :=
endif
SECUREBOOT_DB_CERTS ?= $(SECUREBOOT_SIGN_CERT)
SECUREBOOT_EXTRA_CMDLINE ?=
SECUREBOOT_ROTATION_OLD_CERT ?=
SECUREBOOT_ANCHOR_STAMP := $(BUILD_DIR)/generated/.secureboot-anchor-$(SECUREBOOT_ANCHOR_KIND)
SECUREBOOT_IMAGE_ENV = BUILD_DIR=$(BUILD_DIR) \
    SECUREBOOT_ANCHOR_KIND=$(SECUREBOOT_ANCHOR_KIND) \
    SECUREBOOT_KEY_DIR=$(SECUREBOOT_KEY_DIR) \
    SECUREBOOT_CHAIN_DIR=$(SECUREBOOT_CHAIN_DIR) \
    SECUREBOOT_SIGN_KEY=$(SECUREBOOT_SIGN_KEY) \
    SECUREBOOT_SIGN_CERT=$(SECUREBOOT_SIGN_CERT) \
    SECUREBOOT_BOOTSTRAP_KEY=$(SECUREBOOT_BOOTSTRAP_KEY) \
    SECUREBOOT_BOOTSTRAP_CERT=$(SECUREBOOT_BOOTSTRAP_CERT) \
    SECUREBOOT_PK_KEY=$(SECUREBOOT_PK_KEY) \
    SECUREBOOT_PK_CERT=$(SECUREBOOT_PK_CERT) \
    SECUREBOOT_KEK_KEY=$(SECUREBOOT_KEK_KEY) \
    SECUREBOOT_KEK_CERT=$(SECUREBOOT_KEK_CERT) \
    SECUREBOOT_DB_CERTS="$(SECUREBOOT_DB_CERTS)" \
    SECUREBOOT_MODULE_KEY="$(SECUREBOOT_MODULE_KEY)" \
    SECUREBOOT_ROTATION_OLD_CERT="$(SECUREBOOT_ROTATION_OLD_CERT)" \
    SECUREBOOT_EXTRA_CMDLINE="$(SECUREBOOT_EXTRA_CMDLINE)"
MODULE_DEPS := $(MODULE_OBJECTS:.o=.d) $(M31_MODULE_OBJECT:.o=.d) \
               $(M36_MODULE_OBJECT:.o=.d) $(M45_MODULE_OBJECT:.o=.d)

# Keep module objects after the link: the M37 instrumentation audit walks the
# compiler-emitted prologues in these objects after the frozen build.
.SECONDARY: $(MODULE_OBJECTS) $(M31_MODULE_OBJECT) $(M36_MODULE_OBJECT) \
            $(M45_MODULE_OBJECT)

INITRAMFS_STAGE := $(USER_DIR)/initramfs
INITRAMFS_STAGE_BUILD := $(BUILD_DIR)/initramfs-stage
INITRAMFS := $(BUILD_DIR)/initramfs.cpio
FUZZ_CORPUS_SEED ?= 0x4d353346555a5a31
FUZZ_INITRAMFS_DEPS :=
ifeq ($(FUZZ),1)
FUZZ_INITRAMFS_DEPS := $(USER_FUZZ_ELF) $(FUZZ_CORPUS)
endif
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

.PHONY: all user iso secureboot-iso prod-secureboot-iso prod-release-iso \
        prod-rotation-iso prod-old-reject-iso prod-reject-iso prod-sb-check \
        require-iso tpm-require-iso microcode-require-iso test test-bios test-uefi \
        test-kvm test-bios-kvm \
        test-uefi-kvm test-panic test-panic-run test-panic-kvm inspect \
        test-canary test-canary-run test-canary-module \
        test-canary-module-run instrumentation-audit docs-check \
        ci clean FORCE

all: $(KERNEL) $(USER_ELF) $(USER_M6_ELF) $(USER_M7_ELF) $(USER_M11_ELF) \
     $(USER_M13_ELF) $(USER_M14_ELF) $(USER_M15_ELF) $(USER_M16_ELF) \
     $(USER_M17_ELF) $(USER_M20_ELF) $(USER_M29_ELF) $(USER_M30_ELF) \
     $(USER_M38_ELF) $(USER_M41_ELF) $(USER_M44_ELF) $(USER_M47_ELF) \
     $(USER_M48_ELF) $(USER_M49_ELF) $(USER_M50_ELF) $(USER_M54_ELF) \
     $(FUZZ_USER_TARGET) \
     $(MODULE_ELVES) $(INITRAMFS)

user: $(USER_ELF) $(USER_M6_ELF) $(USER_M7_ELF) $(USER_M11_ELF) \
      $(USER_M13_ELF) $(USER_M14_ELF) $(USER_M15_ELF) $(USER_M16_ELF) \
      $(USER_M17_ELF) $(USER_M20_ELF) $(USER_M29_ELF) $(USER_M30_ELF) \
      $(USER_M38_ELF) $(USER_M41_ELF) $(USER_M44_ELF) $(USER_M47_ELF) \
      $(USER_M48_ELF) $(USER_M49_ELF) $(USER_M50_ELF) $(USER_M54_ELF) \
      $(FUZZ_USER_TARGET)

# The userland is a completely separate build. It shares only the uapi header
# with the kernel; no user object is ever linked into kernel.elf. A single
# phony prerequisite keeps parallel builds from invoking it twice.
.PHONY: user-build
user-build: $(USER_SOURCES)
	$(MAKE) -C $(USER_DIR) BUILD_DIR=$(abspath $(USER_BUILD_DIR)) \
	    COVERAGE=$(COVERAGE) FUZZ=$(FUZZ)

$(USER_ELF) $(USER_M6_ELF) $(USER_M7_ELF) $(USER_M11_ELF) \
$(USER_M13_ELF) $(USER_M14_ELF) $(USER_M15_ELF) $(USER_M16_ELF) \
$(USER_M17_ELF) $(USER_M20_ELF) $(USER_M29_ELF) $(USER_M30_ELF) \
$(USER_M38_ELF) $(USER_M41_ELF) $(USER_M44_ELF) $(USER_M45_ELF) \
$(USER_M47_ELF) $(USER_M48_ELF) $(USER_M49_ELF) $(USER_M50_ELF) \
$(USER_M54_ELF) $(USER_FUZZ_ELF): user-build
	@test -f $@

# Modules are separately linked ET_REL objects. They are never linked into
# kernel.elf; the kernel consumes them as Limine modules.
$(MODULE_BUILD_DIR)/%.o: $(MODULE_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -mindirect-branch=thunk-inline $(COVERAGE_MODULE_DEBUG) -MMD -MP -c $< -o $@

$(MODULE_BUILD_DIR)/%.elf: $(MODULE_BUILD_DIR)/%.o $(MODULE_SIGNER) $(MODULE_SIGN_KEY)
	@mkdir -p $(dir $@)
	$(LD) -m elf_x86_64 -r -o $@ $<
	$(PYTHON) $(MODULE_SIGNER) sign $(MODULE_SIGN_KEY) $@
	@echo "built $@"

# The M31 rotation fixture is signed by the second test key and packed into the
# initramfs. It is not a Limine module, so the boot module list stays fixed.
$(M31_MODULE): $(M31_MODULE_OBJECT) $(MODULE_SIGNER) $(M31_MODULE_SIGN_KEY)
	@mkdir -p $(dir $@)
	$(LD) -m elf_x86_64 -r -o $@ $<
	$(PYTHON) $(MODULE_SIGNER) sign $(M31_MODULE_SIGN_KEY) $@
	@echo "built $@"

# M36 certificate-chain fixtures. The intermediate key is the committed M31
# test key and the root is the committed M25 anchor; the leaf, short-window,
# and grandchild keys are generated per build under $(BUILD_DIR)/generated so
# no new private key material enters the repository. The stamp keeps key
# generation to once per build directory.
$(BUILD_DIR)/generated:
	@mkdir -p $@

$(M36_KEY_STAMP): $(M36_CERT_TOOL) certs/m25-test-key.json \
                  certs/m31-test-key.json | $(BUILD_DIR)/generated
	$(PYTHON) $(M36_CERT_TOOL) keygen $(M36_LEAF_KEY) 3
	$(PYTHON) $(M36_CERT_TOOL) keygen $(M36_SHORT_KEY) 4
	$(PYTHON) $(M36_CERT_TOOL) keygen $(M36_GRANDCHILD_KEY) 5
	@touch $@

$(M36_CERT_HEADER): $(M36_KEY_STAMP) $(M36_CERT_TOOL) \
                    certs/m25-test-key.json certs/m31-test-key.json
	$(PYTHON) $(M36_CERT_TOOL) chain certs/m25-test-key.json \
	    certs/m31-test-key.json $(M36_LEAF_KEY) $(M36_SHORT_KEY) \
	    $(M36_GRANDCHILD_KEY) $@

$(M36_MODULE): $(M36_MODULE_OBJECT) $(MODULE_SIGNER) $(M36_KEY_STAMP)
	@mkdir -p $(dir $@)
	$(LD) -m elf_x86_64 -r -o $@ $<
	$(PYTHON) $(MODULE_SIGNER) sign $(M36_LEAF_KEY) $@
	@echo "built $@"

$(BUILD_DIR)/kernel/tests/m36_tests.o: $(M36_CERT_HEADER)

$(M45_MODULE): $(M45_MODULE_OBJECT) $(MODULE_SIGNER) $(M45_KEY_STAMP)
	@mkdir -p $(dir $@)
	$(LD) -m elf_x86_64 -r -o $@ $<
	$(PYTHON) $(MODULE_SIGNER) sign $(M45_MODULE_A_KEY) $@
	@echo "built $@"

# M45 offline revocation keys and signed bundle fixtures. Only the compiled
# public modulus/fingerprint headers and the release bundle enter the image;
# private keys stay under $(BUILD_DIR)/generated and are never committed.
$(M45_KEY_STAMP): $(M45_REVOCATION_TOOL) certs/m25-test-key.json | $(BUILD_DIR)/generated
	$(PYTHON) $(M45_REVOCATION_TOOL) keygen $(M45_REVOCATION_KEY) 100 \
	    "M45 per-build TEST-ONLY offline revocation key; not committed."
	$(PYTHON) $(M45_REVOCATION_TOOL) keygen $(M45_MODULE_A_KEY) 6 \
	    "M45 per-build TEST-ONLY module key A; not committed."
	$(PYTHON) $(M45_REVOCATION_TOOL) keygen $(M45_MODULE_B_KEY) 7 \
	    "M45 per-build TEST-ONLY module key B; not committed."
	$(PYTHON) $(M45_REVOCATION_TOOL) keygen $(M45_ALTERNATE_KEY) 101 \
	    "M45 per-build TEST-ONLY alternate signing key; not committed."
	@touch $@

$(M45_PUBLIC_KEY_HEADER) $(M45_FIXTURE_HEADER) $(M45_RELEASE_BUNDLE) &: \
        $(M45_KEY_STAMP) $(M45_REVOCATION_TOOL) certs/m25-test-key.json
	$(PYTHON) $(M45_REVOCATION_TOOL) fixtures $(M45_REVOCATION_KEY) \
	    $(M45_MODULE_A_KEY) $(M45_MODULE_B_KEY) $(M45_ALTERNATE_KEY) \
	    certs/m25-test-key.json $(M45_PUBLIC_KEY_HEADER) \
	    $(M45_FIXTURE_HEADER) $(M45_RELEASE_BUNDLE)

$(BUILD_DIR)/kernel/revocation.o: $(M45_PUBLIC_KEY_HEADER)
$(BUILD_DIR)/kernel/tests/m45_tests.o: $(M45_FIXTURE_HEADER)

# M46 UEFI anchor metadata. Test builds generate a throwaway self-signed
# certificate under $(BUILD_DIR)/secureboot/keys; production builds require an
# operator-supplied release certificate under $(SECUREBOOT_KEY_DIR). Only the
# public SHA-256 fingerprint and subject reach the compiled header.
$(SECUREBOOT_ANCHOR_STAMP):
	@mkdir -p $(dir $@)
	@rm -f $(BUILD_DIR)/generated/.secureboot-anchor-test \
	       $(BUILD_DIR)/generated/.secureboot-anchor-production
	@touch $@

$(SECUREBOOT_TEST_STAMP):
	@mkdir -p $(SECUREBOOT_TEST_DIR)
	openssl req -x509 -newkey rsa:2048 -nodes -sha256 -days 3650 \
	    -subj "/CN=Kernel M34 Test Secure Boot/" \
	    -keyout $(SECUREBOOT_TEST_KEY) -out $(SECUREBOOT_TEST_CERT) \
	    -addext "basicConstraints=critical,CA:TRUE" \
	    -addext "keyUsage=critical,digitalSignature,keyCertSign" \
	    -addext "extendedKeyUsage=codeSigning" \
	    >$(SECUREBOOT_TEST_DIR)/keygen.log 2>&1
	chmod 600 $(SECUREBOOT_TEST_KEY)
	@touch $@

$(SECUREBOOT_ANCHOR_HEADER): $(SECUREBOOT_ANCHOR_TOOL) \
                             $(SECUREBOOT_ANCHOR_STAMP) \
                             $(if $(filter test,$(SECUREBOOT_ANCHOR_KIND)),$(SECUREBOOT_TEST_STAMP))
	@test -f $(SECUREBOOT_ANCHOR_CERT) || { \
	    echo "error: PROD_SB=1 requires a production certificate at $(SECUREBOOT_ANCHOR_CERT)" >&2; \
	    echo "error: run tools/make-prod-key-hierarchy.sh $(SECUREBOOT_KEY_DIR)" >&2; \
	    exit 1; \
	}
	$(PYTHON) $(SECUREBOOT_ANCHOR_TOOL) --kind $(SECUREBOOT_ANCHOR_KIND) \
	    --cert $(SECUREBOOT_ANCHOR_CERT) --output $@

$(BUILD_DIR)/kernel/secureboot.o: $(SECUREBOOT_ANCHOR_HEADER)
$(BUILD_DIR)/kernel/tests/m46_tests.o: $(SECUREBOOT_ANCHOR_HEADER)

$(INITRAMFS): $(INITRAMFS_SOURCES) $(USER_M29_ELF) $(USER_M30_ELF) \
              $(USER_M38_ELF) $(USER_M41_ELF) $(USER_M44_ELF) \
              $(USER_M45_ELF) $(USER_M47_ELF) $(USER_M48_ELF) \
              $(USER_M49_ELF) $(USER_M50_ELF) $(USER_M54_ELF) \
              $(FUZZ_INITRAMFS_DEPS) \
              $(M31_MODULE) $(M36_MODULE) \
              $(M45_MODULE) $(M45_RELEASE_BUNDLE) \
              tools/make-exec-fixtures.py
	rm -rf $(INITRAMFS_STAGE_BUILD)
	cp -a $(INITRAMFS_STAGE) $(INITRAMFS_STAGE_BUILD)
	mkdir -p $(INITRAMFS_STAGE_BUILD)/bin $(INITRAMFS_STAGE_BUILD)/mnt
	$(PYTHON) tools/make-exec-fixtures.py $(USER_M47_ELF) \
	    $(INITRAMFS_STAGE_BUILD)/bin $(INITRAMFS_STAGE_BUILD)/mnt
	cp $(USER_M47_ELF) $(INITRAMFS_STAGE_BUILD)/bin/exectest
	cp $(USER_M48_ELF) $(INITRAMFS_STAGE_BUILD)/bin/sigtest
	cp $(USER_M49_ELF) $(INITRAMFS_STAGE_BUILD)/bin/threadtest
	cp $(USER_M50_ELF) $(INITRAMFS_STAGE_BUILD)/bin/mounttest
	cp $(USER_M54_ELF) $(INITRAMFS_STAGE_BUILD)/bin/perfprobe
	cp $(USER_M29_ELF) $(INITRAMFS_STAGE_BUILD)/bin/m29test
	cp $(USER_M30_ELF) $(INITRAMFS_STAGE_BUILD)/bin/m30test
	cp $(USER_M38_ELF) $(INITRAMFS_STAGE_BUILD)/bin/m38test
	cp $(USER_M41_ELF) $(INITRAMFS_STAGE_BUILD)/bin/specprobe
	cp $(USER_M44_ELF) $(INITRAMFS_STAGE_BUILD)/bin/attestprobe
	cp $(USER_M45_ELF) $(INITRAMFS_STAGE_BUILD)/bin/revocationctl
	cp $(M31_MODULE) $(INITRAMFS_STAGE_BUILD)/bin/m31module
	cp $(M36_MODULE) $(INITRAMFS_STAGE_BUILD)/bin/m36module
	cp $(M45_MODULE) $(INITRAMFS_STAGE_BUILD)/bin/m45module
	cp $(M45_RELEASE_BUNDLE) $(INITRAMFS_STAGE_BUILD)/etc/revocations.bundle
ifeq ($(FUZZ),1)
	mkdir -p $(INITRAMFS_STAGE_BUILD)/etc/fuzz
	cp $(USER_FUZZ_ELF) $(INITRAMFS_STAGE_BUILD)/bin/fuzz
	cp $(FUZZ_CORPUS) $(INITRAMFS_STAGE_BUILD)/etc/fuzz/corpus
endif
	tools/make-initramfs.sh $(INITRAMFS_STAGE_BUILD) $@

$(FUZZ_CORPUS): tools/make-fuzz-corpus.py
	@mkdir -p $(dir $@)
	$(PYTHON) tools/make-fuzz-corpus.py --seed $(FUZZ_CORPUS_SEED) \
	    --output $@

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

# The first link establishes code/data addresses. Its fixed-size .kfncov and
# .ksymtab reservations mean the generated tables cannot move those addresses
# on the final link.
$(SYMBOLS_ASM): $(BASE_OBJECTS) kernel/linker.lds tools/gen-symbols.py FORCE
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS_COMMON) -Map $(BUILD_DIR)/generated/symbols-stage.map \
	    -o $(SYMBOLS_STAGE) $(BASE_OBJECTS)
	NM=$(NM) tools/gen-symbols.py $(SYMBOLS_STAGE) $(SYMBOLS_ASM)

$(FUNCTIONS_ASM): $(SYMBOLS_ASM) tools/gen-functions.py
	@mkdir -p $(dir $@)
	NM=$(NM) $(PYTHON) tools/gen-functions.py $(SYMBOLS_STAGE) $(FUNCTIONS_ASM)

$(SYMBOLS_OBJECT): $(SYMBOLS_ASM)
	@mkdir -p $(dir $@)
	$(NASM) $(ASMFLAGS) $(SYMBOLS_ASM) -o $@

$(FUNCTIONS_OBJECT): $(FUNCTIONS_ASM)
	@mkdir -p $(dir $@)
	$(NASM) $(ASMFLAGS) $(FUNCTIONS_ASM) -o $@

$(KERNEL): $(OBJECTS) kernel/linker.lds
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)
	@echo "built $@"

iso: $(ISO)

# The production gate refuses to build a Secure Boot image unless the external
# hierarchy is present and the compiled anchor is the production release
# certificate.  It never removes or replaces an existing image.
prod-sb-check: $(SECUREBOOT_ANCHOR_HEADER)
	@if [ "$(PROD_SB)" = "1" ]; then \
	    for file in "$(SECUREBOOT_KEY_DIR)/root.crt" \
	                "$(SECUREBOOT_KEY_DIR)/root.key" \
	                "$(SECUREBOOT_KEY_DIR)/intermediate.crt" \
	                "$(SECUREBOOT_KEY_DIR)/intermediate.key" \
	                "$(SECUREBOOT_KEY_DIR)/release.crt" \
	                "$(SECUREBOOT_KEY_DIR)/release.key"; do \
	        test -f "$$file" || { \
	            echo "error: PROD_SB=1 requires production key material: $$file" >&2; \
	            echo "error: run tools/make-prod-key-hierarchy.sh $(SECUREBOOT_KEY_DIR)" >&2; \
	            exit 1; }; \
	    done; \
	    subject=$$(openssl x509 -in "$(SECUREBOOT_KEY_DIR)/release.crt" \
	        -noout -subject); \
	    case "$$subject" in \
	        *[Tt][Ee][Ss][Tt]*) \
	            echo "error: PROD_SB=1 refuses a test certificate: $$subject" >&2; \
	            exit 1 ;; \
	    esac; \
	    openssl verify -CAfile "$(SECUREBOOT_KEY_DIR)/root.crt" \
	        -untrusted "$(SECUREBOOT_KEY_DIR)/intermediate.crt" \
	        "$(SECUREBOOT_KEY_DIR)/release.crt" >/dev/null || { \
	        echo "error: release certificate does not chain to the offline root" >&2; \
	        exit 1; }; \
	    grep -q 'SECUREBOOT_ANCHOR_IS_PRODUCTION 1u' \
	        "$(SECUREBOOT_ANCHOR_HEADER)" || { \
	        echo "error: kernel anchor header is not a production anchor" >&2; \
	        exit 1; }; \
	fi

secureboot-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) tools/make-secureboot-image.sh \
	    $(KERNEL) $(SECUREBOOT_ISO)

prod-secureboot-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) \
	    tools/make-secureboot-image.sh $(KERNEL) $(PROD_SECUREBOOT_ISO)

prod-release-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) \
	    SECUREBOOT_EXTRA_CMDLINE="secureboot=production" \
	    tools/make-secureboot-image.sh $(KERNEL) $(PROD_RELEASE_ISO)

prod-rotation-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) \
	    SECUREBOOT_DB_CERTS="$(SECUREBOOT_KEY_DIR)/release-old.crt $(SECUREBOOT_KEY_DIR)/release.crt" \
	    SECUREBOOT_ROTATION_OLD_CERT="$(SECUREBOOT_KEY_DIR)/release-old.crt" \
	    tools/make-secureboot-image.sh $(KERNEL) $(PROD_ROTATION_ISO)

prod-old-reject-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) \
	    SECUREBOOT_SIGN_KEY="$(SECUREBOOT_KEY_DIR)/release-old.key" \
	    SECUREBOOT_SIGN_CERT="$(SECUREBOOT_KEY_DIR)/release-old.crt" \
	    SECUREBOOT_BOOTSTRAP_KEY="$(SECUREBOOT_KEY_DIR)/release-old.key" \
	    SECUREBOOT_BOOTSTRAP_CERT="$(SECUREBOOT_KEY_DIR)/release-old.crt" \
	    SECUREBOOT_DB_CERTS="$(SECUREBOOT_KEY_DIR)/release.crt" \
	    SECUREBOOT_ROTATION_OLD_CERT= \
	    tools/make-secureboot-image.sh $(KERNEL) $(PROD_OLD_REJECT_ISO)

prod-reject-iso: $(ISO) prod-sb-check $(SECUREBOOT_TEST_STAMP)
	BUILD_DIR=$(BUILD_DIR) \
	SECUREBOOT_ANCHOR_KIND=test \
	SECUREBOOT_EXTRA_CMDLINE=secureboot=production \
	SECUREBOOT_SIGN_KEY=$(SECUREBOOT_TEST_KEY) \
	SECUREBOOT_SIGN_CERT=$(SECUREBOOT_TEST_CERT) \
	SECUREBOOT_BOOTSTRAP_KEY=$(SECUREBOOT_TEST_KEY) \
	SECUREBOOT_BOOTSTRAP_CERT=$(SECUREBOOT_TEST_CERT) \
	SECUREBOOT_PK_KEY=$(SECUREBOOT_TEST_KEY) \
	SECUREBOOT_PK_CERT=$(SECUREBOOT_TEST_CERT) \
	SECUREBOOT_KEK_KEY=$(SECUREBOOT_TEST_KEY) \
	SECUREBOOT_KEK_CERT=$(SECUREBOOT_TEST_CERT) \
	SECUREBOOT_DB_CERTS=$(SECUREBOOT_TEST_CERT) \
	SECUREBOOT_CHAIN_DIR= \
	SECUREBOOT_MODULE_KEY= \
	tools/make-secureboot-image.sh $(KERNEL) $(PROD_REJECT_ISO)

require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=require tools/make-variant-iso.sh \
	    $(KERNEL) $(REQUIRE_ISO) secureboot=require

tpm-require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=tpm-require tools/make-variant-iso.sh \
	    $(KERNEL) $(TPM_REQUIRE_ISO) tpm=require

keyseal-require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=keyseal-require \
	    tools/make-variant-iso.sh $(KERNEL) $(KEYSEAL_REQUIRE_ISO) \
	    keyseal=require

keyseal-pcr-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=keyseal-pcr \
	    tools/make-variant-iso.sh $(KERNEL) $(KEYSEAL_PCR_ISO) \
	    m43pcr=mismatch

keyseal-pcr-require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=keyseal-pcr-require \
	    tools/make-variant-iso.sh $(KERNEL) $(KEYSEAL_PCR_REQUIRE_ISO) \
	    keyseal=require m43pcr=mismatch

revocation-seed-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=revocation-seed \
	    tools/make-variant-iso.sh $(KERNEL) $(REVOCATION_SEED_ISO) \
	    revocation=seed

microcode-require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=microcode-require \
	    tools/make-variant-iso.sh $(KERNEL) $(MICROCODE_REQUIRE_ISO) \
	    microcode=require

$(ISO): $(KERNEL) $(USER_ELF) $(USER_M6_ELF) $(USER_M7_ELF) \
        $(USER_M11_ELF) $(USER_M13_ELF) $(USER_M14_ELF) $(USER_M15_ELF) \
        $(USER_M16_ELF) $(USER_M17_ELF) $(USER_M20_ELF) $(USER_M29_ELF) \
        $(USER_M30_ELF) $(USER_M38_ELF) $(USER_M47_ELF) $(USER_M48_ELF) \
        $(USER_M49_ELF) $(MODULE_ELVES) $(INITRAMFS) $(LIMINE_CONF) \
        tools/make-iso.sh
	BUILD_DIR=$(BUILD_DIR) USER_ELF=$(abspath $(USER_ELF)) \
	    USER_M6_ELF=$(abspath $(USER_M6_ELF)) \
	    USER_M7_ELF=$(abspath $(USER_M7_ELF)) \
	    USER_M11_ELF=$(abspath $(USER_M11_ELF)) \
	    USER_M13_ELF=$(abspath $(USER_M13_ELF)) \
	    USER_M14_ELF=$(abspath $(USER_M14_ELF)) \
	    USER_M15_ELF=$(abspath $(USER_M15_ELF)) \
	    USER_M16_ELF=$(abspath $(USER_M16_ELF)) \
	    USER_M17_ELF=$(abspath $(USER_M17_ELF)) \
	    USER_M20_ELF=$(abspath $(USER_M20_ELF)) \
	    MODULE_ELVES="$(abspath $(MODULE_ELVES))" \
	    INITRAMFS=$(abspath $(INITRAMFS)) LIMINE=$(LIMINE) \
	    LIMINE_DIR=$(LIMINE_DIR) LIMINE_CONF=$(abspath $(LIMINE_CONF)) \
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

test-panic:
	$(MAKE) PANIC_TEST=1 test-panic-run

test-panic-run: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) tools/test-qemu.sh bios tcg panic

test-panic-kvm:
	$(MAKE) PANIC_TEST=1 test-panic-kvm-run

test-panic-kvm-run: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) tools/test-qemu.sh bios kvm panic

test-canary:
	$(MAKE) PANIC_TEST=1 CANARY_TEST=1 test-canary-run

test-canary-run: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) tools/test-qemu.sh bios tcg canary

test-canary-module:
	$(MAKE) PANIC_TEST=1 CANARY_TEST=2 test-canary-module-run

test-canary-module-run: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) tools/test-qemu.sh bios tcg canary-module

# Validate the milestone documentation updater and every checked-in spec.
# This is a host-side check; it does not build or boot the kernel.
docs-check:
	$(PYTHON) tools/docs-milestone.py --self-test
	$(PYTHON) tools/check-docs.py
	$(PYTHON) tools/ci-contract.py --check
	$(PYTHON) tools/perf-budget.py --self-test
	$(PYTHON) tools/check-evidence-hashes.py --self-test
	@set -e; \
	latest=$$(ls -d docs/milestones/m*/ | sort -V | tail -n 1); \
	$(PYTHON) tools/docs-milestone.py --spec "$${latest}spec.json" --check

# M54 local CI parity path. The script runs the same required checks recorded
# in docs/ci-contract.json; nightly-kvm mode is available when /dev/kvm exists.
ci:
	tools/ci-local.sh required

inspect: $(KERNEL)
	@echo "== ELF header =="
	readelf -h $(KERNEL)
	@echo "== Program headers =="
	readelf -lW $(KERNEL)
	@echo "== Limine request section =="
	readelf -x .limine_requests $(KERNEL)
	@echo "== Kernel symbols =="
	nm -n $(KERNEL) | grep -E '__kernel_(start|end)|__ksymtab_|__kfncov_|kernel_stack_(bottom|top)|_start|kmain'
	@echo "== Size =="
	size $(KERNEL)

instrumentation-audit: $(KERNEL) $(MODULE_ELVES) $(M31_MODULE) $(M36_MODULE)
	$(PYTHON) tools/check-instrumentation.py --build-dir $(BUILD_DIR) \
	    --exceptions tools/instrumentation-exceptions.txt

clean:
	rm -rf build

FORCE:

-include $(DEPS)
-include $(MODULE_DEPS)
