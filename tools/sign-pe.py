#!/usr/bin/env python3
"""Test-only Authenticode PE/COFF signer.

The kernel and module tooling already use a small test RSA key.  UEFI image
verification, however, consumes Authenticode signatures rather than the
project's custom module format, so M34 needs a signer that emits the exact
PKCS#7/SpcIndirectDataContent structure consumed by EDK2's
DxeImageVerificationLib.

This tool is deliberately limited to test images: RSA-2048/SHA-256, one
embedded signer certificate, and an attached (non-detached) CMS signature with
no signed attributes.  It does not claim to replace sbsign or pesign.

Usage:
    sign-pe.py sign <key.pem> <cert.pem> <input> <output>
    sign-pe.py digest <input>

The digest mode prints the Authenticode image digest and exits.  It is useful
when independently checking an image against the EDK2 hashing rules.
"""

from __future__ import annotations

import hashlib
import os
import struct
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

WIN_CERT_TYPE_PKCS_SIGNED_DATA = 0x0002
WIN_CERT_REVISION_2_0 = 0x0200
ALIGNMENT = 8

SPC_INDIRECT_DATA_OID = "1.3.6.1.4.1.311.2.1.4"
SPC_PE_IMAGE_DATA_OID = "1.3.6.1.4.1.311.2.1.15"
SHA256_OID = "2.16.840.1.101.3.4.2.1"


class SignError(Exception):
    pass


@dataclass
class PeSection:
    name: str
    virtual_size: int
    virtual_address: int
    raw_size: int
    raw_pointer: int


@dataclass
class PeInfo:
    file_size: int
    checksum_offset: int
    security_directory_offset: int
    certificate_offset: int
    certificate_size: int
    size_of_headers: int
    section_table_offset: int
    number_of_sections: int
    sections: list[PeSection]


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def parse_pe(data: bytes) -> PeInfo:
    if len(data) < 0x40 or data[0:2] != b"MZ":
        raise SignError("input is not a PE image (missing MZ header)")

    pe_offset = u32(data, 0x3C)
    if pe_offset + 24 > len(data) or data[pe_offset:pe_offset + 4] != b"PE\0\0":
        raise SignError("input is not a PE image (missing PE signature)")

    coff = pe_offset + 4
    number_of_sections = u16(data, coff + 2)
    optional_size = u16(data, coff + 16)
    optional = coff + 20
    if optional + optional_size > len(data):
        raise SignError("truncated optional header")

    magic = u16(data, optional)
    if magic == 0x10B:
        directory_offset = optional + 96
    elif magic == 0x20B:
        directory_offset = optional + 112
    else:
        raise SignError(f"unsupported PE optional header magic 0x{magic:04x}")

    number_of_rva = u32(data, directory_offset - 4)
    if number_of_rva <= 4:
        raise SignError("PE image has no security data directory")

    checksum_offset = optional + 64
    security_directory_offset = directory_offset + 4 * 8
    certificate_offset = u32(data, security_directory_offset)
    certificate_size = u32(data, security_directory_offset + 4)
    size_of_headers = u32(data, optional + 60)
    if size_of_headers == 0 or size_of_headers > len(data):
        raise SignError("invalid SizeOfHeaders")

    section_table_offset = optional + optional_size
    if section_table_offset + number_of_sections * 40 > len(data):
        raise SignError("truncated section table")
    sections = []
    for index in range(number_of_sections):
        offset = section_table_offset + index * 40
        raw_size = u32(data, offset + 16)
        raw_pointer = u32(data, offset + 20)
        sections.append(PeSection(
            name=data[offset:offset + 8].rstrip(b"\0").decode("ascii", "replace"),
            virtual_size=u32(data, offset + 8),
            virtual_address=u32(data, offset + 12),
            raw_size=raw_size,
            raw_pointer=raw_pointer,
        ))

    if certificate_size != 0:
        if certificate_offset < size_of_headers:
            raise SignError("certificate table overlaps PE headers")
        if certificate_offset + certificate_size > len(data):
            raise SignError("certificate table extends past end of file")

    return PeInfo(
        file_size=len(data),
        checksum_offset=checksum_offset,
        security_directory_offset=security_directory_offset,
        certificate_offset=certificate_offset,
        certificate_size=certificate_size,
        size_of_headers=size_of_headers,
        section_table_offset=section_table_offset,
        number_of_sections=number_of_sections,
        sections=sections,
    )


def strip_signature(data: bytes) -> tuple[bytes, PeInfo]:
    """Remove an existing certificate table so signing is deterministic."""
    info = parse_pe(data)
    if info.certificate_size == 0:
        return data, info
    if info.certificate_offset + info.certificate_size != len(data):
        raise SignError("existing certificate table is not at end of file")
    stripped = bytearray(data[:info.certificate_offset])
    # Clear the certificate directory entry so it is excluded like any other
    # unsigned image.
    struct.pack_into("<II", stripped, info.security_directory_offset, 0, 0)
    return bytes(stripped), parse_pe(bytes(stripped))


def authenticode_digest(data: bytes) -> bytes:
    """Hash a PE image the way EDK2's HashPeImage() does.

    Authenticode does not simply hash the whole file minus the signature:
    EDK2 walks the section table in raw-file order, hashes each section's
    SizeOfRawData, and then hashes any trailing bytes before the certificate
    table.  That distinction matters for images with gaps between sections.
    """
    info = parse_pe(data)
    digest = hashlib.sha256()
    digest.update(data[0:info.checksum_offset])
    digest.update(data[info.checksum_offset + 4:
                       info.security_directory_offset])
    digest.update(data[info.security_directory_offset + 8:
                       info.size_of_headers])

    sum_of_bytes_hashed = info.size_of_headers
    for section in sorted(info.sections, key=lambda item: item.raw_pointer):
        if section.raw_size == 0:
            continue
        end = section.raw_pointer + section.raw_size
        if end > len(data):
            raise SignError(
                f"section {section.name!r} extends past end of file")
        digest.update(data[section.raw_pointer:end])
        sum_of_bytes_hashed += section.raw_size

    if info.file_size > sum_of_bytes_hashed:
        cert_size = info.certificate_size if info.certificate_size else 0
        if info.file_size > cert_size + sum_of_bytes_hashed:
            digest.update(data[sum_of_bytes_hashed:
                               info.file_size - cert_size])
        elif info.file_size < cert_size + sum_of_bytes_hashed:
            raise SignError("certificate table overlaps hashed data")
    return digest.digest()


def der_length(length: int) -> bytes:
    if length < 0x80:
        return bytes([length])
    encoded = length.to_bytes((length.bit_length() + 7) // 8, "big")
    if len(encoded) > 4:
        raise SignError("DER length too large")
    return bytes([0x80 | len(encoded)]) + encoded


def der(tag: int, contents: bytes) -> bytes:
    return bytes([tag]) + der_length(len(contents)) + contents


def der_oid(dotted: str) -> bytes:
    parts = [int(part) for part in dotted.split(".")]
    if len(parts) < 2:
        raise SignError(f"invalid OID {dotted!r}")
    encoded = bytearray([40 * parts[0] + parts[1]])
    for part in parts[2:]:
        if part < 0:
            raise SignError(f"invalid OID component in {dotted!r}")
        chunk = [part & 0x7F]
        part >>= 7
        while part:
            chunk.append(0x80 | (part & 0x7F))
            part >>= 7
        encoded.extend(reversed(chunk))
    return der(0x06, bytes(encoded))


def build_spc_pe_image_data() -> bytes:
    """SpcPeImageData with the obsolete link and file flag set.

    This is the same structure emitted by osslsigncode and Windows tooling:
    flags = 0x80 (the first bit in the BIT STRING), file = [0] [2] BMPString
    "<<<Obsolete>>>".
    """
    obsolete = "<<<Obsolete>>>".encode("utf-16-be")
    spc_string = der(0x80, obsolete)                 # [0] IMPLICIT BMPString
    spc_link = der(0xA2, spc_string)                 # [2] EXPLICIT SpcString
    spc_file = der(0xA0, spc_link)                   # [0] EXPLICIT SpcLink
    flags = der(0x03, b"\x07\x80")                   # BIT STRING, one bit
    return der(0x30, flags + spc_file)


def build_indirect_data(digest: bytes) -> bytes:
    pe_image_data = build_spc_pe_image_data()
    attribute = der(
        0x30,
        der_oid(SPC_PE_IMAGE_DATA_OID) + pe_image_data,
    )
    algorithm = der(0x30, der_oid(SHA256_OID) + b"\x05\x00")
    digest_info = der(0x30, algorithm + der(0x04, digest))
    return der(0x30, attribute + digest_info)


def der_integer(value: int) -> bytes:
    if value < 0:
        raise SignError("negative INTEGER is not supported")
    if value == 0:
        return der(0x02, b"\0")
    encoded = value.to_bytes((value.bit_length() + 7) // 8, "big")
    if encoded[0] & 0x80:
        encoded = b"\0" + encoded
    return der(0x02, encoded)


def split_der_sequence(encoded: bytes) -> bytes:
    """Return the content octets of a DER SEQUENCE, excluding tag/length."""
    if len(encoded) < 2 or encoded[0] != 0x30:
        raise SignError("expected a DER SEQUENCE")
    first = encoded[1]
    if first < 0x80:
        header = 2
        length = first
    elif first == 0x81:
        header = 3
        length = encoded[2]
    elif first == 0x82:
        header = 4
        length = (encoded[2] << 8) | encoded[3]
    else:
        raise SignError("unsupported DER SEQUENCE length encoding")
    if header + length != len(encoded):
        raise SignError("DER SEQUENCE length does not match its payload")
    return encoded[header:]


def read_der_tlv(data: bytes, offset: int) -> tuple[int, int, int]:
    """Return (tag, content_start, content_end) for one DER value."""
    if offset < 0 or offset + 2 > len(data):
        raise SignError("truncated DER value")
    tag = data[offset]
    first = data[offset + 1]
    if first < 0x80:
        header = 2
        length = first
    else:
        count = first & 0x7F
        if count == 0 or count > 4 or offset + 2 + count > len(data):
            raise SignError("unsupported DER length")
        length = int.from_bytes(data[offset + 2:offset + 2 + count], "big")
        header = 2 + count
    start = offset + header
    end = start + length
    if end > len(data):
        raise SignError("DER value extends past end of input")
    return tag, start, end


def x509_issuer_and_serial(cert_der: bytes) -> tuple[bytes, bytes]:
    """Extract the issuer Name and serial INTEGER content from a certificate."""
    tag, start, _ = read_der_tlv(cert_der, 0)
    if tag != 0x30:
        raise SignError("certificate is not a DER SEQUENCE")
    tag, start, _ = read_der_tlv(cert_der, start)
    if tag != 0x30:
        raise SignError("certificate tbsCertificate is malformed")
    if cert_der[start] == 0xA0:  # explicit [0] version
        tag, _, end = read_der_tlv(cert_der, start)
        start = end
    tag, serial_start, serial_end = read_der_tlv(cert_der, start)
    if tag != 0x02:
        raise SignError("certificate serial number is malformed")
    tag, _, end = read_der_tlv(cert_der, serial_end)  # signature algorithm
    if tag != 0x30:
        raise SignError("certificate signature algorithm is malformed")
    issuer_start = end
    tag, _, issuer_end = read_der_tlv(cert_der, issuer_start)
    if tag != 0x30:
        raise SignError("certificate issuer name is malformed")
    return (cert_der[serial_start:serial_end],
            cert_der[issuer_start:issuer_end])


def openssl_path(path) -> str:
    text = str(path)
    return text.replace("\\", "/") if os.name == "nt" else text


def make_signature(key_path: Path, cert_path: Path, spc: bytes) -> bytes:
    """Build a test-only Authenticode PKCS#7 SignedData structure.

    EDK2's AuthenticodeVerify() reads the embedded SpcIndirectDataContent
    SEQUENCE, but Pkcs7Verify() signs the *contents* of that SEQUENCE (the
    bytes after its tag and length).  This "dual content" layout is what
    Authenticode tools emit; OpenSSL's `cms -sign` CLI cannot express it, so
    the structure is assembled directly.  The private-key operation itself is
    delegated to `openssl dgst`, which keeps this tool usable on hosts without
    the Python cryptography package.
    """
    openssl = os.environ.get("OPENSSL") or "openssl"
    try:
        cert_der = subprocess.run(
            [openssl, "x509", "-in", openssl_path(cert_path), "-outform", "DER"],
            check=True, capture_output=True).stdout
    except (OSError, subprocess.CalledProcessError) as error:
        raise SignError(f"could not read certificate with openssl: {error}")
    serial_content, issuer_der = x509_issuer_and_serial(cert_der)

    inner = split_der_sequence(spc)
    with tempfile.TemporaryDirectory(prefix="sign-pe-") as work:
        content_path = Path(work) / "content.bin"
        signature_path = Path(work) / "signature.bin"
        content_path.write_bytes(inner)
        try:
            subprocess.run(
                [openssl, "dgst", "-sha256", "-sign", openssl_path(key_path),
                 "-out", openssl_path(signature_path),
                 openssl_path(content_path)],
                check=True, capture_output=True)
        except (OSError, subprocess.CalledProcessError) as error:
            raise SignError(f"openssl signing failed: {error}")
        signature = signature_path.read_bytes()
    if len(signature) != 256:
        raise SignError(
            f"expected a 256-byte RSA-2048 signature, got {len(signature)}")

    sha256_oid = der_oid(SHA256_OID)
    sha256_alg = der(0x30, sha256_oid + b"\x05\x00")
    rsa_alg = der(0x30, der_oid("1.2.840.113549.1.1.1") + b"\x05\x00")

    digest_algorithms = der(0x31, sha256_alg)
    # EncapsulatedContentInfo carries the full SpcIndirectDataContent DER as
    # an OCTET STRING; EDK2 reads the opaque ASN.1 string and then signs the
    # *contents* of the embedded SEQUENCE (the dual-content Authenticode rule).
    encap_content = der(
        0x30,
        der_oid(SPC_INDIRECT_DATA_OID) + der(0xA0, der(0x04, spc)),
    )
    certificates = der(0xA0, cert_der)
    issuer_and_serial = der(0x30, issuer_der + der(0x02, serial_content))
    signer_info = der(
        0x30,
        der_integer(1) +
        issuer_and_serial +
        sha256_alg +
        rsa_alg +
        der(0x04, signature),
    )
    signed_data = der(
        0x30,
        der_integer(1) +
        digest_algorithms +
        encap_content +
        certificates +
        der(0x31, signer_info),
    )
    cms = der(0x30, der_oid("1.2.840.113549.1.7.2") + der(0xA0, signed_data))

    # EDK2's HashPeImageByType() requires the SHA-256 OID value at offset 32.
    if cms[32:32 + len(sha256_oid) - 2] != sha256_oid[2:]:
        raise SignError("internal error: CMS hash-algorithm offset mismatch")
    return cms


def pe_checksum(data: bytes, checksum_offset: int) -> int:
    total = 0
    length = len(data)
    for offset in range(0, length - 1, 2):
        if checksum_offset <= offset < checksum_offset + 4:
            continue
        total += u16(data, offset)
        total = (total & 0xFFFF) + (total >> 16)
    if length & 1:
        total += data[-1]
        total = (total & 0xFFFF) + (total >> 16)
    total = (total & 0xFFFF) + (total >> 16)
    total += length
    return total & 0xFFFFFFFF


def sign_image(key: Path, cert: Path, source: Path, destination: Path) -> None:
    original = source.read_bytes()
    stripped, info = strip_signature(original)

    # The certificate table must start on an 8-byte boundary.  Pad before
    # hashing: EDK2 hashes this padding as part of the file remainder.
    padding = (-len(stripped)) % ALIGNMENT
    unsigned = stripped + b"\0" * padding

    digest = authenticode_digest(unsigned)
    spc = build_indirect_data(digest)
    signature = make_signature(key, cert, spc)

    certificate_length = 8 + len(signature)
    certificate_padding = (-certificate_length) % ALIGNMENT
    security_size = certificate_length + certificate_padding
    certificate_offset = len(unsigned)
    if certificate_offset % ALIGNMENT != 0:
        raise SignError("internal error: certificate table is not aligned")

    signed = bytearray(certificate_offset + security_size)
    signed[:len(unsigned)] = unsigned
    struct.pack_into("<IHH", signed, certificate_offset,
                     certificate_length, WIN_CERT_REVISION_2_0,
                     WIN_CERT_TYPE_PKCS_SIGNED_DATA)
    signed[certificate_offset + 8:certificate_offset + 8 + len(signature)] = \
        signature
    struct.pack_into("<II", signed, info.security_directory_offset,
                     certificate_offset, security_size)

    # The checksum is excluded from the Authenticode hash, so it can be
    # calculated after the signature is in place.
    struct.pack_into("<I", signed, info.checksum_offset, 0)
    checksum = pe_checksum(bytes(signed), info.checksum_offset)
    struct.pack_into("<I", signed, info.checksum_offset, checksum)

    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(signed)
    if destination.stat().st_size % ALIGNMENT != 0:
        raise SignError("internal error: signed image is not 8-byte aligned")

    print(f"sign-pe: {source} -> {destination}")
    print(f"sign-pe: sha256(image)={digest.hex()}")
    print(f"sign-pe: sha256(unsigned)="
          f"{hashlib.sha256(unsigned).hexdigest()}")
    print(f"sign-pe: sha256(signed)="
          f"{hashlib.sha256(signed).hexdigest()}")
    print(f"sign-pe: certificate_offset=0x{certificate_offset:x} "
          f"certificate_size=0x{security_size:x} signature={len(signature)} "
          f"checksum=0x{checksum:08x}")


def main(argv: list[str]) -> int:
    if len(argv) == 3 and argv[1] == "digest":
        digest = authenticode_digest(Path(argv[2]).read_bytes())
        print(digest.hex())
        return 0
    if len(argv) == 6 and argv[1] == "sign":
        try:
            sign_image(Path(argv[2]), Path(argv[3]), Path(argv[4]),
                       Path(argv[5]))
        except (OSError, SignError) as error:
            print(f"sign-pe: {error}", file=sys.stderr)
            return 1
        return 0
    print(
        "usage: sign-pe.py sign <key.pem> <cert.pem> <input> <output>\n"
        "       sign-pe.py digest <input>",
        file=sys.stderr,
    )
    return 2


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
