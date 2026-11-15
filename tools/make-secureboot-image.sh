#!/usr/bin/env bash
# Build a UEFI Secure Boot test ISO for the Stage 11 M34 milestone.
#
# The image contains a test-only UEFI application that enrolls a generated
# self-signed certificate into PK, KEK, and db, then chainloads a signed
# Limine.  Limine has the BLAKE2b-512 hash of this image's limine.conf
# enrolled, so it enforces hashes on every kernel/module path.
#
# Everything generated here is test material: the private key never leaves
# the build directory, and the certificate is self-signed with CA:TRUE so the
# firmware can use it as the platform key.
#
# Usage: make-secureboot-image.sh <kernel.elf> <output.iso>
# Environment: BUILD_DIR, USER_ELF, USER_M6_ELF, USER_M7_ELF, USER_M11_ELF,
#              USER_M13_ELF, USER_M14_ELF, USER_M15_ELF, USER_M16_ELF,
#              USER_M17_ELF, USER_M20_ELF, MODULE_ELVES, INITRAMFS, LIMINE,
#              LIMINE_DIR, LIMINE_CONF, SECUREBOOT_DIR, SECUREBOOT_KEYS,
#              SECUREBOOT_FAT_SIZE
#
# Outputs (inside SECUREBOOT_DIR):
#   keys/key.pem, keys/cert.pem      test signing material
#   limine/limine.efi                config-hash-enrolled, signed Limine
#   efi.img                          FAT image inside the ISO
#   manifest.txt                     fingerprints and hashes for evidence
#   auth/{PK,KEK,db}.auth            authenticated variable updates

set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 <kernel.elf> <output.iso>" >&2
    exit 2
fi

kernel=$1
iso=$2
build_dir=${BUILD_DIR:-build/selftest}
secureboot_dir=${SECUREBOOT_DIR:-$build_dir/secureboot}
keys_dir=${SECUREBOOT_KEYS:-$secureboot_dir/keys}
work_dir=$secureboot_dir/work
iso_root=$secureboot_dir/iso_root
limine=${LIMINE:-limine}
limine_dir=${LIMINE_DIR:-/usr/share/limine}
limine_conf=${LIMINE_CONF:-limine.conf}
fat_size=${SECUREBOOT_FAT_SIZE:-96M}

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
read -r -a module_array <<< "$module_elves"

fail() {
    echo "make-secureboot-image: $*" >&2
    exit 1
}

require_tool() {
    command -v "$1" >/dev/null 2>&1 || fail "required tool not found: $1"
}

for tool in clang lld-link openssl cert-to-efi-sig-list sign-efi-sig-list \
            b2sum mkfs.fat mcopy mmd truncate xorriso "$limine"; do
    require_tool "$tool"
done

for file in "$kernel" "$user_elf" "$user_m6_elf" "$user_m7_elf" \
            "$user_m11_elf" "$user_m13_elf" "$user_m14_elf" \
            "$user_m15_elf" "$user_m16_elf" "$user_m17_elf" \
            "$user_m20_elf" "${module_array[@]}" \
            "$initramfs" "$limine_conf" "$limine_dir/BOOTX64.EFI"; do
    [[ -f "$file" ]] || fail "required file not found: $file"
done

rm -rf "$work_dir" "$iso_root"
mkdir -p "$work_dir/auth" "$work_dir/limine" "$keys_dir" \
         "$iso_root/EFI" "$iso_root/boot/limine"

# ---------------------------------------------------------------------------
# Test key and self-signed certificate.
# ---------------------------------------------------------------------------
key=$keys_dir/key.pem
cert=$keys_dir/cert.pem
if [[ ! -f "$key" || ! -f "$cert" ]]; then
    rm -f "$key" "$cert"
    openssl req -x509 -newkey rsa:2048 -nodes -sha256 -days 3650 \
        -subj "/CN=Kernel M34 Test Secure Boot/" \
        -keyout "$key" -out "$cert" \
        -addext "basicConstraints=critical,CA:TRUE" \
        -addext "keyUsage=critical,digitalSignature,keyCertSign" \
        -addext "extendedKeyUsage=codeSigning" \
        >"$work_dir/keygen.log" 2>&1 || fail "openssl key generation failed"
fi
chmod 600 "$key"
cert_fingerprint=$(openssl x509 -in "$cert" -noout -fingerprint -sha256 |
                   cut -d= -f2)

# ---------------------------------------------------------------------------
# Kernel/module payload.  The FAT image is what Limine sees as boot(), so
# every file referenced from limine.conf must live there too.
# ---------------------------------------------------------------------------
mkdir -p "$iso_root/boot" "$iso_root/boot/limine" "$work_dir/fat/boot" \
         "$work_dir/fat/EFI/BOOT"

cp "$kernel" "$work_dir/fat/boot/kernel.elf"
cp "$user_elf" "$work_dir/fat/boot/init.elf"
cp "$user_m6_elf" "$work_dir/fat/boot/m6test.elf"
cp "$user_m7_elf" "$work_dir/fat/boot/m7test.elf"
cp "$user_m11_elf" "$work_dir/fat/boot/m11test.elf"
cp "$user_m13_elf" "$work_dir/fat/boot/m13test.elf"
cp "$user_m14_elf" "$work_dir/fat/boot/m14test.elf"
cp "$user_m15_elf" "$work_dir/fat/boot/m15test.elf"
cp "$user_m16_elf" "$work_dir/fat/boot/m16test.elf"
cp "$user_m17_elf" "$work_dir/fat/boot/m17test.elf"
cp "$user_m20_elf" "$work_dir/fat/boot/m20test.elf"
for file in "${module_array[@]}"; do
    cp "$file" "$work_dir/fat/boot/$(basename "$file")"
done
cp "$initramfs" "$work_dir/fat/boot/initramfs.cpio"

# The ISO tree keeps the BIOS files so the hybrid image remains inspectable,
# even though Secure Boot testing only uses the EFI path.
cp "$kernel" "$iso_root/boot/kernel.elf"
for file in "$user_elf" "$user_m6_elf" "$user_m7_elf" "$user_m11_elf" \
            "$user_m13_elf" "$user_m14_elf" "$user_m15_elf" \
            "$user_m16_elf" "$user_m17_elf" "$user_m20_elf" \
            "${module_array[@]}" "$initramfs"; do
    cp "$file" "$iso_root/boot/$(basename "$file")"
done
cp "$limine_dir/limine-bios.sys" "$iso_root/boot/limine/limine-bios.sys"
cp "$limine_dir/limine-bios-cd.bin" "$iso_root/boot/limine/limine-bios-cd.bin"
cp "$limine_dir/limine-uefi-cd.bin" "$iso_root/boot/limine/limine-uefi-cd.bin"

# ---------------------------------------------------------------------------
# Hashed limine.conf.  The Limine Secure Boot policy requires a BLAKE2b
# suffix on every non-EFI path once the config hash is enrolled.
# ---------------------------------------------------------------------------
hashed_conf=$work_dir/fat/EFI/BOOT/limine.conf
: >"$hashed_conf"
hash_of() {
    local path=$1
    if [[ $path == "boot():"* ]]; then
        path=${path#boot():}
        # Strip any existing "#hash" suffix before replacing it.
        path=${path%%#*}
        path=$work_dir/fat$path
    fi
    [[ -f "$path" ]] || fail "cannot hash missing file: $path"
    b2sum -l 512 "$path" | awk '{print $1}'
}
while IFS= read -r line || [[ -n $line ]]; do
    if [[ $line =~ ^([[:space:]]*(path|module_path):[[:space:]]*)([^[:space:]]+)(.*)$ ]]; then
        prefix=${BASH_REMATCH[1]}
        path=${BASH_REMATCH[3]}
        suffix=${BASH_REMATCH[4]}
        if [[ $path == *'#'* ]]; then
            path=${path%%#*}
        fi
        hash=$(hash_of "$path")
        printf '%s%s#%s%s\n' "$prefix" "$path" "$hash" "$suffix" \
            >>"$hashed_conf"
    else
        printf '%s\n' "$line" >>"$hashed_conf"
    fi
done <"$limine_conf"
cp "$hashed_conf" "$iso_root/boot/limine/limine.conf"

config_hash=$(b2sum -l 512 "$hashed_conf" | awk '{print $1}')

# ---------------------------------------------------------------------------
# Signed Limine with the config hash enrolled.
# ---------------------------------------------------------------------------
cp "$limine_dir/BOOTX64.EFI" "$work_dir/limine/limine.efi"
"$limine" enroll-config "$work_dir/limine/limine.efi" "$config_hash" \
    >"$work_dir/enroll-config.log" 2>&1 ||
    fail "limine enroll-config failed"
python3 "$(dirname "$0")/sign-pe.py" sign "$key" "$cert" \
    "$work_dir/limine/limine.efi" "$work_dir/fat/EFI/BOOT/limine.efi" \
    >"$work_dir/sign-limine.log"

# The ISO root also carries the signed Limine for external inspection.
cp "$work_dir/fat/EFI/BOOT/limine.efi" "$iso_root/EFI/BOOTX64.EFI"

# ---------------------------------------------------------------------------
# Enrollment bootstrap.
# ---------------------------------------------------------------------------
clang --target=x86_64-unknown-uefi -std=gnu17 -O2 -ffreestanding \
    -fno-stack-protector -fno-builtin -fshort-wchar -mno-red-zone \
    -Wall -Wextra -Werror -c "$(dirname "$0")/efi-bootstrap.c" \
    -o "$work_dir/bootstrap.o"
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib \
    /out:"$work_dir/bootstrap.efi" "$work_dir/bootstrap.o"
python3 "$(dirname "$0")/sign-pe.py" sign "$key" "$cert" \
    "$work_dir/bootstrap.efi" "$work_dir/fat/EFI/BOOT/BOOTX64.EFI" \
    >"$work_dir/sign-bootstrap.log"

# ---------------------------------------------------------------------------
# Authenticated variable updates.  The timestamps must increase because the
# firmware rejects a time-based update that is not newer than the variable's
# current timestamp.
# ---------------------------------------------------------------------------
cert-to-efi-sig-list "$cert" "$work_dir/db.esl"
sign-efi-sig-list -c "$cert" -k "$key" -t "2026-11-15 00:00:00" \
    PK "$work_dir/db.esl" "$work_dir/auth/PK.auth" >/dev/null
sign-efi-sig-list -c "$cert" -k "$key" -t "2026-11-15 00:00:01" \
    KEK "$work_dir/db.esl" "$work_dir/auth/KEK.auth" >/dev/null
sign-efi-sig-list -c "$cert" -k "$key" -g d719b2cb-3d3a-4596-a3bc-dad00e67656f \
    -t "2026-11-15 00:00:02" db "$work_dir/db.esl" \
    "$work_dir/auth/db.auth" >/dev/null
cp "$work_dir/auth/PK.auth" "$work_dir/fat/EFI/BOOT/PK.auth"
cp "$work_dir/auth/KEK.auth" "$work_dir/fat/EFI/BOOT/KEK.auth"
cp "$work_dir/auth/db.auth" "$work_dir/fat/EFI/BOOT/db.auth"

# ---------------------------------------------------------------------------
# FAT image and El Torito ISO.
# ---------------------------------------------------------------------------
efi_img=$secureboot_dir/efi.img
rm -f "$efi_img"
truncate -s "$fat_size" "$efi_img"
mkfs.fat -F 32 -n KERNELM34 "$efi_img" >/dev/null
mmd -i "$efi_img" ::/EFI ::/EFI/BOOT ::/boot
mcopy -i "$efi_img" "$work_dir/fat/EFI/BOOT/BOOTX64.EFI" \
    ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$efi_img" "$work_dir/fat/EFI/BOOT/limine.efi" \
    ::/EFI/BOOT/limine.efi
mcopy -i "$efi_img" "$work_dir/fat/EFI/BOOT/limine.conf" \
    ::/EFI/BOOT/limine.conf
mcopy -i "$efi_img" "$work_dir/fat/EFI/BOOT/PK.auth" ::/EFI/BOOT/PK.auth
mcopy -i "$efi_img" "$work_dir/fat/EFI/BOOT/KEK.auth" ::/EFI/BOOT/KEK.auth
mcopy -i "$efi_img" "$work_dir/fat/EFI/BOOT/db.auth" ::/EFI/BOOT/db.auth
for file in "$work_dir"/fat/boot/*; do
    mcopy -i "$efi_img" "$file" "::/boot/$(basename "$file")"
done

mkdir -p "$iso_root/EFI"
cp "$efi_img" "$iso_root/EFI/efi.img"
mkdir -p "$(dirname "$iso")"
rm -f "$iso"
xorriso -as mkisofs -R -r -J -V KERNELM34 \
    --efi-boot EFI/efi.img -efi-boot-part --efi-boot-image \
    "$iso_root" -o "$iso" >"$work_dir/xorriso.log" 2>&1 ||
    fail "xorriso failed (see $work_dir/xorriso.log)"

# ---------------------------------------------------------------------------
# Evidence manifest.
# ---------------------------------------------------------------------------
manifest=$secureboot_dir/manifest.txt
{
    echo "M34 Secure Boot test image"
    echo "kernel: $(sha256sum "$kernel" | awk '{print $1}')"
    echo "cert_sha256: $cert_fingerprint"
    echo "cert_subject: $(openssl x509 -in "$cert" -noout -subject)"
    echo "limine_base_sha256: $(sha256sum "$limine_dir/BOOTX64.EFI" | awk '{print $1}')"
    echo "limine_signed_sha256: $(sha256sum "$work_dir/fat/EFI/BOOT/limine.efi" | awk '{print $1}')"
    echo "bootstrap_signed_sha256: $(sha256sum "$work_dir/fat/EFI/BOOT/BOOTX64.EFI" | awk '{print $1}')"
    echo "config_blake2b512: $config_hash"
    echo "config_sha256: $(sha256sum "$hashed_conf" | awk '{print $1}')"
    echo "auth_pk_sha256: $(sha256sum "$work_dir/auth/PK.auth" | awk '{print $1}')"
    echo "auth_kek_sha256: $(sha256sum "$work_dir/auth/KEK.auth" | awk '{print $1}')"
    echo "auth_db_sha256: $(sha256sum "$work_dir/auth/db.auth" | awk '{print $1}')"
    echo "efi_img_sha256: $(sha256sum "$efi_img" | awk '{print $1}')"
    echo "iso_sha256: $(sha256sum "$iso" | awk '{print $1}')"
    echo "limine_auth_digest: $(python3 "$(dirname "$0")/sign-pe.py" digest "$work_dir/fat/EFI/BOOT/limine.efi")"
    echo "bootstrap_auth_digest: $(python3 "$(dirname "$0")/sign-pe.py" digest "$work_dir/fat/EFI/BOOT/BOOTX64.EFI")"
} >"$manifest"

cat "$manifest"
echo "built $iso"
