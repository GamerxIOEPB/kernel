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
#   make fuzz            syscall-fuzz the newest release build (tools/fuzzer)
#   FUZZ=1 make iso      build the M53 coverage-guided fuzz self-test image
#   make inspect         print ELF headers, program headers, and symbols
#   make verify-elf      verify kernel/userland/module ELF contracts
#   make verify-iso      verify hybrid ISO layout and BIOS/UEFI boot entries
#   make verify          run both ELF and ISO verification
#   make clean           remove all generated artifacts
#
# SELFTEST=0 builds a kernel that reports diagnostics and idles instead of
# running the self-tests and exiting QEMU.
#
# Build logic is split by purpose under mk/.

.SUFFIXES:
.DELETE_ON_ERROR:
SHELL := /bin/bash
.DEFAULT_GOAL := all

include mk/toolchain.mk
include mk/config.mk
include mk/sources.mk
include mk/fixtures.mk
include mk/kernel.mk
include mk/images.mk
include mk/tests.mk
include mk/fuzz.mk

.PHONY: FORCE
FORCE:

-include $(DEPS)
-include $(MODULE_DEPS)
