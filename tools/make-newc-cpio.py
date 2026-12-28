#!/usr/bin/env python3
"""Write a deterministic newc cpio archive without host cpio.

Usage: make-newc-cpio.py <staging-directory> <output.cpio>

The archive matches GNU cpio's `-H newc --reproducible` layout: entries are
globally sorted by path bytes, leading `./` is stripped, inode numbers are
assigned sequentially from zero, device numbers are zeroed, and the archive
is padded to a 512-byte boundary. Directories and regular files only.

When INITRAMFS_EXECUTABLES is set (whitespace-separated staging-relative
paths), regular file modes are normalized to 0755 for listed paths and 0644
otherwise, and directories to 0755. This preserves executable bits across
Windows/MSYS2 filesystems. Without the variable, file-system modes are kept.
"""

import os
import stat
import sys

MAGIC = b"070701"
HEADER_SIZE = 110
TRAILER_NAME = b"TRAILER!!!"
BLOCK_SIZE = 512


def align4(value):
    return (value + 3) & ~3


def pad4(value):
    return (-value) & 3


def collect_entries(root, executables):
    entries = []

    def visit(directory, prefix):
        try:
            names = os.listdir(directory)
        except OSError as error:
            raise SystemExit(f"make-newc-cpio: cannot read {directory}: {error}")
        for name in names:
            full = os.path.join(directory, name)
            rel = name if not prefix else prefix + "/" + name
            try:
                info = os.lstat(full)
            except OSError as error:
                raise SystemExit(f"make-newc-cpio: cannot stat {full}: {error}")
            mode = info.st_mode
            if stat.S_ISDIR(mode):
                entries.append((rel, full, info, True))
                visit(full, rel)
            elif stat.S_ISREG(mode):
                entries.append((rel, full, info, False))
            else:
                raise SystemExit(
                    f"make-newc-cpio: unsupported file type in staging tree: {rel}"
                )

    visit(root, "")
    entries.sort(key=lambda item: os.fsencode(item[0]))
    return entries


def entry_mode(rel, info, is_dir, executables):
    if executables is None:
        if is_dir:
            return stat.S_IFDIR | stat.S_IMODE(info.st_mode)
        return stat.S_IFREG | stat.S_IMODE(info.st_mode)
    if is_dir:
        return stat.S_IFDIR | 0o755
    return stat.S_IFREG | (0o755 if rel in executables else 0o644)


def encode_header(ino, mode, uid, gid, nlink, mtime, size, name):
    name_bytes = name.encode("utf-8", errors="surrogateescape") + b"\x00"
    fields = (
        ino,
        mode,
        uid,
        gid,
        nlink,
        int(mtime) & 0xFFFFFFFF,
        size,
        0,
        0,
        0,
        0,
        len(name_bytes),
        0,
    )
    header = MAGIC + b"".join(f"{field & 0xFFFFFFFF:08X}".encode("ascii") for field in fields)
    assert len(header) == HEADER_SIZE
    return name_bytes, header


def write_entry(handle, ino, mode, uid, gid, nlink, mtime, size, name, data):
    name_bytes, header = encode_header(
        ino, mode, uid, gid, nlink, mtime, size, name
    )
    handle.write(header)
    handle.write(name_bytes)
    handle.write(b"\x00" * pad4(HEADER_SIZE + len(name_bytes)))
    if size:
        handle.write(data)
        handle.write(b"\x00" * pad4(size))


def build_archive(root, output, executables_text):
    executables = None
    if executables_text is not None:
        executables = set(executables_text.split())
    entries = collect_entries(root, executables)

    with open(output, "wb") as handle:
        for ino, (rel, full, info, is_dir) in enumerate(entries):
            mode = entry_mode(rel, info, is_dir, executables)
            if is_dir:
                data = b""
            else:
                try:
                    with open(full, "rb") as source:
                        data = source.read()
                except OSError as error:
                    raise SystemExit(
                        f"make-newc-cpio: cannot read {full}: {error}"
                    )
            # GNU cpio --reproducible normalizes directory link counts to 2
            # and regular-file counts to 1.
            nlink = 2 if is_dir else 1
            write_entry(
                handle,
                ino,
                mode,
                info.st_uid,
                info.st_gid,
                nlink,
                info.st_mtime,
                len(data),
                rel,
                data,
            )
        # Trailer: ino=0 mode=0 uid=0 gid=0 nlink=1 mtime=0 size=0.
        write_entry(
            handle,
            0,
            0,
            0,
            0,
            1,
            0,
            0,
            TRAILER_NAME.decode("ascii"),
            b"",
        )
        position = handle.tell()
        padding = (-position) % BLOCK_SIZE
        if padding:
            handle.write(b"\x00" * padding)


def main(argv):
    if len(argv) != 3:
        print(
            "usage: make-newc-cpio.py <staging-directory> <output.cpio>",
            file=sys.stderr,
        )
        return 2
    root = argv[1]
    output = argv[2]
    if not os.path.isdir(root):
        print(
            f"make-newc-cpio: staging directory not found: {root}",
            file=sys.stderr,
        )
        return 1
    executables_text = os.environ.get("INITRAMFS_EXECUTABLES")
    parent = os.path.dirname(os.path.abspath(output))
    if parent:
        os.makedirs(parent, exist_ok=True)
    try:
        build_archive(root, output, executables_text)
    except OSError as error:
        print(f"make-newc-cpio: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
