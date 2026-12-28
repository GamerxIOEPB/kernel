#!/usr/bin/env bash
# Build a BIOS/UEFI hybrid Limine ISO around the kernel ELF.
#
# Usage: make-iso.sh <kernel.elf> <output.iso>
# Environment: BUILD_DIR, USER_ELF, USER_M6_ELF, USER_M7_ELF, USER_M11_ELF,
#              USER_M13_ELF, USER_M14_ELF, USER_M15_ELF, USER_M16_ELF,
#              USER_M17_ELF, USER_M20_ELF, MODULE_ELVES, INITRAMFS, LIMINE,
#              LIMINE_DIR, LIMINE_CONF

set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 <kernel.elf> <output.iso>" >&2
    exit 2
fi

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"
kernel=$1
iso=$2
build_dir=${BUILD_DIR:-build/selftest}
user_elf=${USER_ELF:-$build_dir/user/init.elf}
user_m6_elf=${USER_M6_ELF:-$build_dir/user/m6test.elf}
user_m7_elf=${USER_M7_ELF:-$build_dir/user/m7test.elf}
user_m11_elf=${USER_M11_ELF:-$build_dir/user/m11test.elf}
user_m13_elf=${USER_M13_ELF:-$build_dir/user/m13test.elf}
user_m14_elf=${USER_M14_ELF:-$build_dir/user/m14test.elf}
user_m15_elf=${USER_M15_ELF:-$build_dir/user/m15test.elf}
user_m16_elf=${USER_M16_ELF:-$build_dir/user/m16test.elf}
user_m17_elf=${USER_M17_ELF:-$build_dir/user/m17test.elf}
user_m20_elf=${USER_M20_ELF:-$build_dir/user/m20test.elf}
module_elves=${MODULE_ELVES:-"$build_dir/modules/m12sample.elf $build_dir/modules/m12fault.elf $build_dir/modules/m12undef.elf $build_dir/modules/m12badver.elf $build_dir/modules/m12fail.elf"}
initramfs=${INITRAMFS:-$build_dir/initramfs.cpio}
limine=$LIMINE
limine_dir=$LIMINE_DIR
limine_conf=${LIMINE_CONF:-limine.conf}
iso_root="$build_dir/iso_root"
read -r -a module_array <<< "$module_elves"

for file in "$kernel" "$user_elf" "$user_m6_elf" "$user_m7_elf" \
            "$user_m11_elf" "$user_m13_elf" "$user_m14_elf" \
            "$user_m15_elf" "$user_m16_elf" "$user_m17_elf" \
            "$user_m20_elf" "${module_array[@]}" \
            "$initramfs" "$limine_conf" \
            "$limine_dir/limine-bios.sys" \
            "$limine_dir/limine-bios-cd.bin" \
            "$limine_dir/limine-uefi-cd.bin" \
            "$limine_dir/BOOTX64.EFI"; do
    if [[ ! -f "$file" ]]; then
        echo "error: required file not found: $file" >&2
        exit 1
    fi
done

if ! limine_resolved=$(command -v "$limine" 2>/dev/null || true); then
    limine_resolved=""
fi
if [[ -z "$limine_resolved" && -f "$limine" ]]; then
    limine_resolved=$limine
fi
if [[ -z "$limine_resolved" ]]; then
    echo "error: Limine host utility '$limine' not found (needed for bios-install)" >&2
    exit 1
fi

if ! host_command_exists "$XORRISO"; then
    echo "error: xorriso not found (set XORRISO)" >&2
    exit 1
fi

rm -rf "$iso_root"
mkdir -p "$iso_root/boot/limine" "$iso_root/EFI/BOOT"

cp "$kernel" "$iso_root/boot/kernel.elf"
cp "$user_elf" "$iso_root/boot/init.elf"
cp "$user_m6_elf" "$iso_root/boot/m6test.elf"
cp "$user_m7_elf" "$iso_root/boot/m7test.elf"
cp "$user_m11_elf" "$iso_root/boot/m11test.elf"
cp "$user_m13_elf" "$iso_root/boot/m13test.elf"
cp "$user_m14_elf" "$iso_root/boot/m14test.elf"
cp "$user_m15_elf" "$iso_root/boot/m15test.elf"
cp "$user_m16_elf" "$iso_root/boot/m16test.elf"
cp "$user_m17_elf" "$iso_root/boot/m17test.elf"
cp "$user_m20_elf" "$iso_root/boot/m20test.elf"
for file in "${module_array[@]}"; do
    cp "$file" "$iso_root/boot/$(basename "$file")"
done
cp "$initramfs" "$iso_root/boot/initramfs.cpio"
cp "$limine_conf" "$iso_root/boot/limine/limine.conf"
cp "$limine_dir/limine-bios.sys" "$iso_root/boot/limine/limine-bios.sys"
cp "$limine_dir/limine-bios-cd.bin" "$iso_root/boot/limine/limine-bios-cd.bin"
cp "$limine_dir/limine-uefi-cd.bin" "$iso_root/boot/limine/limine-uefi-cd.bin"
cp "$limine_dir/BOOTX64.EFI" "$iso_root/EFI/BOOT/BOOTX64.EFI"

mkdir -p "$(dirname "$iso")"
rm -f "$iso"

"$XORRISO" -as mkisofs -R -r -J \
    -b boot/limine/limine-bios-cd.bin \
    -no-emul-boot -boot-load-size 4 -boot-info-table \
    --efi-boot boot/limine/limine-uefi-cd.bin \
    -efi-boot-part --efi-boot-image --protective-msdos-label \
    "$(host_posix_path "$iso_root")" -o "$(host_posix_path "$iso")"

"$(host_path "$limine_resolved")" bios-install "$(host_path "$iso")"

echo "built $iso"
