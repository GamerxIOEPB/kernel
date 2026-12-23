#!/usr/bin/env python3
"""Verify SHA-256 entries in frozen Stage 1 evidence manifests.

Each manifest has an ``Evidence hashes (SHA-256)`` section with lines of the
form ``<64-hex-sha256>  <path>``.  Paths are resolved relative to the manifest
directory.  The checker rejects malformed, duplicate, missing, or mismatched
entries and can require every file with a given prefix to be listed.

Usage:
    tools/check-evidence-hashes.py
    tools/check-evidence-hashes.py --manifest docs/evidence/stage1/m53-manifest.txt
    tools/check-evidence-hashes.py --self-test
"""

from __future__ import annotations

import argparse
import hashlib
import re
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_MANIFEST = ROOT / "docs" / "evidence" / "stage1" / "m54-manifest.txt"
HASH_RE = re.compile(r"^([0-9a-f]{64})  (.+)$")
SECTION_RE = re.compile(r"^Evidence hashes \(SHA-256\)\s*$")


class EvidenceError(Exception):
    """Malformed or mismatched evidence manifest."""


def fail(message: str) -> None:
    raise EvidenceError(message)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def parse_manifest(path: Path) -> list[tuple[str, str]]:
    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except OSError as error:
        fail(f"cannot read {path}: {error}")
    try:
        start = next(index for index, line in enumerate(lines)
                     if SECTION_RE.match(line))
    except StopIteration:
        fail(f"{path}: missing Evidence hashes (SHA-256) section")
    entries = []
    for line in lines[start + 1:]:
        if not line.strip():
            continue
        if line.startswith("---") or line.startswith("=="):
            continue
        match = HASH_RE.match(line)
        if not match:
            fail(f"{path}: malformed hash line: {line!r}")
        entries.append((match.group(1), match.group(2).strip()))
    if not entries:
        fail(f"{path}: no evidence hash entries")
    return entries


def verify(manifest: Path, require_prefix: str | None = None) -> int:
    entries = parse_manifest(manifest)
    base = manifest.parent
    seen = set()
    errors = []
    for digest, name in entries:
        if name in seen:
            errors.append(f"duplicate hash entry: {name}")
            continue
        seen.add(name)
        target = (base / name).resolve()
        if not target.is_file():
            errors.append(f"missing evidence file: {name}")
            continue
        actual = sha256(target)
        if actual != digest:
            errors.append(
                f"hash mismatch for {name}: manifest {digest} actual {actual}")
    if require_prefix:
        for candidate in sorted(base.glob(require_prefix + "*")):
            if candidate.name == manifest.name:
                continue
            if candidate.name not in seen:
                errors.append(
                    f"evidence file not listed in manifest: {candidate.name}")
    if errors:
        for error in errors:
            print(f"check-evidence-hashes: error: {error}", file=sys.stderr)
        return 1
    print(f"check-evidence-hashes: PASS manifest={manifest.name} "
          f"entries={len(entries)}")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        base = Path(directory)
        evidence = base / "sample.txt"
        evidence.write_text("evidence\n", encoding="utf-8")
        digest = hashlib.sha256(evidence.read_bytes()).hexdigest()
        manifest = base / "m54-manifest.txt"
        manifest.write_text(
            "M54 manifest\n\nEvidence hashes (SHA-256)\n"
            f"-------------------------\n{digest}  sample.txt\n",
            encoding="utf-8")
        if verify(manifest, "m54-") != 0:
            raise AssertionError("valid manifest failed")
        evidence.write_text("tampered\n", encoding="utf-8")
        if verify(manifest) == 0:
            raise AssertionError("tampered file did not fail")
        evidence.write_text("evidence\n", encoding="utf-8")
        manifest.write_text(
            "M54 manifest\n\nEvidence hashes (SHA-256)\n"
            f"{digest}  sample.txt\n{digest}  sample.txt\n",
            encoding="utf-8")
        if verify(manifest) == 0:
            raise AssertionError("duplicate entry did not fail")
        manifest.write_text("no hashes here\n", encoding="utf-8")
        try:
            verify(manifest)
        except EvidenceError:
            pass
        else:
            raise AssertionError("missing section did not fail")
    print("check-evidence-hashes: self-test PASS "
          "(valid, tamper, duplicate, missing section)")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--manifest", action="append",
                        help="manifest path (may be repeated)")
    parser.add_argument("--require-prefix",
                        help="require every matching file to be listed")
    parser.add_argument("--self-test", action="store_true",
                        help="run synthetic manifest checks")
    args = parser.parse_args(argv)
    try:
        if args.self_test:
            return self_test()
        manifests = [Path(item).resolve() for item in args.manifest] \
            if args.manifest else [DEFAULT_MANIFEST]
        for manifest in manifests:
            code = verify(manifest, args.require_prefix)
            if code != 0:
                return code
        return 0
    except EvidenceError as error:
        print(f"check-evidence-hashes: error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
