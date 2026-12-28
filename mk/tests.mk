# Boot tests, failure-path tests, documentation checks, CI, and inspection.

.PHONY: test test-bios test-uefi test-kvm test-bios-kvm test-uefi-kvm \
        test-panic test-panic-run test-panic-kvm test-panic-kvm-run \
        test-canary test-canary-run test-canary-module \
        test-canary-module-run instrumentation-audit docs-check ci inspect \
        verify-elf verify-iso verify

test: test-bios test-uefi

test-bios: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) bash tools/test-qemu.sh bios tcg

test-uefi: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) bash tools/test-qemu.sh uefi tcg

test-kvm: test-bios-kvm test-uefi-kvm

test-bios-kvm: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) bash tools/test-qemu.sh bios kvm

test-uefi-kvm: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) bash tools/test-qemu.sh uefi kvm

test-panic:
	$(MAKE) PANIC_TEST=1 test-panic-run

test-panic-run: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) bash tools/test-qemu.sh bios tcg panic

test-panic-kvm:
	$(MAKE) PANIC_TEST=1 test-panic-kvm-run

test-panic-kvm-run: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) bash tools/test-qemu.sh bios kvm panic

test-canary:
	$(MAKE) PANIC_TEST=1 CANARY_TEST=1 test-canary-run

test-canary-run: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) bash tools/test-qemu.sh bios tcg canary

test-canary-module:
	$(MAKE) PANIC_TEST=1 CANARY_TEST=2 test-canary-module-run

test-canary-module-run: $(ISO)
	BUILD_DIR=$(BUILD_DIR) ISO=$(ISO) bash tools/test-qemu.sh bios tcg canary-module

# Validate the milestone documentation updater and every checked-in spec.
# This is a host-side check; it does not build or boot the kernel.
docs-check:
	$(PYTHON) tools/docs-milestone.py --self-test
	$(PYTHON) tools/check-docs.py
	$(PYTHON) tools/ci-contract.py --check
	$(PYTHON) tools/perf-budget.py --self-test
	$(PYTHON) tools/check-evidence-hashes.py --self-test
	@set -e; \
	latest=$$(ls -d docs/milestones/m*/ | $(PYTHON) tools/sort-versions.py | tail -n 1); \
	$(PYTHON) tools/docs-milestone.py --spec "$${latest}spec.json" --check

# M54 local CI parity path. The script runs the same required checks recorded
# in docs/ci-contract.json; nightly-kvm mode is available when /dev/kvm exists.
ci:
	bash tools/ci-local.sh required

inspect: $(KERNEL)
	@echo "== ELF header =="
	$(READELF) -h $(KERNEL)
	@echo "== Program headers =="
	$(READELF) -lW $(KERNEL)
	@echo "== Limine request section =="
	$(READELF) -x .limine_requests $(KERNEL)
	@echo "== Kernel symbols =="
	$(NM) -n $(KERNEL) | grep -E '__kernel_(start|end)|__ksymtab_|__kfncov_|kernel_stack_(bottom|top)|_start|kmain'
	@echo "== Size =="
	$(SIZE) $(KERNEL)

instrumentation-audit: $(KERNEL) $(MODULE_ELVES) $(M31_MODULE) $(M36_MODULE)
	$(PYTHON) tools/check-instrumentation.py --build-dir $(BUILD_DIR) \
	    --exceptions tools/instrumentation-exceptions.txt

verify-elf: all
	$(PYTHON) tools/verify-elf.py all --build-dir $(BUILD_DIR)

verify-iso: $(ISO)
	$(PYTHON) tools/verify-iso.py $(ISO) --build-dir $(BUILD_DIR)

verify: verify-elf verify-iso
