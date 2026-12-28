# Generated keys, certificates, signed modules, and test fixture headers.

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

# GNU Make 3.81 (macOS /usr/bin/make) has no grouped targets, so a stamp
# drives the three generated outputs. The stamp is touched before the
# generator writes the outputs so they stay newer than the stamp.
$(M45_FIXTURE_STAMP): $(M45_KEY_STAMP) $(M45_REVOCATION_TOOL) certs/m25-test-key.json
	@mkdir -p $(dir $@)
	@touch $@
	$(PYTHON) $(M45_REVOCATION_TOOL) fixtures $(M45_REVOCATION_KEY) \
	    $(M45_MODULE_A_KEY) $(M45_MODULE_B_KEY) $(M45_ALTERNATE_KEY) \
	    certs/m25-test-key.json $(M45_PUBLIC_KEY_HEADER) \
	    $(M45_FIXTURE_HEADER) $(M45_RELEASE_BUNDLE)

$(M45_PUBLIC_KEY_HEADER) $(M45_FIXTURE_HEADER) $(M45_RELEASE_BUNDLE): \
        $(M45_FIXTURE_STAMP)
	@if [ ! -f $@ ]; then \
	    rm -f $(M45_FIXTURE_STAMP); \
	    $(MAKE) $(M45_FIXTURE_STAMP); \
	fi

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
	@set -u; \
	openssl_bin='$(OPENSSL)'; \
	key='$(SECUREBOOT_TEST_KEY)'; \
	cert='$(SECUREBOOT_TEST_CERT)'; \
	keygen_log='$(SECUREBOOT_TEST_DIR)/keygen.log'; \
	rm -f "$$key" "$$cert" "$$keygen_log"; \
	openssl_resolved=$$(command -v "$$openssl_bin" 2>/dev/null || printf '%s' "$$openssl_bin"); \
	openssl_version=$$("$$openssl_bin" version 2>&1 || true); \
	[ -n "$$openssl_version" ] || openssl_version=unavailable; \
	{ \
	    echo "command: $$openssl_bin req -x509 -newkey rsa:2048 -nodes -sha256 -days 3650 -subj \"/CN=Kernel M34 Test Secure Boot/\" -keyout $$key -out $$cert -addext \"basicConstraints=critical,CA:TRUE\" -addext \"keyUsage=critical,digitalSignature,keyCertSign\" -addext \"extendedKeyUsage=codeSigning\""; \
	    echo "openssl: $$openssl_resolved"; \
	    echo "version: $$openssl_version"; \
	    echo "--- openssl output ---"; \
	} >"$$keygen_log"; \
	keygen_status=0; \
	"$$openssl_bin" req -x509 -newkey rsa:2048 -nodes -sha256 -days 3650 \
	    -subj "/CN=Kernel M34 Test Secure Boot/" \
	    -keyout "$$key" -out "$$cert" \
	    -addext "basicConstraints=critical,CA:TRUE" \
	    -addext "keyUsage=critical,digitalSignature,keyCertSign" \
	    -addext "extendedKeyUsage=codeSigning" \
	    >>"$$keygen_log" 2>&1 || keygen_status=$$?; \
	if [ "$$keygen_status" -ne 0 ]; then \
	    { \
	        echo "error: Secure Boot test certificate generation failed (exit $$keygen_status)"; \
	        echo "keygen log: $$keygen_log"; \
	        cat "$$keygen_log" 2>/dev/null || true; \
	    } >&2; \
	    rm -f "$$key" "$$cert"; \
	    exit 1; \
	fi
	@chmod 600 $(SECUREBOOT_TEST_KEY)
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
