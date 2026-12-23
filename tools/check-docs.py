#!/usr/bin/env python3
"""Check current documentation for broken local links and stale structure.

The checker scans the active documentation set (root status/readme, top-level
docs, the stage-1 evidence README, and current milestone fragments), ignores
fenced code blocks and external URLs, and verifies that every relative
Markdown link target exists.  It also rejects unresolved merge markers and
unbalanced fenced code blocks.  Historical evidence logs are intentionally not
scanned.

Usage:
    tools/check-docs.py
    tools/check-docs.py --self-test
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")
FENCE_RE = re.compile(r"^\s*(```|~~~)")


class DocError(Exception):
    """Documentation link or structure failure."""


def fail(message: str) -> None:
    raise DocError(message)


def default_files(root: Path) -> list[Path]:
    files = [root / "README.md", root / "KERNEL_STATUS.md"]
    files.extend(sorted((root / "docs").glob("*.md")))
    files.append(root / "docs" / "evidence" / "stage1" / "README.md")
    milestones = root / "docs" / "milestones"
    if milestones.is_dir():
        latest = sorted(
            (path for path in milestones.glob("m*") if path.is_dir()),
            key=lambda path: int(path.name[1:]) if path.name[1:].isdigit() else -1,
        )
        if latest:
            files.extend(sorted(latest[-1].glob("*.md")))
    return [path for path in files if path.is_file()]


def check_file(path: Path) -> list[str]:
    text = path.read_text(encoding="utf-8")
    errors = []
    if "<<<<<<<" in text or ">>>>>>>" in text:
        errors.append(f"{path}: unresolved merge marker")
    fence = None
    in_fence = False
    for number, line in enumerate(text.splitlines(), start=1):
        match = FENCE_RE.match(line)
        if match:
            marker = match.group(1)
            if not in_fence:
                in_fence = True
                fence = marker
            elif marker == fence:
                in_fence = False
                fence = None
            continue
        if in_fence:
            continue
        for target in LINK_RE.findall(line):
            target = target.strip()
            if target.startswith("<") and target.endswith(">"):
                target = target[1:-1]
            if not target or target.startswith("#"):
                continue
            if re.match(r"^[A-Za-z][A-Za-z0-9+.-]*:", target):
                continue
            target = target.split("#", 1)[0].split("?", 1)[0]
            if not target:
                continue
            resolved = (path.parent / target).resolve()
            if not resolved.exists():
                errors.append(
                    f"{path}:{number}: broken local link {target!r}")
    if in_fence:
        errors.append(f"{path}: unclosed fenced code block")
    return errors


def check_files(files: list[Path]) -> int:
    errors = []
    for path in files:
        errors.extend(check_file(path))
    if errors:
        for error in errors:
            print(f"check-docs: error: {error}", file=sys.stderr)
        return 1
    print(f"check-docs: PASS files={len(files)}")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "docs").mkdir()
        (root / "docs" / "target.md").write_text("# Target\n", encoding="utf-8")
        good = root / "README.md"
        good.write_text(
            "# Good\n\nSee [target](docs/target.md#section) and "
            "[web](https://example.invalid/x).\n\n```markdown\n"
            "[ignored](missing.md)\n```\n",
            encoding="utf-8")
        if check_file(good):
            raise AssertionError("valid document reported an error")
        bad = root / "bad.md"
        bad.write_text("See [missing](docs/missing.md).\n", encoding="utf-8")
        if not any("broken local link" in error for error in check_file(bad)):
            raise AssertionError("broken link was not detected")
        bad.write_text("```\nunclosed\n", encoding="utf-8")
        if not any("unclosed" in error for error in check_file(bad)):
            raise AssertionError("unclosed fence was not detected")
        bad.write_text("<<<<<<< HEAD\n", encoding="utf-8")
        if not any("merge marker" in error for error in check_file(bad)):
            raise AssertionError("merge marker was not detected")
    print("check-docs: self-test PASS (valid, broken link, fence, merge marker)")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--self-test", action="store_true",
                        help="run synthetic link checks")
    parser.add_argument("files", nargs="*", help="override the default file set")
    args = parser.parse_args(argv)
    try:
        if args.self_test:
            return self_test()
        files = [Path(item).resolve() for item in args.files] \
            if args.files else default_files(ROOT)
        if not files:
            fail("no documentation files found")
        return check_files(files)
    except DocError as error:
        print(f"check-docs: error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
