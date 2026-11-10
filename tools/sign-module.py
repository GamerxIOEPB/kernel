#!/usr/bin/env python3
"""Append or verify the M25 RSA/SHA-256 module signature trailer.

Usage:
    sign-module.py sign   <key.json> <module.elf>
    sign-module.py verify <key.json> <module.elf>
    sign-module.py strip  <module.elf>

The trailer is 320 bytes and is not part of the ELF image. It contains the
signature over every byte preceding the trailer, so the loader can verify the
exact bytes it parses without modifying the ELF layout. RSA PKCS#1 v1.5
signing is deterministic; re-running this tool on a signed file replaces the
trailer rather than appending a second one.

This is a build/test utility. The committed M25 key is a TEST-ONLY trust
anchor; see certs/README.md.
"""

import hashlib
import json
import os
import struct
import sys
import tempfile

MAGIC = b"KMODSIG1"
VERSION = 1
ALGORITHM_RSA2048_SHA256 = 1
TRAILER_SIZE = 8 + 4 + 4 + 4 + 4 + 8 + 32 + 256
SHA256_DIGEST_INFO_PREFIX = bytes.fromhex(
    "3031300d060960864801650304020105000420"
)


def load_key(path):
    with open(path, "r", encoding="utf-8") as handle:
        key = json.load(handle)
    n = int(key["modulus_hex"], 16)
    e = int(key["public_exponent"])
    d = int(key["private_exponent_hex"], 16)
    if n.bit_length() != 2048:
        raise SystemExit("error: module signing key must be RSA-2048")
    if e != 65537:
        raise SystemExit("error: module signing key must use exponent 65537")
    return key, n, e, d


def strip_trailer(data):
    if len(data) >= TRAILER_SIZE and data[-TRAILER_SIZE:-TRAILER_SIZE + 8] == MAGIC:
        return data[:-TRAILER_SIZE]
    return data


def emsa_pkcs1_v15(digest):
    if len(digest) != 32:
        raise SystemExit("error: SHA-256 digest must be 32 bytes")
    encoded = SHA256_DIGEST_INFO_PREFIX + digest
    padding = 256 - len(encoded) - 3
    if padding < 8:
        raise SystemExit("error: RSA key is too small for PKCS#1 v1.5")
    return b"\x00\x01" + b"\xff" * padding + b"\x00" + encoded


def sign(key, key_path, module_path):
    _, n, e, d = load_key(key_path)
    with open(module_path, "rb") as handle:
        original = handle.read()
    payload = strip_trailer(original)
    if len(payload) < 64 or payload[:4] != b"\x7fELF":
        raise SystemExit(f"error: {module_path} is not an ELF image")
    digest = hashlib.sha256(payload).digest()
    encoded = emsa_pkcs1_v15(digest)
    signature = pow(int.from_bytes(encoded, "big"), d, n).to_bytes(256, "big")
    if pow(int.from_bytes(signature, "big"), e, n) != int.from_bytes(encoded, "big"):
        raise SystemExit("error: internal RSA self-check failed")
    trailer = struct.pack(
        "<8sIIIIQ32s256s",
        MAGIC,
        VERSION,
        ALGORITHM_RSA2048_SHA256,
        int(key["key_id"]),
        0,
        len(payload),
        digest,
        signature,
    )
    if len(trailer) != TRAILER_SIZE:
        raise SystemExit("error: internal trailer-size mismatch")

    directory = os.path.dirname(os.path.abspath(module_path))
    fd, temporary = tempfile.mkstemp(prefix=".kmodsig-", dir=directory)
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(payload)
            handle.write(trailer)
        os.chmod(temporary, os.stat(module_path).st_mode & 0o777)
        os.replace(temporary, module_path)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)
    print(
        f"signed {module_path}: payload={len(payload)} trailer={TRAILER_SIZE} "
        f"key={key['key_id']} sha256={hashlib.sha256(payload).hexdigest()}"
    )


def verify(key, key_path, module_path):
    _, n, e, _ = load_key(key_path)
    with open(module_path, "rb") as handle:
        data = handle.read()
    if len(data) < TRAILER_SIZE:
        raise SystemExit(f"error: {module_path} has no signature trailer")
    trailer = data[-TRAILER_SIZE:]
    magic, version, algorithm, key_id, reserved, signed_size, digest, signature = (
        struct.unpack("<8sIIIIQ32s256s", trailer)
    )
    if magic != MAGIC:
        raise SystemExit(f"error: {module_path} has no signature trailer")
    if version != VERSION or algorithm != ALGORITHM_RSA2048_SHA256:
        raise SystemExit("error: unsupported signature trailer")
    if reserved != 0 or signed_size != len(data) - TRAILER_SIZE:
        raise SystemExit("error: malformed signature trailer")
    if key_id != int(key["key_id"]):
        raise SystemExit("error: signature key id does not match")
    payload = data[:signed_size]
    computed = hashlib.sha256(payload).digest()
    if computed != digest:
        raise SystemExit("error: payload digest does not match the trailer")
    recovered = pow(int.from_bytes(signature, "big"), e, n).to_bytes(256, "big")
    if recovered != emsa_pkcs1_v15(computed):
        raise SystemExit("error: RSA signature verification failed")
    print(
        f"verified {module_path}: payload={signed_size} key={key_id} "
        f"sha256={computed.hex()}"
    )


def strip(module_path):
    with open(module_path, "rb") as handle:
        data = handle.read()
    payload = strip_trailer(data)
    if len(payload) == len(data):
        raise SystemExit(f"error: {module_path} has no signature trailer")
    with open(module_path, "wb") as handle:
        handle.write(payload)
    print(f"stripped {module_path}: payload={len(payload)}")


def main(argv):
    if len(argv) < 2:
        raise SystemExit(__doc__)
    command = argv[1]
    if command == "sign" and len(argv) == 4:
        key, _, _, _ = load_key(argv[2])
        sign(key, argv[2], argv[3])
    elif command == "verify" and len(argv) == 4:
        key, _, _, _ = load_key(argv[2])
        verify(key, argv[2], argv[3])
    elif command == "strip" and len(argv) == 3:
        strip(argv[2])
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv)
