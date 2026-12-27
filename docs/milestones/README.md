# Milestone documentation workflow

Every milestone changes a few exact sentences, counts, and sections across the
documentation. Reading whole pages to locate those spots wastes context and
invites stale numbers. This directory keeps each milestone's documentation
change small and reviewable: fragment files hold new prose, and a `spec.json`
lists target files, anchors, exact replacements, and final assertions. The
tool validates every rule before writing anything.

## Retained records

Three milestone records are retained in the tree:

| Directory | Contents | Use |
| --- | --- | --- |
| `docs/milestones/m52/` | Coverage fragments and spec targeting the original monolithic `README.md`, `docs/ARCHITECTURE.md`, and `docs/TESTING.md` | Archival provenance; not runnable against the current split layout |
| `docs/milestones/m53/` | Fuzzing fragments and spec targeting the original monolithic layout | Archival provenance; not runnable against the current split layout |
| `docs/milestones/m54/` | Performance/CI fragments and a checks-only spec for the current split documentation | Current spec validated by `make docs-check` |

The monoliths named by the M52 and M53 specs were split into
[architecture](../architecture/README.md),
[testing](../testing/README.md), [status](../status/README.md), and
[plans](../plans/README.md). Their historical spec text is kept unchanged as a
record of how those milestones were documented. The M54 spec no longer applies
old replacements or inserts fragments; it only checks the current M54 state,
links, and counts in the split pages.

## Layout

```text
docs/milestones/m54/
    spec.json               # anchors, replacements, checks (checks-only here)
    readme-what.md          # one fragment per new section or paragraph
    readme-not.md
    architecture-m54.md
    testing-m54.md
```

A fragment contains only the new prose. A spec names the target file and anchor
for each fragment, plus exact old/new strings for count updates. Nothing is
duplicated in the spec when a fragment file is used. A spec may contain only
`checks` when it validates an already-updated tree, as M54 does.

## Workflow

1. List headings on the current split pages without reading whole documents:

   ```sh
   tools/docs-milestone.py --anchors README.md docs/status/README.md \
       docs/status/milestone-notes.md docs/testing/build-and-run.md
   ```

2. Create any fragment files and `spec.json`. Target the current split pages
   rather than historical monolith names. Use `markdown_file` for insertions
   and `body_file` for section bodies; keep `markdown`/`body` only for very
   short text.

3. Validate every rule without writing:

   ```sh
   tools/docs-milestone.py --spec docs/milestones/m54/spec.json --check
   ```

   An insertion or replacement spec fails if an anchor is missing, ambiguous,
   or a replacement does not match exactly the declared number of times. It
   also fails if a required `present` check is missing or an `absent` check is
   still present. A checks-only spec verifies its assertions directly.

4. For a spec with edits, apply and re-check:

   ```sh
   tools/docs-milestone.py --spec docs/milestones/m54/spec.json --apply
   tools/docs-milestone.py --spec docs/milestones/m54/spec.json --check
   ```

5. Run the host-side checks after changing documentation or the tool:

   ```sh
   tools/docs-milestone.py --self-test
   make docs-check
   ```

   `make docs-check` runs the tool's fixture test, checks local links and
   anchors, validates the CI contract, runs the performance-budget and evidence
   hash self-tests, and checks only the newest spec under
   `docs/milestones/m*/spec.json` (currently `m54`). The retained M52 and M53
   specs are archival and are not checked by that target.

## Spec rules

- `replacements`: exact `old`/`new` strings, or a `regex`/`new` pair. `count`
  defaults to one. A replacement is idempotent when `old` is gone and `new` is
  present.
- `insertions`: insert `markdown` or `markdown_file` before `anchor`, or after
  the anchor's whole section with `"position": "after_section"`. The first
  heading in the fragment is the idempotency key, so a second run does not
  duplicate the section.
- `sections`: replace the body under an exact heading, keeping the heading
  itself. Use this for tables that must be rewritten rather than appended to.
- `checks`: final assertions over the resulting text. Use them for the status
  sentence and for the old count that must no longer appear.

The tool never writes unless every rule succeeds, so a failed run leaves the
tree unchanged.
