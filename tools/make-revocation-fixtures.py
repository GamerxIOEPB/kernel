#!/usr/bin/env python3
"""Generate per-build M45 revocation keys and signed bundle fixtures.

Usage:
    make-revocation-fixtures.py keygen <output.json> <key_id> <note>
    make-revocation-fixtures.py fixtures <revocation-key.json> \
        <module-a-key.json> <module-b-key.json> <alternate-key.json> \
        <m25-key.json> <key-header.h> <fixture-header.h> <release.bundle>

The private keys live under the build directory and are never committed. The
bundle format and signature layout match include/kernel/revocation.h:
a fixed little-endian header, a list of 40-byte entries, and a trailing
RSASSA-PKCS1-v1_5/SHA-256 signature over the header and entries.
"""

import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile

BUNDLE_MAGIC = b"KREVB001"
BUNDLE_VERSION = 1
SIGNATURE_ALGORITHM = 1
HEADER_FORMAT = "<8sIIIIQQII32s"
HEADER_SIZE = 80
ENTRY_FORMAT = "<II32s"
ENTRY_SIZE = 40
SIGNATURE_SIZE = 256
ISSUED_AT = 1764000000
ISSUER_ID = 1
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
        raise SystemExit(f"error: {path} is not an RSA-2048 key")
    if e != 65537:
        raise SystemExit(f"error: {path} must use exponent 65537")
    return key, n, e, d


def modulus_bytes(key):
    return int(key["modulus_hex"], 16).to_bytes(256, "big")


def fingerprint(key):
    return hashlib.sha256(modulus_bytes(key)).digest()


def emsa_pkcs1_v15(digest):
    encoded = SHA256_DIGEST_INFO_PREFIX + digest
    padding = 256 - len(encoded) - 3
    if padding < 8:
        raise SystemExit("error: RSA key is too small for PKCS#1 v1.5")
    return b"\x00\x01" + b"\xff" * padding + b"\x00" + encoded


def sign_sha256(key, message):
    _, n, e, d = key
    encoded = emsa_pkcs1_v15(hashlib.sha256(message).digest())
    signature = pow(int.from_bytes(encoded, "big"), d, n).to_bytes(256, "big")
    if pow(int.from_bytes(signature, "big"), e, n) != \
            int.from_bytes(encoded, "big"):
        raise SystemExit("error: internal RSA self-check failed")
    return signature


def build_bundle(signing_key, issuer_fingerprint, serial, entries,
                 version=BUNDLE_VERSION, entry_flags=0):
    body = struct.pack(
        HEADER_FORMAT,
        BUNDLE_MAGIC,
        version,
        HEADER_SIZE,
        SIGNATURE_ALGORITHM,
        len(entries),
        serial,
        ISSUED_AT,
        ISSUER_ID,
        0,
        issuer_fingerprint,
    )
    if len(body) != HEADER_SIZE:
        raise SystemExit("error: internal bundle header-size mismatch")
    for key_id, key_fingerprint in entries:
        entry = struct.pack(ENTRY_FORMAT, key_id, entry_flags,
                            key_fingerprint)
        if len(entry) != ENTRY_SIZE:
            raise SystemExit("error: internal bundle entry-size mismatch")
        body += entry
    return body + sign_sha256(signing_key, body)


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
        data = bytes.fromhex(values.get(name, "").replace(":", ""))
        if data[:1] == b"\x00":
            data = data[1:]
        return int.from_bytes(data, "big")

    n = parse("modulus")
    d = parse("privateExponent")
    if n.bit_length() != 2048:
        raise SystemExit("error: OpenSSL did not produce an RSA-2048 key")
    return n, 65537, d


def keygen(output, key_id, note):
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
    print(f"generated {output}: key_id={key_id} ")


def write_key_header(path, revocation):
    header = [
        "#ifndef M45_REVOCATION_KEY_H",
        "#define M45_REVOCATION_KEY_H",
        "",
        "/* Generated per build by tools/make-revocation-fixtures.py. */",
        "#include <stdint.h>",
        "",
        "#define M45_REVOCATION_PUBLIC_EXPONENT 65537u",
        "",
        c_array(modulus_bytes(revocation[0]), "m45_revocation_modulus"),
        "",
        c_array(fingerprint(revocation[0]),
                "m45_revocation_key_fingerprint"),
        "",
        "#endif /* M45_REVOCATION_KEY_H */",
        "",
    ]
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(header))


def fixtures(revocation_path, module_a_path, module_b_path, alternate_path,
             m25_path, key_header, fixture_header, release_bundle):
    revocation = load_key(revocation_path)
    module_a = load_key(module_a_path)
    module_b = load_key(module_b_path)
    alternate = load_key(alternate_path)
    m25 = load_key(m25_path)

    revocation_fp = fingerprint(revocation[0])
    alt_fp = fingerprint(alternate[0])
    a_fp = fingerprint(module_a[0])
    b_fp = fingerprint(module_b[0])
    m25_fp = fingerprint(m25[0])
    a_id = int(module_a[0]["key_id"])
    b_id = int(module_b[0]["key_id"])
    unknown_fp = hashlib.sha256(b"m45 unknown key").digest()

    bundles = {
        "m45_bundle_valid_a": build_bundle(
            revocation, revocation_fp, 1, [(a_id, a_fp)]),
        "m45_bundle_valid_b": build_bundle(
            revocation, revocation_fp, 2, [(b_id, b_fp)]),
        "m45_bundle_valid_c": build_bundle(
            revocation, revocation_fp, 3, [(b_id, b_fp)]),
        "m45_bundle_wrong_key": build_bundle(
            alternate, revocation_fp, 3, [(a_id, a_fp)]),
        "m45_bundle_duplicate": build_bundle(
            revocation, revocation_fp, 3, [(a_id, a_fp), (a_id, a_fp)]),
        "m45_bundle_conflict": build_bundle(
            revocation, revocation_fp, 3, [(a_id, a_fp), (a_id, b_fp)]),
        "m45_bundle_self": build_bundle(
            revocation, revocation_fp, 3, [(a_id, revocation_fp)]),
        "m45_bundle_bad_version": build_bundle(
            revocation, revocation_fp, 3, [(a_id, a_fp)], version=2),
        "m45_bundle_unknown_key": build_bundle(
            revocation, revocation_fp, 3, [(42, unknown_fp)]),
        "m45_bundle_bad_issuer": build_bundle(
            revocation, alt_fp, 3, [(a_id, a_fp)]),
        "m45_bundle_bad_entry_flags": build_bundle(
            revocation, revocation_fp, 3, [(a_id, a_fp)], entry_flags=1),
        "m45_bundle_zero_serial": build_bundle(
            revocation, revocation_fp, 0, [(a_id, a_fp)]),
        "m45_bundle_mismatch": build_bundle(
            revocation, revocation_fp, 3, [(a_id, b_fp)]),
    }
    release = build_bundle(revocation, revocation_fp, 1, [(1, m25_fp)])

    write_key_header(key_header, revocation)

    header = [
        "#ifndef M45_REVOCATION_FIXTURES_H",
        "#define M45_REVOCATION_FIXTURES_H",
        "",
        "/* Generated per build by tools/make-revocation-fixtures.py. */",
        "#include <stdint.h>",
        "",
        '#include "m45_revocation_key.h"',
        "",
        f"#define M45_TEST_KEY_A_ID {a_id}u",
        f"#define M45_TEST_KEY_B_ID {b_id}u",
        f"#define M45_RELEASE_KEY_ID 1u",
        "",
        c_array(modulus_bytes(module_a[0]), "m45_test_key_a_modulus"),
        "",
        c_array(a_fp, "m45_test_key_a_fingerprint"),
        "",
        c_array(modulus_bytes(module_b[0]), "m45_test_key_b_modulus"),
        "",
        c_array(b_fp, "m45_test_key_b_fingerprint"),
        "",
        c_array(release, "m45_bundle_release"),
        "",
    ]
    for name, bundle in bundles.items():
        header.extend([c_array(bundle, name), ""])
    header.extend(["#endif /* M45_REVOCATION_FIXTURES_H */", ""])
    with open(fixture_header, "w", encoding="utf-8") as handle:
        handle.write("\n".join(header))

    with open(release_bundle, "wb") as handle:
        handle.write(release)
    print(f"wrote {key_header}: revocation={revocation_fp.hex()} "
          f"a={a_fp.hex()} b={b_fp.hex()}")
    print(f"wrote {fixture_header}: bundles={len(bundles) + 1} "
          f"release_serial=1 release_entries=1")


def main(argv):
    if len(argv) == 5 and argv[1] == "keygen":
        keygen(argv[2], argv[3], argv[4])
        return
    if len(argv) == 10 and argv[1] == "fixtures":
        fixtures(*argv[2:])
        return
    raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv)
