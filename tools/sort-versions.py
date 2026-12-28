#!/usr/bin/env python3
"""Sort path/version lines with natural numeric ordering.

Portable replacement for `sort -V` on macOS and Windows. Reads lines from
standard input unless file arguments are given.
"""

import re
import sys

CHUNK_RE = re.compile(r"(\d+)")


def natural_key(line: str):
    parts = CHUNK_RE.split(line)
    key = []
    for index, part in enumerate(parts):
        if index % 2:
            key.append((1, int(part), part))
        else:
            key.append((0, 0, part))
    # Case-folded tiebreak keeps ordering stable across filesystems.
    return (key, line.lower(), line)


def main(argv):
    if len(argv) > 1:
        lines = []
        for name in argv[1:]:
            with open(name, encoding="utf-8") as handle:
                lines.extend(handle.read().splitlines())
    else:
        lines = sys.stdin.read().splitlines()
    for line in sorted(lines, key=natural_key):
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
