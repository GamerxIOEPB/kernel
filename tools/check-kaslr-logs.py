#!/usr/bin/env python3
"""Prove KASLR from two or more boot logs.

Each log must show a relocated PIE image in the topmost 2 GiB, a consistent
link base of zero, an HHDM direct map below the image, and the module arena at
the kernel image's plus-or-minus 512 MiB anchor. Across the supplied logs the
runtime virtual bases must not all be identical; that is the evidence that
Limine actually applied a random slide instead of merely loading a PIE at a
fixed address.
"""

import re
import sys

TOP_OF_KERNEL_SPACE = 0xFFFFFFFF80000000
UINT64_MAX = 0xFFFFFFFFFFFFFFFF
KMOD_REGION_OFFSET = 512 * 1024 * 1024
KMOD_REGION_SIZE = 8 * 4 * 1024 * 1024
PAGE_SIZE = 4096


class LogError(Exception):
    pass


def parse_hex(text, what):
    try:
        return int(text, 16)
    except ValueError:
        raise LogError(f"invalid {what}: {text}") from None


def parse_log(path):
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as handle:
            text = handle.read()
    except OSError as exc:
        raise LogError(f"cannot read {path}: {exc}") from None

    kernel = re.findall(
        r"^\[INFO\] boot: kernel physical=0x([0-9a-fA-F]+) "
        r"virtual=0x([0-9a-fA-F]+) size=([0-9]+) bytes$",
        text, re.MULTILINE)
    if not kernel:
        raise LogError("missing boot: kernel physical/virtual line")
    physical_text, virtual_text, size_text = kernel[-1]

    pie = re.findall(
        r"^\[INFO\] boot: relocatable PIE link_base=0x([0-9a-fA-F]+) "
        r"runtime_base=0x([0-9a-fA-F]+)$", text, re.MULTILINE)
    if not pie:
        raise LogError("missing relocatable PIE boot line")
    link_text, runtime_text = pie[-1]

    hhdm = re.findall(r"^\[INFO\] boot: HHDM offset=0x([0-9a-fA-F]+)$",
                      text, re.MULTILINE)
    if not hhdm:
        raise LogError("missing HHDM offset line")

    region = re.findall(
        r"^\[INFO\] kmod: loader .* region=0x([0-9a-fA-F]+)$",
        text, re.MULTILINE)
    if not region:
        raise LogError("missing kmod loader region line")

    return {
        "path": path,
        "physical": parse_hex(physical_text, "physical base"),
        "virtual": parse_hex(virtual_text, "virtual base"),
        "size": int(size_text, 10),
        "link_base": parse_hex(link_text, "link base"),
        "runtime_base": parse_hex(runtime_text, "runtime base"),
        "hhdm": parse_hex(hhdm[-1], "HHDM offset"),
        "region": parse_hex(region[-1], "module region"),
    }


def validate(entry):
    virtual = entry["virtual"]
    physical = entry["physical"]
    size = entry["size"]
    region = entry["region"]

    if entry["link_base"] != 0:
        raise LogError(f"{entry['path']}: link base is not zero")
    if entry["runtime_base"] != virtual:
        raise LogError(f"{entry['path']}: runtime base does not match boot base")
    if virtual < TOP_OF_KERNEL_SPACE:
        raise LogError(f"{entry['path']}: virtual base is outside top 2 GiB")
    if virtual & (PAGE_SIZE - 1):
        raise LogError(f"{entry['path']}: virtual base is not page aligned")
    if physical == 0 or physical & (PAGE_SIZE - 1):
        raise LogError(f"{entry['path']}: physical base is invalid")
    if size == 0 or virtual + size <= virtual:
        raise LogError(f"{entry['path']}: image size overflows the address space")
    if virtual + size > UINT64_MAX:
        raise LogError(f"{entry['path']}: image extends past the address space")
    if entry["hhdm"] == 0 or entry["hhdm"] & 0x1FFFFF:
        raise LogError(f"{entry['path']}: HHDM offset is not 2 MiB aligned")
    if entry["hhdm"] >= virtual:
        raise LogError(f"{entry['path']}: HHDM is above the kernel image")

    above = virtual + KMOD_REGION_OFFSET
    expected = above if (above <= UINT64_MAX and
                         above > virtual and
                         above + KMOD_REGION_SIZE <= UINT64_MAX and
                         above + KMOD_REGION_SIZE > above) \
        else virtual - KMOD_REGION_OFFSET
    if region != expected:
        raise LogError(
            f"{entry['path']}: module region 0x{region:x} is not the "
            f"expected 0x{expected:x}")
    if region + KMOD_REGION_SIZE > UINT64_MAX:
        raise LogError(f"{entry['path']}: module region overflows")
    if not (region + KMOD_REGION_SIZE <= virtual or region >= virtual + size):
        raise LogError(f"{entry['path']}: module region overlaps the image")


def main():
    if len(sys.argv) < 3:
        print("usage: check-kaslr-logs.py <log> <log> [<log> ...]",
              file=sys.stderr)
        return 2

    try:
        entries = [parse_log(path) for path in sys.argv[1:]]
        for entry in entries:
            validate(entry)
    except LogError as exc:
        print(f"KASLR log gate: FAIL: {exc}", file=sys.stderr)
        return 1

    bases = {entry["virtual"] for entry in entries}
    if len(bases) < 2:
        print("KASLR log gate: FAIL: every boot used the same virtual base",
              file=sys.stderr)
        return 1

    print("KASLR log gate: PASS")
    print(f"  logs={len(entries)} distinct_virtual_bases={len(bases)}")
    for entry in entries:
        print(f"  {entry['path']}")
        print(f"    physical=0x{entry['physical']:x} "
              f"virtual=0x{entry['virtual']:x} size={entry['size']}")
        print(f"    hhdm=0x{entry['hhdm']:x} "
              f"module_region=0x{entry['region']:x}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
