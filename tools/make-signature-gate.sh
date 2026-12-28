#!/usr/bin/env bash
# Build an M25 release ISO whose /boot/m12sample.elf is unsigned or tampered.
#
# Usage: make-signature-gate.sh <source-build-dir> <unsigned|tampered> [out-dir]
#
# The source build directory must contain a release kernel, user images,
# initramfs, and signed modules. The repository limine.conf is used unchanged,
# so the boot command line stays "m4" and the module list stays at 16 entries.

set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 ]]; then
    echo "usage: $0 <source-build-dir> <unsigned|tampered> [out-dir]" >&2
    exit 2
fi

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"

source_dir=$1
kind=$2
out_dir=${3:-build/m25-signature-gate-$kind}

case "$kind" in
    unsigned|tampered) ;;
    *) echo "error: kind must be unsigned or tampered" >&2; exit 2 ;;
esac

for file in "$source_dir/kernel.elf" "$source_dir/modules/m12sample.elf" \
            "$source_dir/modules/m12fault.elf" \
            "$source_dir/modules/m12undef.elf" \
            "$source_dir/modules/m12badver.elf" \
            "$source_dir/modules/m12fail.elf" \
            "$source_dir/initramfs.cpio" "$source_dir/user/init.elf" \
            "$source_dir/user/m6test.elf" "$source_dir/user/m7test.elf" \
            "$source_dir/user/m11test.elf" "$source_dir/user/m13test.elf" \
            "$source_dir/user/m14test.elf" "$source_dir/user/m15test.elf" \
            "$source_dir/user/m16test.elf" "$source_dir/user/m17test.elf" \
            "$source_dir/user/m20test.elf"; do
    if [[ ! -f "$file" ]]; then
        echo "error: required build artifact not found: $file" >&2
        exit 1
    fi
done

mkdir -p "$out_dir"
cp "$source_dir/modules/m12sample.elf" "$out_dir/m12sample.elf"

if [[ "$kind" == "unsigned" ]]; then
    "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-module.py")" strip \
        "$(host_path "$out_dir/m12sample.elf")"
else
    "$PYTHON" - "$(host_path "$out_dir/m12sample.elf")" <<'PY'
import sys

path = sys.argv[1]
data = bytearray(open(path, "rb").read())
magic = b"KMOD"
offset = data.find(magic)
if offset < 0:
    raise SystemExit("error: .kmod_info magic not found")
# struct kmod_info description starts at offset 60; keep the mutation inside a
# field that the ELF/metadata parser accepts so signature rejection is the
# specific gate under test.
description = offset + 60
data[description] = ord("X") if data[description] != ord("X") else ord("Y")
open(path, "wb").write(data)
PY
fi

BUILD_DIR="$out_dir" \
USER_ELF="$source_dir/user/init.elf" \
USER_M6_ELF="$source_dir/user/m6test.elf" \
USER_M7_ELF="$source_dir/user/m7test.elf" \
USER_M11_ELF="$source_dir/user/m11test.elf" \
USER_M13_ELF="$source_dir/user/m13test.elf" \
USER_M14_ELF="$source_dir/user/m14test.elf" \
USER_M15_ELF="$source_dir/user/m15test.elf" \
USER_M16_ELF="$source_dir/user/m16test.elf" \
USER_M17_ELF="$source_dir/user/m17test.elf" \
USER_M20_ELF="$source_dir/user/m20test.elf" \
MODULE_ELVES="$out_dir/m12sample.elf $source_dir/modules/m12fault.elf $source_dir/modules/m12undef.elf $source_dir/modules/m12badver.elf $source_dir/modules/m12fail.elf" \
INITRAMFS="$source_dir/initramfs.cpio" \
LIMINE_CONF="${LIMINE_CONF:-limine.conf}" \
bash "$HOST_TOOLS_DIR/make-iso.sh" \
    "$source_dir/kernel.elf" "$out_dir/kernel.iso"

echo "built $kind signature gate ISO: $out_dir/kernel.iso"
