#!/usr/bin/env python3
"""Create the M47 initramfs exec fixtures from one built user ELF.

Usage: make-exec-fixtures.py <exectest.elf> <bin-dir> <mnt-dir>

The script intentionally uses only the Python standard library so the build
does not depend on a host ELF tool. The source ELF is copied for every good
fixture, then one fixture gets its first PT_LOAD flags patched to W|X so the
kernel's ELF validator has a deterministic bad-image input. No fixture is a
Limine module; all of them live inside the initramfs archive.
"""

import os
import struct
import sys

ELF_HEADER_SIZE = 64
PROGRAM_HEADER_SIZE = 56
PT_LOAD = 1
PF_W = 2
PF_X = 1


def fail(message):
    print(f"make-exec-fixtures: {message}", file=sys.stderr)
    return 1


def write_file(path, data, mode):
    with open(path, "wb") as stream:
        stream.write(data)
    os.chmod(path, mode)


def patch_wx(elf):
    if len(elf) < ELF_HEADER_SIZE or elf[:4] != b"\x7fELF":
        raise ValueError("source is not an ELF image")
    if elf[4] != 2 or elf[5] != 1:
        raise ValueError("source is not a little-endian ELF64 image")
    e_phoff = struct.unpack_from("<Q", elf, 32)[0]
    e_phentsize = struct.unpack_from("<H", elf, 54)[0]
    e_phnum = struct.unpack_from("<H", elf, 56)[0]
    if e_phentsize != PROGRAM_HEADER_SIZE:
        raise ValueError("unexpected program-header size")
    for index in range(e_phnum):
        offset = e_phoff + index * e_phentsize
        if offset + PROGRAM_HEADER_SIZE > len(elf):
            raise ValueError("program-header table is truncated")
        p_type = struct.unpack_from("<I", elf, offset)[0]
        if p_type != PT_LOAD:
            continue
        flags = struct.unpack_from("<I", elf, offset + 4)[0]
        flags |= PF_W | PF_X
        patched = bytearray(elf)
        struct.pack_into("<I", patched, offset + 4, flags)
        return bytes(patched)
    raise ValueError("source has no PT_LOAD segment")


def main():
    if len(sys.argv) != 4:
        print("usage: make-exec-fixtures.py <exectest.elf> <bin-dir> <mnt-dir>",
              file=sys.stderr)
        return 2
    source_path, bin_dir, mnt_dir = sys.argv[1:]
    try:
        with open(source_path, "rb") as stream:
            elf = stream.read()
        wx = patch_wx(elf)
    except (OSError, ValueError) as error:
        return fail(str(error))

    os.makedirs(bin_dir, exist_ok=True)
    os.makedirs(mnt_dir, exist_ok=True)
    write_file(os.path.join(bin_dir, "exectest"), elf, 0o755)
    write_file(os.path.join(bin_dir, "exectarget"), elf, 0o755)
    write_file(os.path.join(bin_dir, "execmutable"), elf, 0o755)
    write_file(os.path.join(bin_dir, "execnoexec"), elf, 0o644)
    write_file(os.path.join(bin_dir, "execbad"),
               b"this is not an ELF64 image\n", 0o755)
    write_file(os.path.join(bin_dir, "execwx"), wx, 0o755)
    write_file(os.path.join(mnt_dir, "exectarget"), elf, 0o755)
    print(f"built M47 exec fixtures in {bin_dir} and {mnt_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
