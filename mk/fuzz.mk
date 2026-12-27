# Syscall fuzzing. The fuzzer lives in tools/fuzzer and builds only its guest
# and ISOs here; the kernel comes from the selected project build.

.PHONY: fuzz fuzz-build fuzz-run fuzz-report fuzz-check fuzz-clean

fuzz:
	$(MAKE) -C tools/fuzzer fuzz OPS=$(FUZZ_OPS) SEED=$(FUZZ_SEED) \
	    CHUNK=$(FUZZ_CHUNK) ACCEL=$(FUZZ_ACCEL) \
	    AGGRESSIVE=$(FUZZ_AGGRESSIVE) KERNEL_BUILD_DIR=$(FUZZ_KERNEL_BUILD)

fuzz-build:
	$(MAKE) SELFTEST=0 BUILD_DIR=$(FUZZ_BUILD_DIR) iso
	$(MAKE) -C tools/fuzzer build KERNEL_BUILD_DIR=$(FUZZ_BUILD_DIR)

fuzz-run:
	$(MAKE) -C tools/fuzzer run SEED=$(FUZZ_SEED) START=$(FUZZ_START) \
	    COUNT=$(FUZZ_COUNT) ACCEL=$(FUZZ_ACCEL) \
	    KERNEL_BUILD_DIR=$(FUZZ_KERNEL_BUILD)

fuzz-report:
	$(MAKE) -C tools/fuzzer report KERNEL_BUILD_DIR=$(FUZZ_KERNEL_BUILD)

fuzz-check:
	$(MAKE) -C tools/fuzzer check

fuzz-clean:
	$(MAKE) -C tools/fuzzer clean
