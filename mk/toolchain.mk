# Host and target toolchain configuration shared by the kernel, userland, and
# fuzzer builds.
#
# The kernel and userland are freestanding x86-64 ELF binaries, so they need a
# target toolchain even when the host is macOS or Windows (MSYS2).  Linux hosts
# can use the native GCC/binutils because they already target x86-64 ELF;
# macOS and MSYS2 default to the x86_64-elf- prefix instead.
#
# Precedence for every resolved tool is:
#   1. explicit TARGET_<tool> on the command line or in the environment
#   2. explicit <tool> on the command line or in the environment
#      (GNU Make's built-in CC=cc/LD=ld/... defaults do not count)
#   3. the platform default $(TARGET_PREFIX)<tool-name>

ifeq ($(origin HOST_OS), undefined)
ifeq ($(OS),Windows_NT)
HOST_OS := windows
else
MK_UNAME_S := $(shell uname -s 2>/dev/null || echo unknown)
ifeq ($(MK_UNAME_S),Linux)
HOST_OS := linux
else ifeq ($(MK_UNAME_S),Darwin)
HOST_OS := macos
else ifneq ($(filter MSYS% MINGW% CYGWIN% msys% mingw% cygwin%,$(MK_UNAME_S)),)
HOST_OS := windows
else
HOST_OS := $(MK_UNAME_S)
endif
endif
endif

ifeq ($(origin TARGET_PREFIX), undefined)
TARGET_PREFIX :=
ifneq ($(filter macos windows,$(HOST_OS)),)
TARGET_PREFIX := x86_64-elf-
endif
endif

define mk_resolve_target_tool
$(strip $(if $(filter-out undefined default,$(origin TARGET_$(1))),$(TARGET_$(1)),$(if $(filter-out undefined default,$(origin $(1))),$($(1)),$(TARGET_PREFIX)$(2))))
endef

TARGET_CC       := $(call mk_resolve_target_tool,CC,gcc)
TARGET_LD       := $(call mk_resolve_target_tool,LD,ld)
TARGET_NM       := $(call mk_resolve_target_tool,NM,nm)
TARGET_OBJDUMP  := $(call mk_resolve_target_tool,OBJDUMP,objdump)
TARGET_READELF  := $(call mk_resolve_target_tool,READELF,readelf)
TARGET_SIZE     := $(call mk_resolve_target_tool,SIZE,size)
TARGET_ADDR2LINE := $(call mk_resolve_target_tool,ADDR2LINE,addr2line)

CC        := $(TARGET_CC)
LD        := $(TARGET_LD)
NM        := $(TARGET_NM)
OBJDUMP   := $(TARGET_OBJDUMP)
READELF   := $(TARGET_READELF)
SIZE      := $(TARGET_SIZE)
ADDR2LINE := $(TARGET_ADDR2LINE)
NASM      ?= nasm
HOST_CC   ?= cc

# Host-side tools.  Python is resolved with a fallback for MSYS2 installs that
# expose only `python.exe`; all of these remain overridable from the
# environment or command line.
ifeq ($(origin PYTHON), undefined)
PYTHON := $(shell if command -v python3 >/dev/null 2>&1; then echo python3; \
                  elif command -v python >/dev/null 2>&1; then echo python; \
                  else echo python3; fi)
endif
XORRISO  ?= xorriso
# On MSYS2 the native /ucrt64/bin/openssl.exe receives arguments rewritten by
# the MSYS runtime, which turns `-subj /CN=...` into a drive-qualified path.
# Prefer the MSYS-linked OpenSSL from the `openssl` package when available.
ifeq ($(origin OPENSSL), undefined)
ifeq ($(HOST_OS),windows)
ifneq ($(wildcard /usr/bin/openssl.exe),)
OPENSSL := $(shell cygpath -m /usr/bin/openssl.exe 2>/dev/null || echo /usr/bin/openssl.exe)
else
OPENSSL := openssl
endif
else
OPENSSL := openssl
endif
endif
QEMU     ?= qemu-system-x86_64
SOCAT    ?= socat
SWTPM    ?= swtpm
CPIO     ?= cpio

# Resolve the repository root from this makefile's own path so default paths
# exported to nested builds (user/Makefile, tools/fuzzer/Makefile, campaign
# scripts) do not depend on the invoking directory.  GNU Make 3.81 compatible.
MK_TOOLCHAIN_DIR := $(dir $(lastword $(MAKEFILE_LIST)))
MK_REPO_ROOT := $(abspath $(MK_TOOLCHAIN_DIR)..)
MK_LOCAL_LIMINE_DIR := $(MK_REPO_ROOT)/build/limine

# Limine 12.12.0 assets and host utility.  A local build/limine directory (from
# tools/setup-limine.sh) takes precedence; Linux keeps /usr/share/limine as the
# legacy system-asset fallback.
ifeq ($(origin LIMINE_DIR), undefined)
ifneq ($(wildcard $(MK_LOCAL_LIMINE_DIR)/limine-bios.sys),)
LIMINE_DIR := $(MK_LOCAL_LIMINE_DIR)
else ifeq ($(HOST_OS),linux)
LIMINE_DIR := /usr/share/limine
else
LIMINE_DIR := $(MK_LOCAL_LIMINE_DIR)
endif
endif

ifeq ($(origin LIMINE), undefined)
ifneq ($(wildcard $(LIMINE_DIR)/limine),)
LIMINE := $(LIMINE_DIR)/limine
else ifneq ($(wildcard $(LIMINE_DIR)/limine.exe),)
LIMINE := $(LIMINE_DIR)/limine.exe
else ifneq ($(wildcard $(MK_LOCAL_LIMINE_DIR)/limine),)
LIMINE := $(MK_LOCAL_LIMINE_DIR)/limine
else ifneq ($(wildcard $(MK_LOCAL_LIMINE_DIR)/limine.exe),)
LIMINE := $(MK_LOCAL_LIMINE_DIR)/limine.exe
else
LIMINE := limine
endif
endif

MK_TOOL_VARS := \
    HOST_OS TARGET_PREFIX \
    TARGET_CC TARGET_LD TARGET_NM TARGET_OBJDUMP TARGET_READELF \
    TARGET_SIZE TARGET_ADDR2LINE \
    CC LD NM OBJDUMP READELF SIZE ADDR2LINE NASM HOST_CC \
    PYTHON XORRISO LIMINE LIMINE_DIR OPENSSL QEMU SOCAT SWTPM CPIO
export $(MK_TOOL_VARS)
