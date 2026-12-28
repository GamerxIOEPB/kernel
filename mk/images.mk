# Initramfs, bootable ISO images, and Secure Boot/variant image targets.

.PHONY: iso secureboot-iso prod-secureboot-iso prod-release-iso \
        prod-rotation-iso prod-old-reject-iso prod-reject-iso prod-sb-check \
        require-iso tpm-require-iso keyseal-require-iso keyseal-pcr-iso \
        keyseal-pcr-require-iso revocation-seed-iso microcode-require-iso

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
	find $(INITRAMFS_STAGE_BUILD) -type d -exec chmod 0755 {} +
	find $(INITRAMFS_STAGE_BUILD) -type f -exec chmod 0644 {} +
	@for file in $(INITRAMFS_EXECUTABLES); do \
	    chmod 0755 "$(INITRAMFS_STAGE_BUILD)/$$file"; \
	done
	INITRAMFS_EXECUTABLES="$(INITRAMFS_EXECUTABLES)" \
	    bash tools/make-initramfs.sh $(INITRAMFS_STAGE_BUILD) $@

$(FUZZ_CORPUS): tools/make-fuzz-corpus.py
	@mkdir -p $(dir $@)
	$(PYTHON) tools/make-fuzz-corpus.py --seed $(FUZZ_CORPUS_SEED) \
	    --output $@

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
	    subject=$$($(OPENSSL) x509 -in "$(SECUREBOOT_KEY_DIR)/release.crt" \
	        -noout -subject); \
	    case "$$subject" in \
	        *[Tt][Ee][Ss][Tt]*) \
	            echo "error: PROD_SB=1 refuses a test certificate: $$subject" >&2; \
	            exit 1 ;; \
	    esac; \
	    $(OPENSSL) verify -CAfile "$(SECUREBOOT_KEY_DIR)/root.crt" \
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
	$(SECUREBOOT_IMAGE_ENV) bash tools/make-secureboot-image.sh \
	    $(KERNEL) $(SECUREBOOT_ISO)

prod-secureboot-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) \
	    bash tools/make-secureboot-image.sh $(KERNEL) $(PROD_SECUREBOOT_ISO)

prod-release-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) \
	    SECUREBOOT_EXTRA_CMDLINE="secureboot=production" \
	    bash tools/make-secureboot-image.sh $(KERNEL) $(PROD_RELEASE_ISO)

prod-rotation-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) \
	    SECUREBOOT_DB_CERTS="$(SECUREBOOT_KEY_DIR)/release-old.crt $(SECUREBOOT_KEY_DIR)/release.crt" \
	    SECUREBOOT_ROTATION_OLD_CERT="$(SECUREBOOT_KEY_DIR)/release-old.crt" \
	    bash tools/make-secureboot-image.sh $(KERNEL) $(PROD_ROTATION_ISO)

prod-old-reject-iso: $(ISO) prod-sb-check
	$(SECUREBOOT_IMAGE_ENV) \
	    SECUREBOOT_SIGN_KEY="$(SECUREBOOT_KEY_DIR)/release-old.key" \
	    SECUREBOOT_SIGN_CERT="$(SECUREBOOT_KEY_DIR)/release-old.crt" \
	    SECUREBOOT_BOOTSTRAP_KEY="$(SECUREBOOT_KEY_DIR)/release-old.key" \
	    SECUREBOOT_BOOTSTRAP_CERT="$(SECUREBOOT_KEY_DIR)/release-old.crt" \
	    SECUREBOOT_DB_CERTS="$(SECUREBOOT_KEY_DIR)/release.crt" \
	    SECUREBOOT_ROTATION_OLD_CERT= \
	    bash tools/make-secureboot-image.sh $(KERNEL) $(PROD_OLD_REJECT_ISO)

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
	bash tools/make-secureboot-image.sh $(KERNEL) $(PROD_REJECT_ISO)

require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=require bash tools/make-variant-iso.sh \
	    $(KERNEL) $(REQUIRE_ISO) secureboot=require

tpm-require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=tpm-require bash tools/make-variant-iso.sh \
	    $(KERNEL) $(TPM_REQUIRE_ISO) tpm=require

keyseal-require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=keyseal-require \
	    bash tools/make-variant-iso.sh $(KERNEL) $(KEYSEAL_REQUIRE_ISO) \
	    keyseal=require

keyseal-pcr-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=keyseal-pcr \
	    bash tools/make-variant-iso.sh $(KERNEL) $(KEYSEAL_PCR_ISO) \
	    m43pcr=mismatch

keyseal-pcr-require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=keyseal-pcr-require \
	    bash tools/make-variant-iso.sh $(KERNEL) $(KEYSEAL_PCR_REQUIRE_ISO) \
	    keyseal=require m43pcr=mismatch

revocation-seed-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=revocation-seed \
	    bash tools/make-variant-iso.sh $(KERNEL) $(REVOCATION_SEED_ISO) \
	    revocation=seed

microcode-require-iso: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO_VARIANT=microcode-require \
	    bash tools/make-variant-iso.sh $(KERNEL) $(MICROCODE_REQUIRE_ISO) \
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
	    bash tools/make-iso.sh $(KERNEL) $@
