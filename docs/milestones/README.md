# Milestone documentation workflow

The main documents are long and mostly append-only, but every milestone also
changes a few exact sentences and counts. Reading a whole document to find
those locations wastes context and invites stale numbers. This directory keeps
each milestone's documentation change small and reviewable. Only the
active milestone spec is retained in the tree; earlier specs remain in git
history.

## Layout

```
docs/milestones/m51/
    spec.json               # anchors, replacements, checks
    readme-what.md          # one fragment per new section or paragraph
    readme-not.md
    testing-m51.md
```

The fragments contain only the new prose. `spec.json` names the target file and
anchor for each fragment, plus the exact old/new strings for count updates.
Nothing is duplicated in the spec when a fragment file is used.

## Workflow

1. List the headings you may anchor on, without reading the document:

   ```sh
   tools/docs-milestone.py --anchors README.md docs/ARCHITECTURE.md \
       docs/TESTING.md docs/STAGE13_PLAN.md
   ```

2. Create the fragment files and `spec.json`. Use `markdown_file` for
   insertions and `body_file` for section bodies; keep `markdown`/`body` only
   for very short text.

3. Validate every rule without writing:

   ```sh
   tools/docs-milestone.py --spec docs/milestones/m51/spec.json --check
   ```

   The command fails if an anchor is missing, ambiguous, or a replacement does
   not match exactly the declared number of times. It also fails if a required
   `present` check is missing or an `absent` check is still present.

4. Apply and re-check:

   ```sh
   tools/docs-milestone.py --spec docs/milestones/m51/spec.json --apply
   tools/docs-milestone.py --spec docs/milestones/m51/spec.json --check
   ```

5. Run the tool's own fixture test after changing it:

   ```sh
   tools/docs-milestone.py --self-test
   ```

   `make docs-check` runs the fixture test and checks every spec under
   `docs/milestones/*/spec.json`.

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
