#!/usr/bin/env bash
# Sign the M46 production Secure Boot chain and emit operator enrollment
# payloads.
#
# The tool consumes an offline-root hierarchy created by
# tools/make-prod-key-hierarchy.sh:
#
#   root.crt/root.key                  offline root, PK owner
#   intermediate.crt/intermediate.key  signing CA, KEK owner
#   release.crt/release.key            release signer, db owner
#
# It verifies the certificate chain, refuses test-labelled production
# material, PE-signs Limine and the enrollment bootstrap with the release key,
# signs module fixtures with the independent KMODSIG1 key, and writes a
# release-signed chain manifest.  The enrollment payloads update PK with the
# root, KEK with the intermediate, and db with the release certificate; the
# optional --rotation-old adds a previous release certificate to db for the
# documented rotation window.
#
# No private key is copied or printed.  All outputs belong below the ignored
# build directory.
#
# Usage:
#   sign-boot-chain.sh --key-dir DIR --output-dir DIR \
#       --limine LIMINE.EFI --bootstrap BOOTSTRAP.EFI \
#       --kernel KERNEL.ELF --config LIMINE.CONF \
#       [--module MODULE.ELF]... [--module-key KEY.json] \
#       [--rotation-old OLD.crt] [--tag TAG]

set -euo pipefail

usage() {
    sed -n '2,30p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
}

fail() {
    echo "sign-boot-chain: $*" >&2
    exit 1
}

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"

key_dir=""
output_dir=""
limine=""
bootstrap=""
kernel=""
config=""
module_key=""
rotation_old=""
release_key=""
release_cert=""
tag="KERNELM46"
modules=()
db_certs=()

while [[ $# -gt 0 ]]; do
    case "$1" in
        --key-dir) key_dir=${2:-}; shift 2 ;;
        --output-dir) output_dir=${2:-}; shift 2 ;;
        --limine) limine=${2:-}; shift 2 ;;
        --bootstrap) bootstrap=${2:-}; shift 2 ;;
        --kernel) kernel=${2:-}; shift 2 ;;
        --config) config=${2:-}; shift 2 ;;
        --module) modules+=("${2:-}"); shift 2 ;;
        --module-key) module_key=${2:-}; shift 2 ;;
        --rotation-old) rotation_old=${2:-}; shift 2 ;;
        --release-key) release_key=${2:-}; shift 2 ;;
        --release-cert) release_cert=${2:-}; shift 2 ;;
        --db-cert) db_certs+=("${2:-}"); shift 2 ;;
        --tag) tag=${2:-}; shift 2 ;;
        -h|--help) usage ;;
        *) echo "sign-boot-chain: unknown argument: $1" >&2; usage ;;
    esac
done

[[ -n "$key_dir" && -n "$output_dir" && -n "$limine" && -n "$bootstrap" &&
   -n "$kernel" && -n "$config" ]] || usage

cert_to_efi_sig_list=${CERT_TO_EFI_SIG_LIST:-cert-to-efi-sig-list}
sign_efi_sig_list=${SIGN_EFI_SIG_LIST:-sign-efi-sig-list}
for tool in "$OPENSSL" "$cert_to_efi_sig_list" "$sign_efi_sig_list" "$PYTHON"; do
    host_command_exists "$tool" || fail "required tool not found: $tool"
done
for file in "$limine" "$bootstrap" "$kernel" "$config"; do
    [[ -f "$file" ]] || fail "required input not found: $file"
done

root_key=$key_dir/root.key
root_cert=$key_dir/root.crt
intermediate_key=$key_dir/intermediate.key
intermediate_cert=$key_dir/intermediate.crt
[[ -n "$release_key" ]] || release_key=$key_dir/release.key
[[ -n "$release_cert" ]] || release_cert=$key_dir/release.crt
for file in "$root_key" "$root_cert" "$intermediate_key" \
            "$intermediate_cert" "$release_key" "$release_cert"; do
    [[ -f "$file" ]] || fail "production hierarchy is missing $file"
done

repo_root=$(git rev-parse --show-toplevel 2>/dev/null || true)
if [[ -n "$repo_root" ]]; then
    git -C "$repo_root" check-ignore -q "$key_dir" ||
        fail "key directory is not ignored by git: $key_dir"
    git -C "$repo_root" check-ignore -q "$output_dir" ||
        fail "output directory is not ignored by git: $output_dir"
fi

fingerprint() {
    "$OPENSSL" x509 -in "$(host_path "$1")" -noout -fingerprint -sha256 |
        cut -d= -f2
}

subject() {
    "$OPENSSL" x509 -in "$(host_path "$1")" -noout -subject |
        sed 's/^subject=//'
}

check_production_cert() {
    local cert=$1
    local name=$2
    local value
    value=$(subject "$cert")
    value_lower=$(host_lower "$value")
    if [[ "$value_lower" == *test* ]]; then
        fail "$name certificate is test-labelled: $value"
    fi
    [[ -n "$value" ]] || fail "$name certificate has an empty subject"
}

key_matches_cert() {
    local key=$1
    local cert=$2
    local cert_pub key_pub
    cert_pub=$("$OPENSSL" x509 -in "$(host_path "$cert")" -noout -pubkey \
        2>/dev/null) || fail "cannot read public key from $cert"
    key_pub=$("$OPENSSL" pkey -in "$(host_path "$key")" -pubout 2>/dev/null) ||
        fail "cannot read private key $key"
    [[ "$cert_pub" == "$key_pub" ]] ||
        fail "private key does not match certificate: $cert"
}

check_production_cert "$root_cert" root
check_production_cert "$intermediate_cert" intermediate
check_production_cert "$release_cert" release
[[ -z "$rotation_old" ]] || check_production_cert "$rotation_old" rotation-old

"$OPENSSL" verify -CAfile "$(host_path "$root_cert")" \
    -untrusted "$(host_path "$intermediate_cert")" \
    "$(host_path "$release_cert")" >/dev/null ||
    fail "release certificate does not chain to the offline root"
if [[ -n "$rotation_old" ]]; then
    "$OPENSSL" verify -CAfile "$(host_path "$root_cert")" \
        -untrusted "$(host_path "$intermediate_cert")" \
        "$(host_path "$rotation_old")" >/dev/null ||
        fail "rotation certificate does not chain to the offline root"
fi

# The signer certificate and the trusted db set are separate: during rotation
# an old key may sign an image while the new certificate is already the only
# trusted anchor.  Default db to the signer when no explicit set was given.
if [[ ${#db_certs[@]} -eq 0 ]]; then
    db_certs=("$release_cert")
fi
if [[ -n "$rotation_old" ]]; then
    present=0
    for cert in "${db_certs[@]}"; do
        [[ "$cert" == "$rotation_old" ]] && present=1
    done
    [[ $present -eq 1 ]] || db_certs+=("$rotation_old")
fi
for cert in "${db_certs[@]}"; do
    check_production_cert "$cert" db
    "$OPENSSL" verify -CAfile "$(host_path "$root_cert")" \
        -untrusted "$(host_path "$intermediate_cert")" \
        "$(host_path "$cert")" >/dev/null ||
        fail "db certificate does not chain to the offline root: $cert"
done
"$OPENSSL" x509 -in "$(host_path "$root_cert")" -noout -text |
    grep -q 'CA:TRUE' || fail "root certificate is not a CA"
"$OPENSSL" x509 -in "$(host_path "$intermediate_cert")" -noout -text |
    grep -q 'CA:TRUE' || fail "intermediate certificate is not a CA"

key_matches_cert "$root_key" "$root_cert"
key_matches_cert "$intermediate_key" "$intermediate_cert"
key_matches_cert "$release_key" "$release_cert"

if [[ ${#modules[@]} -gt 0 && -z "$module_key" ]]; then
    fail "module fixtures require --module-key so every module stays signed"
fi
if [[ -n "$module_key" && ! -f "$module_key" ]]; then
    fail "module signing key not found: $module_key"
fi

rm -rf "$output_dir"
mkdir -p "$output_dir/auth" "$output_dir/modules"

# ---------------------------------------------------------------------------
# PE-sign Limine and the enrollment bootstrap with the release key.
# ---------------------------------------------------------------------------
"$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-pe.py")" sign \
    "$(host_path "$release_key")" "$(host_path "$release_cert")" \
    "$(host_path "$limine")" "$(host_path "$output_dir/limine-signed.efi")" \
    >"$output_dir/sign-limine.log"
"$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-pe.py")" sign \
    "$(host_path "$release_key")" "$(host_path "$release_cert")" \
    "$(host_path "$bootstrap")" \
    "$(host_path "$output_dir/bootstrap-signed.efi")" \
    >"$output_dir/sign-bootstrap.log"

# ---------------------------------------------------------------------------
# Module fixtures keep the independent KMODSIG1 trust path.  The UEFI anchor
# never replaces or weakens module signature verification.
# ---------------------------------------------------------------------------
for module in "${modules[@]}"; do
    [[ -f "$module" ]] || fail "module fixture not found: $module"
    target=$output_dir/modules/$(basename "$module")
    cp "$module" "$target"
    "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-module.py")" sign \
        "$(host_path "$module_key")" "$(host_path "$target")"
    "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/sign-module.py")" verify \
        "$(host_path "$module_key")" "$(host_path "$target")" >/dev/null
done

# ---------------------------------------------------------------------------
# Enrollment payloads.  PK is owned by the offline root, KEK by the
# intermediate, and db by the release certificate.  Timestamps increase
# because UEFI rejects a time-based update that is not newer.
# ---------------------------------------------------------------------------
"$cert_to_efi_sig_list" "$(host_path "$root_cert")" \
    "$(host_path "$output_dir/pk.esl")"
"$cert_to_efi_sig_list" "$(host_path "$intermediate_cert")" \
    "$(host_path "$output_dir/kek.esl")"
: >"$output_dir/db.esl"
for cert in "${db_certs[@]}"; do
    "$cert_to_efi_sig_list" "$(host_path "$cert")" \
        "$(host_path "$output_dir/db-part.esl")"
    cat "$output_dir/db-part.esl" >>"$output_dir/db.esl"
done

"$sign_efi_sig_list" -c "$(host_path "$root_cert")" \
    -k "$(host_path "$root_key")" -t "2026-11-15 00:00:00" PK \
    "$(host_path "$output_dir/pk.esl")" \
    "$(host_path "$output_dir/auth/PK.auth")" >/dev/null
"$sign_efi_sig_list" -c "$(host_path "$root_cert")" \
    -k "$(host_path "$root_key")" -t "2026-11-15 00:00:01" KEK \
    "$(host_path "$output_dir/kek.esl")" \
    "$(host_path "$output_dir/auth/KEK.auth")" >/dev/null
"$sign_efi_sig_list" -c "$(host_path "$intermediate_cert")" \
    -k "$(host_path "$intermediate_key")" \
    -g d719b2cb-3d3a-4596-a3bc-dad00e67656f \
    -t "2026-11-15 00:00:02" db "$(host_path "$output_dir/db.esl")" \
    "$(host_path "$output_dir/auth/db.auth")" >/dev/null

# ---------------------------------------------------------------------------
# Release-signed chain manifest.  The kernel and module payloads are bound by
# their BLAKE2b-512 hashes in limine.conf; this manifest additionally records
# SHA-256 hashes and is signed with the same release key as Limine.
# ---------------------------------------------------------------------------
manifest=$output_dir/chain-manifest.txt
{
    echo "M46 signed boot chain"
    echo "tag: $tag"
    echo "root_fingerprint_sha256: $(fingerprint "$root_cert")"
    echo "intermediate_fingerprint_sha256: $(fingerprint "$intermediate_cert")"
    echo "release_fingerprint_sha256: $(fingerprint "$release_cert")"
    echo "signer_fingerprint_sha256: $(fingerprint "$release_cert")"
    for cert in "${db_certs[@]}"; do
        echo "db_cert_fingerprint_sha256: $(fingerprint "$cert")"
    done
    if [[ -n "$rotation_old" ]]; then
        echo "rotation_old_fingerprint_sha256: $(fingerprint "$rotation_old")"
    fi
    echo "kernel_sha256: $(host_hash "$kernel" sha256)"
    echo "kernel_blake2b512: $(host_hash "$kernel" blake2b-512)"
    echo "limine_unsigned_sha256: $(host_hash "$limine" sha256)"
    echo "limine_signed_sha256: $(host_hash "$output_dir/limine-signed.efi" sha256)"
    echo "bootstrap_signed_sha256: $(host_hash "$output_dir/bootstrap-signed.efi" sha256)"
    echo "config_blake2b512: $(host_hash "$config" blake2b-512)"
    echo "db_esl_sha256: $(host_hash "$output_dir/db.esl" sha256)"
    for module in "${modules[@]}"; do
        target=$output_dir/modules/$(basename "$module")
        echo "module: $(basename "$module") sha256=$(host_hash "$target" sha256) blake2b512=$(host_hash "$target" blake2b-512)"
    done
} >"$manifest"

"$OPENSSL" x509 -in "$(host_path "$release_cert")" -noout -pubkey \
    >"$output_dir/release.pub"
"$OPENSSL" dgst -sha256 -sign "$(host_path "$release_key")" \
    -out "$(host_path "$output_dir/chain.sig")" "$(host_path "$manifest")"
"$OPENSSL" dgst -sha256 -verify "$(host_path "$output_dir/release.pub")" \
    -signature "$(host_path "$output_dir/chain.sig")" \
    "$(host_path "$manifest")" >/dev/null ||
    fail "chain manifest signature verification failed"

{
    echo "M46 operator enrollment payload"
    echo "tag: $tag"
    echo "pk_cert_sha256: $(fingerprint "$root_cert")"
    echo "kek_cert_sha256: $(fingerprint "$intermediate_cert")"
    for cert in "${db_certs[@]}"; do
        echo "db_cert_sha256: $(fingerprint "$cert")"
    done
    echo "signer_cert_sha256: $(fingerprint "$release_cert")"
    echo "chain_manifest_sha256: $(host_hash "$manifest" sha256)"
    echo "chain_signature: chain.sig"
    echo "modules_signed: ${#modules[@]}"
    echo "private_keys_in_payload: 0"
} >"$output_dir/enrollment.txt"

cat "$output_dir/enrollment.txt"
echo "signed boot chain written to $output_dir"
