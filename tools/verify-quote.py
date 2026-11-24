#!/usr/bin/env python3
"""Verify an M44 TPM remote-attestation bundle.

The verifier consumes only public evidence: the quote header and payload, the
TPM2B_ATTEST body, the TPMT_SIGNATURE, the AK public area, the captured TCG2
event log, and the kernel measurement log. It never needs a TPM or a kernel
private value.

Usage:
    verify-quote.py --image build/.../kfs-uefi-tcg.img
    verify-quote.py --bundle /m44/attest.bundle
    verify-quote.py --bundle FILE --nonce HEX
    verify-quote.py --bundle FILE --pcr-override 8=HEX

Exit status is 0 only when every structural, cryptographic, and replay check
passes. `--nonce` makes the check a freshness challenge: a quote whose nonce
does not match is rejected. `--pcr-override` is a negative-test hook that
replaces a quoted PCR value so the verifier can demonstrate rejection of
altered PCR evidence.
"""

import argparse
import hashlib
import struct
import sys
from pathlib import Path

VERIFIER_VERSION = "1.0"
BUNDLE_MAGIC = 0x4234344D
BUNDLE_VERSION = 1
BUNDLE_SIZE = 112
QUOTE_MAGIC = 0x51545441
QUOTE_VERSION = 1
QUOTE_HEADER_SIZE = 176
LOG_MAGIC = 0x474C5441
MEAS_MAGIC = 0x314C4D41
MEAS_HEADER_SIZE = 96
MEAS_ENTRY_SIZE = 248

TPM_GENERATED_VALUE = 0xFF544347
TPM_ST_ATTEST_QUOTE = 0x8018
TPM_ALG_SHA256 = 0x000B
TPM_ALG_ECDSA = 0x0018
TPM_ALG_ECC = 0x0023
TPM_ALG_NULL = 0x0010
TPM_ECC_NIST_P256 = 0x0003

# NIST P-256 domain parameters.
P256_P = 0xFFFFFFFF00000001000000000000000000000000FFFFFFFFFFFFFFFFFFFFFFFF
P256_A = P256_P - 3
P256_B = 0x5AC635D8AA3A93E7B3EBBD55769886BC651D06B0CC53B0F63BCE3C3E27D2604B
P256_GX = 0x6B17D1F2E12C4247F8BCE6E563A440F277037D812DEB33A0F4A13945D898C296
P256_GY = 0x4FE342E2FE1A7F9B8EE7EB4A7C0F9E162BCE33576B315ECECBB6406837BF51F5
P256_N = 0xFFFFFFFF00000000FFFFFFFFFFFFFFFFBCE6FAADA7179E84F3B9CAC2FC632551


class VerifyError(Exception):
    pass


def fail(message):
    raise VerifyError(message)


def sha256(data):
    return hashlib.sha256(data).digest()


def hex32(data):
    return data.hex()


def require(condition, message):
    if not condition:
        fail(message)


class Reader:
    def __init__(self, data, label):
        self.data = data
        self.label = label
        self.position = 0

    def remaining(self):
        return len(self.data) - self.position

    def take(self, size):
        require(self.position + size <= len(self.data),
                f"{self.label}: truncated at offset {self.position}")
        value = self.data[self.position:self.position + size]
        self.position += size
        return value

    def u8(self):
        return self.take(1)[0]

    def u16(self):
        return struct.unpack(">H", self.take(2))[0]

    def u32(self):
        return struct.unpack(">I", self.take(4))[0]

    def u64(self):
        return struct.unpack(">Q", self.take(8))[0]

    def tpm2b(self):
        size = self.u16()
        return self.take(size)


def le16(data, offset):
    return struct.unpack_from("<H", data, offset)[0]


def le32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


def le64(data, offset):
    return struct.unpack_from("<Q", data, offset)[0]


def find_bundle(image):
    data = Path(image).read_bytes()
    start = 0
    while True:
        offset = data.find(b"M44B", start)
        if offset < 0:
            fail(f"image: no M44B bundle found in {image}")
        if offset + BUNDLE_SIZE <= len(data):
            header = data[offset:offset + BUNDLE_SIZE]
            total = le32(header, 8)
            if (le32(header, 0) == BUNDLE_MAGIC and
                    le16(header, 6) == BUNDLE_SIZE and
                    BUNDLE_SIZE <= total <= len(data) - offset):
                return data[offset:offset + total]
        start = offset + 1


def parse_bundle(data):
    require(len(data) >= BUNDLE_SIZE, "bundle: truncated header")
    magic, version, header_size = struct.unpack_from("<IHH", data, 0)
    require(magic == BUNDLE_MAGIC, "bundle: bad magic")
    require(version == BUNDLE_VERSION, "bundle: unsupported version")
    require(header_size == BUNDLE_SIZE, "bundle: bad header size")
    total, quote_size, tcg2_size, measure_size = struct.unpack_from(
        "<IIII", data, 8)
    nonce_size, pcr_mask, quote_flags = struct.unpack_from(
        "<III", data, 24)
    nonce = data[36:100]
    status = le32(data, 100)
    require(total == len(data), "bundle: total size mismatch")
    require(status == 0, "bundle: producer reported failure")
    require(total == BUNDLE_SIZE + quote_size + tcg2_size + measure_size,
            "bundle: section sizes do not add up")
    require(nonce_size <= 64, "bundle: nonce too large")
    position = BUNDLE_SIZE
    quote = data[position:position + quote_size]
    position += quote_size
    tcg2 = data[position:position + tcg2_size]
    position += tcg2_size
    measure = data[position:position + measure_size]
    position += measure_size
    require(position == len(data), "bundle: trailing bytes")
    return {
        "quote": quote,
        "tcg2": tcg2,
        "measure": measure,
        "nonce": nonce[:nonce_size],
        "pcr_mask": pcr_mask,
        "quote_flags": quote_flags,
    }


def popcount(value):
    return bin(value).count("1")


def selection_bytes(mask):
    selection = bytearray(3)
    for index in range(24):
        if mask & (1 << index):
            selection[index // 8] |= 1 << (index % 8)
    return bytes(selection)


def parse_quote_header(quote):
    require(len(quote) >= QUOTE_HEADER_SIZE, "quote: truncated header")
    (magic, version, flags, size, nonce_size, pcr_count, quote_size,
     signature_size, ak_size) = struct.unpack_from("<IHHIIIIII", quote, 0)
    require(magic == QUOTE_MAGIC, "quote: bad magic")
    require(version == QUOTE_VERSION, "quote: unsupported version")
    require(size == len(quote), "quote: declared size mismatch")
    require(flags & 0x0001, "quote: not TPM-backed")
    require(flags & ~0x0003 == 0, "quote: unknown flags")
    require(nonce_size <= 64, "quote: nonce too large")
    require(1 <= pcr_count <= 8, "quote: bad PCR count")
    require(quote_size > 0 and signature_size > 0 and ak_size > 0,
            "quote: empty payload section")
    header = {
        "flags": flags,
        "size": size,
        "nonce_size": nonce_size,
        "pcr_count": pcr_count,
        "quote_size": quote_size,
        "signature_size": signature_size,
        "ak_size": ak_size,
        "ak_fingerprint": quote[32:64],
        "nonce": quote[64:64 + nonce_size],
        "pcr_selection": quote[128:131],
        "pcr_digest": quote[136:168],
    }
    position = QUOTE_HEADER_SIZE
    require(position + ak_size + pcr_count * 32 + quote_size +
            signature_size == len(quote), "quote: payload sizes mismatch")
    header["ak"] = quote[position:position + ak_size]
    position += ak_size
    header["pcrs"] = [
        quote[position + i * 32:position + (i + 1) * 32]
        for i in range(pcr_count)
    ]
    position += pcr_count * 32
    header["attest"] = quote[position:position + quote_size]
    position += quote_size
    header["signature"] = quote[position:position + signature_size]
    return header


def parse_ak(ak):
    reader = Reader(ak, "ak")
    require(reader.u16() == TPM_ALG_ECC, "ak: not an ECC key")
    require(reader.u16() == TPM_ALG_SHA256, "ak: unexpected name algorithm")
    attributes = reader.u32()
    require(attributes & 0x00010000, "ak: key is not restricted")
    require(attributes & 0x00040000, "ak: key is not a signing key")
    require(reader.tpm2b() == b"", "ak: unexpected auth policy")
    require(reader.u16() == TPM_ALG_NULL, "ak: unexpected symmetric mode")
    require(reader.u16() == TPM_ALG_ECDSA, "ak: scheme is not ECDSA")
    require(reader.u16() == TPM_ALG_SHA256, "ak: scheme hash is not SHA-256")
    require(reader.u16() == TPM_ECC_NIST_P256, "ak: curve is not P-256")
    require(reader.u16() == TPM_ALG_NULL, "ak: unexpected KDF")
    x = reader.tpm2b()
    y = reader.tpm2b()
    require(len(x) == 32 and len(y) == 32, "ak: point is not P-256")
    require(reader.remaining() == 0, "ak: trailing bytes")
    return int.from_bytes(x, "big"), int.from_bytes(y, "big")


def point_add(left, right):
    if left is None:
        return right
    if right is None:
        return left
    x1, y1 = left
    x2, y2 = right
    if x1 == x2 and (y1 + y2) % P256_P == 0:
        return None
    if left == right:
        slope = (3 * x1 * x1 + P256_A) * pow(2 * y1, -1, P256_P)
    else:
        slope = (y2 - y1) * pow(x2 - x1, -1, P256_P)
    slope %= P256_P
    x3 = (slope * slope - x1 - x2) % P256_P
    y3 = (slope * (x1 - x3) - y1) % P256_P
    return x3, y3


def point_mul(scalar, point):
    result = None
    addend = point
    while scalar:
        if scalar & 1:
            result = point_add(result, addend)
        addend = point_add(addend, addend)
        scalar >>= 1
    return result


def verify_ecdsa(public_key, digest, signature):
    reader = Reader(signature, "signature")
    require(reader.u16() == TPM_ALG_ECDSA, "signature: not ECDSA")
    require(reader.u16() == TPM_ALG_SHA256, "signature: not SHA-256")
    r_bytes = reader.tpm2b()
    s_bytes = reader.tpm2b()
    require(len(r_bytes) == 32 and len(s_bytes) == 32,
            "signature: ECDSA parameters are not P-256")
    require(reader.remaining() == 0, "signature: trailing bytes")
    r = int.from_bytes(r_bytes, "big")
    s = int.from_bytes(s_bytes, "big")
    require(1 <= r < P256_N and 1 <= s < P256_N,
            "signature: scalar out of range")
    z = int.from_bytes(digest, "big")
    w = pow(s, -1, P256_N)
    point = point_add(point_mul((z * w) % P256_N, (P256_GX, P256_GY)),
                      point_mul((r * w) % P256_N, public_key))
    require(point is not None, "signature: point at infinity")
    return point[0] % P256_N == r


def parse_attest(attest):
    reader = Reader(attest, "attest")
    require(reader.u32() == TPM_GENERATED_VALUE, "attest: bad generated value")
    require(reader.u16() == TPM_ST_ATTEST_QUOTE, "attest: not a quote")
    reader.tpm2b()  # qualifiedSigner
    nonce = reader.tpm2b()
    reader.take(17)  # clockInfo
    reader.take(8)   # firmwareVersion
    selection_count = reader.u32()
    require(selection_count == 1, "attest: expected one PCR selection")
    require(reader.u16() == TPM_ALG_SHA256, "attest: not a SHA-256 bank")
    select_size = reader.u8()
    require(select_size == 3, "attest: unexpected selection width")
    selection = reader.take(select_size)
    pcr_digest = reader.tpm2b()
    require(reader.remaining() == 0, "attest: trailing bytes")
    return {
        "nonce": nonce,
        "selection": selection,
        "pcr_digest": pcr_digest,
    }


def replay_measurement_log(data):
    require(len(data) >= MEAS_HEADER_SIZE, "measure: truncated header")
    (magic, version, entry_size, count, modules, flags) = struct.unpack_from(
        "<IHHIII", data, 0)
    initial = data[20:52]
    final = data[52:84]
    require(magic == MEAS_MAGIC, "measure: bad magic")
    require(version == 1, "measure: unsupported version")
    require(entry_size == MEAS_ENTRY_SIZE, "measure: bad entry size")
    require(len(data) == MEAS_HEADER_SIZE + count * entry_size,
            "measure: count does not match size")
    chain = bytearray(initial)
    entries = []
    for index in range(count):
        offset = MEAS_HEADER_SIZE + index * entry_size
        label_length, data_length = struct.unpack_from("<HH", data, offset)
        require(label_length <= 48, "measure: label too long")
        require(data_length <= 128, "measure: data too long")
        digest = data[offset + 8:offset + 40]
        recorded_chain = data[offset + 40:offset + 72]
        chain = sha256(bytes(chain) + digest)
        require(chain == recorded_chain,
                f"measure: chain mismatch at entry {index}")
        entries.append({
            "label": data[offset + 72:offset + 72 + label_length]
            .decode("utf-8", errors="replace"),
            "digest": digest.hex(),
            "chain": chain.hex(),
        })
    require(bytes(chain) == final, "measure: final value mismatch")
    return {
        "count": count,
        "modules": modules,
        "flags": flags,
        "initial": initial.hex(),
        "final": final.hex(),
        "entries": entries,
    }


def tcg_digest_size(algorithm_id):
    return {
        0x0004: 20,  # SHA-1
        0x000B: 32,  # SHA-256
        0x000C: 48,  # SHA-384
        0x000D: 64,  # SHA-512
        0x0012: 32,  # SM3-256
    }.get(algorithm_id)


def replay_tcg2_log(data):
    if not data:
        return {"present": False, "pcr8": None, "pcr9": None, "records": 0}
    require(len(data) >= 32, "tcg2: truncated event header")
    pcr_index, event_type, _digest, event_size = struct.unpack_from(
        "<II20sI", data, 0)
    require(pcr_index == 0 and event_type == 0x00000003,
            "tcg2: unexpected first event")
    require(32 + event_size <= len(data), "tcg2: truncated log spec")
    spec = data[32:32 + event_size]
    require(spec[:16] == b"Spec ID Event03\x00", "tcg2: bad log spec")
    algorithm_count = le32(spec, 24)
    require(1 <= algorithm_count <= 16, "tcg2: bad algorithm count")
    digest_sizes = {}
    position = 28
    for _ in range(algorithm_count):
        require(position + 4 <= len(spec), "tcg2: truncated algorithm list")
        algorithm_id, size = struct.unpack_from("<HH", spec, position)
        require(size != 0 and size <= 64, "tcg2: bad digest size")
        digest_sizes[algorithm_id] = size
        position += 4
    require(position < len(spec), "tcg2: missing vendor size")
    vendor_size = spec[position]
    require(position + 1 + vendor_size <= len(spec),
            "tcg2: truncated vendor info")
    require(TPM_ALG_SHA256 in digest_sizes, "tcg2: no SHA-256 digests")
    position = 32 + event_size
    pcr8 = bytearray(32)
    pcr9 = bytearray(32)
    records = 0
    while position < len(data):
        require(position + 12 <= len(data), "tcg2: truncated event record")
        pcr_index, event_type, digest_count = struct.unpack_from(
            "<III", data, position)
        position += 12
        require(1 <= digest_count <= len(digest_sizes),
                "tcg2: bad digest count")
        sha256_digest = None
        for _ in range(digest_count):
            require(position + 2 <= len(data), "tcg2: truncated digest id")
            algorithm_id = le16(data, position)
            position += 2
            size = digest_sizes.get(algorithm_id)
            require(size is not None, "tcg2: unknown digest algorithm")
            require(position + size <= len(data), "tcg2: truncated digest")
            if algorithm_id == TPM_ALG_SHA256:
                sha256_digest = data[position:position + size]
            position += size
        require(position + 4 <= len(data), "tcg2: truncated event size")
        size = le32(data, position)
        position += 4
        require(position + size <= len(data), "tcg2: truncated event data")
        position += size
        if sha256_digest is not None:
            if pcr_index == 8:
                pcr8[:] = sha256(bytes(pcr8) + sha256_digest)
            elif pcr_index == 9:
                pcr9[:] = sha256(bytes(pcr9) + sha256_digest)
        records += 1
    require(position == len(data), "tcg2: trailing bytes")
    return {
        "present": True,
        "pcr8": bytes(pcr8),
        "pcr9": bytes(pcr9),
        "records": records,
    }


def parse_overrides(values):
    overrides = {}
    for value in values or []:
        require("=" in value, f"override: expected INDEX=HEX, got {value}")
        index_text, hex_text = value.split("=", 1)
        try:
            index = int(index_text, 10)
        except ValueError:
            fail(f"override: bad PCR index {index_text}")
        require(0 <= index < 24, "override: PCR index out of range")
        try:
            digest = bytes.fromhex(hex_text)
        except ValueError:
            fail("override: PCR value is not hexadecimal")
        require(len(digest) == 32, "override: PCR value must be 32 bytes")
        overrides[index] = digest
    return overrides


def selected_indices(mask):
    return [index for index in range(24) if mask & (1 << index)]


def verify(args):
    data = find_bundle(args.image) if args.image else Path(args.bundle).read_bytes()
    bundle = parse_bundle(data)
    quote = parse_quote_header(bundle["quote"])
    require(quote["nonce"] == bundle["nonce"],
            "nonce: bundle and quote disagree")
    require(quote["pcr_selection"] == selection_bytes(bundle["pcr_mask"]),
            "selection: quote bitmap does not match the requested mask")
    indices = selected_indices(bundle["pcr_mask"])
    require(len(indices) == quote["pcr_count"],
            "selection: quoted PCR count does not match the mask")
    require(len(set(indices)) == len(indices), "selection: duplicate PCR index")
    attests = parse_attest(quote["attest"])
    require(attests["nonce"] == quote["nonce"],
            "nonce: TPMS_ATTEST does not echo the quote nonce")
    require(attests["selection"] == quote["pcr_selection"],
            "selection: TPMS_ATTEST selection mismatch")
    require(attests["pcr_digest"] == quote["pcr_digest"],
            "digest: TPMS_ATTEST PCR digest mismatch")
    if args.nonce is not None:
        try:
            challenge = bytes.fromhex(args.nonce)
        except ValueError:
            fail("nonce: challenge is not hexadecimal")
        require(challenge == quote["nonce"],
                "nonce: challenge mismatch (replayed quote rejected)")

    overrides = parse_overrides(args.pcr_override)
    pcr_values = {}
    for index, value in zip(indices, quote["pcrs"]):
        pcr_values[index] = overrides.get(index, value)
    digest = sha256(b"".join(pcr_values[index] for index in indices))
    require(digest == quote["pcr_digest"],
            "digest: quoted PCR values do not match the PCR digest")

    require(sha256(quote["ak"]) == quote["ak_fingerprint"],
            "ak: fingerprint mismatch")
    public_key = parse_ak(quote["ak"])
    require(verify_ecdsa(public_key, sha256(quote["attest"]),
                         quote["signature"]),
            "signature: ECDSA verification failed")

    measure = replay_measurement_log(bundle["measure"])
    if 10 in pcr_values:
        require(pcr_values[10] == bytes.fromhex(measure["final"]),
                "measure: quoted PCR 10 does not match the replay")

    tcg2 = replay_tcg2_log(bundle["tcg2"])
    if tcg2["present"]:
        if 8 in pcr_values:
            require(pcr_values[8] == tcg2["pcr8"],
                    "tcg2: quoted PCR 8 does not match the replay")
        if 9 in pcr_values:
            require(pcr_values[9] == tcg2["pcr9"],
                    "tcg2: quoted PCR 9 does not match the replay")

    return {
        "bundle": bundle,
        "quote": quote,
        "pcr_indices": indices,
        "pcr_values": pcr_values,
        "measure": measure,
        "tcg2": tcg2,
    }


def main():
    parser = argparse.ArgumentParser(
        description="Verify an M44 TPM remote-attestation bundle")
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--image", help="raw KFS image containing M44B")
    source.add_argument("--bundle", help="extracted M44B bundle")
    parser.add_argument("--nonce", help="expected challenge nonce in hex")
    parser.add_argument("--pcr-override", action="append", default=[],
                        metavar="INDEX=HEX",
                        help="negative-test hook: replace a quoted PCR value")
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args()

    try:
        result = verify(args)
    except VerifyError as error:
        print(f"verify-quote {VERIFIER_VERSION}: FAIL: {error}")
        return 1
    except OSError as error:
        print(f"verify-quote {VERIFIER_VERSION}: FAIL: {error}")
        return 1

    quote = result["quote"]
    measure = result["measure"]
    tcg2 = result["tcg2"]
    if not args.quiet:
        print(f"verify-quote {VERIFIER_VERSION}: PASS")
        print(f"quote: flags=0x{quote['flags']:x} bytes={quote['size']} "
              f"nonce={quote['nonce'].hex()} pcr_count={quote['pcr_count']}")
        print(f"quote_sha256={sha256(result['bundle']['quote']).hex()}")
        print(f"ak_fingerprint={quote['ak_fingerprint'].hex()}")
        print(f"ak_public_sha256={sha256(quote['ak']).hex()}")
        print("signature=ecdsa-p256-sha256-ok")
        print(f"pcr_indices={','.join(str(i) for i in result['pcr_indices'])}")
        for index in result["pcr_indices"]:
            print(f"pcr[{index}]={result['pcr_values'][index].hex()}")
        print(f"measurement: entries={measure['count']} "
              f"modules={measure['modules']} final={measure['final']}")
        if tcg2["present"]:
            print(f"tcg2: bytes={len(result['bundle']['tcg2'])} "
                  f"records={tcg2['records']}")
            print(f"tcg2_pcr8={tcg2['pcr8'].hex()}")
            print(f"tcg2_pcr9={tcg2['pcr9'].hex()}")
        else:
            print("tcg2: absent")
        print(f"tcg2_sha256={sha256(result['bundle']['tcg2']).hex()}")
        print(f"measure_sha256={sha256(result['bundle']['measure']).hex()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
