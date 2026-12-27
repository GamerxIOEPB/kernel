#!/usr/bin/env python3
"""Host-side self-test for the fuzzer's triage logic.

A real kernel panic is expensive to stage, so this test pins down the parts of
the host that decide what a panic *means*:

  * the log parser tolerates interleaved kernel output, \\r\\n, NUL bytes and
    guest lines that were glued together by a missing newline;
  * bisection converges on the single operation that panics, using a fake
    kernel whose panic depends on the operation index;
  * a panic that needs a combined window is reported as such instead of
    looping forever;
  * findings and the index are written with a runnable repro.

Run with: python3 tools/selftest_triage.py
"""

from __future__ import annotations

import json
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import campaign as C  # noqa: E402

FAILURES: list[str] = []


def check(name: str, condition: bool, detail: str = "") -> None:
    if condition:
        print(f"PASS {name}")
        return
    FAILURES.append(name)
    print(f"FAIL {name}{': ' + detail if detail else ''}")


# ---------------------------------------------------------------- log parsing

PANIC_LOG = (
    "limine: Loading executable `boot():/boot/kernel.elf`...\r\n"
    "[INFO] user: fork parent=1 child=3 tid=6\r\n"
    "[FB] base=0 n=256\r\n"
    "[FUZZ] EXIT op=41 status=7 batch=0[FUZZ] SUMMARY seed=0x0000000000000001 "
    "start=0 requested=256 ops=256 batches=1 faults=0 exits=1\r\n"
    "[FUZZ] TOP nr=70 calls=5 cycles=3724934155\r\n"
    "[INFO] paging: read\x00only page table\r\n"
    "\r\n*** KERNEL PANIC ***\r\n"
    "build: m50-dev\r\n"
    "reason: kernel panic\r\n"
    "detail: page fault in copy_from_user\r\n"
    "[EXC] fatal vector=14 (page fault)\r\n"
    "[TRACE] current stack\r\n"
    "[TRACE] #0 0xffffffffbe57c5ef kpanic+0xbf\r\n"
    "[TRACE] #1 0xffffffffbe123456 syscall_write+0x42\r\n"
)


def test_parse_panic_log() -> None:
    parsed = C.parse_log(PANIC_LOG)
    check("parse: panic detected", parsed["panic"])
    check(
        "parse: detail extracted",
        parsed["panic_detail"] == "detail: page fault in copy_from_user",
        parsed["panic_detail"],
    )
    check(
        "parse: trace captured",
        any("syscall_write" in line for line in parsed["panic_lines"]),
        str(parsed["panic_lines"]),
    )
    check(
        "parse: glued SUMMARY still parsed",
        parsed["summary"].get("ops") == 256,
        str(parsed["summary"]),
    )
    check("parse: batch line found", parsed["last_batch"] == (0, 256))
    check("parse: exit line found", len(parsed["early_exits"]) == 1)

    with_fault = PANIC_LOG.replace(
        "[INFO] paging: read\x00only page table",
        "[FUZZ] FAULT op=12 nr=26 args=0x1,0x2,0x3,0x4,0x5,0x6 ret=-13 "
        "status=137 progress=12 batch=0 n=256",
    ).replace(
        "[TRACE] #1 0xffffffffbe123456 syscall_write+0x42",
        "[TRACE] #1 0xffffffffbe123456 syscall_write+0x42\r\n"
        "[ERROR] user: pid=3 terminated vector=14 (page fault) rip=0x4",
    )
    parsed = C.parse_log(with_fault)
    check("parse: fault line parsed", len(parsed["faults"]) == 1, str(parsed["faults"]))
    check(
        "parse: exception classified",
        parsed["faults"] and parsed["faults"][0]["kind"] == "exception",
        str(parsed["faults"]),
    )


def test_terminated_is_not_an_exception() -> None:
    log = PANIC_LOG.replace(
        "[INFO] paging: read\x00only page table",
        "[FUZZ] FAULT op=12 nr=9 args=0x1,0x2,0x3,0x4,0x5,0x6 ret=1 "
        "status=137 progress=12 batch=0 n=256",
    )
    parsed = C.parse_log(log)
    check(
        "parse: quota kill not called an exception",
        parsed["faults"] and parsed["faults"][0]["kind"] == "terminated",
        str(parsed["faults"]),
    )


# ------------------------------------------------------------------- bisection


def fake_runner(secret_window: tuple[int, int], needs_company: bool):
    """Build a run_once stand-in that panics only on operations in a range."""

    lo, hi = secret_window
    calls: list[tuple[int, int]] = []

    def run_once(seed, start, count, aggressive=False, accel="auto", timeout=90.0):
        calls.append((start, count))
        inside = start < hi and lo < start + count
        panics = inside and (not needs_company or (start <= lo and start + count >= hi))
        return C.RunResult(
            seed=seed,
            start=start,
            count=count,
            log_path=Path("/dev/null"),
            elapsed=0.0,
            qemu_rc=35 if panics else 0,
            panic=panics,
            panic_detail="detail: fake fault" if panics else "",
            panic_lines=["[EXC] fatal vector=14 (page fault)"] if panics else [],
            boot_line="",
            batches=1,
            done=not panics,
        )

    run_once.calls = calls  # type: ignore[attr-defined]
    return run_once


def test_bisect_single_op() -> None:
    original = C.run_once
    C.run_once = fake_runner((1234, 1235), needs_company=False)
    try:
        minimal = C.bisect(7, 1024, 256, False, "tcg", 1.0)
        check("bisect: finds the single operation", minimal is not None, "no result")
        if minimal is not None:
            start, count, result = minimal
            check("bisect: window is one op", count == 1 and start == 1234, f"{start},{count}")
            check("bisect: result is a panic", result.panic)
            check(
                "bisect: sublinear boot count",
                len(C.run_once.calls) <= 20,  # type: ignore[attr-defined]
                str(len(C.run_once.calls)),  # type: ignore[attr-defined]
            )
    finally:
        C.run_once = original


def test_bisect_needs_company() -> None:
    """A panic that only happens for the whole window must not loop forever."""
    original = C.run_once
    C.run_once = fake_runner((1100, 1200), needs_company=True)
    try:
        minimal = C.bisect(7, 1024, 256, False, "tcg", 1.0)
        check("bisect: combined window reported", minimal is not None)
        if minimal is not None:
            start, count, _ = minimal
            check(
                "bisect: combined window still contains the cause",
                start <= 1100 and start + count >= 1200,
                f"{start},{count}",
            )
    finally:
        C.run_once = original


def test_bisect_absent_cause() -> None:
    original = C.run_once
    C.run_once = fake_runner((9000, 9001), needs_company=False)
    try:
        minimal = C.bisect(7, 1024, 256, False, "tcg", 1.0)
        check("bisect: no panic means no finding", minimal is None)
    finally:
        C.run_once = original


# -------------------------------------------------------------------- findings


def test_findings_roundtrip() -> None:
    original_findings = C.FINDINGS
    with tempfile.TemporaryDirectory() as tmp:
        C.FINDINGS = Path(tmp) / "findings"
        log = Path(tmp) / "run.log"
        log.write_text(PANIC_LOG)
        result = C.RunResult(
            seed=1,
            start=1234,
            count=1,
            log_path=log,
            elapsed=9.9,
            qemu_rc=35,
            panic=True,
            panic_detail="detail: page fault in copy_from_user",
            panic_lines=["[EXC] fatal vector=14 (page fault)"],
            boot_line="",
            batches=1,
            done=False,
        )
        path = C.write_finding(result, 1, 1234, 1, deterministic=True)
        meta = json.loads((path / "meta.json").read_text())
        check("finding: meta written", meta["count"] == 1 and meta["start"] == 1234)
        check("finding: repro is executable", (path / "repro.sh").stat().st_mode & 0o111)
        check("finding: log copied", (path / "log.txt").read_bytes() == PANIC_LOG.encode())
        alternate = Path(tmp) / "alternate.log"
        alternate.write_text("preserved panic boot\n")
        C.write_finding(result, 1, 1234, 1, True, log_source=alternate)
        check(
            "finding: log override wins",
            (path / "log.txt").read_bytes() == b"preserved panic boot\n",
        )
        check(
            "finding: signature is stable",
            path.name == C.write_finding(result, 1, 1234, 1, True).name,
        )
        index = C.write_index(
            [
                {
                    "kind": "kernel-panic",
                    "signature": path.name,
                    "detail": meta["panic_detail"],
                    "resolution": "fixed in test",
                    "seed": 1,
                    "start": 1234,
                    "count": 1,
                    "operation": "write (nr=1)",
                    "log": str(path / "log.txt"),
                }
            ]
        )
        text = index.read_text()
        check("finding: index lists it", path.name in text and "write (nr=1)" in text)
        check(
            "finding: index records resolution",
            "- status: fixed in test" in text,
        )
        C.FINDINGS = original_findings


def test_kernel_build_detection() -> None:
    original_repo = C.KERNEL_REPO
    original_build = C.KERNEL_BUILD
    original_env = os.environ.pop("KERNEL_BUILD_DIR", None)
    try:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)

            def make(name: str, selftest: bool, mtime: int) -> Path:
                build = root / "build" / name
                (build / "iso_root" / "boot" / "limine").mkdir(parents=True)
                (build / "user").mkdir()
                (build / "kernel.elf").write_text("elf")
                (build / "iso_root" / "boot" / "limine" / "limine.conf").write_text("x")
                (build / "user" / "start.o").write_text("o")
                (build / "user" / "entry.o").write_text("o")
                (build / "kernel.map").write_text(
                    "kernel_selftests_run\n" if selftest else "kmain\n"
                )
                os.utime(build / "kernel.elf", (mtime, mtime))
                return build

            make("old-release", False, 1000)
            make("new-selftest", True, 3000)
            new_release = make("new-release", False, 2000)

            C.KERNEL_REPO = root
            C.KERNEL_BUILD = None
            picked = C.kernel_build()
            check(
                "kernel: newest release build selected",
                picked == new_release.resolve(),
                str(picked),
            )
            check(
                "kernel: release build not flagged as selftest",
                not C.kernel_is_selftest(new_release / "kernel.elf"),
            )
            (new_release / "kernel.map").write_text("kernel_selftests_run\n")
            check(
                "kernel: selftest build detected",
                C.kernel_is_selftest(new_release / "kernel.elf"),
            )
    finally:
        C.KERNEL_REPO = original_repo
        C.KERNEL_BUILD = original_build
        if original_env is not None:
            os.environ["KERNEL_BUILD_DIR"] = original_env


def main() -> int:
    test_parse_panic_log()
    test_terminated_is_not_an_exception()
    test_bisect_single_op()
    test_bisect_needs_company()
    test_bisect_absent_cause()
    test_findings_roundtrip()
    test_kernel_build_detection()
    if FAILURES:
        print(f"\n{len(FAILURES)} check(s) failed")
        return 1
    print("\nall triage checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
