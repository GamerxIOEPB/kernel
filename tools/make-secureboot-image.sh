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

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"

kernel=$1
iso=$2
build_dir=${BUILD_DIR:-build/selftest}
secureboot_dir=${SECUREBOOT_DIR:-$build_dir/secureboot}
keys_dir=${SECUREBOOT_KEYS:-$secureboot_dir/keys}
work_dir=$secureboot_dir/work
iso_root=$secureboot_dir/iso_root
limine=$LIMINE
limine_dir=$LIMINE_DIR
limine_conf=${LIMINE_CONF:-limine.conf}
clang_cmd=${CLANG:-clang}
lld_link_cmd=${LLD_LINK:-lld-link}
cert_to_efi_sig_list=${CERT_TO_EFI_SIG_LIST:-cert-to-efi-sig-list}
sign_efi_sig_list=${SIGN_EFI_SIG_LIST:-sign-efi-sig-list}
mkfs_fat_cmd=${MKFS_FAT:-mkfs.fat}
mcopy_cmd=${MCOPY:-mcopy}
mmd_cmd=${MMD:-mmd}
fat_size=${SECUREBOOT_FAT_SIZE:-96M}
anchor_kind=${SECUREBOOT_ANCHOR_KIND:-test}
tag=${SECUREBOOT_TAG:-KERNELM34}
extra_cmdline=${SECUREBOOT_EXTRA_CMDLINE:-}
chain_dir=${SECUREBOOT_CHAIN_DIR:-}
key_dir=${SECUREBOOT_KEY_DIR:-}
rotation_old=${SECUREBOOT_ROTATION_OLD_CERT:-}
sign_key=${SECUREBOOT_SIGN_KEY:-$keys_dir/key.pem}
sign_cert=${SECUREBOOT_SIGN_CERT:-$keys_dir/cert.pem}
bootstrap_key=${SECUREBOOT_BOOTSTRAP_KEY:-$sign_key}
bootstrap_cert=${SECUREBOOT_BOOTSTRAP_CERT:-$sign_cert}
pk_key=${SECUREBOOT_PK_KEY:-$bootstrap_key}
pk_cert=${SECUREBOOT_PK_CERT:-$bootstrap_cert}
kek_key=${SECUREBOOT_KEK_KEY:-$pk_key}
kek_cert=${SECUREBOOT_KEK_CERT:-$pk_cert}
db_certs=${SECUREBOOT_DB_CERTS:-$sign_cert}
explicit_sign=0
if [[ -n "${SECUREBOOT_SIGN_KEY:-}" || -n "${SECUREBOOT_SIGN_CERT:-}" ]]; then
    explicit_sign=1
fi
read -r -a db_cert_array <<<"$db_certs"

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

log_command() {
    printf 'command:'
    printf ' %s' "$@"
    printf '\n'
}

# Run a build/signing step with output preserved in a per-step log.  On
# failure print the description, exit status, command, and log contents so CI
# failures are self-contained without exposing generated key material.
run_logged() {
    local description=$1
    local log_file=$2
    local status=0
    shift 2
    log_command "$@" >>"$log_file"
    "$@" >>"$log_file" 2>&1 || status=$?
    if [[ $status -ne 0 ]]; then
        {
            echo "make-secureboot-image: $description failed (exit $status)"
            echo "log: $log_file"
            cat "$log_file" 2>/dev/null || true
        } >&2
        return "$status"
    fi
    return 0
}

require_tool() {
    host_command_exists "$1" || fail "required tool not found: $1"
}

for tool in "$clang_cmd" "$lld_link_cmd" "$OPENSSL" "$cert_to_efi_sig_list" \
            "$sign_efi_sig_list" "$mkfs_fat_cmd" "$mcopy_cmd" "$mmd_cmd" \
            "$XORRISO" "$limine" "$PYTHON"; do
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
# Signing material. Test builds generate a per-build self-signed certificate;
# production builds must point SECUREBOOT_SIGN_KEY/CERT at an operator-owned
# release key issued by the production hierarchy.
# ---------------------------------------------------------------------------
case "$anchor_kind" in
    test|production) ;;
    *) fail "SECUREBOOT_ANCHOR_KIND must be test or production" ;;
esac
if [[ "$anchor_kind" == "production" && "$explicit_sign" == "0" ]]; then
    fail "production anchor requires SECUREBOOT_SIGN_KEY and SECUREBOOT_SIGN_CERT"
fi
if [[ -n "$chain_dir" ]]; then
    [[ "$anchor_kind" == "production" ]] ||
        fail "SECUREBOOT_CHAIN_DIR requires a production anchor"
    [[ -n "$key_dir" ]] ||
        fail "SECUREBOOT_CHAIN_DIR requires SECUREBOOT_KEY_DIR"
fi
if [[ ! -f "$sign_key" || ! -f "$sign_cert" ]]; then
    if [[ "$explicit_sign" != "0" ]]; then
        fail "configured signing key/certificate is missing"
    fi
    rm -f "$sign_key" "$sign_cert"
    openssl_resolved=$(command -v "$OPENSSL" 2>/dev/null || printf '%s' "$OPENSSL")
    openssl_version=$("$OPENSSL" version 2>&1 || true)
    {
        printf 'openssl: %s\n' "$openssl_resolved"
        printf 'version: %s\n' "${openssl_version:-unavailable}"
    } >"$work_dir/keygen.log"
    if ! run_logged "openssl key generation" "$work_dir/keygen.log" \
        "$OPENSSL" req -x509 -newkey rsa:2048 -nodes -sha256 -days 3650 \
        -subj "/CN=Kernel M34 Test Secure Boot/" \
        -keyout "$(host_path "$sign_key")" -out "$(host_path "$sign_cert")" \
        -addext "basicConstraints=critical,CA:TRUE" \
        -addext "keyUsage=critical,digitalSignature,keyCertSign" \
        -addext "extendedKeyUsage=codeSigning"; then
        rm -f "$sign_key" "$sign_cert"
        exit 1
    fi
fi
for file in "$bootstrap_key" "$bootstrap_cert" "$pk_key" "$pk_cert" \
            "$kek_key" "$kek_cert" "${db_cert_array[@]}"; do
    [[ -f "$file" ]] || fail "required signing file not found: $file"
done
chmod 600 "$sign_key" "$bootstrap_key" "$pk_key" "$kek_key" 2>/dev/null || true
cert_fingerprint=$("$OPENSSL" x509 -in "$(host_path "$sign_cert")" -noout \
    -fingerprint -sha256 | cut -d= -f2)
if [[ "$anchor_kind" == "production" ]]; then
    subject=$("$OPENSSL" x509 -in "$(host_path "$sign_cert")" -noout -subject)
    subject_lower=$(host_lower "$subject")
    if [[ "$subject_lower" == *test* ]]; then
        fail "refusing to use a test certificate as the production anchor"
    fi
fi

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

# Production chain builds sign every module fixture before the configuration
# hashes are computed, so limine.conf binds the exact KMODSIG1-signed bytes
# that the image carries.  The module key stays independent of the UEFI
# release hierarchy.
if [[ -n "$chain_dir" ]]; then
    [[ -n "${SECUREBOOT_MODULE_KEY:-}" ]] ||
        fail "production chain requires SECUREBOOT_MODULE_KEY for module fixtures"
    for module in "${module_array[@]}"; do
        base=$(basename "$module")
        "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-module.py")" sign \
            "$(host_path "$SECUREBOOT_MODULE_KEY")" \
            "$(host_path "$work_dir/fat/boot/$base")" >/dev/null
        cp "$work_dir/fat/boot/$base" "$iso_root/boot/$base"
    done
fi

# ---------------------------------------------------------------------------
# Hashed limine.conf.  The Limine Secure Boot policy requires a BLAKE2b
# suffix on every non-EFI path once the config hash is enrolled.
# ---------------------------------------------------------------------------
input_conf=$limine_conf
if [[ -n "$extra_cmdline" ]]; then
    [[ "$extra_cmdline" =~ ^[A-Za-z0-9_=.,:+-]+$ ]] ||
        fail "SECUREBOOT_EXTRA_CMDLINE contains unsupported characters"
    awk -v extra="$extra_cmdline" '
        /^[[:space:]]*cmdline:/ {
            if (done) {
                print "make-secureboot-image: duplicate cmdline entry" > "/dev/stderr"
                exit 1
            }
            print $0 " " extra
            done = 1
            next
        }
        { print }
        END {
            if (!done) {
                print "make-secureboot-image: missing cmdline entry" > "/dev/stderr"
                exit 1
            }
        }
    ' "$limine_conf" >"$work_dir/limine-input.conf"
    input_conf=$work_dir/limine-input.conf
fi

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
    host_hash "$path" blake2b-512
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
done <"$input_conf"
cp "$hashed_conf" "$iso_root/boot/limine/limine.conf"

config_hash=$(host_hash "$hashed_conf" blake2b-512)

# ---------------------------------------------------------------------------
# Signed Limine with the config hash enrolled.
# ---------------------------------------------------------------------------
cp "$limine_dir/BOOTX64.EFI" "$work_dir/limine/limine.efi"
run_logged "limine enroll-config" "$work_dir/enroll-config.log" \
    "$limine" enroll-config "$(host_path "$work_dir/limine/limine.efi")" \
    "$config_hash"
if [[ -z "$chain_dir" ]]; then
    run_logged "PE signing Limine" "$work_dir/sign-limine.log" \
        "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-pe.py")" sign \
        "$(host_path "$sign_key")" "$(host_path "$sign_cert")" \
        "$(host_path "$work_dir/limine/limine.efi")" \
        "$(host_path "$work_dir/fat/EFI/BOOT/limine.efi")"
fi

# ---------------------------------------------------------------------------
# Enrollment bootstrap.
# ---------------------------------------------------------------------------
"$clang_cmd" --target=x86_64-unknown-uefi -std=gnu17 -O2 -ffreestanding \
    -fno-stack-protector -fno-builtin -fshort-wchar -mno-red-zone \
    -Wall -Wextra -Werror -c "$(host_path "$HOST_TOOLS_DIR/efi-bootstrap.c")" \
    -o "$(host_path "$work_dir/bootstrap.o")"
"$lld_link_cmd" /subsystem:efi_application /entry:efi_main /nodefaultlib \
    "/out:$(host_path "$work_dir/bootstrap.efi")" \
    "$(host_path "$work_dir/bootstrap.o")"
if [[ -z "$chain_dir" ]]; then
    run_logged "PE signing enrollment bootstrap" "$work_dir/sign-bootstrap.log" \
        "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-pe.py")" sign \
        "$(host_path "$bootstrap_key")" "$(host_path "$bootstrap_cert")" \
        "$(host_path "$work_dir/bootstrap.efi")" \
        "$(host_path "$work_dir/fat/EFI/BOOT/BOOTX64.EFI")"
fi

# ---------------------------------------------------------------------------
# Production chain signing.  The hierarchy-aware tool signs Limine, the
# bootstrap, and every module fixture, then emits the enrollment payloads.
# ---------------------------------------------------------------------------
if [[ -n "$chain_dir" ]]; then
    chain_args=(
        --key-dir "$key_dir"
        --output-dir "$chain_dir"
        --limine "$work_dir/limine/limine.efi"
        --bootstrap "$work_dir/bootstrap.efi"
        --kernel "$kernel"
        --config "$hashed_conf"
        --tag "$tag"
        --release-key "$sign_key"
        --release-cert "$sign_cert"
    )
    for db_cert in "${db_cert_array[@]}"; do
        chain_args+=(--db-cert "$db_cert")
    done
    if [[ -n "$rotation_old" ]]; then
        chain_args+=(--rotation-old "$rotation_old")
    fi
    if [[ -n "${SECUREBOOT_MODULE_KEY:-}" ]]; then
        chain_args+=(--module-key "$SECUREBOOT_MODULE_KEY")
        for module in "${module_array[@]}"; do
            chain_args+=(--module "$work_dir/fat/boot/$(basename "$module")")
        done
    fi
    bash "$HOST_TOOLS_DIR/sign-boot-chain.sh" "${chain_args[@]}"
    cp "$chain_dir/limine-signed.efi" "$work_dir/fat/EFI/BOOT/limine.efi"
    cp "$chain_dir/bootstrap-signed.efi" \
        "$work_dir/fat/EFI/BOOT/BOOTX64.EFI"
    for module in "${module_array[@]}"; do
        base=$(basename "$module")
        cmp -s "$chain_dir/modules/$base" "$work_dir/fat/boot/$base" ||
            fail "signed module differs from the image payload: $base"
    done
fi

# The ISO root also carries the signed Limine for external inspection.
cp "$work_dir/fat/EFI/BOOT/limine.efi" "$iso_root/EFI/BOOTX64.EFI"

# ---------------------------------------------------------------------------
# Authenticated variable updates.  The timestamps must increase because the
# firmware rejects a time-based update that is not newer than the variable's
# current timestamp.
# ---------------------------------------------------------------------------
if [[ -n "$chain_dir" ]]; then
    cp "$chain_dir/pk.esl" "$work_dir/pk.esl"
    cp "$chain_dir/kek.esl" "$work_dir/kek.esl"
    cp "$chain_dir/db.esl" "$work_dir/db.esl"
    cp "$chain_dir/auth/PK.auth" "$work_dir/auth/PK.auth"
    cp "$chain_dir/auth/KEK.auth" "$work_dir/auth/KEK.auth"
    cp "$chain_dir/auth/db.auth" "$work_dir/auth/db.auth"
else
    "$cert_to_efi_sig_list" "$(host_path "$pk_cert")" \
        "$(host_path "$work_dir/pk.esl")"
    "$cert_to_efi_sig_list" "$(host_path "$kek_cert")" \
        "$(host_path "$work_dir/kek.esl")"
    : >"$work_dir/db.esl"
    for db_cert in "${db_cert_array[@]}"; do
        "$cert_to_efi_sig_list" "$(host_path "$db_cert")" \
            "$(host_path "$work_dir/db-part.esl")"
        cat "$work_dir/db-part.esl" >>"$work_dir/db.esl"
    done
    "$sign_efi_sig_list" -c "$(host_path "$pk_cert")" \
        -k "$(host_path "$pk_key")" -t "2026-11-15 00:00:00" \
        PK "$(host_path "$work_dir/pk.esl")" \
        "$(host_path "$work_dir/auth/PK.auth")" >/dev/null
    "$sign_efi_sig_list" -c "$(host_path "$pk_cert")" \
        -k "$(host_path "$pk_key")" -t "2026-11-15 00:00:01" \
        KEK "$(host_path "$work_dir/kek.esl")" \
        "$(host_path "$work_dir/auth/KEK.auth")" >/dev/null
    "$sign_efi_sig_list" -c "$(host_path "$kek_cert")" \
        -k "$(host_path "$kek_key")" -g d719b2cb-3d3a-4596-a3bc-dad00e67656f \
        -t "2026-11-15 00:00:02" db "$(host_path "$work_dir/db.esl")" \
        "$(host_path "$work_dir/auth/db.auth")" >/dev/null
fi
cp "$work_dir/auth/PK.auth" "$work_dir/fat/EFI/BOOT/PK.auth"
cp "$work_dir/auth/KEK.auth" "$work_dir/fat/EFI/BOOT/KEK.auth"
cp "$work_dir/auth/db.auth" "$work_dir/fat/EFI/BOOT/db.auth"

# ---------------------------------------------------------------------------
# FAT image and El Torito ISO.
# ---------------------------------------------------------------------------
efi_img=$secureboot_dir/efi.img
efi_img_path=$(host_path "$efi_img")
rm -f "$efi_img"
host_truncate "$efi_img" "$fat_size"
"$mkfs_fat_cmd" -F 32 -n "$tag" "$efi_img_path" >/dev/null
"$mmd_cmd" -i "$efi_img_path" ::/EFI ::/EFI/BOOT ::/boot
"$mcopy_cmd" -i "$efi_img_path" \
    "$(host_path "$work_dir/fat/EFI/BOOT/BOOTX64.EFI")" ::/EFI/BOOT/BOOTX64.EFI
"$mcopy_cmd" -i "$efi_img_path" \
    "$(host_path "$work_dir/fat/EFI/BOOT/limine.efi")" ::/EFI/BOOT/limine.efi
"$mcopy_cmd" -i "$efi_img_path" \
    "$(host_path "$work_dir/fat/EFI/BOOT/limine.conf")" ::/EFI/BOOT/limine.conf
"$mcopy_cmd" -i "$efi_img_path" \
    "$(host_path "$work_dir/fat/EFI/BOOT/PK.auth")" ::/EFI/BOOT/PK.auth
"$mcopy_cmd" -i "$efi_img_path" \
    "$(host_path "$work_dir/fat/EFI/BOOT/KEK.auth")" ::/EFI/BOOT/KEK.auth
"$mcopy_cmd" -i "$efi_img_path" \
    "$(host_path "$work_dir/fat/EFI/BOOT/db.auth")" ::/EFI/BOOT/db.auth
for file in "$work_dir"/fat/boot/*; do
    "$mcopy_cmd" -i "$efi_img_path" "$(host_path "$file")" \
        "::/boot/$(basename "$file")"
done

mkdir -p "$iso_root/EFI"
cp "$efi_img" "$iso_root/EFI/efi.img"
mkdir -p "$(dirname "$iso")"
rm -f "$iso"
run_logged "xorriso ISO creation" "$work_dir/xorriso.log" \
    "$XORRISO" -as mkisofs -R -r -J -V "$tag" \
    --efi-boot EFI/efi.img -efi-boot-part --efi-boot-image \
    "$(host_path "$iso_root")" -o "$(host_path "$iso")"

# ---------------------------------------------------------------------------
# Evidence manifest.
# ---------------------------------------------------------------------------
manifest=$secureboot_dir/manifest.txt
cert_fingerprint_of() {
    "$OPENSSL" x509 -in "$(host_path "$1")" -noout -fingerprint -sha256 |
        cut -d= -f2
}
cert_subject_of() {
    "$OPENSSL" x509 -in "$(host_path "$1")" -noout -subject
}
{
    echo "M46 Secure Boot image"
    echo "anchor_kind: $anchor_kind"
    echo "chain: ${chain_dir:-test-self-signed}"
    echo "kernel: $(host_hash "$kernel" sha256)"
    echo "cert_sha256: $cert_fingerprint"
    echo "cert_subject: $(cert_subject_of "$sign_cert")"
    echo "bootstrap_cert_sha256: $(cert_fingerprint_of "$bootstrap_cert")"
    echo "pk_cert_sha256: $(cert_fingerprint_of "$pk_cert")"
    echo "kek_cert_sha256: $(cert_fingerprint_of "$kek_cert")"
    for db_cert in "${db_cert_array[@]}"; do
        echo "db_cert_sha256: $(cert_fingerprint_of "$db_cert")"
    done
    echo "db_esl_sha256: $(host_hash "$work_dir/db.esl" sha256)"
    if [[ -n "$rotation_old" ]]; then
        echo "rotation_old_cert_sha256: $(cert_fingerprint_of "$rotation_old")"
    fi
    echo "cmdline_extra: $extra_cmdline"
    echo "limine_base_sha256: $(host_hash "$limine_dir/BOOTX64.EFI" sha256)"
    echo "limine_signed_sha256: $(host_hash "$work_dir/fat/EFI/BOOT/limine.efi" sha256)"
    echo "bootstrap_signed_sha256: $(host_hash "$work_dir/fat/EFI/BOOT/BOOTX64.EFI" sha256)"
    echo "config_blake2b512: $config_hash"
    echo "config_sha256: $(host_hash "$hashed_conf" sha256)"
    echo "auth_pk_sha256: $(host_hash "$work_dir/auth/PK.auth" sha256)"
    echo "auth_kek_sha256: $(host_hash "$work_dir/auth/KEK.auth" sha256)"
    echo "auth_db_sha256: $(host_hash "$work_dir/auth/db.auth" sha256)"
    echo "efi_img_sha256: $(host_hash "$efi_img" sha256)"
    echo "iso_sha256: $(host_hash "$iso" sha256)"
    echo "limine_auth_digest: $("$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-pe.py")" digest "$(host_path "$work_dir/fat/EFI/BOOT/limine.efi")")"
    echo "bootstrap_auth_digest: $("$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-pe.py")" digest "$(host_path "$work_dir/fat/EFI/BOOT/BOOTX64.EFI")")"
} >"$manifest"

cat "$manifest"
echo "built $iso"
