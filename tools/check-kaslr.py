#!/usr/bin/env python3
"""Validate that a kernel ELF is a KASLR-relocatable ET_DYN image.

Limine only relocates an ELF and honours `kaslr: yes` when the kernel is
ET_DYN with a PT_DYNAMIC segment carrying R_X86_64_RELATIVE relocations.
This host-side gate rejects an ET_EXEC/non-PIE image, a link-time high base,
missing dynamic metadata, or an empty relocation set before QEMU runs.
"""

import struct
import sys

ET_DYN = 3
EM_X86_64 = 62
PT_LOAD = 1
PT_DYNAMIC = 2
PT_INTERP = 3
SHT_RELA = 4
SHT_DYNAMIC = 6
DT_NULL = 0
DT_RELA = 7
DT_RELASZ = 8
DT_RELAENT = 9
DT_RELACOUNT = 0x6FFFFFF9
DT_FLAGS_1 = 0x6FFFFFFB
DF_1_PIE = 0x08000000
R_X86_64_NONE = 0
R_X86_64_RELATIVE = 8
TOP_OF_KERNEL_SPACE = 0xFFFFFFFF80000000


class ElfError(Exception):
    pass


def checked_range(offset, size, limit, what):
    if offset < 0 or size < 0 or offset + size > limit:
        raise ElfError(f"{what} is outside the file")


def read_cstr(data, offset, limit):
    if offset < 0 or offset >= limit:
        raise ElfError("string offset is outside its table")
    end = data.find(b"\0", offset, limit)
    if end < 0:
        raise ElfError("unterminated string in string table")
    return data[offset:end].decode("utf-8", "replace")


def main():
    if len(sys.argv) != 2:
        print("usage: check-kaslr.py <kernel.elf>", file=sys.stderr)
        return 2

    path = sys.argv[1]
    try:
        with open(path, "rb") as handle:
            data = handle.read()
    except OSError as exc:
        print(f"check-kaslr: cannot read {path}: {exc}", file=sys.stderr)
        return 1

    try:
        if len(data) < 64 or data[:4] != b"\x7fELF":
            raise ElfError("not an ELF file")
        if data[4] != 2 or data[5] != 1:
            raise ElfError("not a little-endian ELF64 file")

        (e_type, e_machine, _version, e_entry, e_phoff, e_shoff, _flags,
         _ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum,
         e_shstrndx) = struct.unpack_from("<HHIQQQIHHHHHH", data, 16)

        if e_type != ET_DYN:
            raise ElfError(f"e_type is {e_type}, not ET_DYN ({ET_DYN})")
        if e_machine != EM_X86_64:
            raise ElfError(f"e_machine is {e_machine}, not EM_X86_64")
        if e_phentsize != 56 or e_phnum == 0:
            raise ElfError("invalid program header table")
        if e_shentsize != 64 or e_shnum == 0:
            raise ElfError("invalid section header table")
        checked_range(e_phoff, e_phnum * e_phentsize, len(data),
                      "program header table")
        checked_range(e_shoff, e_shnum * e_shentsize, len(data),
                      "section header table")

        phdrs = []
        for index in range(e_phnum):
            phdr = struct.unpack_from("<IIQQQQQQ", data,
                                      e_phoff + index * e_phentsize)
            phdrs.append({
                "type": phdr[0],
                "flags": phdr[1],
                "offset": phdr[2],
                "vaddr": phdr[3],
                "paddr": phdr[4],
                "filesz": phdr[5],
                "memsz": phdr[6],
                "align": phdr[7],
            })

        loads = [phdr for phdr in phdrs if phdr["type"] == PT_LOAD]
        if not loads:
            raise ElfError("no PT_LOAD segments")
        if any(phdr["type"] == PT_INTERP for phdr in phdrs):
            raise ElfError("static PIE kernel must not have PT_INTERP")

        min_vaddr = min(phdr["vaddr"] for phdr in loads)
        max_vaddr = max(phdr["vaddr"] + phdr["memsz"] for phdr in loads)
        if min_vaddr != 0:
            raise ElfError(f"lowest PT_LOAD vaddr is 0x{min_vaddr:x}, not 0")
        if max_vaddr <= 0x100000:
            raise ElfError(f"linked image is implausibly small: 0x{max_vaddr:x}")
        if max_vaddr >= 0x100000000:
            raise ElfError(f"linked image is not low: end 0x{max_vaddr:x}")
        if e_entry < min_vaddr or e_entry >= max_vaddr:
            raise ElfError(
                f"entry 0x{e_entry:x} is outside [0x{min_vaddr:x}, "
                f"0x{max_vaddr:x})")
        if e_entry >= TOP_OF_KERNEL_SPACE:
            raise ElfError(f"entry 0x{e_entry:x} is already in the top 2 GiB")

        for phdr in loads:
            if phdr["filesz"] > phdr["memsz"]:
                raise ElfError("PT_LOAD filesz exceeds memsz")
            checked_range(phdr["offset"], phdr["filesz"], len(data),
                          "PT_LOAD segment")
            if phdr["vaddr"] + phdr["memsz"] >= 0x100000000:
                raise ElfError("PT_LOAD lies outside the low link window")

        dynamic = [phdr for phdr in phdrs if phdr["type"] == PT_DYNAMIC]
        if len(dynamic) != 1:
            raise ElfError(f"expected exactly one PT_DYNAMIC, found {len(dynamic)}")
        dyn = dynamic[0]
        if dyn["filesz"] == 0 or dyn["memsz"] == 0:
            raise ElfError("PT_DYNAMIC is empty")
        checked_range(dyn["offset"], dyn["filesz"], len(data), "PT_DYNAMIC")
        if not any(phdr["vaddr"] <= dyn["vaddr"] and
                   dyn["vaddr"] + dyn["memsz"] <=
                   phdr["vaddr"] + phdr["memsz"] for phdr in loads):
            raise ElfError("PT_DYNAMIC is not covered by a PT_LOAD segment")

        sections = []
        for index in range(e_shnum):
            section = struct.unpack_from("<IIQQQQIIQQ", data,
                                         e_shoff + index * e_shentsize)
            sections.append({
                "name_offset": section[0],
                "type": section[1],
                "flags": section[2],
                "addr": section[3],
                "offset": section[4],
                "size": section[5],
                "link": section[6],
                "info": section[7],
                "addralign": section[8],
                "entsize": section[9],
            })
        if e_shstrndx >= len(sections):
            raise ElfError("section name string table index is invalid")
        shstr = sections[e_shstrndx]
        checked_range(shstr["offset"], shstr["size"], len(data),
                      "section name string table")
        for section in sections:
            section["name"] = read_cstr(data, shstr["offset"] +
                                        section["name_offset"],
                                        shstr["offset"] + shstr["size"])

        rela_sections = [section for section in sections
                         if section["type"] == SHT_RELA]
        if not rela_sections:
            raise ElfError("no SHT_RELA relocation section")
        rela = next((section for section in rela_sections
                     if section["name"] == ".rela.dyn"), None)
        if rela is None:
            raise ElfError("no .rela.dyn relocation section")
        if rela["entsize"] != 24:
            raise ElfError(f".rela.dyn entry size is {rela['entsize']}, not 24")
        if rela["size"] == 0 or rela["size"] % 24 != 0:
            raise ElfError(".rela.dyn size is not a positive multiple of 24")
        checked_range(rela["offset"], rela["size"], len(data), ".rela.dyn")

        relative = 0
        other = 0
        relocation_count = rela["size"] // 24
        for index in range(relocation_count):
            r_info = struct.unpack_from("<Q", data,
                                        rela["offset"] + index * 24 + 8)[0]
            relocation_type = r_info & 0xFFFFFFFF
            if relocation_type == R_X86_64_RELATIVE:
                relative += 1
            elif relocation_type != R_X86_64_NONE:
                other += 1
        if other != 0:
            raise ElfError(f".rela.dyn has {other} non-RELATIVE relocations")
        if relative < 1000:
            raise ElfError(f"only {relative} R_X86_64_RELATIVE relocations")

        dynamic_sections = [section for section in sections
                            if section["type"] == SHT_DYNAMIC]
        if not dynamic_sections:
            raise ElfError("no SHT_DYNAMIC section")
        dynamic_section = dynamic_sections[0]
        if dynamic_section["entsize"] != 16:
            raise ElfError("dynamic entry size is not 16")
        if dynamic_section["size"] == 0 or dynamic_section["size"] % 16 != 0:
            raise ElfError("dynamic section size is invalid")
        checked_range(dynamic_section["offset"], dynamic_section["size"],
                      len(data), "dynamic section")

        dt = {}
        dynamic_count = dynamic_section["size"] // 16
        for index in range(dynamic_count):
            tag, value = struct.unpack_from("<qQ", data,
                                            dynamic_section["offset"] +
                                            index * 16)
            if tag == DT_NULL:
                break
            dt.setdefault(tag, value)
        if DT_RELA not in dt or DT_RELASZ not in dt or DT_RELAENT not in dt:
            raise ElfError("dynamic section is missing DT_RELA metadata")
        if dt[DT_RELAENT] != 24:
            raise ElfError("DT_RELAENT is not 24")
        if dt[DT_RELASZ] != rela["size"]:
            raise ElfError("DT_RELASZ does not match .rela.dyn")
        if dt.get(DT_RELACOUNT) != relative:
            raise ElfError("DT_RELACOUNT does not match RELATIVE relocations")
        if dt.get(DT_FLAGS_1, 0) & DF_1_PIE == 0:
            raise ElfError("DF_1_PIE is not set")

        print("KASLR ELF gate: PASS")
        print(f"  file={path}")
        print(f"  type=ET_DYN machine=EM_X86_64 entry=0x{e_entry:x}")
        print(f"  linked image=[0x{min_vaddr:x},0x{max_vaddr:x}) "
              f"({max_vaddr - min_vaddr} bytes)")
        print(f"  PT_DYNAMIC offset=0x{dyn['offset']:x} "
              f"vaddr=0x{dyn['vaddr']:x} size={dyn['filesz']}")
        print(f"  .rela.dyn entries={relative} all=R_X86_64_RELATIVE")
        print("  DF_1_PIE=yes PT_INTERP=no")
        return 0
    except (ElfError, struct.error) as exc:
        print(f"KASLR ELF gate: FAIL: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
