# Kernel and userland build targets and compile/link rules.

.PHONY: all user clean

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
	    COVERAGE=$(COVERAGE) FUZZ=$(FUZZ) \
	    TARGET_PREFIX="$(TARGET_PREFIX)" \
	    TARGET_CC="$(TARGET_CC)" TARGET_LD="$(TARGET_LD)" \
	    TARGET_NM="$(TARGET_NM)" NASM="$(NASM)" PYTHON="$(PYTHON)"

$(USER_ELF) $(USER_M6_ELF) $(USER_M7_ELF) $(USER_M11_ELF) \
$(USER_M13_ELF) $(USER_M14_ELF) $(USER_M15_ELF) $(USER_M16_ELF) \
$(USER_M17_ELF) $(USER_M20_ELF) $(USER_M29_ELF) $(USER_M30_ELF) \
$(USER_M38_ELF) $(USER_M41_ELF) $(USER_M44_ELF) $(USER_M45_ELF) \
$(USER_M47_ELF) $(USER_M48_ELF) $(USER_M49_ELF) $(USER_M50_ELF) \
$(USER_M54_ELF) $(USER_FUZZ_ELF): user-build
	@test -f $@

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
	NM=$(NM) $(PYTHON) tools/gen-symbols.py $(SYMBOLS_STAGE) $(SYMBOLS_ASM)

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

clean:
	rm -rf build
