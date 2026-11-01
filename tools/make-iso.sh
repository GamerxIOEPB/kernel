#!/usr/bin/env bash
# Build a BIOS/UEFI hybrid Limine ISO around the kernel ELF.
#
# Usage: make-iso.sh <kernel.elf> <output.iso>
# Environment: BUILD_DIR, USER_ELF, USER_M6_ELF, USER_M7_ELF, USER_M11_ELF,
#              INITRAMFS, LIMINE, LIMINE_DIR

set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 <kernel.elf> <output.iso>" >&2
    exit 2
fi

kernel=$1
iso=$2
build_dir=${BUILD_DIR:-build/selftest}
user_elf=${USER_ELF:-$build_dir/user/init.elf}
user_m6_elf=${USER_M6_ELF:-$build_dir/user/m6test.elf}
user_m7_elf=${USER_M7_ELF:-$build_dir/user/m7test.elf}
user_m11_elf=${USER_M11_ELF:-$build_dir/user/m11test.elf}
initramfs=${INITRAMFS:-$build_dir/initramfs.cpio}
limine=${LIMINE:-limine}
limine_dir=${LIMINE_DIR:-/usr/share/limine}
iso_root="$build_dir/iso_root"

for file in "$kernel" "$user_elf" "$user_m6_elf" "$user_m7_elf" \
            "$user_m11_elf" "$initramfs" limine.conf \
            "$limine_dir/limine-bios.sys" \
            "$limine_dir/limine-bios-cd.bin" \
            "$limine_dir/limine-uefi-cd.bin" \
            "$limine_dir/BOOTX64.EFI"; do
    if [[ ! -f "$file" ]]; then
        echo "error: required file not found: $file" >&2
        exit 1
    fi
done

if ! command -v "$limine" >/dev/null 2>&1; then
    echo "error: Limine host utility '$limine' not found (needed for bios-install)" >&2
    exit 1
fi

if ! command -v xorriso >/dev/null 2>&1; then
    echo "error: xorriso not found" >&2
    exit 1
fi

rm -rf "$iso_root"
mkdir -p "$iso_root/boot/limine" "$iso_root/EFI/BOOT"

cp "$kernel" "$iso_root/boot/kernel.elf"
cp "$user_elf" "$iso_root/boot/init.elf"
cp "$user_m6_elf" "$iso_root/boot/m6test.elf"
cp "$user_m7_elf" "$iso_root/boot/m7test.elf"
cp "$user_m11_elf" "$iso_root/boot/m11test.elf"
cp "$initramfs" "$iso_root/boot/initramfs.cpio"
cp limine.conf "$iso_root/boot/limine/limine.conf"
cp "$limine_dir/limine-bios.sys" "$iso_root/boot/limine/limine-bios.sys"
cp "$limine_dir/limine-bios-cd.bin" "$iso_root/boot/limine/limine-bios-cd.bin"
cp "$limine_dir/limine-uefi-cd.bin" "$iso_root/boot/limine/limine-uefi-cd.bin"
cp "$limine_dir/BOOTX64.EFI" "$iso_root/EFI/BOOT/BOOTX64.EFI"

mkdir -p "$(dirname "$iso")"
rm -f "$iso"

xorriso -as mkisofs -R -r -J \
    -b boot/limine/limine-bios-cd.bin \
    -no-emul-boot -boot-load-size 4 -boot-info-table \
    --efi-boot boot/limine/limine-uefi-cd.bin \
    -efi-boot-part --efi-boot-image --protective-msdos-label \
    "$iso_root" -o "$iso"

"$limine" bios-install "$iso"

echo "built $iso"
