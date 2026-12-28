#!/usr/bin/env python3
"""Print a portable SHA-256 or BLAKE2b-512 digest for a file.

Usage: file-hash.py <sha256|blake2b-512> <file>

Standard-library-only replacement for sha256sum/b2sum in build scripts.
"""

import hashlib
import sys


def open_digest(algorithm):
    name = algorithm.lower().replace("_", "-")
    if name in ("sha256", "sha-256"):
        return hashlib.sha256()
    if name in ("blake2b-512", "blake2b512", "b2sum", "b2", "b2-512"):
        return hashlib.blake2b(digest_size=64)
    raise ValueError(f"unsupported hash algorithm: {algorithm}")


def hash_file(algorithm, path):
    digest = open_digest(algorithm)
    with open(path, "rb") as handle:
        while True:
            chunk = handle.read(1024 * 1024)
            if not chunk:
                break
            digest.update(chunk)
    return digest.hexdigest()


def main(argv):
    if len(argv) != 3:
        print("usage: file-hash.py <sha256|blake2b-512> <file>", file=sys.stderr)
        return 2
    try:
        print(hash_file(argv[1], argv[2]))
    except (OSError, ValueError) as error:
        print(f"file-hash: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
