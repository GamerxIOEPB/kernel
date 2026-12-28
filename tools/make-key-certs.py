#!/usr/bin/env python3
"""Generate per-build M36 RSA-2048 certificate-chain fixtures.

Usage:
    make-key-certs.py keygen <output.json> <key_id>
    make-key-certs.py chain <root-key.json> <intermediate-key.json> \
        <leaf-key.json> <short-key.json> <grandchild-key.json> <output.h>

The generated private keys live under the build directory and are never
committed. Certificates are deterministic once the keys exist: the body is a
fixed 352-byte little-endian structure and the signature is RSASSA-PKCS1-v1_5
with SHA-256, which is deterministic.

The chain produced for the self-tests is:

    root (M25 test anchor, depth 0)
      -> intermediate (M31 test key, id 2, depth 1)
           -> leaf (id 3, depth 2, unbounded)          signed m36 module
           -> short (id 4, depth 2, [1000, 2000))      expiry tests
           -> grandchild (id 5, depth 3)               depth-limit rejection

all signed over the canonical body defined in
include/kernel/module_certificate.h.
"""

import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile

MAGIC = 0x4D333643
VERSION = 1
BODY_FORMAT = "<IHHIIQQ32s256s32s"
BODY_SIZE = 352
CERT_SIZE = 608
SHA256_DIGEST_INFO_PREFIX = bytes.fromhex(
    "3031300d060960864801650304020105000420"
)
UNBOUNDED = (1 << 64) - 1


def load_key(path):
    with open(path, "r", encoding="utf-8") as handle:
        key = json.load(handle)
    n = int(key["modulus_hex"], 16)
    e = int(key["public_exponent"])
    d = int(key["private_exponent_hex"], 16)
    if n.bit_length() != 2048:
        raise SystemExit(f"error: {path} is not an RSA-2048 key")
    if e != 65537:
        raise SystemExit(f"error: {path} must use exponent 65537")
    return key, n, e, d


def modulus_bytes(key):
    return int(key["modulus_hex"], 16).to_bytes(256, "big")


def emsa_pkcs1_v15(digest):
    if len(digest) != 32:
        raise SystemExit("error: SHA-256 digest must be 32 bytes")
    encoded = SHA256_DIGEST_INFO_PREFIX + digest
    padding = 256 - len(encoded) - 3
    if padding < 8:
        raise SystemExit("error: RSA key is too small for PKCS#1 v1.5")
    return b"\x00\x01" + b"\xff" * padding + b"\x00" + encoded


def make_certificate(issuer_key, subject_key, subject_id, depth,
                     not_before, not_after):
    _, issuer_n, issuer_e, issuer_d = issuer_key
    subject_modulus = modulus_bytes(subject_key)
    subject_fingerprint = hashlib.sha256(subject_modulus).digest()
    issuer_fingerprint = hashlib.sha256(modulus_bytes(issuer_key[0])).digest()
    body = struct.pack(
        BODY_FORMAT,
        MAGIC,
        VERSION,
        BODY_SIZE,
        subject_id,
        depth,
        not_before,
        not_after,
        issuer_fingerprint,
        subject_modulus,
        subject_fingerprint,
    )
    if len(body) != BODY_SIZE:
        raise SystemExit("error: internal certificate body-size mismatch")
    digest = hashlib.sha256(body).digest()
    encoded = emsa_pkcs1_v15(digest)
    signature = pow(int.from_bytes(encoded, "big"), issuer_d,
                    issuer_n).to_bytes(256, "big")
    if pow(int.from_bytes(signature, "big"), issuer_e,
           issuer_n) != int.from_bytes(encoded, "big"):
        raise SystemExit("error: internal RSA self-check failed")
    certificate = body + signature
    if len(certificate) != CERT_SIZE:
        raise SystemExit("error: internal certificate-size mismatch")
    return certificate, subject_fingerprint


def c_array(data, name, indent="    "):
    lines = [f"static const uint8_t {name}[{len(data)}] = {{"]
    for offset in range(0, len(data), 12):
        chunk = data[offset:offset + 12]
        lines.append(indent + ", ".join(f"0x{byte:02x}u" for byte in chunk) +
                     ",")
    lines.append("};")
    return "\n".join(lines)


def openssl_path(path):
    text = str(path)
    return text.replace("\\", "/") if os.name == "nt" else text


def openssl_command():
    return os.environ.get("OPENSSL") or "openssl"


def openssl_pkey_values(pem_path):
    """Extract (n, e, d) from an OpenSSL-generated private key."""
    result = subprocess.run(
        [openssl_command(), "pkey", "-in", openssl_path(pem_path),
         "-text", "-noout"],
        check=True, capture_output=True, text=True)
    values = {}
    current = None
    for line in result.stdout.splitlines():
        stripped = line.strip()
        if stripped.startswith("modulus:"):
            current = "modulus"
            values[current] = ""
            continue
        if stripped.startswith("privateExponent:"):
            current = "privateExponent"
            values[current] = ""
            continue
        if stripped.startswith("publicExponent:"):
            current = None
            continue
        if current is not None:
            if line[:1].isspace():
                values[current] += stripped
            else:
                current = None

    def parse(name):
        text = values.get(name, "")
        data = bytes.fromhex(text.replace(":", ""))
        if data[:1] == b"\x00":
            data = data[1:]
        return int.from_bytes(data, "big")

    n = parse("modulus")
    d = parse("privateExponent")
    if n.bit_length() != 2048:
        raise SystemExit("error: OpenSSL did not produce an RSA-2048 key")
    return n, 65537, d


def openssl_keygen(output, key_id, note):
    with tempfile.TemporaryDirectory() as directory:
        pem_path = os.path.join(directory, "key.pem")
        subprocess.run(
            [openssl_command(), "genpkey", "-algorithm", "RSA",
             "-pkeyopt", "rsa_keygen_bits:2048", "-out", openssl_path(pem_path)],
            check=True, capture_output=True)
        n, e, d = openssl_pkey_values(pem_path)
    payload = {
        "note": note,
        "key_id": int(key_id),
        "algorithm": "rsa-2048-pkcs1v15-sha256",
        "public_exponent": e,
        "modulus_hex": format(n, "x").zfill(512),
        "private_exponent_hex": format(d, "x"),
    }
    with open(output, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2, sort_keys=True)
        handle.write("\n")
    print(f"generated {output}: key_id={key_id} "
          f"sha256={hashlib.sha256(modulus_bytes(payload)).hexdigest()}")


def keygen(output, key_id):
    note = "M36 per-build TEST-ONLY RSA-2048 key; not committed."
    try:
        from cryptography.hazmat.primitives.asymmetric import rsa
    except ImportError:
        openssl_keygen(output, key_id, note)
        return

    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    numbers = key.private_numbers()
    public = numbers.public_numbers
    payload = {
        "note": note,
        "key_id": int(key_id),
        "algorithm": "rsa-2048-pkcs1v15-sha256",
        "public_exponent": public.e,
        "modulus_hex": format(public.n, "x").zfill(512),
        "private_exponent_hex": format(numbers.d, "x"),
    }
    with open(output, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2, sort_keys=True)
        handle.write("\n")
    print(f"generated {output}: key_id={key_id} "
          f"sha256={hashlib.sha256(modulus_bytes(payload)).hexdigest()}")


def chain(root_path, intermediate_path, leaf_path, short_path,
          grandchild_path, output):
    root = load_key(root_path)
    intermediate = load_key(intermediate_path)
    leaf = load_key(leaf_path)
    short = load_key(short_path)
    grandchild = load_key(grandchild_path)

    intermediate_cert, intermediate_fp = make_certificate(
        root, intermediate[0], int(intermediate[0]["key_id"]), 1, 0,
        UNBOUNDED)
    leaf_cert, leaf_fp = make_certificate(
        intermediate, leaf[0], int(leaf[0]["key_id"]), 2, 0, UNBOUNDED)
    short_cert, short_fp = make_certificate(
        intermediate, short[0], int(short[0]["key_id"]), 2, 1000, 2000)
    grandchild_cert, grandchild_fp = make_certificate(
        leaf, grandchild[0], int(grandchild[0]["key_id"]), 3, 0, UNBOUNDED)

    header = [
        "#ifndef M36_CERTIFICATES_H",
        "#define M36_CERTIFICATES_H",
        "",
        "/* Generated per build by tools/make-key-certs.py. Do not edit. */",
        "#include <stdint.h>",
        "",
        f"#define M36_INTERMEDIATE_KEY_ID {int(intermediate[0]['key_id'])}u",
        f"#define M36_LEAF_KEY_ID {int(leaf[0]['key_id'])}u",
        f"#define M36_SHORT_KEY_ID {int(short[0]['key_id'])}u",
        f"#define M36_GRANDCHILD_KEY_ID {int(grandchild[0]['key_id'])}u",
        "",
        c_array(intermediate_cert, "m36_intermediate_certificate"),
        "",
        c_array(leaf_cert, "m36_leaf_certificate"),
        "",
        c_array(short_cert, "m36_short_certificate"),
        "",
        c_array(grandchild_cert, "m36_grandchild_certificate"),
        "",
        c_array(modulus_bytes(leaf[0]), "m36_leaf_modulus"),
        "",
        c_array(leaf_fp, "m36_leaf_fingerprint"),
        "",
        c_array(short_fp, "m36_short_fingerprint"),
        "",
        c_array(grandchild_fp, "m36_grandchild_fingerprint"),
        "",
        "static inline uint32_t m36_leaf_key_id(void) {",
        f"    return {int(leaf[0]['key_id'])}u;",
        "}",
        "",
        "#endif /* M36_CERTIFICATES_H */",
        "",
    ]
    with open(output, "w", encoding="utf-8") as handle:
        handle.write("\n".join(header))
    print(f"wrote {output}: intermediate={intermediate_fp.hex()} "
          f"leaf={leaf_fp.hex()} short={short_fp.hex()} "
          f"grandchild={grandchild_fp.hex()}")


def main(argv):
    if len(argv) == 4 and argv[1] == "keygen":
        keygen(argv[2], argv[3])
        return
    if len(argv) == 8 and argv[1] == "chain":
        chain(*argv[2:])
        return
    raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv)
