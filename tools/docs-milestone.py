#!/usr/bin/env python3
"""Apply a milestone documentation update from a small JSON spec.

Every milestone touches the same handful of documentation locations: status
paragraphs, ABI/test counts, ownership tables, and one new section per
document.  Editing those by hand means re-reading large pages and invites
half-updated counts.  This tool keeps that work out of the model's context:
the milestone author writes the new prose once in small fragment files, lists
the exact anchors/replacements in a spec, and the tool validates every rule
before writing anything.  A spec may also contain only ``checks`` to validate
the current split documentation, as the retained M54 spec does.

Typical layout::

    docs/milestones/m54/
        spec.json
        readme-what.md
        readme-not.md
        architecture-m54.md
        testing-m54.md

Usage::

    tools/docs-milestone.py --spec docs/milestones/m54/spec.json --check
    tools/docs-milestone.py --spec docs/milestones/m54/spec.json --apply
    tools/docs-milestone.py --anchors README.md docs/status/README.md
    tools/docs-milestone.py --self-test

Spec format (JSON, UTF-8).  Every ``markdown``/``body`` key may instead be a
``markdown_file``/``body_file`` path relative to the spec directory::

    {
      "milestone": "M54",
      "replacements": [
        {"file": "README.md", "old": "exact text", "new": "new text",
         "count": 1}
      ],
      "insertions": [
        {"file": "docs/status/milestone-notes.md",
         "anchor": "## What M53 actually does",
         "position": "before", "markdown_file": "what-m54.md"}
      ],
      "sections": [
        {"file": "docs/plans/stage13.md", "heading": "## ABI progression",
         "body_file": "abi.md"}
      ],
      "checks": [
        {"file": "docs/status/README.md", "absent": "M54 remains planned"},
        {"file": "docs/status/README.md",
         "present": "| Latest milestone | M54: performance budgets and CI automation |"}
      ]
    }

Rules:

- Exact replacements must match exactly ``count`` times (default 1).
- ``regex`` replacements use Python re syntax; ``new`` may use backrefs.
- A replacement whose ``old`` text is already gone and whose ``new`` text is
  present is treated as already applied, so ``--apply`` is idempotent.
- Insertions are skipped when their first heading already exists, so the
  command is safe to run again after a partial review.
- ``sections`` replace the body between a heading and the next heading of the
  same or higher level; the heading line itself is kept.
- ``--check`` applies everything in memory and exits 1 if the tree is stale.
- ``--anchors`` prints headings with line numbers so an author can pick an
  anchor without reading a whole document.
- Nothing is written unless every required rule succeeds.

Only the Python standard library is used.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import tempfile
from pathlib import Path


class SpecError(Exception):
    """A rule could not be applied without guessing."""


def _line_heading_level(line: str) -> int:
    stripped = line.lstrip()
    if not stripped.startswith("#"):
        return 0
    return len(stripped) - len(stripped.lstrip("#"))


def _find_heading(lines: list[str], pattern: str) -> int:
    matches = [i for i, line in enumerate(lines) if line.rstrip("\n") == pattern]
    if not matches:
        raise SpecError(f"heading not found: {pattern!r}")
    if len(matches) > 1:
        raise SpecError(f"heading is ambiguous ({len(matches)} matches): {pattern!r}")
    return matches[0]


def _has_heading(text: str, heading: str) -> bool:
    return any(line.rstrip("\n") == heading for line in text.split("\n"))


def _next_heading(lines: list[str], start: int, level: int) -> int:
    for i in range(start + 1, len(lines)):
        candidate = _line_heading_level(lines[i])
        if candidate and candidate <= level:
            return i
    return len(lines)


def _normalise_block(markdown: str) -> list[str]:
    return markdown.strip("\n").split("\n")


def _read_block(rule: dict, key: str, spec_dir: Path) -> str:
    inline = rule.get(key)
    filename = rule.get(f"{key}_file")
    if inline is not None and filename is not None:
        raise SpecError(f"use either {key!r} or {key + '_file'!r}, not both")
    if filename is not None:
        path = spec_dir / filename
        try:
            return path.read_text(encoding="utf-8")
        except FileNotFoundError:
            raise SpecError(f"fragment not found: {path}") from None
    if inline is not None:
        return inline
    raise SpecError(f"missing {key!r} or {key + '_file'!r} in rule for {rule.get('file')!r}")


def _insert_block(lines: list[str], index: int, block: list[str]) -> None:
    """Insert block at index, keeping exactly one blank line on each side."""
    prefix: list[str] = []
    suffix: list[str] = []
    if index > 0 and lines[index - 1].strip() != "":
        prefix = [""]
    if index < len(lines) and lines[index].strip() != "":
        suffix = [""]
    lines[index:index] = prefix + block + suffix


def _apply_insertion(text: str, rule: dict, spec_dir: Path) -> str:
    markdown = _read_block(rule, "markdown", spec_dir)
    block = _normalise_block(markdown)
    if not block or not block[0].startswith("#"):
        raise SpecError(f"{rule['file']}: insertion must start with a heading")
    idempotent = rule.get("idempotent_heading", block[0])
    if idempotent and _has_heading(text, idempotent):
        return text

    lines = text.split("\n")
    anchor = rule["anchor"]
    position = rule.get("position", "before")
    if position not in ("before", "after_section"):
        raise SpecError(f"invalid insertion position: {position!r}")

    index = _find_heading(lines, anchor)
    if position == "after_section":
        index = _next_heading(lines, index, _line_heading_level(lines[index]))
    _insert_block(lines, index, block)
    return "\n".join(lines)


def _apply_section(text: str, rule: dict, spec_dir: Path) -> str:
    lines = text.split("\n")
    index = _find_heading(lines, rule["heading"])
    level = _line_heading_level(lines[index])
    end = _next_heading(lines, index, level)
    body = _normalise_block(_read_block(rule, "body", spec_dir))
    replacement = [lines[index], ""] + body + [""]
    return "\n".join(lines[:index] + replacement + lines[end:])


def _count_matches(text: str, rule: dict) -> int:
    if "regex" in rule:
        return len(re.findall(rule["regex"], text, re.MULTILINE))
    return text.count(rule["old"])


def _apply_replacement(text: str, rule: dict) -> str:
    expected = int(rule.get("count", 1))
    actual = _count_matches(text, rule)
    if actual != expected:
        new = rule.get("new")
        if actual == 0 and new is not None and text.count(new) > 0:
            return text
        raise SpecError(
            f"{rule['file']}: expected {expected} match(es), found {actual}: "
            f"{(rule.get('old') or rule.get('regex'))!r}"
        )
    if "regex" in rule:
        return re.sub(rule["regex"], rule["new"], text, count=expected,
                      flags=re.MULTILINE)
    return text.replace(rule["old"], rule["new"], expected)


def _load_spec(path: Path) -> dict:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        raise SpecError(f"spec not found: {path}") from None
    except json.JSONDecodeError as exc:
        raise SpecError(f"invalid JSON in {path}: {exc}") from None


def _apply_spec(root: Path, spec: dict, spec_dir: Path) -> dict[str, str]:
    files: dict[str, str] = {}

    def current(name: str) -> str:
        if name not in files:
            files[name] = (root / name).read_text(encoding="utf-8")
        return files[name]

    for rule in spec.get("replacements", []):
        files[rule["file"]] = _apply_replacement(current(rule["file"]), rule)
    for rule in spec.get("insertions", []):
        files[rule["file"]] = _apply_insertion(current(rule["file"]), rule,
                                               spec_dir)
    for rule in spec.get("sections", []):
        files[rule["file"]] = _apply_section(current(rule["file"]), rule,
                                             spec_dir)

    for rule in spec.get("checks", []):
        text = current(rule["file"])
        if "present" in rule and rule["present"] not in text:
            raise SpecError(
                f"{rule['file']}: required text is missing: {rule['present']!r}"
            )
        if "absent" in rule and rule["absent"] in text:
            raise SpecError(
                f"{rule['file']}: stale text is still present: {rule['absent']!r}"
            )
    return files


def _list_anchors(paths: list[Path]) -> int:
    for path in paths:
        try:
            text = path.read_text(encoding="utf-8")
        except FileNotFoundError:
            print(f"docs-milestone: missing file: {path}", file=sys.stderr)
            return 1
        for number, line in enumerate(text.split("\n"), start=1):
            if _line_heading_level(line):
                print(f"{path}:{number}: {line.rstrip()}")
    return 0


def _run_self_test() -> int:
    sample = (
        "# Title M48\n\n"
        "M47 and M48 are complete; M49–M54 remain planned.\n\n"
        "## What M48 actually does\n\nold body\n\n"
        "## ABI\n\n| 82 |\n"
    )
    spec = {
        "milestone": "M49",
        "replacements": [
            {"file": "README.md", "old": "M47 and M48 are complete",
             "new": "M47, M48, and M49 are complete", "count": 1},
            {"file": "README.md", "old": "M49–M54 remain planned",
             "new": "M50–M54 remain planned", "count": 1},
        ],
        "insertions": [
            {"file": "README.md", "anchor": "## What M48 actually does",
             "position": "before", "markdown_file": "what.md"},
        ],
        "sections": [
            {"file": "README.md", "heading": "## ABI", "body_file": "abi.md"},
        ],
        "checks": [
            {"file": "README.md", "present": "## What M49 actually does"},
            {"file": "README.md", "absent": "M49–M54 remain planned"},
        ],
    }
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "README.md").write_text(sample, encoding="utf-8")
        (root / "what.md").write_text("## What M49 actually does\n\nnew body\n",
                                      encoding="utf-8")
        (root / "abi.md").write_text("| 85 |\n", encoding="utf-8")
        (root / "spec.json").write_text(json.dumps(spec), encoding="utf-8")
        parsed = _load_spec(root / "spec.json")
        first = _apply_spec(root, parsed, root)
        for name, text in first.items():
            (root / name).write_text(text, encoding="utf-8")
        second = _apply_spec(root, parsed, root)
        if second != first:
            raise SpecError("self-test: second application changed the document")
        final = (root / "README.md").read_text(encoding="utf-8")
        for expected in ("## What M49 actually does", "| 85 |",
                         "M50–M54 remain planned"):
            if expected not in final:
                raise SpecError(f"self-test: missing {expected!r}")
        if final.count("## What M49 actually does") != 1:
            raise SpecError("self-test: insertion was not idempotent")
    print("docs-milestone: self-test PASS")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--spec", type=Path, help="milestone JSON spec")
    parser.add_argument("--root", type=Path,
                        default=Path(__file__).resolve().parent.parent,
                        help="repository root (default: parent of tools/)")
    parser.add_argument("--anchors", nargs="+", type=Path, metavar="FILE",
                        help="print headings with line numbers and exit")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--apply", action="store_true", help="write the changes")
    mode.add_argument("--check", action="store_true",
                      help="validate and fail if the tree is stale")
    mode.add_argument("--self-test", action="store_true",
                      help="exercise the tool on a temporary fixture")
    args = parser.parse_args(argv)

    if args.anchors:
        return _list_anchors(args.anchors)
    if args.self_test:
        try:
            return _run_self_test()
        except SpecError as exc:
            print(f"docs-milestone: self-test FAIL: {exc}", file=sys.stderr)
            return 1

    if args.spec is None:
        parser.error("--spec is required unless --self-test or --anchors is used")

    try:
        spec = _load_spec(args.spec)
        files = _apply_spec(args.root, spec, args.spec.resolve().parent)
    except SpecError as exc:
        print(f"docs-milestone: {exc}", file=sys.stderr)
        return 1

    changed = []
    for name, text in sorted(files.items()):
        path = args.root / name
        current = path.read_text(encoding="utf-8")
        if current != text:
            changed.append(name)

    if not changed:
        print("docs-milestone: already up to date")
        return 0
    if args.check or not args.apply:
        print("docs-milestone: would update " + ", ".join(changed))
        return 1 if args.check else 0

    for name in changed:
        (args.root / name).write_text(files[name], encoding="utf-8")
    print("docs-milestone: updated " + ", ".join(changed))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
