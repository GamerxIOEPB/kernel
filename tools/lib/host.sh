#!/usr/bin/env bash
# Shared host/tool discovery for shell build and test scripts.
#
# Source this file from repository scripts.  It is compatible with macOS
# /bin/bash 3.2 and MSYS2 bash, and exports both target and host tool
# selections so nested add-on tools see the same configuration as make.

if [[ -z "${HOST_OS:-}" ]]; then
    case "${OS:-}" in
        Windows_NT)
            HOST_OS=windows
            ;;
        *)
            _host_uname=$(uname -s 2>/dev/null || echo unknown)
            case "$_host_uname" in
                Linux) HOST_OS=linux ;;
                Darwin) HOST_OS=macos ;;
                MSYS*|MINGW*|CYGWIN*|msys*|mingw*|cygwin*)
                    HOST_OS=windows ;;
                *) HOST_OS=$_host_uname ;;
            esac
            unset _host_uname
            ;;
    esac
fi
export HOST_OS

_host_lib_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
HOST_REPO_ROOT=$(cd "$_host_lib_dir/../.." && pwd)
HOST_TOOLS_DIR=$HOST_REPO_ROOT/tools
unset _host_lib_dir
export HOST_REPO_ROOT HOST_TOOLS_DIR

if [[ -z "${TARGET_PREFIX+x}" ]]; then
    case "$HOST_OS" in
        macos|windows) TARGET_PREFIX=x86_64-elf- ;;
        *) TARGET_PREFIX= ;;
    esac
fi
export TARGET_PREFIX

host_target_tool() {
    local target_var=$1
    local tool_var=$2
    local fallback=$3
    local target_value=""
    local tool_value=""
    eval "target_value=\${${target_var}-}"
    if [[ -n "$target_value" ]]; then
        printf '%s' "$target_value"
        return 0
    fi
    eval "tool_value=\${${tool_var}-}"
    if [[ -n "$tool_value" ]]; then
        printf '%s' "$tool_value"
        return 0
    fi
    printf '%s%s' "$TARGET_PREFIX" "$fallback"
}

TARGET_CC=$(host_target_tool TARGET_CC CC gcc)
TARGET_LD=$(host_target_tool TARGET_LD LD ld)
TARGET_NM=$(host_target_tool TARGET_NM NM nm)
TARGET_OBJDUMP=$(host_target_tool TARGET_OBJDUMP OBJDUMP objdump)
TARGET_READELF=$(host_target_tool TARGET_READELF READELF readelf)
TARGET_SIZE=$(host_target_tool TARGET_SIZE SIZE size)
TARGET_ADDR2LINE=$(host_target_tool TARGET_ADDR2LINE ADDR2LINE addr2line)
CC=$TARGET_CC
LD=$TARGET_LD
NM=$TARGET_NM
OBJDUMP=$TARGET_OBJDUMP
READELF=$TARGET_READELF
SIZE=$TARGET_SIZE
ADDR2LINE=$TARGET_ADDR2LINE
NASM=${NASM:-nasm}
HOST_CC=${HOST_CC:-cc}
export TARGET_CC TARGET_LD TARGET_NM TARGET_OBJDUMP TARGET_READELF \
    TARGET_SIZE TARGET_ADDR2LINE CC LD NM OBJDUMP READELF SIZE ADDR2LINE \
    NASM HOST_CC

if [[ -z "${PYTHON:-}" ]]; then
    if command -v python3 >/dev/null 2>&1; then
        PYTHON=python3
    elif command -v python >/dev/null 2>&1; then
        PYTHON=python
    else
        PYTHON=python3
    fi
fi
XORRISO=${XORRISO:-xorriso}
if [[ -z "${OPENSSL:-}" ]]; then
    # MSYS2 ships an MSYS-linked OpenSSL at /usr/bin/openssl.exe and a native
    # Windows build under /ucrt64/bin.  The MSYS runtime rewrites arguments
    # such as `-subj /CN=...` when spawning native executables, corrupting the
    # certificate subject; the MSYS-linked build is immune to that conversion.
    if [[ "$HOST_OS" == "windows" && -x /usr/bin/openssl.exe ]]; then
        OPENSSL=/usr/bin/openssl.exe
        if command -v cygpath >/dev/null 2>&1; then
            OPENSSL=$(cygpath -m "$OPENSSL")
        fi
    else
        OPENSSL=openssl
    fi
fi
QEMU=${QEMU:-qemu-system-x86_64}
SOCAT=${SOCAT:-socat}
SWTPM=${SWTPM:-swtpm}
CPIO=${CPIO:-cpio}
export PYTHON XORRISO OPENSSL QEMU SOCAT SWTPM CPIO

host_command_exists() {
    local name=$1
    if [[ "$name" == */* ]]; then
        if [[ -x "$name" ]]; then
            return 0
        fi
        if [[ "$HOST_OS" == "windows" && -f "$name" ]]; then
            return 0
        fi
        return 1
    fi
    command -v "$name" >/dev/null 2>&1
}

host_is_abs_path() {
    case "$1" in
        /*|[A-Za-z]:[\\/]*) return 0 ;;
        *) return 1 ;;
    esac
}

if [[ -z "${LIMINE_DIR:-}" ]]; then
    if [[ -f "$HOST_REPO_ROOT/build/limine/limine-bios.sys" ]]; then
        LIMINE_DIR=$HOST_REPO_ROOT/build/limine
    elif [[ "$HOST_OS" == "linux" && -f /usr/share/limine/limine-bios.sys ]]; then
        LIMINE_DIR=/usr/share/limine
    else
        LIMINE_DIR=$HOST_REPO_ROOT/build/limine
    fi
fi
if [[ -z "${LIMINE:-}" ]]; then
    for candidate in \
        "$LIMINE_DIR/limine" \
        "$LIMINE_DIR/limine.exe" \
        "$HOST_REPO_ROOT/build/limine/limine" \
        "$HOST_REPO_ROOT/build/limine/limine.exe"; do
        if [[ -f "$candidate" ]] && host_command_exists "$candidate"; then
            LIMINE=$candidate
            break
        fi
    done
    if [[ -z "${LIMINE:-}" ]]; then
        LIMINE=limine
    fi
fi
export LIMINE_DIR LIMINE

host_path() {
    local path=$1
    if [[ -z "$path" ]]; then
        printf ''
        return 0
    fi
    if [[ "$HOST_OS" != "windows" ]]; then
        printf '%s' "$path"
        return 0
    fi
    # MSYS2 exposes executables without their .exe suffix in PATH lookups;
    # native tools launched by Python need the actual extension.
    if [[ ! -e "$path" && -e "$path.exe" ]]; then
        path="$path.exe"
    fi
    if command -v cygpath >/dev/null 2>&1; then
        if ! host_is_abs_path "$path"; then
            path="$PWD/$path"
        fi
        cygpath -m "$path"
        return 0
    fi
    printf '%s' "$path"
}

# Native path for tools linked against the MSYS2 runtime (xorriso, mtools,
# the MSYS-linked OpenSSL).  On Windows those programs expect POSIX paths such
# as /d/repo/build; passing a cygpath -m drive path to a path-walking tool such
# as xorriso makes it resolve the drive string relative to its working
# directory.  Non-Windows hosts use the path unchanged.
host_posix_path() {
    local path=$1
    if [[ -z "$path" ]]; then
        printf ''
        return 0
    fi
    if [[ "$HOST_OS" != "windows" ]]; then
        printf '%s' "$path"
        return 0
    fi
    if command -v cygpath >/dev/null 2>&1; then
        cygpath -u "$path"
        return 0
    fi
    printf '%s' "$path"
}

host_lower() {
    printf '%s' "$1" | tr '[:upper:]' '[:lower:]'
}

host_cpu_count() {
    if [[ -n "${NUMBER_OF_PROCESSORS:-}" ]]; then
        printf '%s' "$NUMBER_OF_PROCESSORS"
        return 0
    fi
    if command -v nproc >/dev/null 2>&1; then
        nproc 2>/dev/null && return 0
    fi
    if command -v sysctl >/dev/null 2>&1; then
        sysctl -n hw.ncpu 2>/dev/null && return 0
    fi
    if command -v getconf >/dev/null 2>&1; then
        getconf _NPROCESSORS_ONLN 2>/dev/null && return 0
    fi
    printf '1'
}

# Python helpers run under the host Python interpreter and should receive
# native POSIX paths on MSYS2.  Passing cygpath -m drive paths to the
# MSYS-linked Python makes its startup path handling treat them as relative
# (for example, prepending the working directory to the script path).
host_python() {
    "$PYTHON" "$@"
}

host_hash() {
    host_python "$HOST_TOOLS_DIR/file-hash.py" "$2" "$1"
}

host_truncate() {
    host_python "$HOST_TOOLS_DIR/truncate-file.py" "$1" "$2"
}

host_find_ovmf_combined() {
    local qemu_share=""
    local qemu_path=""
    if host_command_exists "$QEMU"; then
        qemu_path=$(command -v "$QEMU" 2>/dev/null || true)
        if [[ -n "$qemu_path" ]]; then
            qemu_share="$(dirname "$qemu_path")/../share/qemu"
        fi
    fi
    local candidate
    for candidate in \
        "$HOST_REPO_ROOT/build/ovmf/OVMF.fd" \
        /usr/share/edk2/x64/OVMF.4m.fd \
        /usr/share/edk2/x64/OVMF.fd \
        /usr/share/edk2/ovmf/OVMF.fd \
        /usr/share/OVMF/OVMF.fd \
        /usr/share/ovmf/OVMF.fd \
        /usr/share/qemu/OVMF.fd \
        /usr/local/share/qemu/OVMF.fd \
        /opt/homebrew/share/qemu/OVMF.fd \
        ${qemu_share:+"$qemu_share/OVMF.fd"}; do
        if [[ -f "$candidate" ]]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done
    return 1
}

host_find_ovmf_split() {
    local mode=${1:-plain}
    local qemu_share=""
    local qemu_path=""
    local pair code vars
    if host_command_exists "$QEMU"; then
        qemu_path=$(command -v "$QEMU" 2>/dev/null || true)
        if [[ -n "$qemu_path" ]]; then
            qemu_share="$(dirname "$qemu_path")/../share/qemu"
        fi
    fi
    local -a pairs
    if [[ "$mode" == "secureboot" ]]; then
        pairs=(
            "$HOST_REPO_ROOT/build/ovmf/OVMF_CODE.secboot.fd|$HOST_REPO_ROOT/build/ovmf/OVMF_VARS.fd"
            "$HOST_REPO_ROOT/build/ovmf/OVMF_CODE.secboot.4m.fd|$HOST_REPO_ROOT/build/ovmf/OVMF_VARS.4m.fd"
            "/usr/share/edk2/x64/OVMF_CODE.secboot.4m.fd|/usr/share/edk2/x64/OVMF_VARS.4m.fd"
            "/usr/share/edk2/x64/OVMF_CODE.secboot.fd|/usr/share/edk2/x64/OVMF_VARS.fd"
            "/usr/share/edk2-ovmf/x64/OVMF_CODE.secboot.4m.fd|/usr/share/edk2-ovmf/x64/OVMF_VARS.4m.fd"
            "/usr/share/edk2-ovmf/x64/OVMF_CODE.secboot.fd|/usr/share/edk2-ovmf/x64/OVMF_VARS.fd"
            "/usr/share/OVMF/OVMF_CODE.secboot.4m.fd|/usr/share/OVMF/OVMF_VARS.4m.fd"
            "/usr/share/OVMF/OVMF_CODE.secboot.fd|/usr/share/OVMF/OVMF_VARS.fd"
            "/usr/share/OVMF/OVMF_CODE_4M.secboot.fd|/usr/share/OVMF/OVMF_VARS_4M.fd"
        )
    else
        pairs=()
    fi
    pairs+=(
        "$HOST_REPO_ROOT/build/ovmf/OVMF_CODE.fd|$HOST_REPO_ROOT/build/ovmf/OVMF_VARS.fd"
        "/usr/share/edk2/x64/OVMF_CODE.4m.fd|/usr/share/edk2/x64/OVMF_VARS.4m.fd"
        "/usr/share/edk2/x64/OVMF_CODE.fd|/usr/share/edk2/x64/OVMF_VARS.fd"
        "/usr/share/edk2-ovmf/x64/OVMF_CODE.4m.fd|/usr/share/edk2-ovmf/x64/OVMF_VARS.4m.fd"
        "/usr/share/edk2-ovmf/x64/OVMF_CODE.fd|/usr/share/edk2-ovmf/x64/OVMF_VARS.fd"
        "/usr/share/OVMF/OVMF_CODE.4m.fd|/usr/share/OVMF/OVMF_VARS.4m.fd"
        "/usr/share/OVMF/OVMF_CODE.fd|/usr/share/OVMF/OVMF_VARS.fd"
        "/usr/share/OVMF/OVMF_CODE_4M.fd|/usr/share/OVMF/OVMF_VARS_4M.fd"
        "/usr/share/ovmf/OVMF_CODE.fd|/usr/share/ovmf/OVMF_VARS.fd"
        "/usr/share/qemu/edk2-x86_64-code.fd|/usr/share/qemu/edk2-x86_64-vars.fd"
        "/usr/local/share/qemu/edk2-x86_64-code.fd|/usr/local/share/qemu/edk2-x86_64-vars.fd"
        "/opt/homebrew/share/qemu/edk2-x86_64-code.fd|/opt/homebrew/share/qemu/edk2-x86_64-vars.fd"
        "/opt/homebrew/opt/qemu/share/qemu/edk2-x86_64-code.fd|/opt/homebrew/opt/qemu/share/qemu/edk2-x86_64-vars.fd"
        "/mingw64/share/qemu/edk2-x86_64-code.fd|/mingw64/share/qemu/edk2-x86_64-vars.fd"
        "/ucrt64/share/qemu/edk2-x86_64-code.fd|/ucrt64/share/qemu/edk2-x86_64-vars.fd"
    )
    if [[ -n "$qemu_share" ]]; then
        pairs+=(
            "$qemu_share/edk2-x86_64-code.fd|$qemu_share/edk2-x86_64-vars.fd"
        )
    fi
    for pair in "${pairs[@]}"; do
        code=${pair%%|*}
        vars=${pair#*|}
        if [[ -f "$code" && -f "$vars" ]]; then
            printf '%s|%s\n' "$code" "$vars"
            return 0
        fi
    done
    return 1
}
