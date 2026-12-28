#!/usr/bin/env python3
"""Portable ISO layout and boot-entry verifier for the hybrid Limine image.

Usage:
    tools/verify-iso.py <kernel.iso> [--build-dir DIR]

The verifier parses the ISO9660/Rock Ridge volume and El Torito boot catalog
directly in Python, so it does not depend on host xorriso output formatting.
It checks that:

  * the ISO image has a valid primary volume descriptor and Rock Ridge tree;
  * the kernel, initramfs, Limine configuration/assets, and UEFI fallback
    loader are present;
  * every kernel/module path in the Limine configuration resolves inside the
    ISO;
  * BIOS and UEFI El Torito boot entries are present, bootable, and point at
    the expected boot images;
  * the hybrid MBR has a valid partition table and Limine's BIOS stage was
    installed;
  * with --build-dir, the kernel, userland, modules, and initramfs embedded in
    the ISO byte-match the freshly built files.
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

SECTOR = 2048
VOLUME_DESCRIPTOR_TYPE_BOOT = 0
VOLUME_DESCRIPTOR_TYPE_PRIMARY = 1
VOLUME_DESCRIPTOR_TYPE_TERMINATOR = 255
EL_TORITO_ID = b"EL TORITO SPECIFICATION"

ISO_REQUIRED_FILES = (
    "boot/kernel.elf",
    "boot/initramfs.cpio",
    "boot/limine/limine.conf",
    "boot/limine/limine-bios.sys",
    "boot/limine/limine-bios-cd.bin",
    "boot/limine/limine-uefi-cd.bin",
    "EFI/BOOT/BOOTX64.EFI",
)


class IsoError(Exception):
    pass


def le16(data: bytes, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def le32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def checked_slice(data: bytes, offset: int, size: int, what: str) -> bytes:
    if offset < 0 or size < 0 or offset + size > len(data):
        raise IsoError(f"{what} is outside the ISO image")
    return data[offset:offset + size]


def decode_iso_name(raw: bytes) -> str:
    if raw.endswith(b";1"):
        raw = raw[:-2]
    name = raw.decode("ascii", "replace")
    if name.endswith(".") and "." not in name[:-1]:
        name = name[:-1]
    return name


def parse_susp_name(system_use: bytes, data: bytes, depth: int = 0) -> str | None:
    """Extract an RRIP NM name from a system-use area (with CE continuations)."""
    if depth > 8:
        raise IsoError("Rock Ridge continuation chain is too deep")
    parts: list[bytes] = []
    pos = 0
    while pos + 4 <= len(system_use):
        signature = system_use[pos:pos + 2]
        length = system_use[pos + 2]
        if signature == b"\x00\x00" or length == 0:
            break
        if length < 4 or pos + length > len(system_use):
            raise IsoError("malformed Rock Ridge system-use entry")
        entry = system_use[pos:pos + length]
        if signature == b"NM" and length >= 5:
            flags = entry[4]
            if flags & 0x02:  # CURRENT
                return "."
            if flags & 0x04:  # PARENT
                return ".."
            parts.append(entry[5:])
            if not (flags & 0x01):  # CONTINUE
                break
        elif signature == b"CE":
            if length < 28:
                raise IsoError("short Rock Ridge CE entry")
            block = le32(entry, 4)
            offset = le32(entry, 12)
            size = le32(entry, 20)
            continuation = checked_slice(
                data, block * SECTOR + offset, size,
                "Rock Ridge continuation area")
            more = parse_susp_name(continuation, data, depth + 1)
            if more is not None:
                parts.append(more.encode("utf-8"))
        pos += length
    if not parts:
        return None
    return b"".join(parts).decode("utf-8", "replace")


def parse_directory_record(record: bytes, data: bytes) -> dict:
    if len(record) < 34:
        raise IsoError("short ISO9660 directory record")
    extent = le32(record, 2)
    size = le32(record, 10)
    flags = record[25]
    ext_attr_blocks = record[1]
    name_length = record[32]
    if 33 + name_length > len(record):
        raise IsoError("directory record name exceeds record length")
    raw_name = record[33:33 + name_length]
    name_end = 33 + name_length
    if name_length % 2 == 0:
        name_end += 1
    if name_end > len(record):
        raise IsoError("directory record padding exceeds record length")
    system_use = record[name_end:]
    if name_length == 1 and raw_name in (b"\x00", b"\x01"):
        name = "." if raw_name == b"\x00" else ".."
    else:
        name = parse_susp_name(system_use, data)
        if name is None:
            name = decode_iso_name(raw_name)
    if not name or "/" in name or "\0" in name:
        raise IsoError(f"invalid ISO9660 entry name {name!r}")
    return {
        "extent": extent,
        "ext_attr_blocks": ext_attr_blocks,
        "size": size,
        "flags": flags,
        "is_dir": bool(flags & 0x02),
        "name": name,
    }


def read_iso_tree(data: bytes, root: dict, volume_sectors: int):
    files: dict[str, dict] = {}
    directories: dict[str, dict] = {}
    visited: set[tuple[int, int]] = set()

    def walk(extent: int, size: int, prefix: str) -> None:
        if (extent, size) in visited:
            return
        visited.add((extent, size))
        raw = checked_slice(data, extent * SECTOR, size,
                            f"directory {prefix or '/'}")
        pos = 0
        while pos < len(raw):
            length = raw[pos]
            if length == 0:
                pos = (pos // SECTOR + 1) * SECTOR
                continue
            if pos + length > len(raw):
                raise IsoError(
                    f"directory record in {prefix or '/'} exceeds extent")
            entry = parse_directory_record(raw[pos:pos + length], data)
            pos += length
            name = entry["name"]
            if name in (".", ".."):
                continue
            path = f"{prefix}/{name}" if prefix else name
            file_lba = entry["extent"] + entry["ext_attr_blocks"]
            if file_lba + (entry["size"] + SECTOR - 1) // SECTOR > \
                    volume_sectors:
                raise IsoError(f"{path} extent is outside the ISO volume")
            if entry["is_dir"]:
                directories[path] = entry
                walk(file_lba, entry["size"], path)
            else:
                entry["data_lba"] = file_lba
                files[path] = entry

    walk(root["extent"] + root["ext_attr_blocks"], root["size"], "")
    return files, directories


def read_file_entry(data: bytes, entry: dict, path: str) -> bytes:
    return checked_slice(data, entry["data_lba"] * SECTOR, entry["size"],
                         f"file {path}")


def parse_volume_descriptors(data: bytes) -> tuple[dict, list[dict]]:
    if len(data) < 17 * SECTOR:
        raise IsoError("file is too small to contain an ISO9660 volume")
    pvd = None
    boot_records = []
    seen_terminator = False
    for lba in range(16, min(len(data) // SECTOR, 16 + 64)):
        descriptor = data[lba * SECTOR:(lba + 1) * SECTOR]
        if descriptor[1:6] != b"CD001":
            raise IsoError(f"volume descriptor at LBA {lba} has bad ID")
        descriptor_type = descriptor[0]
        if descriptor_type == VOLUME_DESCRIPTOR_TYPE_PRIMARY:
            if pvd is None:
                pvd = descriptor
        elif descriptor_type == VOLUME_DESCRIPTOR_TYPE_BOOT:
            if descriptor[7:39].startswith(EL_TORITO_ID):
                boot_records.append({
                    "lba": lba,
                    "catalog_lba": le32(descriptor, 71),
                })
        elif descriptor_type == VOLUME_DESCRIPTOR_TYPE_TERMINATOR:
            seen_terminator = True
            break
    if pvd is None:
        raise IsoError("missing ISO9660 primary volume descriptor")
    if not seen_terminator:
        raise IsoError("missing ISO9660 volume descriptor terminator")
    logical_block_size = le16(pvd, 128)
    if logical_block_size != SECTOR:
        raise IsoError(
            f"unsupported ISO logical block size {logical_block_size}")
    volume_sectors = le32(pvd, 80)
    if volume_sectors == 0 or volume_sectors * SECTOR > len(data):
        raise IsoError(
            f"ISO volume size {volume_sectors} sectors exceeds image size")
    root_record = pvd[156:156 + pvd[156]]
    if len(root_record) < 34:
        raise IsoError("missing primary volume root directory record")
    root = parse_directory_record(root_record, data)
    if not root["is_dir"]:
        raise IsoError("primary volume root record is not a directory")
    pvd_info = {
        "root": root,
        "volume_sectors": volume_sectors,
        "volume_id": pvd[40:72].decode("ascii", "replace").rstrip(" \0"),
    }
    return pvd_info, boot_records


def parse_el_torito(data: bytes, boot_records: list[dict],
                    volume_sectors: int) -> list[dict]:
    if not boot_records:
        raise IsoError("missing El Torito boot record volume descriptor")
    record = boot_records[0]
    catalog_lba = record["catalog_lba"]
    catalog_size = 2048
    if catalog_lba + 1 > volume_sectors:
        raise IsoError("El Torito boot catalog is outside the ISO volume")
    catalog = checked_slice(data, catalog_lba * SECTOR, catalog_size,
                            "El Torito boot catalog")
    if catalog[0] != 0x01:
        raise IsoError("invalid El Torito validation entry header ID")
    if catalog[30:32] != b"\x55\xaa":
        raise IsoError("invalid El Torito validation entry key")
    if sum(struct.unpack_from("<16H", catalog, 0)) & 0xFFFF:
        raise IsoError("El Torito validation entry checksum mismatch")
    validation_platform = catalog[1]

    entries: list[dict] = []

    def add_entry(raw: bytes, platform: int, section: str) -> None:
        boot_indicator = raw[0]
        if boot_indicator != 0x88:
            return
        media_type = raw[1]
        load_sectors = le16(raw, 6)
        load_rba = le32(raw, 8)
        if media_type != 0:
            raise IsoError(
                f"{section} El Torito entry uses unsupported media type "
                f"{media_type}")
        if load_sectors == 0:
            raise IsoError(f"{section} El Torito entry has zero load size")
        byte_offset = load_rba * SECTOR
        if load_rba == 0 or byte_offset >= len(data) or \
                byte_offset + load_sectors * 512 > len(data):
            raise IsoError(
                f"{section} El Torito load image at LBA {load_rba} is outside "
                f"the ISO image")
        entries.append({
            "platform": platform,
            "media": media_type,
            "load_sectors": load_sectors,
            "load_rba": load_rba,
            "section": section,
        })

    if len(catalog) < 64:
        raise IsoError("truncated El Torito boot catalog")
    add_entry(catalog[32:64], validation_platform, "initial")
    current_platform = validation_platform
    pos = 64
    while pos + 32 <= len(catalog):
        raw = catalog[pos:pos + 32]
        if raw[0] == 0 and not any(raw):
            break
        if raw[0] in (0x90, 0x91):
            current_platform = raw[1]
            pos += 32
            continue
        if raw[0] in (0x00, 0x88):
            add_entry(raw, current_platform, "section")
        pos += 32
    return entries


def limine_config_paths(config: bytes) -> tuple[list[str], list[str]]:
    boot_paths: list[str] = []
    module_paths: list[str] = []
    for raw_line in config.decode("utf-8", "replace").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        if ":" not in line:
            continue
        key, value = line.split(":", 1)
        key = key.strip().lower()
        value = value.strip()
        if key not in ("path", "module_path"):
            continue
        if value.startswith("boot():"):
            value = value[len("boot():"):]
        elif "():" in value:
            raise IsoError(
                f"unsupported Limine path scheme in {key}: {value}")
        path = value.lstrip("/")
        if not path:
            raise IsoError(f"empty Limine path for {key}")
        if key == "path":
            boot_paths.append(path)
        else:
            module_paths.append(path)
    return boot_paths, module_paths


def verify_mbr(data: bytes, volume_sectors: int) -> None:
    mbr = checked_slice(data, 0, 512, "hybrid MBR")
    if mbr[510:512] != b"\x55\xaa":
        raise IsoError("hybrid MBR boot signature is missing")
    if b"LIMINE" not in mbr:
        raise IsoError("Limine BIOS stage was not installed in the MBR")
    partitions = []
    for index in range(4):
        raw = mbr[446 + index * 16:462 + index * 16]
        status = raw[0]
        part_type = raw[4]
        start = le32(raw, 8)
        sectors = le32(raw, 12)
        if part_type == 0 and sectors == 0:
            continue
        if sectors == 0 or start >= volume_sectors:
            raise IsoError(
                f"hybrid MBR partition {index + 1} has invalid geometry")
        partitions.append({
            "status": status,
            "type": part_type,
            "start": start,
            "sectors": sectors,
        })
    if not partitions:
        raise IsoError("hybrid MBR has no partitions")
    if not any(part["status"] == 0x80 and
               part["start"] + part["sectors"] <= volume_sectors
               for part in partitions):
        raise IsoError("hybrid MBR has no valid active partition")
    if not any(part["type"] == 0xEF and
               part["start"] + part["sectors"] <= volume_sectors
               for part in partitions):
        raise IsoError("hybrid MBR has no valid EFI system partition entry")


def compare_build_dir(data: bytes, files: dict[str, dict],
                      build_dir: Path) -> int:
    comparisons = [
        ("boot/kernel.elf", build_dir / "kernel.elf"),
        ("boot/initramfs.cpio", build_dir / "initramfs.cpio"),
    ]
    for iso_path in sorted(files):
        if not (iso_path.startswith("boot/") and iso_path.endswith(".elf")):
            continue
        if iso_path == "boot/kernel.elf" or "/" in iso_path[len("boot/"):]:
            continue
        basename = iso_path.rsplit("/", 1)[-1]
        candidates = [
            build_dir / "user" / basename,
            build_dir / "modules" / basename,
        ]
        local = next((candidate for candidate in candidates
                      if candidate.is_file()), None)
        if local is None:
            raise IsoError(
                f"cannot map ISO file {iso_path} to a file under {build_dir}")
        comparisons.append((iso_path, local))
    for iso_path, local in comparisons:
        if not local.is_file():
            raise IsoError(f"missing build file {local}")
        embedded = read_file_entry(data, files[iso_path], iso_path)
        current = local.read_bytes()
        if embedded != current:
            raise IsoError(
                f"ISO {iso_path} differs from build file {local}")
    return len(comparisons)


def verify_iso(iso_path: Path, build_dir: Path | None) -> list[str]:
    try:
        data = iso_path.read_bytes()
    except OSError as error:
        raise IsoError(f"cannot read ISO: {error}") from error

    pvd, boot_records = parse_volume_descriptors(data)
    files, _directories = read_iso_tree(
        data, pvd["root"], pvd["volume_sectors"])
    results = [
        f"ISO {iso_path}: {pvd['volume_sectors']} sectors, "
        f"{len(files)} files, volume_id={pvd['volume_id']!r}"
    ]

    for required in ISO_REQUIRED_FILES:
        if required not in files:
            raise IsoError(f"missing required ISO file: {required}")
    results.append(
        f"required files present ({len(ISO_REQUIRED_FILES)} paths)")

    kernel = read_file_entry(data, files["boot/kernel.elf"],
                             "boot/kernel.elf")
    if kernel[:4] != b"\x7fELF":
        raise IsoError("boot/kernel.elf is not an ELF file")
    initramfs = read_file_entry(
        data, files["boot/initramfs.cpio"], "boot/initramfs.cpio")
    if initramfs[:6] not in (b"070701", b"070702"):
        raise IsoError("boot/initramfs.cpio is not a newc cpio archive")
    for path in sorted(files):
        if path.startswith("boot/") and path.endswith(".elf"):
            if read_file_entry(data, files[path], path)[:4] != b"\x7fELF":
                raise IsoError(f"{path} is not an ELF file")
    results.append("kernel, userland/module ELFs, and initramfs are valid")

    config = read_file_entry(
        data, files["boot/limine/limine.conf"],
        "boot/limine/limine.conf")
    boot_paths, module_paths = limine_config_paths(config)
    if "boot/kernel.elf" not in boot_paths:
        raise IsoError("limine.conf does not reference boot/kernel.elf")
    if "boot/initramfs.cpio" not in module_paths:
        raise IsoError(
            "limine.conf does not reference boot/initramfs.cpio as a module")
    referenced = boot_paths + module_paths
    for path in referenced:
        if path not in files:
            raise IsoError(f"limine.conf path is missing from ISO: {path}")
    results.append(
        f"limine.conf references {len(referenced)} present files")

    entries = parse_el_torito(data, boot_records, pvd["volume_sectors"])
    bios = next((entry for entry in entries
                 if entry["platform"] == 0), None)
    uefi = next((entry for entry in entries
                 if entry["platform"] == 0xEF), None)
    if bios is None:
        raise IsoError("El Torito has no BIOS boot entry")
    if uefi is None:
        raise IsoError("El Torito has no UEFI boot entry")

    bios_path = "boot/limine/limine-bios-cd.bin"
    bios_file = read_file_entry(data, files[bios_path], bios_path)
    if bios["load_rba"] != files[bios_path]["data_lba"]:
        raise IsoError(
            f"BIOS El Torito LBA {bios['load_rba']} does not match "
            f"{bios_path} LBA {files[bios_path]['data_lba']}")
    if bios["load_sectors"] * 512 > len(bios_file):
        raise IsoError("BIOS El Torito load size exceeds boot image")
    patched = read_file_entry(
        data, {"data_lba": bios["load_rba"], "size": len(bios_file)},
        "BIOS boot image")
    # xorriso patches the ISO9660 Boot Info Table (bytes 8..63) in place.
    if patched[:8] != bios_file[:8] or patched[64:] != bios_file[64:]:
        raise IsoError("BIOS boot image at El Torito LBA is corrupted")

    uefi_path = "boot/limine/limine-uefi-cd.bin"
    uefi_file = read_file_entry(data, files[uefi_path], uefi_path)
    if uefi["load_rba"] != files[uefi_path]["data_lba"]:
        raise IsoError(
            f"UEFI El Torito LBA {uefi['load_rba']} does not match "
            f"{uefi_path} LBA {files[uefi_path]['data_lba']}")
    if uefi["load_sectors"] * 512 > len(uefi_file):
        raise IsoError("UEFI El Torito load size exceeds boot image")
    if read_file_entry(
            data, {"data_lba": uefi["load_rba"], "size": len(uefi_file)},
            "UEFI boot image") != uefi_file:
        raise IsoError("UEFI boot image at El Torito LBA is corrupted")
    results.append(
        f"El Torito BIOS LBA {bios['load_rba']}, "
        f"UEFI LBA {uefi['load_rba']}")

    verify_mbr(data, pvd["volume_sectors"])
    results.append("hybrid MBR and Limine BIOS stage present")

    if build_dir is not None:
        compared = compare_build_dir(data, files, build_dir)
        results.append(
            f"{compared} embedded files match build directory {build_dir}")

    return results


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("iso", type=Path, help="hybrid ISO image to verify")
    parser.add_argument(
        "--build-dir", type=Path, default=None,
        help="also compare embedded files with this build directory")
    args = parser.parse_args(argv)

    try:
        results = verify_iso(args.iso, args.build_dir)
    except (IsoError, struct.error, OSError) as error:
        print(f"verify-iso: FAIL: {error}", file=sys.stderr)
        return 1

    for line in results:
        print(f"verify-iso: {line}")
    print("verify-iso: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
