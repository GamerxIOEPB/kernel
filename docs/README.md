# Documentation

This directory documents the x86-64 kernel in this repository: its design,
build and test workflow, current delivery status, limits, and historical
evidence. The [root README](../README.md) is the shortest path to building and
booting the kernel.

## Start here

- **Build and boot the kernel:** follow [build and run](testing/build-and-run.md)
  and the per-platform setup in [environment](testing/environment.md).
- **Run the test suite and CI checks:** see the [testing overview](testing/README.md),
  including portable Linux/macOS/MSYS2 checks and QEMU TCG verification.
- **Check current delivery state and limits:** see the [status overview](status/README.md) and [limitations](status/limitations.md).
- **Understand the design:** see the [architecture overview](architecture/README.md).
- **Read stage scope and non-claims:** see the [plans index](plans/README.md).

## Documentation map

| Section | What it covers | Start at |
| --- | --- | --- |
| [Architecture](architecture/README.md) | Boot path, memory, VFS and devices, networking, modules, isolation, subsystems, build ownership | [Architecture overview](architecture/README.md) |
| [Testing](testing/README.md) | Cross-platform environment and toolchain overrides, build variants, verify targets, QEMU harness, test cases, gates, matrices, release hardening, reproducibility, troubleshooting | [Testing overview](testing/README.md) |
| [Status](status/README.md) | Current roadmap and snapshot, milestone notes and gates, verification matrix, history, provenance, limitations | [Status overview](status/README.md) |
| [Plans](plans/README.md) | Completed Stage 11, Stage 12, and Stage 13 plans | [Plans index](plans/README.md) |
| [Evidence](evidence/stage1/README.md) | Frozen per-milestone logs, manifests, hashes, and environment records | [Stage 1 evidence index](evidence/stage1/README.md) |
| [Milestones](milestones/README.md) | Milestone documentation workflow and retained automated spec records | [Milestone workflow](milestones/README.md) |

## Conventions

- Current-facing pages describe the verified M54 state and current repository
  layout. They are updated when behavior changes.
- Historical pages and evidence logs are retained as records of the milestone
  that produced them. They may mention paths or layouts that existed when they
  were written; the [plans index](plans/README.md) and
  [status history](status/history.md) explain the older records.
- Frozen evidence files under `docs/evidence/stage1/` are not rewritten.
  Verification manifests are checked with `tools/check-evidence-hashes.py`.
- Run `make docs-check` after editing documentation. It checks local links,
  heading anchors, code fences, milestone specs, CI contract data, performance
  budget fixtures, and frozen evidence hashes.

## Related top-level files

- [README.md](../README.md) — concise project overview, platform support, prerequisites, build/run quick start, and licensing notes.
- [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) — vendored component notices and host-installed build dependencies.
- [certs/README.md](../certs/README.md) — committed test-only certificate fixtures.
- [tools/fuzzer/README.md](../tools/fuzzer/README.md) — black-box fuzzer host tool and workflow.
