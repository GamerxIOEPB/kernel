#!/usr/bin/env python3
"""Host-side orchestrator for the fuzzsys kernel syscall fuzzer.

Responsibilities:
  * build the kernel in release mode once and the guest fuzzer ELF
  * assemble a per-configuration ISO (configuration lives in the module name)
  * boot it under QEMU, watch the serial log, and stop on completion or panic
  * bisect a kernel panic down to a single syscall invocation
  * deduplicate and file findings with a replayable recipe

The guest fuzzer is deterministic: operation N is a pure function of
(seed, N). That is the only reason bisection is sound, so never change the
generator without treating existing findings as stale.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import signal
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent
KERNEL_REPO = Path(
    os.environ.get("KERNEL_REPO", PROJECT.parent.parent)
).resolve()
BUILD = Path(os.environ.get("FUZZ_BUILD", PROJECT / "build")).resolve()
FINDINGS = PROJECT / "findings"

KERNEL_BUILD: Path | None = None

GUEST_BUILD = BUILD / "guest"
ISO_DIR = BUILD / "iso"
LOG_DIR = BUILD / "logs"
DISK_DIR = BUILD / "disks"

GUEST_SOURCES = ["fuzzsys.c", "fuzzops.c"]

BOOT_DONE_RE = re.compile(r"kernel: M\d+ boot complete")
PANIC_BANNER = "*** KERNEL PANIC ***"


# --------------------------------------------------------------------- structs


@dataclass
class RunResult:
    seed: int
    start: int
    count: int
    log_path: Path
    elapsed: float
    qemu_rc: int | None
    panic: bool
    panic_detail: str
    panic_lines: list[str]
    boot_line: str
    batches: int
    faults: list[dict] = field(default_factory=list)
    exceptions: list[str] = field(default_factory=list)
    early_exits: list[dict] = field(default_factory=list)
    summary: dict = field(default_factory=dict)
    done: bool = False
    timed_out: bool = False
    abort: str = ""
    last_batch: tuple[int, int] | None = None

    @property
    def signature(self) -> str:
        basis = f"{self.panic_detail}|{'/'.join(self.panic_lines[:3])}"
        return hashlib.sha256(basis.encode()).hexdigest()[:12]


# ------------------------------------------------------------------- utilities


def log(message: str) -> None:
    print(message, flush=True)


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


def target_tool(name: str, default: str) -> str:
    for variable in (f"TARGET_{name}", name):
        value = os.environ.get(variable, "").strip()
        if value:
            return value
    prefix = os.environ.get("TARGET_PREFIX")
    if prefix is None:
        prefix = "x86_64-elf-" if host_os_name() in ("macos", "windows") else ""
    return prefix + default


def subprocess_path(path) -> str:
    text = str(path)
    if host_os_name() == "windows":
        return text.replace("\\", "/")
    return text


def windows_native_path(value: str) -> str:
    if host_os_name() != "windows":
        return value
    cygpath = shutil.which("cygpath")
    if cygpath:
        try:
            result = subprocess.run(
                [cygpath, "-m", value],
                capture_output=True,
                text=True,
                check=False,
            )
            if result.returncode == 0 and result.stdout.strip():
                return result.stdout.strip()
        except OSError:
            pass
    return subprocess_path(value)


def resolve_executable(value: str) -> str:
    raw = value.strip()
    if not raw:
        return value
    if os.path.exists(raw):
        return subprocess_path(raw)
    native = windows_native_path(raw)
    if native != raw and os.path.exists(native):
        return native
    if host_os_name() == "windows" and os.path.exists(raw + ".exe"):
        return subprocess_path(raw + ".exe")
    found = shutil.which(raw)
    if found:
        return subprocess_path(found)
    if host_os_name() == "windows" and not raw.lower().endswith(".exe"):
        found = shutil.which(raw + ".exe")
        if found:
            return subprocess_path(found)
    return native


def tool_argv(name: str, default: str) -> list[str]:
    value = target_tool(name, default)
    if os.path.exists(value):
        return [subprocess_path(value)]
    native = windows_native_path(value)
    if os.path.exists(native):
        return [native]
    parts = shlex.split(value) or [value]
    parts[0] = resolve_executable(parts[0])
    return parts


def host_tool(name: str, env_var: str = "") -> str:
    value = os.environ.get(env_var, "").strip() if env_var else ""
    return resolve_executable(value or name)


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


def shell_script_command(script: Path, args: list[str]) -> list[str]:
    bash = resolve_executable(os.environ.get("BASH", "").strip() or "bash")
    if host_os_name() == "windows":
        return [bash, posix_shell_path(script), *args]
    return [bash, str(script), *args]


def popen_options() -> dict:
    if os.name == "nt":
        flags = getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
        return {"creationflags": flags} if flags else {}
    return {"start_new_session": True}


def signal_process_tree(process: subprocess.Popen, force: bool) -> None:
    if process.poll() is not None:
        return
    if os.name == "nt":
        try:
            subprocess.run(
                ["taskkill", "/F", "/T", "/PID", str(process.pid)],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                check=False,
            )
        except OSError:
            pass
        try:
            if force:
                process.kill()
            else:
                process.terminate()
        except OSError:
            pass
        return
    signum = signal.SIGKILL if force else signal.SIGTERM
    try:
        os.killpg(os.getpgid(process.pid), signum)
        return
    except OSError:
        pass
    try:
        process.send_signal(signum)
    except OSError:
        pass


def stop_process(process: subprocess.Popen) -> None:
    signal_process_tree(process, False)
    try:
        process.wait(timeout=3)
        return
    except subprocess.TimeoutExpired:
        pass
    signal_process_tree(process, True)
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        pass


def run_command(cmd: list[str], log_path: Path, timeout: float | None = None) -> int:
    log_path.parent.mkdir(parents=True, exist_ok=True)
    with log_path.open("wb") as sink:
        process = subprocess.Popen(
            cmd,
            cwd=str(KERNEL_REPO),
            stdout=sink,
            stderr=subprocess.STDOUT,
            **popen_options(),
        )
        try:
            return process.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            stop_process(process)
            return -1


def parse_syscall_names() -> dict[int, str]:
    header = KERNEL_REPO / "uapi" / "syscall.h"
    names: dict[int, str] = {}
    if not header.exists():
        return names
    pattern = re.compile(r"^#define\s+UAPI_SYS_([A-Z0-9_]+)\s+(\d+)u\s*$")
    for line in header.read_text().splitlines():
        match = pattern.match(line.strip())
        if match:
            names[int(match.group(2))] = match.group(1).lower()
    return names


SYSCALL_NAMES = parse_syscall_names()


# ----------------------------------------------------------------------- build


def kernel_is_selftest(elf: Path) -> bool:
    """True when this ELF was linked with kernel/tests.

    The release and self-test kernels print the same boot marker, but only the
    self-test build contains `kernel_selftests_run`. The linker map is cheaper
    to read than the ELF; fall back to `nm` when the map is absent.
    """
    map_path = elf.parent / "kernel.map"
    if map_path.is_file():
        try:
            if "kernel_selftests_run" in map_path.read_text(errors="replace"):
                return True
            return False
        except OSError:
            pass
    try:
        result = subprocess.run(
            tool_argv("NM", "nm") + [subprocess_path(elf)],
            capture_output=True,
            text=True,
            check=False,
        )
    except OSError:
        return False
    return result.returncode == 0 and "kernel_selftests_run" in result.stdout


def kernel_build() -> Path:
    """Resolve the kernel build the fuzzer should boot.

    `KERNEL_BUILD_DIR` wins. Otherwise pick the newest release build under the
    project's `build/` that has a kernel ELF, an ISO root, and the userland
    start/entry objects. Self-test builds are skipped because they run their
    own tests instead of launching the fuzzer as init. If no release build
    exists, fall back to `build/release` and build it on demand.
    """
    global KERNEL_BUILD
    if KERNEL_BUILD is not None:
        return KERNEL_BUILD

    explicit = os.environ.get("KERNEL_BUILD_DIR", "").strip()
    if explicit:
        path = Path(explicit)
        if not path.is_absolute():
            path = KERNEL_REPO / path
        KERNEL_BUILD = path.resolve()
        return KERNEL_BUILD

    candidates: list[Path] = []
    build_root = KERNEL_REPO / "build"
    if build_root.is_dir():
        for child in build_root.iterdir():
            if not child.is_dir():
                continue
            if not (child / "kernel.elf").is_file():
                continue
            if not (child / "iso_root" / "boot" / "limine" / "limine.conf").is_file():
                continue
            if not (child / "user" / "start.o").is_file():
                continue
            if not (child / "user" / "entry.o").is_file():
                continue
            if kernel_is_selftest(child / "kernel.elf"):
                continue
            candidates.append(child)

    if candidates:
        KERNEL_BUILD = max(
            candidates, key=lambda p: (p / "kernel.elf").stat().st_mtime
        ).resolve()
    else:
        KERNEL_BUILD = (KERNEL_REPO / "build" / "release").resolve()
    return KERNEL_BUILD


def kernel_ready(path: Path | None = None) -> bool:
    path = path or kernel_build()
    return (path / "kernel.elf").is_file() and (path / "iso_root").is_dir()


def newest_kernel_source_mtime() -> float:
    patterns = (
        "kernel/**/*.c",
        "kernel/**/*.h",
        "kernel/**/*.asm",
        "kernel/**/*.lds",
        "include/**/*.h",
        "uapi/**/*.h",
        "user/**/*.c",
        "user/**/*.h",
        "user/**/*.asm",
        "user/**/*.lds",
        "modules/*.c",
        "Makefile",
        "user/Makefile",
    )
    newest = 0.0
    for pattern in patterns:
        for path in KERNEL_REPO.glob(pattern):
            try:
                if path.is_file():
                    newest = max(newest, path.stat().st_mtime)
            except OSError:
                pass
    return newest


def build_kernel(force: bool = False) -> None:
    target = kernel_build()
    if kernel_ready(target) and not force:
        log(f"kernel: using {target}")
        try:
            built = (target / "kernel.elf").stat().st_mtime
        except OSError:
            built = 0.0
        if newest_kernel_source_mtime() > built:
            log(
                "kernel: warning: this build is older than the kernel sources; "
                "run 'make fuzz-build' for a fresh release build"
            )
        return
    LOG_DIR.mkdir(parents=True, exist_ok=True)
    log(f"kernel: building release kernel in {target} (this can take a few minutes)")
    started = time.time()
    rc = run_command(
        [
            host_tool("make", "MAKE"),
            "-C",
            subprocess_path(KERNEL_REPO),
            "SELFTEST=0",
            f"BUILD_DIR={subprocess_path(target)}",
            "iso",
        ],
        LOG_DIR / "kernel-build.log",
        timeout=3600,
    )
    if rc != 0:
        tail = (LOG_DIR / "kernel-build.log").read_text(errors="replace")[-4000:]
        raise SystemExit(f"kernel build failed (rc={rc}); tail:\n{tail}")
    log(f"kernel: built in {time.time() - started:.1f}s")


GUEST_CFLAGS = [
    "-std=gnu17",
    "-O2",
    "-g",
    "-ffreestanding",
    "-fstack-protector-strong",
    "-mstack-protector-guard=global",
    "-mstack-protector-guard-symbol=__stack_chk_guard",
    "-fno-pic",
    "-fno-pie",
    "-fno-asynchronous-unwind-tables",
    "-fno-unwind-tables",
    "-fno-optimize-sibling-calls",
    "-fcf-protection=none",
    "-mno-red-zone",
    "-mno-sse",
    "-mno-mmx",
    "-mno-80387",
    "-Wall",
    "-Wextra",
    "-Werror",
    "-Wmissing-prototypes",
    "-Wstrict-prototypes",
    "-Wold-style-definition",
    "-Wvla",
    "-Wpointer-arith",
    "-Wwrite-strings",
    "-Wshadow",
    "-Wundef",
]


def build_guest(force: bool = False) -> Path:
    GUEST_BUILD.mkdir(parents=True, exist_ok=True)
    objects: list[Path] = []

    guest_headers = [
        PROJECT / "guest" / "fuzzproto.h",
        KERNEL_REPO / "uapi" / "syscall.h",
        KERNEL_REPO / "user" / "include" / "userlib.h",
    ]
    for source in GUEST_SOURCES:
        obj = GUEST_BUILD / (Path(source).stem + ".o")
        objects.append(obj)
        dependencies = [PROJECT / "guest" / source, *guest_headers]
        if (
            not force
            and obj.exists()
            and all(obj.stat().st_mtime > dep.stat().st_mtime for dep in dependencies)
        ):
            continue
        cmd = (
            tool_argv("CC", "gcc")
            + GUEST_CFLAGS
            + [
                f"-I{subprocess_path(KERNEL_REPO)}",
                f"-I{subprocess_path(KERNEL_REPO / 'user' / 'include')}",
                f"-I{subprocess_path(PROJECT / 'guest')}",
                "-c",
                subprocess_path(PROJECT / "guest" / source),
                "-o",
                subprocess_path(obj),
            ]
        )
        result = subprocess.run(cmd, capture_output=True, text=True)
        if result.returncode != 0:
            raise SystemExit(f"guest compile failed for {source}:\n{result.stderr}")

    user_build = kernel_build() / "user"
    start_obj = user_build / "start.o"
    entry_obj = user_build / "entry.o"
    for obj in (start_obj, entry_obj):
        if not obj.exists():
            raise SystemExit(
                f"missing {obj}; run the kernel build first (it builds userland)"
            )

    elf = GUEST_BUILD / "fuzzsys.elf"
    cmd = tool_argv("LD", "ld") + [
        "-m",
        "elf_x86_64",
        "-nostdlib",
        "-static",
        "-no-pie",
        "-z",
        "noexecstack",
        "--build-id=none",
        "-T",
        subprocess_path(KERNEL_REPO / "user" / "user.lds"),
        "-o",
        subprocess_path(elf),
    ] + [subprocess_path(obj) for obj in objects] + [
        subprocess_path(start_obj),
        subprocess_path(entry_obj),
    ]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit(f"guest link failed:\n{result.stderr}")
    return elf


# ------------------------------------------------------------------------ boot


def pick_accel(requested: str) -> str:
    if requested != "auto":
        return requested
    try:
        os.close(os.open("/dev/kvm", os.O_RDWR))
        return "kvm"
    except OSError:
        return "tcg"


def fresh_disks() -> tuple[Path, Path]:
    """Recreate both ATA images so every boot starts from identical storage.

    The kernel probes the ATA bus during swap init; with no disks that probe
    costs ~25 s per boot, and reusing an image would make a replay depend on
    files a previous campaign left behind. Both are worth avoiding.
    """
    DISK_DIR.mkdir(parents=True, exist_ok=True)
    paths = []
    for name in ("swap", "kfs"):
        path = DISK_DIR / f"{name}.img"
        if path.exists():
            path.unlink()
        with path.open("wb") as handle:
            handle.truncate(16 * 1024 * 1024)
        paths.append(path)
    return paths[0], paths[1]


def qemu_argv(accel: str, iso: Path, swap: Path, kfs: Path) -> list[str]:
    if accel == "kvm":
        machine = ["-M", "q35,kernel-irqchip=split", "-accel", "kvm", "-cpu", "host"]
    else:
        machine = ["-M", "q35", "-accel", "tcg,thread=single", "-cpu", "max"]
    qemu = host_tool("qemu-system-x86_64", "QEMU")
    return [
        qemu,
        *machine,
        "-m",
        "512M",
        "-smp",
        "2",
        "-display",
        "none",
        "-monitor",
        "none",
        "-serial",
        "stdio",
        "-device",
        "piix3-ide,id=ide",
        "-drive",
        f"id=swap,if=none,format=raw,file={subprocess_path(swap)}",
        "-device",
        "ide-hd,drive=swap,bus=ide.0,unit=0",
        "-drive",
        f"id=kfs,if=none,format=raw,file={subprocess_path(kfs)}",
        "-device",
        "ide-hd,drive=kfs,bus=ide.0,unit=1",
        "-no-reboot",
        "-device",
        "isa-debug-exit,iobase=0x501,iosize=4",
        "-netdev",
        "user,id=net0",
        "-device",
        "virtio-net-pci,netdev=net0",
        "-cdrom",
        subprocess_path(iso),
        "-boot",
        "order=d",
    ]


def build_iso(seed: int, start: int, count: int, aggressive: bool) -> Path:
    ISO_DIR.mkdir(parents=True, exist_ok=True)
    name = f"f_{seed:016x}_{start:08x}_{count:08x}{'_a' if aggressive else ''}"
    iso = ISO_DIR / f"{name}.iso"
    windows_host = host_os_name() == "windows"
    iso_arg = posix_shell_path(iso) if windows_host else str(iso)
    cmd = [
        *shell_script_command(
            PROJECT / "tools" / "fuzziso.sh",
            [
                iso_arg,
                f"{seed:016x}",
                f"{start:08x}",
                f"{count:08x}",
            ]
            + (["a"] if aggressive else []),
        )
    ]
    env = dict(os.environ)
    env_path = posix_shell_path if windows_host else str
    env["KERNEL_REPO"] = env_path(KERNEL_REPO)
    env["BUILD_DIR"] = env_path(BUILD)
    env["ISO_ROOT"] = env_path(kernel_build() / "iso_root")
    env["GUEST_ELF"] = env_path(GUEST_BUILD / "fuzzsys.elf")
    result = subprocess.run(cmd, capture_output=True, text=True, env=env)
    if result.returncode != 0:
        raise SystemExit(f"ISO build failed:\n{result.stderr}")
    return iso


def parse_fault_lines(lines: list[str]) -> tuple[list[dict], list[dict]]:
    faults: list[dict] = []
    exits: list[dict] = []
    # search(), not match(): kernel console output from another CPU can be
    # interleaved into the middle of a guest line.
    fault_re = re.compile(
        r"\[FUZZ\] FAULT op=(\d+) nr=(\d+) args=(\S+?) ret=(-?\d+) "
        r"status=(-?\d+) progress=(\d+) batch=(\d+) n=(\d+)"
    )
    exit_re = re.compile(
        r"\[FUZZ\] EXIT op=(\d+) status=(-?\d+) batch=(\d+)"
    )
    for line in lines:
        match = fault_re.search(line)
        if match:
            faults.append(
                {
                    "op": int(match.group(1)),
                    "nr": int(match.group(2)),
                    "args": match.group(3).split(","),
                    "ret": int(match.group(4)),
                    "status": int(match.group(5)),
                    "progress": int(match.group(6)),
                    "batch": int(match.group(7)),
                    "batch_count": int(match.group(8)),
                }
            )
            continue
        match = exit_re.search(line)
        if match:
            exits.append(
                {
                    "op": int(match.group(1)),
                    "status": int(match.group(2)),
                    "batch": int(match.group(3)),
                }
            )
    return faults, exits


def parse_summary(lines: list[str]) -> dict:
    pattern = re.compile(
        r"\[FUZZ\] SUMMARY seed=(\S+) start=(\d+) requested=(\d+) ops=(\d+) "
        r"batches=(\d+) faults=(\d+) exits=(\d+)"
    )
    for line in lines:
        match = pattern.search(line)
        if match:
            return {
                "seed": match.group(1),
                "start": int(match.group(2)),
                "requested": int(match.group(3)),
                "ops": int(match.group(4)),
                "batches": int(match.group(5)),
                "faults": int(match.group(6)),
                "exits": int(match.group(7)),
            }
    return {}


def parse_log(text: str) -> dict:
    # Split on newlines only: a fuzzed write can emit \r, \x0b or \x0c, and
    # str.splitlines() would treat those as record separators.
    lines = [line.rstrip("\r") for line in text.split("\n")]
    detail = ""
    panic_lines: list[str] = []
    panic = False
    for index, line in enumerate(lines):
        if PANIC_BANNER in line:
            panic = True
            for follow in lines[index + 1 : index + 40]:
                if follow.startswith("detail:") and not detail:
                    detail = follow
                if follow.startswith(("[EXC]", "[TRACE]", "detail:")):
                    panic_lines.append(follow)
                if len(panic_lines) >= 8:
                    break
    batches = [line for line in lines if "[FB] base=" in line]
    last_batch = None
    if batches:
        match = re.search(r"\[FB\] base=(\d+) n=(\d+)", batches[-1])
        if match:
            last_batch = (int(match.group(1)), int(match.group(2)))
    boot_line = next((line for line in lines if line.startswith("[FUZZ] boot")), "")
    done = "[FUZZ] done" in text or BOOT_DONE_RE.search(text) is not None
    abort_match = re.search(r"\[FUZZ\] ABORT reason=(\S+)", text)
    faults, exits = parse_fault_lines(lines)
    exception_lines = [
        line.strip()
        for line in lines
        if "terminated vector=" in line
    ]
    for fault in faults:
        # A batch has exactly one runner; if the kernel logged a CPL3 exception
        # in this boot, the batch that did not finish died of that exception.
        # Otherwise it was reaped by something benign (container CPU quota,
        # fuzzed exit, seccomp denial).
        fault["kind"] = "exception" if exception_lines else "terminated"
    return {
        "exceptions": exception_lines,
        "panic": panic,
        "panic_detail": detail,
        "panic_lines": panic_lines,
        "boot_line": boot_line,
        "batches": len(batches),
        "last_batch": last_batch,
        "done": done,
        "abort": abort_match.group(1) if abort_match else "",
        "faults": faults,
        "early_exits": exits,
        "summary": parse_summary(lines),
    }


def run_once(
    seed: int,
    start: int,
    count: int,
    aggressive: bool = False,
    accel: str = "auto",
    timeout: float = 90.0,
) -> RunResult:
    iso = build_iso(seed, start, count, aggressive)
    LOG_DIR.mkdir(parents=True, exist_ok=True)
    log_path = LOG_DIR / f"{iso.stem}.log"
    if log_path.exists():
        log_path.unlink()

    accel = pick_accel(accel)
    swap, kfs = fresh_disks()
    started = time.time()
    with log_path.open("wb") as sink:
        process = subprocess.Popen(
            qemu_argv(accel, iso, swap, kfs),
            stdout=sink,
            stderr=subprocess.STDOUT,
            **popen_options(),
        )
        timed_out = False

        def stop() -> None:
            stop_process(process)

        while True:
            if process.poll() is not None:
                break
            if time.time() - started > timeout:
                timed_out = True
                stop()
                break
            if log_path.exists() and log_path.stat().st_size > 0:
                tail = log_path.read_text(errors="replace")
                if PANIC_BANNER in tail:
                    # The banner reaches the host before the detail and trace
                    # lines. Give the kernel a moment to flush them, otherwise
                    # the finding loses its signature and looks like a
                    # different crash on every run.
                    deadline = time.time() + 1.0
                    while time.time() < deadline:
                        time.sleep(0.05)
                        tail = log_path.read_text(errors="replace")
                        _, _, after = tail.partition(PANIC_BANNER)
                        if "detail:" in after and "[TRACE]" in after:
                            break
                    stop()
                    break
                if BOOT_DONE_RE.search(tail):
                    stop()
                    break
            time.sleep(0.05)
    elapsed = time.time() - started

    text = log_path.read_text(errors="replace")
    parsed = parse_log(text)
    boot = parsed["boot_line"]
    if boot:
        got_seed = re.search(r"seed=(0x[0-9a-f]+)", boot)
        got_start = re.search(r"start=(\d+)", boot)
        got_count = re.search(r"count=(\d+)", boot)
        got = (
            int(got_seed.group(1), 16) if got_seed else None,
            int(got_start.group(1)) if got_start else None,
            int(got_count.group(1)) if got_count else None,
        )
        if got != (seed, start, count):
            raise SystemExit(
                "guest did not adopt the requested window: asked "
                f"{(seed, start, count)}, boot line says {got}: {boot}"
            )
    return RunResult(
        seed=seed,
        start=start,
        count=count,
        log_path=log_path,
        elapsed=elapsed,
        qemu_rc=process.returncode,
        timed_out=timed_out,
        **parsed,
    )


# --------------------------------------------------------------------- bisect


class BudgetExhausted(RuntimeError):
    pass


def bisect(
    seed: int,
    start: int,
    count: int,
    aggressive: bool,
    accel: str,
    timeout: float,
    first: RunResult | None = None,
    budget: list[int] | None = None,
) -> tuple[int, int, RunResult] | None:
    """Shrink a panicking window to the smallest reproducing [start, count)."""

    def attempt(lo: int, span: int) -> RunResult:
        if budget is not None:
            budget[0] -= 1
            if budget[0] < 0:
                raise BudgetExhausted
        result = run_once(seed, lo, span, aggressive, accel, timeout)
        log(
            f"  bisect: [{lo}, {lo + span}) panicked={result.panic} "
            f"{result.elapsed:.1f}s"
        )
        return result

    result = first if first is not None else attempt(start, count)
    if result is None or not result.panic:
        return None

    while count > 1:
        left = (count + 1) // 2
        first_half = attempt(start, left)
        if first_half.panic:
            result = first_half
            count = left
            continue
        second_half = attempt(start + left, count - left)
        if second_half.panic:
            result = second_half
            start = start + left
            count = count - left
            continue
        # Neither half panics on its own: the window needs accumulated kernel
        # state, so this combined prefix is already minimal for bisection.
        log("  bisect: panic needs the combined window; keeping it")
        break
    return start, count, result


# ------------------------------------------------------------------- findings


def syscall_label(nr: int) -> str:
    return SYSCALL_NAMES.get(nr, f"sys{nr}")


def write_finding(
    result: RunResult,
    seed: int,
    start: int,
    count: int,
    deterministic: bool,
    log_source: Path | None = None,
) -> Path:
    FINDINGS.mkdir(parents=True, exist_ok=True)
    signature = result.signature
    signature = f"panic-{signature}"
    target = FINDINGS / signature
    target.mkdir(parents=True, exist_ok=True)

    meta = {
        "kind": "kernel-panic",
        "signature": signature,
        "seed": f"0x{seed:016x}",
        "start": start,
        "count": count,
        "deterministic": deterministic,
        "elapsed_seconds": round(result.elapsed, 2),
        "panic_detail": result.panic_detail,
        "panic_lines": result.panic_lines,
        "last_batch": result.last_batch,
        "log": "log.txt",
    }
    (target / "meta.json").write_text(json.dumps(meta, indent=2) + "\n")
    shutil.copyfile(log_source or result.log_path, target / "log.txt")
    repro = (
        "#!/bin/sh\n"
        "# Replay this finding: one boot of the minimized window.\n"
        "set -eu\n"
        f"cd {shlex.quote(str(PROJECT))}\n"
        "if command -v python3 >/dev/null 2>&1; then PY=python3; "
        "else PY=python; fi\n"
        f'exec "$PY" tools/campaign.py replay --seed 0x{seed:016x} '
        f"--start {start} --count {count}\n"
    )
    (target / "repro.sh").write_text(repro)
    (target / "repro.sh").chmod(0o755)
    return target


def write_user_finding(
    result: RunResult, fault: dict, seed: int, deterministic: bool
) -> Path:
    """File a syscall that killed the runner process in user mode."""
    FINDINGS.mkdir(parents=True, exist_ok=True)
    basis = f"user|{fault['nr']}|{fault['status']}|{fault['ret']}"
    signature = "user-" + hashlib.sha256(basis.encode()).hexdigest()[:12]
    target = FINDINGS / signature
    target.mkdir(parents=True, exist_ok=True)
    detail = (
        result.exceptions[0]
        if result.exceptions
        else f"runner died with status {fault['status']}"
    )
    meta = {
        "kind": "user-exception",
        "signature": signature,
        "seed": f"0x{seed:016x}",
        "start": fault["op"],
        "count": 1,
        "op": fault["op"],
        "syscall": syscall_label(fault["nr"]),
        "syscall_nr": fault["nr"],
        "args": fault["args"],
        "ret": fault["ret"],
        "status": fault["status"],
        "deterministic": deterministic,
        "detail": detail,
        "exception_lines": result.exceptions[:4],
        "log": "log.txt",
    }
    (target / "meta.json").write_text(json.dumps(meta, indent=2) + "\n")
    shutil.copyfile(result.log_path, target / "log.txt")
    repro = (
        "#!/bin/sh\n"
        "# Replay this finding: the single operation that killed the runner.\n"
        "set -eu\n"
        f"cd {shlex.quote(str(PROJECT))}\n"
        "if command -v python3 >/dev/null 2>&1; then PY=python3; "
        "else PY=python; fi\n"
        f'exec "$PY" tools/campaign.py replay --seed 0x{seed:016x} '
        f"--start {fault['op']} --count 1\n"
    )
    (target / "repro.sh").write_text(repro)
    (target / "repro.sh").chmod(0o755)
    return target


def probe_operation(seed: int, op_index: int, timeout: float, accel: str) -> str:
    """Describe one operation by asking the guest to run exactly that index."""
    result = run_once(seed, op_index, 1, False, accel, timeout)
    for fault in result.faults:
        return (
            f"{syscall_label(fault['nr'])} (nr={fault['nr']}) "
            f"args={','.join(fault['args'])}"
        )
    if result.panic:
        return "operation still panics in isolation"
    return "operation completed without a user-visible fault"


def write_index(entries: list[dict]) -> Path:
    FINDINGS.mkdir(parents=True, exist_ok=True)
    index = FINDINGS / "index.md"
    lines = ["# Fuzz findings", ""]
    if not entries:
        lines.append("No findings recorded.")
    for entry in entries:
        lines.append(f"## {entry['signature']}")
        lines.append("")
        lines.append(f"- kind: {entry['kind']}")
        lines.append(f"- detail: {entry['detail']}")
        if entry.get("resolution"):
            lines.append(f"- status: {entry['resolution']}")
        lines.append(
            f"- window: seed=0x{entry['seed']:016x} start={entry['start']} "
            f"count={entry['count']}"
        )
        if entry.get("operation"):
            lines.append(f"- operation: {entry['operation']}")
        lines.append(f"- log: `{entry['log']}`")
        lines.append("")
    index.write_text("\n".join(lines) + "\n")
    return index


# ------------------------------------------------------------------- campaign


def campaign(args: argparse.Namespace) -> int:
    build_kernel()
    build_guest()

    seed = args.seed
    total_ops = args.ops
    chunk = min(args.chunk, total_ops)
    base = 0
    budget = [args.budget] if args.budget else None
    entries: list[dict] = []
    guest_faults: dict[int, int] = {}
    terminated: dict[int, int] = {}
    user_findings: set[str] = set()
    boot_seconds: list[float] = []

    log(
        f"campaign: seed=0x{seed:016x} ops={total_ops} chunk={chunk} "
        f"accel={pick_accel(args.accel)}"
    )
    try:
        while base < total_ops:
            span = min(chunk, total_ops - base)
            result = run_once(
                seed, base, span, args.aggressive, args.accel, args.timeout
            )
            boot_seconds.append(result.elapsed)
            summary = result.summary
            executed = summary.get("ops", span)
            faults = len(result.faults)
            for fault in result.faults:
                if fault["kind"] != "exception":
                    terminated[fault["nr"]] = terminated.get(fault["nr"], 0) + 1
                    continue
                guest_faults[fault["nr"]] = guest_faults.get(fault["nr"], 0) + 1
                confirm = run_once(
                    seed, fault["op"], 1, args.aggressive, args.accel, args.timeout
                )
                reproduced = any(f["kind"] == "exception" for f in confirm.faults)
                path = write_user_finding(result, fault, seed, reproduced)
                if path.name not in user_findings:
                    user_findings.add(path.name)
                    entries.append(
                        {
                            "kind": "user-exception",
                            "signature": path.name,
                            "detail": result.exceptions[0]
                            if result.exceptions
                            else "runner died",
                            "seed": seed,
                            "start": fault["op"],
                            "count": 1,
                            "operation": (
                                f"{syscall_label(fault['nr'])} "
                                f"(nr={fault['nr']}) args="
                                + ",".join(fault["args"])
                            ),
                            "log": str(path / "log.txt"),
                        }
                    )
                    log(
                        f"campaign: user-exception finding {path.name} op="
                        f"{fault['op']} {syscall_label(fault['nr'])} "
                        f"deterministic={reproduced}"
                    )
            log(
                f"campaign: [{base}, {base + span}) {result.elapsed:.1f}s "
                f"ops={executed} batches={result.batches} "
                f"guest_faults={faults} panic={result.panic}"
                + (f" timed_out={result.timed_out}" if result.timed_out else "")
            )

            if result.panic:
                log(f"campaign: panic detail: {result.panic_detail}")
                minimal = bisect(
                    seed,
                    base,
                    span,
                    args.aggressive,
                    args.accel,
                    args.timeout,
                    first=result,
                    budget=budget,
                )
                if minimal is None:
                    log("campaign: panic did not reproduce; treating as flaky")
                    base += span
                    continue
                m_start, m_count, m_result = minimal
                # Preserve the panicking boot's log before the confirmation
                # run reuses the same window and overwrites its log path.
                panic_log: Path | None = None
                if m_result.log_path.exists():
                    panic_log = LOG_DIR / (
                        f"{m_result.log_path.stem}.panic-{time.time_ns()}.log"
                    )
                    try:
                        shutil.copyfile(m_result.log_path, panic_log)
                    except OSError as error:
                        log(f"campaign: could not preserve panic log: {error}")
                        panic_log = None
                confirm = run_once(
                    seed, m_start, m_count, args.aggressive, args.accel, args.timeout
                )
                deterministic = confirm.panic
                operation = ""
                if m_count == 1:
                    operation = probe_operation(
                        seed, m_start, args.timeout, args.accel
                    )
                path = write_finding(
                    m_result, seed, m_start, m_count, deterministic,
                    log_source=panic_log,
                )
                if panic_log is not None:
                    try:
                        panic_log.unlink()
                    except OSError:
                        pass
                entry = {
                    "kind": "kernel-panic",
                    "signature": path.name,
                    "detail": m_result.panic_detail or "panic without detail line",
                    "seed": seed,
                    "start": m_start,
                    "count": m_count,
                    "operation": operation,
                    "log": str(path / "log.txt"),
                }
                if not any(e["signature"] == entry["signature"] for e in entries):
                    entries.append(entry)
                    log(
                        f"campaign: finding {path.name} window=({m_start}, "
                        f"{m_count}) deterministic={deterministic}"
                    )
                base = m_start + max(m_count, 1)
            else:
                if result.abort:
                    log(f"campaign: harness aborted: {result.abort}")
                elif not result.done and not result.timed_out:
                    log("campaign: boot ended without the completion marker")
                base += span
    except BudgetExhausted:
        log("campaign: bisection budget exhausted")

    index = write_index(entries)
    avg = sum(boot_seconds) / len(boot_seconds) if boot_seconds else 0.0
    log("")
    log(f"campaign: {len(boot_seconds)} boots, avg {avg:.1f}s each")
    log(f"campaign: {len(entries)} kernel-panic finding(s)")
    if guest_faults:
        names = ", ".join(
            f"{syscall_label(nr)}={count}" for nr, count in sorted(guest_faults.items())
        )
        log(f"campaign: user-mode exceptions by syscall: {names}")
    if terminated:
        names = ", ".join(
            f"{syscall_label(nr)}={count}" for nr, count in sorted(terminated.items())
        )
        log(f"campaign: benched batches (quota/exit/seccomp kills): {names}")
    log(f"campaign: index written to {index}")
    return 0 if not entries else 1


# ------------------------------------------------------------------------ CLI


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument(
        "--kernel-build",
        default="",
        metavar="DIR",
        help=(
            "kernel build directory (default: newest release build under "
            "build/; KERNEL_BUILD_DIR also works)"
        ),
    )
    sub = parser.add_subparsers(dest="command", required=True)

    build = sub.add_parser(
        "build", parents=[common], help="build the kernel, guest, and nothing else"
    )
    build.add_argument("--force", action="store_true")

    run = sub.add_parser("run", parents=[common], help="boot one window")
    run.add_argument("--seed", type=lambda v: int(v, 0), default=1)
    run.add_argument("--start", type=int, default=0)
    run.add_argument("--count", type=int, default=2000)
    run.add_argument("--aggressive", action="store_true")
    run.add_argument("--accel", default="auto", choices=["auto", "tcg", "kvm"])
    run.add_argument("--timeout", type=float, default=90.0)

    camp = sub.add_parser(
        "campaign", parents=[common], help="run a campaign and bisect panics"
    )
    camp.add_argument("--seed", type=lambda v: int(v, 0), default=1)
    camp.add_argument("--ops", type=int, default=2000)
    camp.add_argument("--chunk", type=int, default=2000)
    camp.add_argument("--aggressive", action="store_true")
    camp.add_argument("--accel", default="auto", choices=["auto", "tcg", "kvm"])
    camp.add_argument("--timeout", type=float, default=90.0)
    camp.add_argument("--budget", type=int, default=0, help="max bisection boots")

    shrink = sub.add_parser(
        "bisect", parents=[common], help="bisect an already-panicking window"
    )
    shrink.add_argument("--seed", type=lambda v: int(v, 0), required=True)
    shrink.add_argument("--start", type=int, required=True)
    shrink.add_argument("--count", type=int, required=True)
    shrink.add_argument("--aggressive", action="store_true")
    shrink.add_argument("--accel", default="auto", choices=["auto", "tcg", "kvm"])
    shrink.add_argument("--timeout", type=float, default=90.0)

    replay = sub.add_parser(
        "replay", parents=[common], help="replay a window or a finding"
    )
    replay.add_argument("--finding")
    replay.add_argument("--seed", type=lambda v: int(v, 0))
    replay.add_argument("--start", type=int, default=0)
    replay.add_argument("--count", type=int, default=1)
    replay.add_argument("--accel", default="auto", choices=["auto", "tcg", "kvm"])
    replay.add_argument("--timeout", type=float, default=90.0)

    summary = sub.add_parser(
        "report", parents=[common], help="rebuild findings/index.md"
    )
    summary.add_argument("--accel", default="auto", choices=["auto", "tcg", "kvm"])
    summary.add_argument("--timeout", type=float, default=90.0)

    args = parser.parse_args(argv)
    if args.kernel_build:
        os.environ["KERNEL_BUILD_DIR"] = args.kernel_build

    if args.command == "build":
        build_kernel(force=args.force)
        path = build_guest(force=args.force)
        log(f"guest: {path}")
        return 0

    if args.command == "run":
        build_kernel()
        build_guest()
        result = run_once(
            args.seed, args.start, args.count, args.aggressive, args.accel, args.timeout
        )
        log((result.boot_line or "(no boot line)"))
        log(
            f"run: {result.elapsed:.1f}s panic={result.panic} done={result.done} "
            f"batches={result.batches} summary={result.summary}"
        )
        if result.panic:
            log(f"panic: {result.panic_detail}")
            for line in result.panic_lines[:6]:
                log(f"  {line}")
        for fault in result.faults[:8]:
            log(
                f"guest fault: op={fault['op']} {syscall_label(fault['nr'])} "
                f"args={','.join(fault['args'])} status={fault['status']}"
            )
        return 0

    if args.command == "campaign":
        return campaign(args)

    if args.command == "bisect":
        build_kernel()
        build_guest()
        minimal = bisect(
            args.seed, args.start, args.count, args.aggressive, args.accel,
            args.timeout,
        )
        if minimal is None:
            log("bisect: the window did not panic")
            return 1
        start, count, result = minimal
        log(f"bisect: minimal window start={start} count={count}")
        log(f"bisect: detail: {result.panic_detail}")
        return 0

    if args.command == "replay":
        build_kernel()
        build_guest()
        seed, start, count = args.seed, args.start, args.count
        if args.finding:
            meta = json.loads((Path(args.finding) / "meta.json").read_text())
            seed = int(meta["seed"], 0)
            start = int(meta["start"])
            count = int(meta["count"])
        if seed is None:
            raise SystemExit("replay needs --finding or --seed")
        result = run_once(seed, start, count, False, args.accel, args.timeout)
        log(f"replay: panic={result.panic} detail={result.panic_detail}")
        log(f"replay: log {result.log_path}")
        return 0

    if args.command == "report":
        entries = []
        for meta_path in sorted(FINDINGS.glob("*/meta.json")):
            meta = json.loads(meta_path.read_text())
            entries.append(
                {
                    "kind": meta.get("kind", "kernel-panic"),
                    "signature": meta.get("signature", meta_path.parent.name),
                    "detail": meta.get("panic_detail", ""),
                    "resolution": meta.get("resolution"),
                    "seed": int(meta["seed"], 0),
                    "start": meta["start"],
                    "count": meta["count"],
                    "log": str(meta_path.parent / "log.txt"),
                }
            )
        path = write_index(entries)
        log(f"report: {len(entries)} finding(s); index at {path}")
        return 0

    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
