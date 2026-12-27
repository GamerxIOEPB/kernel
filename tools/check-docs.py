#!/usr/bin/env python3
"""Check active documentation for broken links, anchors, and structure.

The checker scans the root README, every Markdown file under docs/ except
frozen evidence records (the Stage 1 evidence README remains active), and the
milestone documentation fragments. It ignores fenced code blocks when scanning
links and headings, verifies relative links and GitHub-style heading anchors,
requires exactly one H1 heading on each ordinary page, and rejects unresolved
merge markers and unbalanced fenced code blocks. Historical evidence logs,
manifests, and frozen Markdown reports are intentionally not scanned.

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
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parent.parent
LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")
FENCE_RE = re.compile(r"^[ \t]*(`{3,}|~{3,})")
HEADING_RE = re.compile(r"^(#{1,6})[ \t]+(.*?)[ \t]*$")
SCHEME_RE = re.compile(r"^[A-Za-z][A-Za-z0-9+.-]*:")
MILESTONE_DIR_RE = re.compile(r"m\d+")


class DocError(Exception):
    """Documentation link or structure failure."""


def fail(message: str) -> None:
    raise DocError(message)


def default_files(root: Path) -> list[Path]:
    files: list[Path] = []
    readme = root / "README.md"
    if readme.is_file():
        files.append(readme)
    docs = root / "docs"
    if docs.is_dir():
        for path in sorted(docs.rglob("*.md")):
            rel = path.relative_to(root)
            if rel.parts[:2] == ("docs", "evidence"):
                if rel == Path("docs/evidence/stage1/README.md"):
                    files.append(path)
                continue
            files.append(path)
    return files


def is_fragment(path: Path) -> bool:
    """Milestone fragments are inserted into pages and need no H1 of their own."""
    parent = path.parent
    return (
        parent.parent.name == "milestones"
        and MILESTONE_DIR_RE.fullmatch(parent.name) is not None
    )


def inside_fenced_lines(text: str) -> tuple[list[tuple[int, str]], bool]:
    """Return (line_number, line) pairs outside code fences and fence status."""
    lines: list[tuple[int, str]] = []
    in_fence = False
    fence_char = ""
    fence_len = 0
    for number, line in enumerate(text.splitlines(), start=1):
        if not in_fence:
            match = FENCE_RE.match(line)
            if match:
                in_fence = True
                fence = match.group(1)
                fence_char = fence[0]
                fence_len = len(fence)
                continue
            lines.append((number, line))
        else:
            if re.match(
                rf"^[ \t]*{re.escape(fence_char)}{{{fence_len},}}[ \t]*$",
                line,
            ):
                in_fence = False
                fence_char = ""
                fence_len = 0
    return lines, in_fence


def clean_heading(raw: str) -> str:
    text = raw.rstrip()
    text = re.sub(r"[ \t]+#+[ \t]*$", "", text)
    return text


def heading_text(raw: str) -> str:
    text = re.sub(r"!\[([^\]]*)\]\([^)]*\)", r"\1", raw)
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"\[([^\]]*)\]\[[^\]]*\]", r"\1", text)
    text = re.sub(r"<[^>]+>", "", text)
    return text


def github_slug(raw: str) -> str:
    text = heading_text(raw).strip().lower()
    chars: list[str] = []
    for char in text:
        if char in " \t":
            chars.append("-")
        elif char in "-_" or char.isalnum():
            chars.append(char)
    return "".join(chars)


def parse_headings(
    text: str,
) -> tuple[list[tuple[int, int, str, str]], bool]:
    """Return (line, level, text, anchor) for each heading and fence status."""
    entries, unclosed = inside_fenced_lines(text)
    used: set[str] = set()
    headings: list[tuple[int, int, str, str]] = []
    for number, line in entries:
        match = HEADING_RE.match(line)
        if not match:
            continue
        level = len(match.group(1))
        raw = clean_heading(match.group(2))
        base = github_slug(raw)
        slug = base
        suffix = 1
        while slug in used:
            slug = f"{base}-{suffix}"
            suffix += 1
        used.add(slug)
        headings.append((number, level, raw, slug))
    return headings, unclosed


def anchors_for(path: Path, cache: dict[Path, set[str] | None]) -> set[str] | None:
    resolved = path.resolve()
    if resolved not in cache:
        try:
            text = resolved.read_text(encoding="utf-8")
        except OSError:
            cache[resolved] = None
        else:
            headings, _ = parse_headings(text)
            cache[resolved] = {heading[3] for heading in headings}
    return cache[resolved]


def split_link_target(raw: str) -> str:
    target = raw.strip()
    if target.startswith("<"):
        end = target.find(">")
        if end != -1:
            return target[1:end]
    parts = target.split()
    return parts[0] if parts else ""


def check_file(
    path: Path,
    anchor_cache: dict[Path, set[str] | None] | None = None,
) -> list[str]:
    if anchor_cache is None:
        anchor_cache = {}
    text = path.read_text(encoding="utf-8")
    errors: list[str] = []
    if "<<<<<<<" in text or ">>>>>>>" in text:
        errors.append(f"{path}: unresolved merge marker")
    entries, unclosed = inside_fenced_lines(text)
    if unclosed:
        errors.append(f"{path}: unclosed fenced code block")

    headings, _ = parse_headings(text)
    h1_count = sum(1 for heading in headings if heading[1] == 1)
    if not is_fragment(path) and h1_count != 1:
        errors.append(
            f"{path}: expected exactly one H1 heading, found {h1_count}")

    for number, line in entries:
        for raw in LINK_RE.findall(line):
            target = split_link_target(raw)
            if not target or target.startswith("#") and len(target) == 1:
                continue
            if SCHEME_RE.match(target) or target.startswith("//"):
                continue
            file_part, separator, fragment = target.partition("#")
            file_part = unquote(file_part.split("?", 1)[0])
            fragment = unquote(fragment)
            if file_part:
                resolved = (path.parent / file_part).resolve()
                if not resolved.exists():
                    errors.append(
                        f"{path}:{number}: broken local link {target!r}")
                    continue
            else:
                resolved = path.resolve()
            if (
                separator
                and fragment
                and resolved.is_file()
                and resolved.suffix.lower() in (".md", ".markdown")
            ):
                anchors = anchors_for(resolved, anchor_cache)
                if anchors is not None and fragment not in anchors:
                    errors.append(
                        f"{path}:{number}: broken local anchor "
                        f"#{fragment} in {target!r}")
    return errors


def check_files(files: list[Path]) -> int:
    errors: list[str] = []
    anchor_cache: dict[Path, set[str] | None] = {}
    for path in files:
        errors.extend(check_file(path, anchor_cache))
    if errors:
        for error in errors:
            print(f"check-docs: error: {error}", file=sys.stderr)
        return 1
    print(f"check-docs: PASS files={len(files)}")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "docs" / "nested").mkdir(parents=True)
        (root / "docs" / "milestones" / "m99").mkdir(parents=True)
        (root / "docs" / "evidence" / "stage1").mkdir(parents=True)

        target = root / "docs" / "nested" / "target.md"
        target.write_text(
            "# Target\n\n## Section\n\ntext\n\n## Section\n\n"
            "### Other\n",
            encoding="utf-8")
        good = root / "README.md"
        good.write_text(
            "# Good\n\nSee [target](docs/nested/target.md#section), "
            "[duplicate](docs/nested/target.md#section-1), "
            "[same](#good), and [web](https://example.invalid/x).\n\n"
            "```markdown\n# not a heading\n[ignored](missing.md)\n```\n",
            encoding="utf-8")
        cache: dict[Path, set[str] | None] = {}
        if check_file(good, cache):
            raise AssertionError("valid document reported an error")

        bad = root / "bad.md"
        bad.write_text("See [missing](docs/missing.md).\n", encoding="utf-8")
        if not any("broken local link" in error
                   for error in check_file(bad, cache)):
            raise AssertionError("broken link was not detected")

        bad.write_text(
            "# Bad\n\nSee [target](docs/nested/target.md#missing).\n",
            encoding="utf-8")
        if not any("broken local anchor" in error
                   for error in check_file(bad, cache)):
            raise AssertionError("broken anchor was not detected")

        bad.write_text("```\nunclosed\n", encoding="utf-8")
        if not any("unclosed" in error for error in check_file(bad, cache)):
            raise AssertionError("unclosed fence was not detected")

        bad.write_text("<<<<<<< HEAD\n", encoding="utf-8")
        if not any("merge marker" in error for error in check_file(bad, cache)):
            raise AssertionError("merge marker was not detected")

        bad.write_text("## No title\n", encoding="utf-8")
        if not any("exactly one H1" in error
                   for error in check_file(bad, cache)):
            raise AssertionError("missing H1 was not detected")

        bad.write_text("# First\n\n# Second\n", encoding="utf-8")
        if not any("exactly one H1" in error
                   for error in check_file(bad, cache)):
            raise AssertionError("duplicate H1 was not detected")

        fragment = root / "docs" / "milestones" / "m99" / "fragment.md"
        fragment.write_text("## Fragment\n\nNo page title here.\n",
                            encoding="utf-8")
        if check_file(fragment, cache):
            raise AssertionError("milestone fragment requested an H1")

        (root / "docs" / "evidence" / "frozen.md").write_text(
            "# Frozen\n", encoding="utf-8")
        (root / "docs" / "evidence" / "stage1" / "README.md").write_text(
            "# Evidence\n", encoding="utf-8")
        (root / "docs" / "milestones" / "README.md").write_text(
            "# Milestones\n", encoding="utf-8")
        discovered = default_files(root)
        if good not in discovered or target not in discovered:
            raise AssertionError("nested active document was not discovered")
        if fragment not in discovered:
            raise AssertionError("milestone fragment was not discovered")
        if root / "docs" / "evidence" / "frozen.md" in discovered:
            raise AssertionError("frozen evidence document was discovered")
        if (root / "docs" / "evidence" / "stage1" / "README.md") not in discovered:
            raise AssertionError("Stage 1 evidence README was not discovered")
    print("check-docs: self-test PASS "
          "(links, anchors, headings, fences, markers, discovery)")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--self-test", action="store_true",
                        help="run synthetic documentation checks")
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
