#!/usr/bin/env bash
# Build one fuzz ISO: the kernel's own release ISO layout, with our fuzzer as
# the first Limine module (the kernel's init) under a configuration name.
#
# The module path is what the kernel hands to the process as argv[0], so the
# file name carries the campaign configuration:
#
#   boot():/boot/f_<seed:16hex>_<start:8hex>_<count:8hex>[_a].elf
#
# Usage: fuzziso.sh <output.iso> <seed-hex16> <start-hex8> <count-hex8> [a]
#
# Environment:
#   KERNEL_REPO       kernel checkout (default: two levels above this script)
#   BUILD_DIR         fuzzer build directory (default: tools/fuzzer/build)
#   KERNEL_BUILD_DIR  kernel build directory (default: build/release)
#   ISO_ROOT          prepared ISO root from the kernel build
#                     (default: $KERNEL_BUILD_DIR/iso_root)

set -euo pipefail

if [[ $# -lt 4 || $# -gt 5 ]]; then
    echo "usage: $0 <output.iso> <seed-hex16> <start-hex8> <count-hex8> [a]" >&2
    exit 2
fi

source "$(cd "$(dirname "$0")" && pwd)/../../lib/host.sh"

iso_out=$1
seed=$2
start=$3
count=$4
aggressive=${5:-}
here=$(cd "$(dirname "$0")" && pwd)
project=$(cd "$here/.." && pwd)
kernel_repo=${KERNEL_REPO:-$project/../..}
build_dir=${BUILD_DIR:-$project/build}
kernel_build=${KERNEL_BUILD_DIR:-$kernel_repo/build/release}
if ! host_is_abs_path "$kernel_build"; then
    kernel_build=$kernel_repo/$kernel_build
fi
iso_root=${ISO_ROOT:-$kernel_build/iso_root}
limine=$LIMINE
guest_elf=${GUEST_ELF:-$build_dir/guest/fuzzsys.elf}

for value in "$seed" "$start" "$count"; do
    [[ "$value" =~ ^[0-9a-f]+$ ]] || {
        echo "fuzziso: '$value' is not lowercase hex" >&2
        exit 2
    }
done
[[ ${#seed} -eq 16 && ${#start} -eq 8 && ${#count} -eq 8 ]] || {
    echo "fuzziso: expected 16/8/8 hex digits, got ${#seed}/${#start}/${#count}" >&2
    exit 2
}
[[ -z "$aggressive" || "$aggressive" == "a" ]] || {
    echo "fuzziso: aggressive flag must be empty or 'a'" >&2
    exit 2
}
[[ -d "$iso_root" ]] || {
    echo "fuzziso: ISO root '$iso_root' is missing; build the kernel ISO once" >&2
    exit 2
}
[[ -f "$guest_elf" ]] || {
    echo "fuzziso: guest ELF '$guest_elf' is missing; run 'make guest'" >&2
    exit 2
}
[[ -f "$kernel_repo/limine.conf" ]] || {
    echo "fuzziso: kernel limine.conf not found under $kernel_repo" >&2
    exit 2
}

module="f_${seed}_${start}_${count}${aggressive:+_a}.elf"
boot_dir=$iso_root/boot

# Keep exactly one fuzz module in the ISO so repeated runs cannot accumulate
# stale images next to the kernel's normal init.elf.
rm -f "$boot_dir"/f_*.elf
cp "$guest_elf" "$boot_dir/$module"

# Replace only the first module_path (the kernel's init) and leave the rest of
# the kernel configuration untouched, including cmdline, KASLR and the other
# fifteen modules the kernel expects at fixed indices.
awk -v module="$module" '
    /^[[:space:]]*module_path:/ {
        if (!replaced) {
            print "    module_path: boot():/boot/" module
            replaced = 1
            next
        }
    }
    { print }
    END {
        if (!replaced) {
            print "fuzziso: limine.conf has no module_path entry" > "/dev/stderr"
            exit 1
        }
    }
' "$kernel_repo/limine.conf" >"$boot_dir/limine/limine.conf"

if ! limine_resolved=$(command -v "$limine" 2>/dev/null || true); then
    limine_resolved=""
fi
if [[ -z "$limine_resolved" && -f "$limine" ]]; then
    limine_resolved=$limine
fi
if [[ -z "$limine_resolved" ]]; then
    echo "fuzziso: Limine host utility '$limine' not found" >&2
    exit 1
fi
if ! host_command_exists "$XORRISO"; then
    echo "fuzziso: xorriso not found (set XORRISO)" >&2
    exit 1
fi

mkdir -p "$(dirname "$iso_out")"
rm -f "$iso_out"

"$XORRISO" -as mkisofs -R -r -J \
    -b boot/limine/limine-bios-cd.bin \
    -no-emul-boot -boot-load-size 4 -boot-info-table \
    --efi-boot boot/limine/limine-uefi-cd.bin \
    -efi-boot-part --efi-boot-image --protective-msdos-label \
    "$(host_posix_path "$iso_root")" -o "$(host_posix_path "$iso_out")" >/dev/null

"$(host_path "$limine_resolved")" bios-install "$(host_path "$iso_out")" >/dev/null

echo "$iso_out"
