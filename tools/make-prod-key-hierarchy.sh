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

out=$1
repo_root=$(git rev-parse --show-toplevel 2>/dev/null || true)
if [[ -n "$repo_root" ]]; then
    if ! git -C "$repo_root" check-ignore -q "$out"; then
        echo "error: key directory must be ignored by git: $out" >&2
        exit 1
    fi
fi

command -v openssl >/dev/null 2>&1 || {
    echo "error: openssl is required" >&2
    exit 1
}

rm -rf "$out"
mkdir -p "$out"
chmod 700 "$out"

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

openssl req -x509 -newkey rsa:2048 -nodes -sha256 -days 3650 \
    -subj "/CN=Kernel M46 Offline Root CA/" \
    -addext "basicConstraints=critical,CA:TRUE,pathlen:1" \
    -addext "keyUsage=critical,keyCertSign,cRLSign" \
    -keyout "$root_key" -out "$root_cert" >/dev/null 2>&1

openssl req -new -newkey rsa:2048 -nodes -sha256 \
    -subj "/CN=Kernel M46 Intermediate Signing CA/" \
    -keyout "$intermediate_key" -out "$intermediate_csr" >/dev/null 2>&1
openssl x509 -req -in "$intermediate_csr" -CA "$root_cert" \
    -CAkey "$root_key" -CAcreateserial -days 1825 -sha256 \
    -extfile <(printf '%s\n' \
        "basicConstraints=critical,CA:TRUE,pathlen:0" \
        "keyUsage=critical,keyCertSign,cRLSign") \
    -out "$intermediate_cert" >/dev/null 2>&1

issue_release() {
    local name=$1
    local key=$2
    local csr=$3
    local cert=$4
    local subject="/CN=Kernel M46 Production Release Signing"

    if [[ -n "$name" ]]; then
        subject+=" $name"
    fi
    openssl req -new -newkey rsa:2048 -nodes -sha256 \
        -subj "$subject" \
        -keyout "$key" -out "$csr" >/dev/null 2>&1
    openssl x509 -req -in "$csr" -CA "$intermediate_cert" \
        -CAkey "$intermediate_key" -CAcreateserial -days 730 -sha256 \
        -extfile <(printf '%s\n' \
            "basicConstraints=critical,CA:FALSE" \
            "keyUsage=critical,digitalSignature" \
            "extendedKeyUsage=codeSigning") \
        -out "$cert" >/dev/null 2>&1
}

issue_release "" "$release_key" "$release_csr" "$release_cert"
issue_release "(old)" "$old_key" "$old_csr" "$old_cert"

openssl verify -CAfile "$root_cert" -untrusted "$intermediate_cert" \
    "$release_cert" "$old_cert" >/dev/null

chmod 600 "$root_key" "$intermediate_key" "$release_key" "$old_key"
chmod 644 "$root_cert" "$intermediate_cert" "$release_cert" "$old_cert"

fingerprint() {
    openssl x509 -in "$1" -noout -fingerprint -sha256 |
        cut -d= -f2
}

manifest=$out/manifest.txt
{
    echo "M46 throwaway production Secure Boot hierarchy"
    echo "root_subject: $(openssl x509 -in "$root_cert" -noout -subject)"
    echo "root_sha256: $(fingerprint "$root_cert")"
    echo "intermediate_subject: $(openssl x509 -in "$intermediate_cert" -noout -subject)"
    echo "intermediate_sha256: $(fingerprint "$intermediate_cert")"
    echo "release_subject: $(openssl x509 -in "$release_cert" -noout -subject)"
    echo "release_sha256: $(fingerprint "$release_cert")"
    echo "release_old_subject: $(openssl x509 -in "$old_cert" -noout -subject)"
    echo "release_old_sha256: $(fingerprint "$old_cert")"
    echo "chain_verify: ok"
} >"$manifest"

cat "$manifest"
echo "generated throwaway hierarchy in $out"
