# Status

Current delivery state: **M0–M54 are complete for the recorded scope**. Stage 13
(M43–M54) is complete; the kernel exposes an 85-call syscall ABI and a
403-test in-kernel suite. M0–M42 evidence remains frozen and is verified by
hash manifests.

Use this section to understand what is implemented, how it was verified, what
is limited, and where historical records live.

## Status at a glance

| Item | Current state |
| --- | --- |
| Latest milestone | M54: performance budgets and CI automation |
| Syscall ABI | 85 calls; M50–M54 add no syscall |
| In-kernel tests | 403 passing in the ordinary self-test matrix |
| Boot configuration | Limine 12.12.0, `cmdline: m4`, 16 module paths, `kaslr: yes`, `measured_boot: yes` |
| Firmware/accelerator cells | BIOS and UEFI64; QEMU TCG and KVM where available |
| Required CI checks | `build`, `docs`, `tcg-matrix`, `coverage` |
| Optional/nightly jobs | `fuzz-smoke` (scheduled/manual workflow), `evidence-hashes`, and `nightly-kvm` when `/dev/kvm` is available |
| Remaining planned work | None for the recorded Stage 13 scope |
| Known limits | See [Limitations](limitations.md) |

## Page map

| Page | Contents |
| --- | --- |
| [Roadmap and snapshot](snapshot.md) | Stage roadmap, current configuration snapshot, frozen M54 artifact hashes, Stage 13 completion detail |
| [Implemented and tested](implemented.md) | Historical M0–M32 implementation and test inventory, retained for reference |
| [Milestone notes](milestone-notes.md) | Delivered-scope summaries for M50–M54 |
| [Milestone gates](milestone-gates.md) | Retained M1–M47 gate tables and evidence references (the M33 gate is in testing gate verification) |
| [Verification matrix](verification-matrix.md) | M34–M54 and retained M32 per-milestone test counts and cell matrices |
| [Limitations](limitations.md) | Current source-verified partial/limited behavior and non-claims |
| [Provenance](provenance.md) | Compatibility/provenance rules, status rules, historical M32 verification, and older artifact records |
| [History](history.md) | Status by stage, Stage 1–11 roadmap, and the superseded historical M49 snapshot |

## Reading historical records

- Frozen logs, manifests, screenshots, and historical reports under
  `docs/evidence/stage1/` are records of the milestone that produced them. They
  are not updated to match later layouts or counts.
- The [plans](../plans/README.md) preserve stage scope and non-claims. Stage 11
  and Stage 12 plans are archival; Stage 13 is complete.
- [Provenance](provenance.md) records how status and evidence rules are applied.
- Current limits override any superseded limitation wording in older plans or
  historical pages.
