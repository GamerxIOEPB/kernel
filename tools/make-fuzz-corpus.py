#!/usr/bin/env python3
"""Build the deterministic M53 seed corpus.

The corpus is a versioned little-endian container shared with the kernel and
the initramfs fuzz driver.  It is intentionally small: the seeds exercise the
same validators used by syscalls and parsers, and the driver grows the corpus
with mutations retained by coverage feedback.

Usage:
    tools/make-fuzz-corpus.py --seed 0x4d353346555a5a31 --output corpus.bin
    tools/make-fuzz-corpus.py --hang-probe --output hang.bin
"""

from __future__ import annotations

import argparse
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable


CORPUS_MAGIC = 0x4633354D  # "M53F"
CORPUS_VERSION = 1
HEADER_SIZE = 56
ENTRY_SIZE = 8
MAX_BYTES = 256 * 1024
MAX_ENTRIES = 256
MAX_INPUT = 512
SYSCALL_OP_SIZE = 56
FNV64_OFFSET = 0xCBF29CE484222325
FNV64_PRIME = 0x100000001B3
CHECKSUM_OFFSET = 44
U64_MASK = (1 << 64) - 1

ENTRY_SYSCALL = 0
ENTRY_PATH = 1
ENTRY_NET = 2
ENTRY_ELF = 3
ENTRY_CPIO = 4
ENTRY_KFS = 5
ENTRY_BOUNDARY = 6
ENTRY_HANG = 7

EXPECT_ACCEPT = 0x0001
EXPECT_REJECT = 0x0002
NET_FRAME = 0x0010
NET_SOCKADDR = 0x0020
EXEC_SAFE = 0x0040

CORPUS_FLAG_TRACE_ALL = 0x00000001
CORPUS_FLAG_WATCHDOG_PROBE = 0x00000002
CORPUS_FLAG_SKIP_SEED_REPLAY = 0x00000004

ARG_POINTER = 1 << 63

SYS_EXIT = 2
SYS_GETPID = 3
SYS_YIELD = 4
SYS_GETTID = 5
SYS_MMAP = 6
SYS_MUNMAP = 7
SYS_WRITE = 1
SYS_READ = 12
SYS_OPEN = 15
SYS_STAT = 23
SYS_SOCKET = 29
SYS_CONNECT = 31
SYS_SEND = 36

PROT_READ = 0x1
PROT_WRITE = 0x2
MAP_PRIVATE = 0x02
MAP_ANONYMOUS = 0x20
STDOUT_FILENO = 1

AF_INET = 2
AF_INET6 = 10
SOCK_DGRAM = 2

LOOPBACK_MAC = bytes.fromhex("020000000001")


def fnv64(data: bytes, skip: range | None = None) -> int:
    value = FNV64_OFFSET
    for index, byte in enumerate(data):
        if skip is not None and index in skip:
            continue
        value ^= byte
        value = (value * FNV64_PRIME) & U64_MASK
    return value


def fnv32(data: bytes) -> int:
    value = 2166136261
    for byte in data:
        value ^= byte
        value = (value * 16777619) & 0xFFFFFFFF
    return value


@dataclass
class Entry:
    kind: int
    data: bytes
    flags: int = 0

    def __post_init__(self) -> None:
        if len(self.data) > MAX_INPUT:
            raise ValueError(f"entry of {len(self.data)} bytes exceeds {MAX_INPUT}")
        if self.kind < 0 or self.kind > ENTRY_HANG:
            raise ValueError(f"invalid entry kind {self.kind}")


@dataclass
class Corpus:
    entries: list[Entry] = field(default_factory=list)
    seed: int = 0x4D353346555A5A31
    flags: int = CORPUS_FLAG_TRACE_ALL
    max_inputs: int = 64
    max_mutations: int = 4
    max_input_size: int = MAX_INPUT

    def add(self, kind: int, data: bytes, flags: int = 0) -> None:
        self.entries.append(Entry(kind, data, flags))

    def encode(self) -> bytes:
        if not self.entries:
            raise ValueError("corpus needs at least one entry")
        if len(self.entries) > MAX_ENTRIES:
            raise ValueError("too many corpus entries")
        body = bytearray()
        for entry in self.entries:
            body += struct.pack("<HHI", entry.kind, entry.flags, len(entry.data))
            body += entry.data
        total = HEADER_SIZE + len(body)
        if total > MAX_BYTES:
            raise ValueError("corpus exceeds the byte bound")
        header = struct.pack(
            "<IHHIIQIIIIII8x",
            CORPUS_MAGIC,
            CORPUS_VERSION,
            HEADER_SIZE,
            len(self.entries),
            self.flags,
            self.seed,
            self.max_inputs,
            self.max_mutations,
            self.max_input_size,
            0,
            total,
            0,
        )
        if len(header) != HEADER_SIZE:
            raise AssertionError("corpus header size mismatch")
        data = bytearray(header + body)
        checksum = fnv64(bytes(data), range(CHECKSUM_OFFSET, CHECKSUM_OFFSET + 4))
        struct.pack_into("<I", data, CHECKSUM_OFFSET, checksum & 0xFFFFFFFF)
        return bytes(data)


def decode(data: bytes) -> Corpus:
    """Parse a corpus container (used by the host runner for validation)."""
    if len(data) < HEADER_SIZE or len(data) > MAX_BYTES:
        raise ValueError("corpus size is outside the bound")
    (
        magic,
        version,
        header_size,
        entry_count,
        flags,
        seed,
        max_inputs,
        max_mutations,
        max_input_size,
        _reserved0,
        total_size,
        checksum,
    ) = struct.unpack_from("<IHHIIQIIIIII", data)
    if magic != CORPUS_MAGIC:
        raise ValueError("corpus magic is invalid")
    if version != CORPUS_VERSION or header_size != HEADER_SIZE:
        raise ValueError("corpus version is unsupported")
    if total_size != len(data):
        raise ValueError("corpus length does not match the header")
    if not 0 < entry_count <= MAX_ENTRIES:
        raise ValueError("corpus entry count is outside the bound")
    if not 0 < max_inputs <= 100000 or not 0 < max_mutations <= 32:
        raise ValueError("corpus limits are outside the bound")
    if not 0 < max_input_size <= MAX_INPUT:
        raise ValueError("corpus input limit is outside the bound")
    expected = fnv64(data, range(CHECKSUM_OFFSET, CHECKSUM_OFFSET + 4))
    if (expected & 0xFFFFFFFF) != checksum:
        raise ValueError("corpus checksum does not match")
    offset = HEADER_SIZE
    entries: list[Entry] = []
    for _ in range(entry_count):
        if offset + ENTRY_SIZE > len(data):
            raise ValueError("corpus entry table is truncated")
        kind, entry_flags, length = struct.unpack_from("<HHI", data, offset)
        offset += ENTRY_SIZE
        if kind > ENTRY_HANG:
            raise ValueError("corpus entry kind is unsupported")
        if length > max_input_size or offset + length > len(data):
            raise ValueError("corpus entry length is outside the bound")
        entries.append(Entry(kind, data[offset : offset + length], entry_flags))
        offset += length
    if offset != len(data):
        raise ValueError("corpus has trailing bytes")
    return Corpus(entries, seed, flags, max_inputs, max_mutations, max_input_size)


def syscall_op(number: int, args: Iterable[int] = (), argc: int | None = None) -> bytes:
    supplied = list(args)
    values = [value & U64_MASK for value in supplied[:6]]
    values += [0] * (6 - len(values))
    if argc is None:
        argc = len(supplied)
    return struct.pack("<HHI6Q", number, 0, argc, *values)


def ipv4_checksum(data: bytes) -> int:
    total = 0
    for index in range(0, len(data) - 1, 2):
        total += data[index] << 8
        total += data[index + 1]
    while total >> 16:
        total = (total & 0xFFFF) + (total >> 16)
    return (~total) & 0xFFFF


def ipv4_frame(valid: bool) -> bytes:
    ethernet = LOOPBACK_MAC + LOOPBACK_MAC + struct.pack(">H", 0x0800)
    header = bytearray(20)
    header[0] = 0x45
    struct.pack_into(">H", header, 2, 20)
    header[8] = 64
    header[9] = 253
    struct.pack_into(">I", header, 12, 0x7F000001)
    struct.pack_into(">I", header, 16, 0x7F000001)
    checksum = ipv4_checksum(bytes(header))
    if not valid:
        checksum ^= 0xFFFF
    struct.pack_into(">H", header, 10, checksum)
    return ethernet + bytes(header)


def sockaddr(family: int, port: int, address: bytes) -> bytes:
    payload = bytearray(32)
    struct.pack_into("<H", payload, 0, family)
    struct.pack_into(">H", payload, 2, port)
    payload[4 : 4 + len(address)] = address
    return bytes(payload)


def minimal_elf() -> bytes:
    # One ET_EXEC PT_LOAD R|X segment with the entry inside it.
    total = 64 + 56 + 32
    ident = bytearray(16)
    ident[0:4] = b"\x7fELF"
    ident[4] = 2  # ELFCLASS64
    ident[5] = 1  # ELFDATA2LSB
    ident[6] = 1  # EV_CURRENT
    header = struct.pack(
        "<16sHHIQQQIHHHHHH",
        bytes(ident),
        2,  # ET_EXEC
        62,  # EM_X86_64
        1,
        0x400078,
        64,
        0,
        0,
        64,
        56,
        1,
        0,
        0,
        0,
    )
    program = struct.pack(
        "<IIQQQQQQ",
        1,  # PT_LOAD
        5,  # PF_R | PF_X
        0,
        0x400000,
        0x400000,
        total,
        total,
        0x1000,
    )
    return header + program + b"\x90" * 32


def cpio_archive() -> bytes:
    def header(name: bytes, mode: int, data: bytes) -> bytes:
        fields = [
            1,  # ino
            mode,
            0,
            0,
            1,
            0,
            len(data),
            0,
            0,
            0,
            0,
            len(name),
            0,
        ]
        text = "070701" + "".join(f"{value:08x}" for value in fields)
        if len(text) != 110:
            raise AssertionError("cpio header size mismatch")
        block = bytearray(text.encode("ascii") + name)
        while len(block) % 4:
            block.append(0)
        block += data
        while len(block) % 4:
            block.append(0)
        return bytes(block)

    return (
        header(b"hello\0", 0o100644, b"m53")
        + header(b"TRAILER!!!\0", 0, b"")
    )


def kfs_superblock(valid: bool = True) -> bytes:
    block = bytearray(136)
    block[0:6] = b"KFS1M7"
    struct.pack_into("<I", block, 8, 1)  # version
    struct.pack_into("<I", block, 12, 4096)  # block_size
    struct.pack_into("<I", block, 16, 256)  # total_blocks
    struct.pack_into("<I", block, 20, 44)  # data_start
    struct.pack_into("<I", block, 24, 256)  # inode_count
    struct.pack_into("<I", block, 28, 4)  # inode_table_block
    struct.pack_into("<I", block, 32, 2)  # block_bitmap_block
    struct.pack_into("<I", block, 36, 3)  # inode_bitmap_block
    struct.pack_into("<I", block, 40, 12)  # journal_start
    struct.pack_into("<I", block, 44, 32)  # journal_blocks
    struct.pack_into("<I", block, 48, 1)  # root_inode
    struct.pack_into("<Q", block, 56, 1)  # generation
    struct.pack_into("<I", block, 64, 0)  # flags
    struct.pack_into("<I", block, 68, 0)  # checksum
    struct.pack_into("<I", block, 68, fnv32(bytes(block)))
    if not valid:
        block[68] ^= 0x01
    return bytes(block)


BOUNDARY_VALUES = [
    0,
    1,
    2,
    8,
    0x1000 - 1,
    0x1000,
    0x1000 + 1,
    0x7FFFFFFF,
    0x80000000,
    0xFFFFFFFF,
    0x1_0000_0000,
    0x7FFF_FFFF_FFFF_FFFF,
    0x8000_0000_0000_0000,
    0xFFFF_FFFF_FFFF_FFFF,
    0xDEAD_0000,
    0x0000_5A5A_0000_0000,
]


def seed_corpus(seed: int, max_inputs: int = 64, max_mutations: int = 4) -> Corpus:
    corpus = Corpus(seed=seed, max_inputs=max_inputs, max_mutations=max_mutations)

    valid_calls = b"".join(
        [
            syscall_op(SYS_GETPID),
            syscall_op(SYS_GETTID),
            syscall_op(SYS_YIELD),
            syscall_op(SYS_WRITE, [STDOUT_FILENO, ARG_POINTER, 16]),
            syscall_op(
                SYS_MMAP,
                [0, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0],
            ),
            syscall_op(SYS_MMAP, [0, 0, 0, 0, -1, 0]),
            syscall_op(SYS_STAT, [ARG_POINTER]),
            syscall_op(SYS_READ, [-1, ARG_POINTER, 8]),
        ]
    )
    corpus.add(ENTRY_SYSCALL, valid_calls, EXPECT_ACCEPT)

    invalid_calls = b"".join(
        [
            syscall_op(0, [0, 0, 0, 0, 0, 0]),
            syscall_op(0xFFFF, [0xFFFF_FFFF_FFFF_FFFF] * 6),
            syscall_op(SYS_WRITE, [STDOUT_FILENO, 0xDEAD_0000, 0xFFFF_FFFF_FFFF_FFFF]),
            syscall_op(SYS_OPEN, [0xDEAD_0000, 0, 0]),
            syscall_op(SYS_MMAP, [0, 0xFFFF_FFFF_FFFF_FFFF, 0, 0, -1, 0]),
            syscall_op(SYS_SOCKET, [0xFFFF_FFFF, 0xFFFF_FFFF, 0xFFFF_FFFF]),
            syscall_op(SYS_CONNECT, [-1, 0xDEAD_0000, 0xFFFF_FFFF]),
            syscall_op(SYS_SEND, [-1, 0xDEAD_0000, 0xFFFF_FFFF, 0]),
        ]
    )
    corpus.add(ENTRY_SYSCALL, invalid_calls, EXPECT_REJECT)

    corpus.add(ENTRY_PATH, b"/etc/motd\0", EXPECT_ACCEPT)
    corpus.add(ENTRY_PATH, b"/bin/fuzz\0", EXPECT_ACCEPT)
    corpus.add(ENTRY_PATH, b"/m53/does-not-exist\0", EXPECT_REJECT)
    corpus.add(ENTRY_PATH, b"\0", EXPECT_REJECT)

    corpus.add(ENTRY_NET, ipv4_frame(valid=True), NET_FRAME | EXPECT_ACCEPT)
    corpus.add(ENTRY_NET, ipv4_frame(valid=False), NET_FRAME | EXPECT_REJECT)
    corpus.add(
        ENTRY_NET,
        sockaddr(AF_INET, 39002, bytes([127, 0, 0, 1])),
        NET_SOCKADDR,
    )
    corpus.add(
        ENTRY_NET,
        sockaddr(AF_INET6, 39002, bytes(range(16))),
        NET_SOCKADDR,
    )
    corpus.add(ENTRY_NET, sockaddr(0xFFFF, 0, b""), NET_SOCKADDR)

    elf = minimal_elf()
    corpus.add(ENTRY_ELF, elf, EXPECT_ACCEPT)
    broken_elf = bytearray(elf)
    broken_elf[0] = 0
    corpus.add(ENTRY_ELF, bytes(broken_elf), EXPECT_REJECT)
    corpus.add(ENTRY_ELF, elf[:16], EXPECT_REJECT)

    cpio = cpio_archive()
    corpus.add(ENTRY_CPIO, cpio, EXPECT_ACCEPT)
    broken_cpio = bytearray(cpio)
    broken_cpio[0] = ord("X")
    corpus.add(ENTRY_CPIO, bytes(broken_cpio), EXPECT_REJECT)

    kfs = kfs_superblock(valid=True)
    corpus.add(ENTRY_KFS, kfs, EXPECT_ACCEPT)
    corpus.add(ENTRY_KFS, kfs_superblock(valid=False), EXPECT_REJECT)

    corpus.add(
        ENTRY_BOUNDARY,
        b"".join(struct.pack("<Q", value) for value in BOUNDARY_VALUES),
    )
    return corpus


def hang_corpus(seed: int) -> Corpus:
    corpus = Corpus(seed=seed, flags=CORPUS_FLAG_WATCHDOG_PROBE,
                    max_inputs=1, max_mutations=1)
    corpus.add(ENTRY_SYSCALL, syscall_op(SYS_GETPID))
    corpus.add(ENTRY_HANG, b"watchdog-probe\0")
    return corpus


def write_corpus(corpus: Corpus, output: Path) -> bytes:
    data = corpus.encode()
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(data)
    return data


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=lambda value: int(value, 0),
                        default=0x4D353346555A5A31)
    parser.add_argument("--output", type=Path, default=Path("build/fuzz/corpus.bin"))
    parser.add_argument("--max-inputs", type=int, default=64)
    parser.add_argument("--max-mutations", type=int, default=4)
    parser.add_argument("--hang-probe", action="store_true",
                        help="emit a corpus whose HANG seed exercises the host timeout")
    parser.add_argument("--check", action="store_true",
                        help="decode the output after writing it")
    args = parser.parse_args(argv)
    corpus = (
        hang_corpus(args.seed)
        if args.hang_probe
        else seed_corpus(args.seed, args.max_inputs, args.max_mutations)
    )
    data = write_corpus(corpus, args.output)
    if args.check:
        verify = decode(data)
        if len(verify.entries) != len(corpus.entries):
            raise SystemExit("corpus round-trip lost entries")
    checksum = struct.unpack_from("<I", data, CHECKSUM_OFFSET)[0]
    print(
        f"wrote {args.output}: entries={len(corpus.entries)} "
        f"bytes={len(data)} checksum={checksum:08x} seed=0x{args.seed:016x}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
