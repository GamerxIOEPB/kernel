#!/usr/bin/env python3
"""Host runner for the M53 coverage-guided fuzz campaign.

The guest is the normal FUZZ=1 self-test image with two additions: the
initramfs contains /bin/fuzz and /etc/fuzz/corpus, and the kernel diverts to
the driver once the 403 kernel tests pass.  This tool:

  * builds/re-packages the ISO with the current retained corpus,
  * boots one or more QEMU cells through tools/test-qemu.sh,
  * parses [FUZZ] KEEP lines and appends new coverage inputs to the corpus,
  * enforces a wall-clock budget, restarts after crashes, keeps triage logs,
  * writes a machine-readable campaign report.

The driver's mutation sequence is deterministic for a recorded seed.  When a
crash is observed the runner can re-seed the next boot (default) so a
deterministic hang is not replayed forever; the report records every seed.

Usage:
    tools/fuzz-run.py check --corpus build/fuzz/fuzz-corpus.bin
    tools/fuzz-run.py campaign --budget 120 --boots 3
    tools/fuzz-run.py replay --corpus build/fuzz/fuzz-corpus.bin
    tools/fuzz-run.py hang-probe --timeout 30
    tools/fuzz-run.py report
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLS = ROOT / "tools"
TEST_QEMU = TOOLS / "test-qemu.sh"
CORPUS_TOOL = TOOLS / "make-fuzz-corpus.py"
DEFAULT_BUILD_DIR = Path("build/fuzz")
DEFAULT_WORK = DEFAULT_BUILD_DIR / "campaign"
DEFAULT_CORPUS = DEFAULT_BUILD_DIR / "fuzz-corpus.bin"


def _load_corpus_tool():
    spec = importlib.util.spec_from_file_location("m53_corpus_tool", CORPUS_TOOL)
    if spec is None or spec.loader is None:
        raise SystemExit(f"error: cannot load {CORPUS_TOOL}")
    module = importlib.util.module_from_spec(spec)
    sys.modules["m53_corpus_tool"] = module
    spec.loader.exec_module(module)
    return module


CORPUS = _load_corpus_tool()

KEEP_RE = re.compile(
    r"\[FUZZ\] KEEP kind=(\d+) flags=(\d+) data=([0-9a-f]*)"
)
DRIVER_RE = re.compile(
    r"\[FUZZ\] DRIVER inputs=(\d+) retained=(\d+) seed=([0-9a-f]+) "
    r"generation=([0-9a-f]+)"
)
PARSER_RE = re.compile(
    r"\[FUZZ\] PARSER SUMMARY entries=(\d+) mismatches=(\d+)"
)
BOOT_RE = re.compile(
    r"\[FUZZ\] BOOT exit status=(-?\d+) parser_mismatches=(\d+) abi=(\d+) "
    r"view=(\d+)"
)
TIMEOUT_BOOT_RE = re.compile(
    r"\[FUZZ\] BOOT exit status=124 reason=timeout abi=(\d+)"
)
TRIAGE_RE = re.compile(
    r"\[FUZZ\] TRIAGE kind=(\w+) original=(\d+) minimized=(\d+) "
    r"checksum=([0-9a-f]+) data=([0-9a-f]*)"
)
SUMMARY_RE = re.compile(r"^\[TEST\] summary: (\d+) passed, (\d+) failed$", re.MULTILINE)
REPLAY_RE = re.compile(r"\[FUZZ\] REPLAY ")


def log(message: str) -> None:
    print(f"fuzz-run: {message}", flush=True)


def corpus_digest(data: bytes) -> str:
    return f"{CORPUS.fnv64(data):016x}"


def write_corpus(corpus, path: Path) -> bytes:
    data = corpus.encode()
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return data


def read_corpus(path: Path):
    try:
        return CORPUS.decode(path.read_bytes())
    except (OSError, ValueError) as exc:
        raise SystemExit(f"error: {path}: {exc}") from exc


def merge_keeps(corpus, keeps: list[tuple[int, int, bytes]]) -> list:
    existing = {(entry.kind, entry.flags, entry.data) for entry in corpus.entries}
    added = []
    for kind, flags, data in keeps:
        key = (kind, flags, data)
        if key in existing:
            continue
        candidate = CORPUS.Corpus(
            list(corpus.entries) + [CORPUS.Entry(kind, data, flags)],
            corpus.seed,
            corpus.flags,
            corpus.max_inputs,
            corpus.max_mutations,
            corpus.max_input_size,
        )
        try:
            candidate.encode()
        except ValueError:
            continue
        corpus.entries.append(CORPUS.Entry(kind, data, flags))
        existing.add(key)
        added.append((kind, flags, len(data), data))
    return added


def parse_log(path: Path, corpus) -> dict:
    if not path.exists():
        return {"exists": False}
    text = path.read_text(errors="replace")
    keeps = [
        (int(kind), int(flags), bytes.fromhex(data) if data else b"")
        for kind, flags, data in KEEP_RE.findall(text)
    ]
    driver = DRIVER_RE.search(text)
    parser = PARSER_RE.search(text)
    boot = BOOT_RE.search(text)
    timeout_boot = TIMEOUT_BOOT_RE.search(text)
    triage = [
        {
            "kind": kind,
            "original": int(original),
            "minimized": int(minimized),
            "checksum": f"{int(checksum, 16):016x}",
            "data": data,
        }
        for kind, original, minimized, checksum, data in TRIAGE_RE.findall(text)
    ]
    summary = SUMMARY_RE.search(text)
    panic = None
    for line in text.splitlines():
        if "KERNEL PANIC" in line or line.startswith("panic:"):
            panic = line.strip()
            break
    return {
        "exists": True,
        "keeps": keeps,
        "driver": {
            "inputs": int(driver.group(1)),
            "retained": int(driver.group(2)),
            "seed": int(driver.group(3), 16),
            "generation": int(driver.group(4), 16),
        }
        if driver
        else None,
        "parser": {
            "entries": int(parser.group(1)),
            "mismatches": int(parser.group(2)),
        }
        if parser
        else None,
        "boot": {
            "status": int(boot.group(1)),
            "parser_mismatches": int(boot.group(2)),
            "abi": int(boot.group(3)),
            "view": int(boot.group(4)),
        }
        if boot
        else (
            {
                "status": 124,
                "parser_mismatches": 0,
                "abi": int(timeout_boot.group(1)),
                "view": 1,
                "reason": "timeout",
            }
            if timeout_boot
            else None
        ),
        "triage": triage,
        "summary": {
            "passed": int(summary.group(1)),
            "failed": int(summary.group(2)),
        }
        if summary
        else None,
        "panic": panic,
        "replay": bool(REPLAY_RE.search(text)),
    }


def classify(rc: int, info: dict) -> str | None:
    if rc == 124:
        return "timeout"
    if info.get("panic"):
        return "panic"
    boot = info.get("boot")
    if boot is not None and boot.get("reason") == "timeout":
        return "timeout"
    if rc != 0:
        return "fault"
    if boot is None or boot["status"] != 0 or boot["parser_mismatches"] != 0:
        return "fault"
    return None


def crash_triage(kind: str, corpus, info: dict) -> dict:
    kernel_triage = info.get("triage") or []
    if kernel_triage:
        record = kernel_triage[-1]
        return {
            "kind": record["kind"],
            "original_size": record["original"],
            "minimized_size": record["minimized"],
            "checksum": int(record["checksum"], 16),
            "data": record["data"],
            "panic": info.get("panic"),
        }
    data = b""
    if kind == "timeout":
        for entry in corpus.entries:
            if entry.kind == CORPUS.ENTRY_HANG:
                data = entry.data
                break
    result = {
        "kind": kind,
        "original_size": len(data),
        "minimized_size": len(data),
        "checksum": CORPUS.fnv64(data),
        "data": data.hex(),
        "panic": info.get("panic"),
    }
    return result


def triage_line(result: dict) -> str:
    return (
        f"[FUZZ] TRIAGE kind={result['kind']} "
        f"original={result['original_size']} "
        f"minimized={result['minimized_size']} "
        f"checksum={result['checksum']:016x} data={result['data']}"
    )


def host_os_name() -> str:
    configured = os.environ.get("HOST_OS", "").strip().lower()
    if configured:
        return configured
    if os.environ.get("OS") == "Windows_NT":
        return "windows"
    if os.name == "nt" or sys.platform.startswith(("cygwin", "msys")):
        return "windows"
    if sys.platform == "darwin":
        return "macos"
    if sys.platform.startswith("linux"):
        return "linux"
    return sys.platform


def subprocess_path(path) -> str:
    text = str(path)
    if host_os_name() == "windows":
        return text.replace("\\", "/")
    return text


def posix_shell_path(path) -> str:
    if host_os_name() != "windows":
        return str(path)
    cygpath = shutil.which("cygpath")
    if cygpath:
        try:
            result = subprocess.run(
                [cygpath, "-u", str(path)],
                capture_output=True,
                text=True,
                check=False,
            )
            if result.returncode == 0 and result.stdout.strip():
                return result.stdout.strip()
        except OSError:
            pass
    text = str(path).replace("\\", "/")
    if len(text) > 1 and text[1] == ":":
        return "/" + text[0].lower() + text[2:]
    return text


def bash_script_command(script: Path, args: list[str]) -> list[str]:
    bash = shutil.which("bash") or os.environ.get("BASH") or "bash"
    if host_os_name() == "windows":
        return [bash, posix_shell_path(script), *args]
    return [bash, str(script), *args]


def run_command(command: list[str], **kwargs) -> subprocess.CompletedProcess:
    return subprocess.run(command, cwd=ROOT, text=True, **kwargs)


def build_iso(build_dir: Path, corpus_path: Path, jobs: int) -> None:
    # The corpus file is rewritten between boots, but a same-second write can
    # be older than the initramfs it must replace. Touch it so make repackages
    # the initramfs even when the previous boot used a different corpus path.
    corpus_path.touch()
    command = [
        shutil.which("make") or "make",
        "-j",
        str(jobs),
        "FUZZ=1",
        f"BUILD_DIR={subprocess_path(build_dir)}",
        f"FUZZ_CORPUS={subprocess_path(corpus_path.resolve())}",
        "iso",
    ]
    log("building " + " ".join(command))
    started = time.monotonic()
    proc = run_command(command, capture_output=True)
    if proc.returncode != 0:
        sys.stderr.write(proc.stdout)
        sys.stderr.write(proc.stderr)
        raise SystemExit("error: FUZZ ISO build failed")
    log(f"build ok in {time.monotonic() - started:.1f}s")


def pick_accel(requested: str) -> str:
    if requested != "auto":
        return requested
    if sys.platform.startswith("linux") and os.access(
        "/dev/kvm", os.R_OK | os.W_OK
    ):
        return "kvm"
    return "tcg"


def boot_once(args, corpus_path: Path, timeout: float, label: str) -> dict:
    build_dir = Path(args.build_dir)
    if not args.no_build:
        build_iso(build_dir, corpus_path, args.jobs)
    accel = pick_accel(args.accel)
    env = os.environ.copy()
    path_for_shell = posix_shell_path if host_os_name() == "windows" else str
    env["BUILD_DIR"] = path_for_shell(build_dir)
    env["ISO"] = path_for_shell(build_dir / "kernel.iso")
    env["TIMEOUT"] = str(max(1, int(timeout)))
    log_path = build_dir / "logs" / f"{args.mode}-{accel}-fuzz.log"
    command = bash_script_command(
        TEST_QEMU, [args.mode, accel, "fuzz"]
    )
    started = time.monotonic()
    log(f"boot {label}: mode={args.mode} accel={accel} timeout={int(timeout)}s")
    proc = run_command(command, env=env, capture_output=True)
    elapsed = time.monotonic() - started
    info = parse_log(log_path, read_corpus(corpus_path))
    if log_path.exists():
        saved = Path(args.work) / f"{label}.log"
        saved.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(log_path, saved)
        info["log"] = str(saved)
    if proc.returncode not in (0, 124):
        tail = "\n".join(proc.stdout.splitlines()[-20:])
        if tail:
            sys.stderr.write(tail + "\n")
    kind = classify(proc.returncode, info)
    info.update({"label": label, "rc": proc.returncode, "seconds": elapsed,
                 "crash": kind, "accel": accel})
    log(
        f"boot {label}: rc={proc.returncode} seconds={elapsed:.1f} "
        f"crash={kind or 'none'}"
    )
    return info


def record_boot(report: dict, info: dict, before: int, added: list,
                corpus, corpus_path: Path) -> None:
    data = corpus_path.read_bytes()
    entry = {
        "label": info["label"],
        "mode": info.get("mode"),
        "accel": info.get("accel"),
        "rc": info["rc"],
        "seconds": round(info["seconds"], 3),
        "crash": info["crash"],
        "driver": info.get("driver"),
        "parser": info.get("parser"),
        "boot": info.get("boot"),
        "triage": info.get("triage", []),
        "summary": info.get("summary"),
        "panic": info.get("panic"),
        "log": info.get("log"),
        "new_entries": len(added),
        "corpus_entries_before": before,
        "corpus_entries_after": len(corpus.entries),
        "corpus_bytes": len(data),
        "corpus_checksum": f"{CORPUS.fnv64(data):016x}",
    }
    report["boots"].append(entry)
    if info["crash"]:
        triage = crash_triage(info["crash"], corpus, info)
        report["triage"].append(triage)
        path = Path(info.get("work", DEFAULT_WORK)) / f"triage-{info['label']}.txt"
        path.parent.mkdir(parents=True, exist_ok=True)
        line = triage_line(triage)
        path.write_text(line + "\n")
        log("triage: " + line)
    report["totals"]["inputs"] += (info.get("driver") or {}).get("inputs", 0)
    report["totals"]["retained"] += (info.get("driver") or {}).get("retained", 0)
    report["totals"]["new_entries"] += len(added)
    report["totals"]["crashes"] += 1 if info["crash"] else 0


def save_report(report: dict, work: Path) -> None:
    work.mkdir(parents=True, exist_ok=True)
    (work / "campaign.json").write_text(json.dumps(report, indent=2) + "\n")


def campaign(args) -> int:
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    corpus_path = Path(args.corpus) if args.corpus else work / "corpus.bin"
    if args.corpus:
        corpus = read_corpus(corpus_path)
    else:
        corpus = CORPUS.seed_corpus(args.seed, args.max_inputs, args.max_mutations)
        write_corpus(corpus, corpus_path)
    report = {
        "kind": "campaign",
        "started": datetime.now(timezone.utc).isoformat(),
        "budget_seconds": args.budget,
        "seed": corpus.seed,
        "corpus_start": str(corpus_path),
        "boots": [],
        "triage": [],
        "totals": {"inputs": 0, "retained": 0, "new_entries": 0, "crashes": 0},
    }
    started = time.monotonic()
    crashes = 0
    boot_index = 0
    while boot_index < args.boots:
        remaining = args.budget - (time.monotonic() - started)
        if remaining < args.min_boot_seconds:
            log(f"budget exhausted (remaining={remaining:.0f}s)")
            break
        timeout = min(args.boot_timeout, remaining)
        label = f"boot-{boot_index + 1:02d}"
        before = len(corpus.entries)
        info = boot_once(args, corpus_path, timeout, label)
        info["work"] = str(work)
        info["mode"] = args.mode
        added = merge_keeps(corpus, info.get("keeps", []))
        if added:
            write_corpus(corpus, corpus_path)
            log(
                f"{label}: retained {len(added)} new inputs "
                f"(corpus entries={len(corpus.entries)})"
            )
        record_boot(report, info, before, added, corpus, corpus_path)
        save_report(report, work)
        if info["crash"]:
            crashes += 1
            if args.max_crashes and crashes >= args.max_crashes:
                log(f"stopping after {crashes} crash(es)")
                break
            if not args.no_reseed_on_crash:
                corpus.seed ^= (0x9E3779B97F4A7C15 * (boot_index + 1)) & CORPUS.U64_MASK
                write_corpus(corpus, corpus_path)
                log(f"{label}: re-seeded next boot with 0x{corpus.seed:016x}")
        boot_index += 1
    report["finished"] = datetime.now(timezone.utc).isoformat()
    report["elapsed_seconds"] = round(time.monotonic() - started, 3)
    report["final_corpus"] = {
        "path": str(corpus_path),
        "entries": len(corpus.entries),
        "bytes": corpus_path.stat().st_size if corpus_path.exists() else 0,
        "checksum": corpus_digest(corpus_path.read_bytes())
        if corpus_path.exists()
        else "0" * 16,
        "seed": corpus.seed,
    }
    save_report(report, work)
    log(
        f"campaign complete: boots={len(report['boots'])} "
        f"inputs={report['totals']['inputs']} "
        f"new_entries={report['totals']['new_entries']} "
        f"crashes={report['totals']['crashes']} "
        f"elapsed={report['elapsed_seconds']:.1f}s"
    )
    return 0 if report["totals"]["crashes"] == 0 else 1


def replay(args) -> int:
    corpus_path = Path(args.corpus)
    corpus = read_corpus(corpus_path)
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    timeout = args.timeout
    info = boot_once(args, corpus_path, timeout, "replay")
    info["work"] = str(work)
    info["mode"] = args.mode
    boot = info.get("boot")
    ok = (
        info["rc"] == 0
        and boot is not None
        and boot["status"] == 0
        and boot["parser_mismatches"] == 0
        and info["crash"] is None
    )
    log(
        f"replay {'PASS' if ok else 'FAIL'}: entries={len(corpus.entries)} "
        f"bytes={corpus_path.stat().st_size} checksum={corpus_digest(corpus_path.read_bytes())}"
    )
    return 0 if ok else 1


def hang_probe(args) -> int:
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    hang_path = work / "hang-corpus.bin"
    seed_path = work / "seed-corpus.bin"
    hang = CORPUS.hang_corpus(args.seed)
    write_corpus(hang, hang_path)
    seed = CORPUS.seed_corpus(args.seed)
    write_corpus(seed, seed_path)

    report = {
        "kind": "hang-probe",
        "started": datetime.now(timezone.utc).isoformat(),
        "boots": [],
        "triage": [],
        "totals": {"inputs": 0, "retained": 0, "new_entries": 0, "crashes": 0},
    }
    info = boot_once(args, hang_path, args.timeout, "hang")
    info["work"] = str(work)
    info["mode"] = args.mode
    crashed = info["crash"] == "timeout" and "HANG begin" in (
        Path(info.get("log", "")).read_text(errors="replace")
        if info.get("log")
        else ""
    )
    record_boot(report, info, len(hang.entries), [], hang, hang_path)
    # A healthy boot after the timeout proves the host restarts cleanly.
    info2 = boot_once(args, seed_path, args.restart_timeout, "restart")
    info2["work"] = str(work)
    info2["mode"] = args.mode
    boot2 = info2.get("boot")
    healthy = (
        info2["rc"] == 0
        and boot2 is not None
        and boot2["status"] == 0
        and info2["crash"] is None
    )
    report["boots"].append(
        {
            "label": info2["label"],
            "rc": info2["rc"],
            "seconds": round(info2["seconds"], 3),
            "crash": info2["crash"],
            "boot": info2.get("boot"),
            "log": info2.get("log"),
        }
    )
    report["finished"] = datetime.now(timezone.utc).isoformat()
    report["result"] = {
        "timeout_triaged": bool(crashed),
        "restart_healthy": bool(healthy),
    }
    save_report(report, work)
    log(
        f"hang-probe: timeout_triaged={crashed} restart_healthy={healthy}"
    )
    return 0 if crashed and healthy else 1


def check(args) -> int:
    path = Path(args.corpus)
    corpus = read_corpus(path)
    data = path.read_bytes()
    kinds = {entry.kind for entry in corpus.entries}
    missing = [
        name
        for name, kind in (
            ("syscall", CORPUS.ENTRY_SYSCALL),
            ("path", CORPUS.ENTRY_PATH),
            ("net", CORPUS.ENTRY_NET),
            ("elf", CORPUS.ENTRY_ELF),
            ("cpio", CORPUS.ENTRY_CPIO),
            ("kfs", CORPUS.ENTRY_KFS),
            ("boundary", CORPUS.ENTRY_BOUNDARY),
        )
        if kind not in kinds
    ]
    expected = 0
    for entry in corpus.entries:
        if entry.flags & (CORPUS.EXPECT_ACCEPT | CORPUS.EXPECT_REJECT):
            expected += 1
    bad = [
        entry
        for entry in corpus.entries
        if len(entry.data) > corpus.max_input_size
        or len(entry.data) > CORPUS.MAX_INPUT
    ]
    log(
        f"{path}: entries={len(corpus.entries)} bytes={len(data)} "
        f"checksum={corpus_digest(data)} seed=0x{corpus.seed:016x} "
        f"expected={expected} max_inputs={corpus.max_inputs} "
        f"max_mutations={corpus.max_mutations}"
    )
    if missing:
        level = "FAIL" if args.strict_seed else "note"
        log(f"check {level}: missing seed categories: {', '.join(missing)}")
    if bad:
        log(f"check FAIL: {len(bad)} entries exceed the input bound")
    if (args.strict_seed and missing) or bad:
        return 1
    log("check PASS")
    return 0


def report(args) -> int:
    path = Path(args.work) / "campaign.json"
    if not path.exists():
        log(f"no campaign report at {path}")
        return 1
    data = json.loads(path.read_text())
    print(json.dumps(data, indent=2))
    totals = data.get("totals", {})
    log(
        f"boots={len(data.get('boots', []))} "
        f"inputs={totals.get('inputs', 0)} "
        f"new_entries={totals.get('new_entries', 0)} "
        f"crashes={totals.get('crashes', 0)}"
    )
    return 0


def add_common(parser: argparse.ArgumentParser, work_default: Path) -> None:
    parser.add_argument("--mode", choices=("bios", "uefi"), default="bios")
    parser.add_argument("--accel", choices=("auto", "tcg", "kvm"), default="auto")
    parser.add_argument("--build-dir", default=str(DEFAULT_BUILD_DIR))
    parser.add_argument("--work", default=str(work_default))
    parser.add_argument("--no-build", action="store_true",
                        help="boot the existing ISO without re-packaging the corpus")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)

    campaign_parser = sub.add_parser("campaign", help="run a bounded multi-boot campaign")
    add_common(campaign_parser, DEFAULT_WORK)
    campaign_parser.add_argument("--budget", type=float, default=120.0,
                                 help="wall-clock seconds for guest execution")
    campaign_parser.add_argument("--boots", type=int, default=3)
    campaign_parser.add_argument("--boot-timeout", type=float, default=420.0)
    campaign_parser.add_argument("--min-boot-seconds", type=float, default=60.0)
    campaign_parser.add_argument("--corpus", default=None)
    campaign_parser.add_argument("--seed", type=lambda value: int(value, 0),
                                 default=0x4D353346555A5A31)
    campaign_parser.add_argument("--max-inputs", type=int, default=64)
    campaign_parser.add_argument("--max-mutations", type=int, default=4)
    campaign_parser.add_argument("--max-crashes", type=int, default=1)
    campaign_parser.add_argument("--no-reseed-on-crash", action="store_true")

    replay_parser = sub.add_parser("replay", help="boot one corpus and require a clean run")
    add_common(replay_parser, DEFAULT_WORK / "replay")
    replay_parser.add_argument("--corpus", default=str(DEFAULT_CORPUS))
    replay_parser.add_argument("--timeout", type=float, default=420.0)

    hang_parser = sub.add_parser("hang-probe", help="prove host timeout, triage, and restart")
    add_common(hang_parser, DEFAULT_WORK / "hang")
    hang_parser.add_argument("--timeout", type=float, default=150.0,
                             help="host watchdog while the hanging corpus runs")
    hang_parser.add_argument("--restart-timeout", type=float, default=420.0,
                             help="timeout for the clean re-boot after the hang")
    hang_parser.add_argument("--seed", type=lambda value: int(value, 0),
                             default=0x4D353346555A5A31)

    check_parser = sub.add_parser("check", help="validate a corpus container")
    check_parser.add_argument("--corpus", default=str(DEFAULT_CORPUS))
    check_parser.add_argument("--strict-seed", action="store_true")

    report_parser = sub.add_parser("report", help="print the last campaign report")
    report_parser.add_argument("--work", default=str(DEFAULT_WORK))

    args = parser.parse_args(argv)
    if args.command == "campaign":
        return campaign(args)
    if args.command == "replay":
        return replay(args)
    if args.command == "hang-probe":
        return hang_probe(args)
    if args.command == "check":
        return check(args)
    if args.command == "report":
        return report(args)
    raise SystemExit(f"unknown command {args.command}")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
