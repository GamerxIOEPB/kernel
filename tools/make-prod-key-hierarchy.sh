#!/usr/bin/env bash
# Generate a throwaway M46 production Secure Boot key hierarchy.
#
# The hierarchy is intentionally split into three roles:
#   root.key/crt          offline trust root (CA:TRUE, pathlen:1)
#   intermediate.key/crt  signing CA issued by the root (pathlen:0)
#   release.key/crt       release signer issued by the intermediate
#   release-old.key/crt   previous release signer for rotation tests
#
# Everything is written below an ignored directory (normally
# build/prod-keys/).  The script refuses to write into a tracked path.  The
# generated private keys are TEST-ONLY throwaway material for CI and the
# milestone evidence; a real operator would keep the root offline and use an
# HSM for the release key.
#
# Usage: make-prod-key-hierarchy.sh <output-directory>

set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "usage: $0 <output-directory>" >&2
    exit 2
fi

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"

out=$1
repo_root=$(git rev-parse --show-toplevel 2>/dev/null || true)
if [[ -n "$repo_root" ]]; then
    if ! git -C "$repo_root" check-ignore -q "$out"; then
        echo "error: key directory must be ignored by git: $out" >&2
        exit 1
    fi
fi

host_command_exists "$OPENSSL" || {
    echo "error: openssl is required (set OPENSSL)" >&2
    exit 1
}

rm -rf "$out"
mkdir -p "$out"
chmod 700 "$out"

openssl_log=$out/keygen.log
openssl_resolved=$(command -v "$OPENSSL" 2>/dev/null || printf '%s' "$OPENSSL")
{
    printf 'openssl: %s\n' "$openssl_resolved"
    printf 'version: %s\n' "$("$OPENSSL" version 2>&1 || true)"
} >"$openssl_log"

log_command() {
    printf 'command:'
    printf ' %s' "$@"
    printf '\n'
}

# Run OpenSSL with output preserved in keygen.log and print the command/error
# on failure.  No private key material is written to the log.
run_openssl() {
    local description=$1
    shift
    local status=0
    log_command "$OPENSSL" "$@" >>"$openssl_log"
    "$OPENSSL" "$@" >>"$openssl_log" 2>&1 || status=$?
    if [[ $status -ne 0 ]]; then
        {
            echo "make-prod-key-hierarchy: $description failed (exit $status)"
            echo "log: $openssl_log"
            cat "$openssl_log" 2>/dev/null || true
        } >&2
        exit 1
    fi
}

root_key=$out/root.key
root_cert=$out/root.crt
intermediate_key=$out/intermediate.key
intermediate_csr=$out/intermediate.csr
intermediate_cert=$out/intermediate.crt
release_key=$out/release.key
release_csr=$out/release.csr
release_cert=$out/release.crt
old_key=$out/release-old.key
old_csr=$out/release-old.csr
old_cert=$out/release-old.crt

intermediate_ext=$out/intermediate.ext
release_ext=$out/release.ext
printf '%s\n' \
    "basicConstraints=critical,CA:TRUE,pathlen:0" \
    "keyUsage=critical,keyCertSign,cRLSign" >"$intermediate_ext"
printf '%s\n' \
    "basicConstraints=critical,CA:FALSE" \
    "keyUsage=critical,digitalSignature" \
    "extendedKeyUsage=codeSigning" >"$release_ext"

run_openssl "offline root certificate generation" \
    req -x509 -newkey rsa:2048 -nodes -sha256 -days 3650 \
    -subj "/CN=Kernel M46 Offline Root CA/" \
    -addext "basicConstraints=critical,CA:TRUE,pathlen:1" \
    -addext "keyUsage=critical,keyCertSign,cRLSign" \
    -keyout "$(host_path "$root_key")" -out "$(host_path "$root_cert")"

run_openssl "intermediate key and CSR generation" \
    req -new -newkey rsa:2048 -nodes -sha256 \
    -subj "/CN=Kernel M46 Intermediate Signing CA/" \
    -keyout "$(host_path "$intermediate_key")" \
    -out "$(host_path "$intermediate_csr")"
run_openssl "intermediate certificate signing" \
    x509 -req -in "$(host_path "$intermediate_csr")" \
    -CA "$(host_path "$root_cert")" -CAkey "$(host_path "$root_key")" \
    -CAcreateserial -days 1825 -sha256 \
    -extfile "$(host_path "$intermediate_ext")" \
    -out "$(host_path "$intermediate_cert")"

issue_release() {
    local name=$1
    local key=$2
    local csr=$3
    local cert=$4
    local subject="/CN=Kernel M46 Production Release Signing"

    if [[ -n "$name" ]]; then
        subject+=" $name"
    fi
    run_openssl "release key and CSR generation ($subject)" \
        req -new -newkey rsa:2048 -nodes -sha256 \
        -subj "$subject" \
        -keyout "$(host_path "$key")" -out "$(host_path "$csr")"
    run_openssl "release certificate signing ($subject)" \
        x509 -req -in "$(host_path "$csr")" \
        -CA "$(host_path "$intermediate_cert")" \
        -CAkey "$(host_path "$intermediate_key")" -CAcreateserial -days 730 \
        -sha256 -extfile "$(host_path "$release_ext")" \
        -out "$(host_path "$cert")"
}

issue_release "" "$release_key" "$release_csr" "$release_cert"
issue_release "(old)" "$old_key" "$old_csr" "$old_cert"

run_openssl "certificate chain verification" \
    verify -CAfile "$(host_path "$root_cert")" \
    -untrusted "$(host_path "$intermediate_cert")" \
    "$(host_path "$release_cert")" "$(host_path "$old_cert")"

rm -f "$intermediate_ext" "$release_ext"
chmod 600 "$root_key" "$intermediate_key" "$release_key" "$old_key"
chmod 644 "$root_cert" "$intermediate_cert" "$release_cert" "$old_cert"

fingerprint() {
    "$OPENSSL" x509 -in "$(host_path "$1")" -noout -fingerprint -sha256 |
        cut -d= -f2
}

subject_of() {
    "$OPENSSL" x509 -in "$(host_path "$1")" -noout -subject
}

manifest=$out/manifest.txt
{
    echo "M46 throwaway production Secure Boot hierarchy"
    echo "root_subject: $(subject_of "$root_cert")"
    echo "root_sha256: $(fingerprint "$root_cert")"
    echo "intermediate_subject: $(subject_of "$intermediate_cert")"
    echo "intermediate_sha256: $(fingerprint "$intermediate_cert")"
    echo "release_subject: $(subject_of "$release_cert")"
    echo "release_sha256: $(fingerprint "$release_cert")"
    echo "release_old_subject: $(subject_of "$old_cert")"
    echo "release_old_sha256: $(fingerprint "$old_cert")"
    echo "chain_verify: ok"
} >"$manifest"

cat "$manifest"
echo "generated throwaway hierarchy in $out"
