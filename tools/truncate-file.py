#!/usr/bin/env python3
"""Create or resize a file to a given size without requiring host truncate.

Usage: truncate-file.py <file> <size>

Size accepts K/M/G/T suffixes (binary multiples), optionally followed by B
or iB. Fractions such as 1.5M are accepted.
"""

import os
import sys

UNITS = {
    "": 1,
    "b": 1,
    "k": 1024,
    "kb": 1024,
    "kib": 1024,
    "m": 1024 ** 2,
    "mb": 1024 ** 2,
    "mib": 1024 ** 2,
    "g": 1024 ** 3,
    "gb": 1024 ** 3,
    "gib": 1024 ** 3,
    "t": 1024 ** 4,
    "tb": 1024 ** 4,
    "tib": 1024 ** 4,
}


def parse_size(text):
    value = text.strip()
    if not value:
        raise ValueError("empty size")
    number = []
    suffix = []
    seen_suffix = False
    for char in value:
        if char.isdigit() or char == ".":
            if seen_suffix:
                raise ValueError(f"invalid size: {text}")
            number.append(char)
        else:
            seen_suffix = True
            suffix.append(char)
    if not number:
        raise ValueError(f"invalid size: {text}")
    multiplier = UNITS.get("".join(suffix).lower())
    if multiplier is None:
        raise ValueError(f"unknown size suffix: {text}")
    size = float("".join(number)) * multiplier
    if size < 0 or size != int(size):
        raise ValueError(f"size must be a whole number of bytes: {text}")
    return int(size)


def main(argv):
    if len(argv) != 3:
        print("usage: truncate-file.py <file> <size>", file=sys.stderr)
        return 2
    path = argv[1]
    try:
        size = parse_size(argv[2])
        parent = os.path.dirname(os.path.abspath(path))
        if parent:
            os.makedirs(parent, exist_ok=True)
        with open(path, "a+b") as handle:
            handle.truncate(size)
    except (OSError, ValueError) as error:
        print(f"truncate-file: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
