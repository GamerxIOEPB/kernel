#!/usr/bin/env python3
"""Portable ELF contract verifier for the kernel, userland, and modules.

Usage:
    tools/verify-elf.py kernel <kernel.elf>
    tools/verify-elf.py user <user.elf> [<user.elf> ...]
    tools/verify-elf.py module <module.elf> [<module.elf> ...]
    tools/verify-elf.py all [--build-dir DIR]

The checks are independent of host binutils so they work the same on Linux,
macOS, and Windows/MSYS2 after a cross-toolchain build. They validate the ELF
formats and relocation contracts expected by Limine and the kernel's own
module loader; ``all`` checks kernel.elf, user/*.elf, and modules/*.elf under
a build directory (default: build/selftest).
"""

import argparse
import struct
import sys
from pathlib import Path

ET_REL = 1
ET_EXEC = 2
ET_DYN = 3
EM_X86_64 = 62

PT_LOAD = 1
PT_DYNAMIC = 2
PT_INTERP = 3
PT_GNU_STACK = 0x6474E551
PF_X = 1
PF_W = 2

SHT_NULL = 0
SHT_PROGBITS = 1
SHT_SYMTAB = 2
SHT_STRTAB = 3
SHT_RELA = 4
SHT_DYNAMIC = 6
SHT_NOTE = 7
SHT_NOBITS = 8
SHT_REL = 9
SHF_WRITE = 1
SHF_ALLOC = 2
SHF_EXECINSTR = 4

DT_NULL = 0
DT_RELA = 7
DT_RELASZ = 8
DT_RELAENT = 9
DT_RELACOUNT = 0x6FFFFFF9
DT_FLAGS_1 = 0x6FFFFFFB
DF_1_PIE = 0x08000000
R_X86_64_NONE = 0
R_X86_64_RELATIVE = 8

KERNEL_TOP = 0xFFFFFFFF80000000
KERNEL_TOP_LINK = 0x100000000
KERNEL_MIN_IMAGE = 0x100000
USER_BASE = 0x400000

KMOD_INFO_SECTION = ".kmod_info"
KMOD_INFO_SIZE = 124
KMOD_INFO_MAGIC = 0x444F4D4B
KMOD_ABI_VERSION = 1
MODULE_RELOCATION_TYPES = {
    0,   # R_X86_64_NONE
    1,   # R_X86_64_64
    2,   # R_X86_64_PC32
    4,   # R_X86_64_PLT32
    10,  # R_X86_64_32
    11,  # R_X86_64_32S
    12,  # R_X86_64_16
    13,  # R_X86_64_PC16
    14,  # R_X86_64_8
    15,  # R_X86_64_PC8
    24,  # R_X86_64_PC64
}


class ElfError(Exception):
    pass


def checked_range(offset, size, limit, what):
    if offset < 0 or size < 0 or offset + size > limit:
        raise ElfError(f"{what} is outside the file")


def read_cstr(data, offset, limit, what):
    if offset < 0 or offset >= limit:
        raise ElfError(f"{what} string offset is outside its table")
    end = data.find(b"\0", offset, limit)
    if end < 0:
        raise ElfError(f"unterminated string in {what}")
    return data[offset:end].decode("utf-8", "replace")


def parse_elf(path):
    try:
        data = Path(path).read_bytes()
    except OSError as error:
        raise ElfError(f"cannot read file: {error}") from error
    if len(data) < 64 or data[:4] != b"\x7fELF":
        raise ElfError("not an ELF file")
    if data[4] != 2 or data[5] != 1:
        raise ElfError("not a little-endian ELF64 file")
    (e_type, e_machine, e_version, e_entry, e_phoff, e_shoff, _e_flags,
     e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum,
     e_shstrndx) = struct.unpack_from("<HHIQQQIHHHHHH", data, 16)
    if e_version != 1:
        raise ElfError(f"unsupported ELF version {e_version}")
    if e_ehsize != 64:
        raise ElfError(f"ELF header size is {e_ehsize}, not 64")
    if e_machine != EM_X86_64:
        raise ElfError(f"e_machine is {e_machine}, not EM_X86_64")
    if e_shentsize != 64 or e_shnum == 0:
        raise ElfError("missing or invalid section header table")
    checked_range(e_shoff, e_shnum * e_shentsize, len(data),
                  "section header table")

    phdrs = []
    if e_phnum:
        if e_phentsize != 56:
            raise ElfError("invalid program header entry size")
        checked_range(e_phoff, e_phnum * e_phentsize, len(data),
                      "program header table")
        for index in range(e_phnum):
            raw = struct.unpack_from("<IIQQQQQQ", data,
                                     e_phoff + index * e_phentsize)
            phdr = {
                "type": raw[0],
                "flags": raw[1],
                "offset": raw[2],
                "vaddr": raw[3],
                "paddr": raw[4],
                "filesz": raw[5],
                "memsz": raw[6],
                "align": raw[7],
            }
            if phdr["filesz"] > phdr["memsz"]:
                raise ElfError("program header filesz exceeds memsz")
            if phdr["vaddr"] + phdr["memsz"] > (1 << 64):
                raise ElfError("program header virtual range overflows")
            if phdr["type"] == PT_LOAD:
                checked_range(phdr["offset"], phdr["filesz"], len(data),
                              "PT_LOAD segment")
            phdrs.append(phdr)

    sections = []
    for index in range(e_shnum):
        raw = struct.unpack_from("<IIQQQQIIQQ", data,
                                 e_shoff + index * e_shentsize)
        sections.append({
            "index": index,
            "name_offset": raw[0],
            "type": raw[1],
            "flags": raw[2],
            "addr": raw[3],
            "offset": raw[4],
            "size": raw[5],
            "link": raw[6],
            "info": raw[7],
            "addralign": raw[8],
            "entsize": raw[9],
        })
    if e_shstrndx >= len(sections):
        raise ElfError("section name string table index is invalid")
    shstr = sections[e_shstrndx]
    if shstr["type"] != SHT_STRTAB:
        raise ElfError("section name table is not SHT_STRTAB")
    checked_range(shstr["offset"], shstr["size"], len(data),
                  "section name string table")
    for section in sections:
        section["name"] = read_cstr(data, shstr["offset"] +
                                    section["name_offset"],
                                    shstr["offset"] + shstr["size"],
                                    "section name table")
        if section["type"] not in (SHT_NULL, SHT_NOBITS) and section["size"]:
            checked_range(section["offset"], section["size"], len(data),
                          f"section {section['name'] or section['index']}")

    return {
        "path": Path(path),
        "data": data,
        "type": e_type,
        "machine": e_machine,
        "entry": e_entry,
        "phdrs": phdrs,
        "sections": sections,
    }


def find_sections(elf, name):
    return [section for section in elf["sections"]
            if section["name"] == name]


def require_section(elf, name, section_type=None):
    matches = find_sections(elf, name)
    if not matches:
        raise ElfError(f"missing {name} section")
    if len(matches) != 1:
        raise ElfError(f"duplicate {name} section")
    section = matches[0]
    if section_type is not None and section["type"] != section_type:
        raise ElfError(f"{name} has wrong section type {section['type']}")
    return section


def check_loads_wx(elf):
    for phdr in elf["phdrs"]:
        if phdr["type"] == PT_GNU_STACK and (phdr["flags"] & PF_X):
            raise ElfError("PT_GNU_STACK is executable")
        if phdr["type"] == PT_LOAD and \
                (phdr["flags"] & PF_W) and (phdr["flags"] & PF_X):
            raise ElfError("PT_LOAD segment is writable and executable")


def verify_kernel(path):
    elf = parse_elf(path)
    data = elf["data"]
    if elf["type"] != ET_DYN:
        raise ElfError(f"e_type is {elf['type']}, not ET_DYN")
    if not elf["phdrs"]:
        raise ElfError("kernel has no program headers")
    check_loads_wx(elf)

    loads = [phdr for phdr in elf["phdrs"] if phdr["type"] == PT_LOAD]
    if not loads:
        raise ElfError("no PT_LOAD segments")
    if any(phdr["type"] == PT_INTERP for phdr in elf["phdrs"]):
        raise ElfError("static PIE kernel must not have PT_INTERP")
    min_vaddr = min(phdr["vaddr"] for phdr in loads)
    max_vaddr = max(phdr["vaddr"] + phdr["memsz"] for phdr in loads)
    if min_vaddr != 0:
        raise ElfError(f"lowest PT_LOAD vaddr is 0x{min_vaddr:x}, not 0")
    if max_vaddr <= KERNEL_MIN_IMAGE:
        raise ElfError(f"linked image is implausibly small: 0x{max_vaddr:x}")
    if max_vaddr >= KERNEL_TOP_LINK:
        raise ElfError(f"linked image is not low: end 0x{max_vaddr:x}")
    if not (min_vaddr <= elf["entry"] < max_vaddr):
        raise ElfError(
            f"entry 0x{elf['entry']:x} is outside "
            f"[0x{min_vaddr:x},0x{max_vaddr:x})")
    if elf["entry"] >= KERNEL_TOP:
        raise ElfError(f"entry 0x{elf['entry']:x} is in the top 2 GiB")

    requests = require_section(elf, ".limine_requests", SHT_PROGBITS)
    if requests["size"] == 0:
        raise ElfError(".limine_requests section is empty")
    if (requests["flags"] & SHF_ALLOC) == 0:
        raise ElfError(".limine_requests is not allocated")

    dynamic_phdrs = [phdr for phdr in elf["phdrs"]
                     if phdr["type"] == PT_DYNAMIC]
    if len(dynamic_phdrs) != 1:
        raise ElfError(
            f"expected exactly one PT_DYNAMIC, found {len(dynamic_phdrs)}")
    dynamic_phdr = dynamic_phdrs[0]
    if dynamic_phdr["filesz"] == 0 or dynamic_phdr["memsz"] == 0:
        raise ElfError("PT_DYNAMIC is empty")
    checked_range(dynamic_phdr["offset"], dynamic_phdr["filesz"], len(data),
                  "PT_DYNAMIC")
    if not any(
        phdr["vaddr"] <= dynamic_phdr["vaddr"] and
        dynamic_phdr["vaddr"] + dynamic_phdr["memsz"] <=
        phdr["vaddr"] + phdr["memsz"]
        for phdr in loads
    ):
        raise ElfError("PT_DYNAMIC is not covered by a PT_LOAD segment")

    rela = require_section(elf, ".rela.dyn", SHT_RELA)
    if rela["entsize"] != 24:
        raise ElfError(f".rela.dyn entry size is {rela['entsize']}, not 24")
    if rela["size"] == 0 or rela["size"] % 24 != 0:
        raise ElfError(".rela.dyn size is not a positive multiple of 24")
    relative = 0
    for index in range(rela["size"] // 24):
        offset, info, _addend = struct.unpack_from(
            "<QQq", data, rela["offset"] + index * 24)
        relocation_type = info & 0xFFFFFFFF
        if relocation_type == R_X86_64_RELATIVE:
            relative += 1
        elif relocation_type != R_X86_64_NONE:
            raise ElfError(
                f".rela.dyn has unsupported relocation type {relocation_type}")
        if not any(phdr["vaddr"] <= offset <
                   phdr["vaddr"] + phdr["memsz"] for phdr in loads):
            raise ElfError(
                f"relocation target 0x{offset:x} is outside PT_LOAD ranges")
    if relative < 1000:
        raise ElfError(f"only {relative} R_X86_64_RELATIVE relocations")

    dynamic_section = require_section(elf, ".dynamic", SHT_DYNAMIC)
    if dynamic_section["entsize"] != 16:
        raise ElfError(".dynamic entry size is not 16")
    if dynamic_section["size"] == 0 or dynamic_section["size"] % 16 != 0:
        raise ElfError(".dynamic section size is invalid")
    entries = {}
    for index in range(dynamic_section["size"] // 16):
        tag, value = struct.unpack_from(
            "<qQ", data, dynamic_section["offset"] + index * 16)
        if tag == DT_NULL:
            break
        entries.setdefault(tag, value)
    for required in (DT_RELA, DT_RELASZ, DT_RELAENT):
        if required not in entries:
            raise ElfError("dynamic section is missing DT_RELA metadata")
    if entries[DT_RELAENT] != 24:
        raise ElfError("DT_RELAENT is not 24")
    if entries[DT_RELASZ] != rela["size"]:
        raise ElfError("DT_RELASZ does not match .rela.dyn")
    if entries.get(DT_RELACOUNT) != relative:
        raise ElfError("DT_RELACOUNT does not match RELATIVE relocations")
    if entries.get(DT_FLAGS_1, 0) & DF_1_PIE == 0:
        raise ElfError("DF_1_PIE is not set")
    if entries[DT_RELA] != rela["addr"]:
        raise ElfError("DT_RELA does not point at .rela.dyn")

    return (
        f"KERNEL {path}: ET_DYN, entry=0x{elf['entry']:x}, "
        f"image=0x{max_vaddr - min_vaddr:x}, RELATIVE={relative}"
    )


def verify_user(path):
    elf = parse_elf(path)
    data = elf["data"]
    if elf["type"] != ET_EXEC:
        raise ElfError(f"e_type is {elf['type']}, not ET_EXEC")
    if not elf["phdrs"]:
        raise ElfError("user program has no program headers")
    check_loads_wx(elf)
    if any(phdr["type"] == PT_INTERP for phdr in elf["phdrs"]):
        raise ElfError("static user program must not have PT_INTERP")
    if any(phdr["type"] == PT_DYNAMIC for phdr in elf["phdrs"]):
        raise ElfError("static user program must not have PT_DYNAMIC")
    if find_sections(elf, ".dynamic") or any(
        section["type"] == SHT_DYNAMIC for section in elf["sections"]
    ):
        raise ElfError("static user program must not have SHT_DYNAMIC")
    if any(section["type"] in (SHT_REL, SHT_RELA)
           for section in elf["sections"]):
        raise ElfError("static user program must not have relocation sections")

    loads = [phdr for phdr in elf["phdrs"] if phdr["type"] == PT_LOAD]
    if not loads:
        raise ElfError("no PT_LOAD segments")
    min_vaddr = min(phdr["vaddr"] for phdr in loads)
    max_vaddr = max(phdr["vaddr"] + phdr["memsz"] for phdr in loads)
    if min_vaddr != USER_BASE:
        raise ElfError(
            f"lowest PT_LOAD vaddr is 0x{min_vaddr:x}, not 0x{USER_BASE:x}")
    if max_vaddr >= KERNEL_TOP_LINK:
        raise ElfError(f"user image is not low: end 0x{max_vaddr:x}")
    if not any(
        (phdr["flags"] & PF_X) and
        phdr["vaddr"] <= elf["entry"] < phdr["vaddr"] + phdr["memsz"]
        for phdr in loads
    ):
        raise ElfError(
            f"entry 0x{elf['entry']:x} is not in an executable PT_LOAD")
    text = require_section(elf, ".text", SHT_PROGBITS)
    if text["size"] == 0 or (text["flags"] & SHF_EXECINSTR) == 0:
        raise ElfError(".text section is empty or not executable")
    return (
        f"USER {path}: ET_EXEC, entry=0x{elf['entry']:x}, "
        f"image=0x{max_vaddr - min_vaddr:x}"
    )


def verify_module(path):
    elf = parse_elf(path)
    data = elf["data"]
    if elf["type"] != ET_REL:
        raise ElfError(f"e_type is {elf['type']}, not ET_REL")
    if any(section["type"] == SHT_REL for section in elf["sections"]):
        raise ElfError("module uses unsupported SHT_REL relocations")

    symtabs = [section for section in elf["sections"]
               if section["type"] == SHT_SYMTAB]
    if len(symtabs) != 1:
        raise ElfError(
            f"expected exactly one symbol table, found {len(symtabs)}")
    symtab = symtabs[0]
    if symtab["entsize"] != 24 or symtab["size"] % 24 != 0:
        raise ElfError("module symbol table entry size/size is invalid")
    if symtab["link"] >= len(elf["sections"]) or \
            elf["sections"][symtab["link"]]["type"] != SHT_STRTAB:
        raise ElfError("module symbol table string table link is invalid")
    symbol_count = symtab["size"] // 24

    info_sections = find_sections(elf, KMOD_INFO_SECTION)
    if len(info_sections) != 1:
        raise ElfError(
            f"expected one {KMOD_INFO_SECTION} section, found "
            f"{len(info_sections)}")
    info = info_sections[0]
    if info["type"] != SHT_PROGBITS or (info["flags"] & SHF_ALLOC) == 0:
        raise ElfError(f"{KMOD_INFO_SECTION} is not allocated PROGBITS")
    if info["size"] != KMOD_INFO_SIZE:
        raise ElfError(
            f"{KMOD_INFO_SECTION} size is {info['size']}, "
            f"not {KMOD_INFO_SIZE}")
    magic, abi_version = struct.unpack_from("<IH", data, info["offset"])
    if magic != KMOD_INFO_MAGIC:
        raise ElfError(f"{KMOD_INFO_SECTION} magic is invalid")
    if abi_version != KMOD_ABI_VERSION:
        raise ElfError(f"{KMOD_INFO_SECTION} ABI version is invalid")

    for section in elf["sections"]:
        if (section["flags"] & SHF_ALLOC) == 0:
            continue
        if section["type"] == SHT_NOTE:
            continue
        if section["type"] not in (SHT_PROGBITS, SHT_NOBITS):
            raise ElfError(
                f"unsupported allocated section {section['name']!r}")
        if (section["flags"] & SHF_WRITE) and \
                (section["flags"] & SHF_EXECINSTR):
            raise ElfError(
                f"allocated section {section['name']!r} is writable and "
                f"executable")

    relocations = 0
    for section in elf["sections"]:
        if section["type"] != SHT_RELA:
            continue
        if section["entsize"] != 24 or section["size"] % 24 != 0:
            raise ElfError(
                f"relocation section {section['name']!r} format is invalid")
        if section["link"] >= len(elf["sections"]) or \
                elf["sections"][section["link"]]["type"] != SHT_SYMTAB:
            raise ElfError(
                f"relocation section {section['name']!r} has invalid "
                f"symbol table link")
        if section["info"] >= len(elf["sections"]):
            raise ElfError(
                f"relocation section {section['name']!r} has invalid target")
        target = elf["sections"][section["info"]]
        for index in range(section["size"] // 24):
            offset, info_word, _addend = struct.unpack_from(
                "<QQq", data, section["offset"] + index * 24)
            relocation_type = info_word & 0xFFFFFFFF
            symbol_index = info_word >> 32
            if relocation_type not in MODULE_RELOCATION_TYPES:
                raise ElfError(
                    f"unsupported relocation type {relocation_type} in "
                    f"{section['name']!r}")
            if offset > target["size"]:
                raise ElfError(
                    f"relocation offset 0x{offset:x} is outside target "
                    f"section {target['name']!r}")
            if relocation_type != R_X86_64_NONE and \
                    symbol_index >= symbol_count:
                raise ElfError(
                    f"relocation symbol index {symbol_index} is out of range")
            relocations += 1

    return (
        f"MODULE {path}: ET_REL, kmod_info={info['size']} bytes, "
        f"relocations={relocations}"
    )


def verify_build(build_dir):
    root = Path(build_dir)
    kernel = root / "kernel.elf"
    if not kernel.is_file():
        raise ElfError(f"missing kernel ELF: {kernel}")
    users = sorted((root / "user").glob("*.elf"))
    if not users:
        raise ElfError(f"no user ELFs found in {root / 'user'}")
    modules = sorted((root / "modules").glob("*.elf"))
    if not modules:
        raise ElfError(f"no module ELFs found in {root / 'modules'}")

    results = [verify_kernel(kernel)]
    results.extend(verify_user(path) for path in users)
    results.extend(verify_module(path) for path in modules)
    return results


def main(argv):
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mode", choices=["kernel", "user", "module", "all"])
    parser.add_argument("paths", nargs="*",
                        help="input ELF file(s), or build directory for all")
    parser.add_argument("--build-dir", default=None,
                        help="build directory for all mode "
                             "(default: build/selftest)")
    args = parser.parse_args(argv)

    try:
        if args.mode == "kernel":
            if len(args.paths) != 1 or args.build_dir is not None:
                raise ElfError("kernel mode requires exactly one kernel ELF")
            results = [verify_kernel(args.paths[0])]
        elif args.mode == "user":
            if not args.paths or args.build_dir is not None:
                raise ElfError("user mode requires one or more user ELFs")
            results = [verify_user(path) for path in args.paths]
        elif args.mode == "module":
            if not args.paths or args.build_dir is not None:
                raise ElfError("module mode requires one or more module ELFs")
            results = [verify_module(path) for path in args.paths]
        else:
            if args.build_dir is not None and args.paths:
                raise ElfError(
                    "all mode accepts either --build-dir or a positional "
                    "build directory, not both")
            if args.build_dir is not None:
                build_dir = args.build_dir
            elif len(args.paths) == 1:
                build_dir = args.paths[0]
            elif not args.paths:
                build_dir = "build/selftest"
            else:
                raise ElfError("all mode accepts only one build directory")
            results = verify_build(build_dir)
    except (ElfError, struct.error) as error:
        print(f"verify-elf: FAIL: {error}", file=sys.stderr)
        return 1

    for line in results:
        print(f"verify-elf: {line}")
    print(f"verify-elf: PASS ({len(results)} ELF files)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
