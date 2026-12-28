# Build configuration: feature switches and artifact paths.
# Host/target tool selection lives in mk/toolchain.mk.

LIMINE_CONF ?= limine.conf
MODULE_SIGN_KEY ?= certs/m25-test-key.json
M31_MODULE_SIGN_KEY ?= certs/m31-test-key.json
MODULE_SIGNER ?= tools/sign-module.py

# Syscall fuzzer (tools/fuzzer). With no FUZZ_KERNEL_BUILD it boots the newest
# release build under build/; pin a build directory to override that choice.
FUZZ_KERNEL_BUILD ?=
FUZZ_BUILD_DIR ?= build/fuzz
FUZZ_OPS ?= 2000
FUZZ_SEED ?= 1
FUZZ_CHUNK ?= 2000
FUZZ_START ?= 0
FUZZ_COUNT ?= 200
FUZZ_ACCEL ?= auto
FUZZ_AGGRESSIVE ?= 0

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
M45_FIXTURE_STAMP := $(BUILD_DIR)/generated/m45-fixtures.stamp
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
# Execute permission is explicit rather than inferred from file content:
# /bin/execnoexec is intentionally mode 0644 and must fail execve with EACCES.
INITRAMFS_EXECUTABLES := \
    bin/exectest bin/exectarget bin/execmutable bin/execbad bin/execwx \
    mnt/exectarget bin/sigtest bin/threadtest bin/mounttest bin/perfprobe \
    bin/m29test bin/m30test bin/m38test bin/specprobe bin/attestprobe \
    bin/revocationctl
ifeq ($(FUZZ),1)
INITRAMFS_EXECUTABLES += bin/fuzz
endif
FUZZ_CORPUS_SEED ?= 0x4d353346555a5a31
FUZZ_INITRAMFS_DEPS :=
ifeq ($(FUZZ),1)
FUZZ_INITRAMFS_DEPS := $(USER_FUZZ_ELF) $(FUZZ_CORPUS)
endif
