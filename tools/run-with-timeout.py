#!/usr/bin/env python3
"""Run a command with a wall-clock timeout and portable process-tree teardown.

Usage: run-with-timeout.py <seconds> -- <command> [args...]

Exit status is the child's status, 124 when the timeout expires, or
128+signal when interrupted. QEMU's isa-debug-exit statuses (33/35) are
preserved unchanged.
"""

import os
import signal
import subprocess
import sys
import time


class Interrupted(Exception):
    def __init__(self, signum):
        super().__init__(signum)
        self.signum = signum


def signal_process_tree(process, signum, windows=False):
    if os.name != "nt":
        try:
            os.killpg(os.getpgid(process.pid), signum)
            return
        except (OSError, ProcessLookupError):
            pass
        try:
            process.send_signal(signum)
        except OSError:
            pass
        return
    if windows and process.poll() is None:
        # Best-effort tree teardown on Windows; terminate/kill below remain
        # the portable fallback.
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
        if signum == signal.SIGKILL:
            process.kill()
        else:
            process.terminate()
    except OSError:
        pass


def stop_process(process):
    if process.poll() is not None:
        return
    if os.name != "nt":
        signal_process_tree(process, signal.SIGTERM)
    else:
        signal_process_tree(process, signal.SIGTERM, windows=True)
    try:
        process.wait(timeout=2.0)
        return
    except subprocess.TimeoutExpired:
        pass
    if os.name != "nt":
        signal_process_tree(process, signal.SIGKILL)
    else:
        signal_process_tree(process, signal.SIGKILL, windows=True)
    try:
        process.wait(timeout=5.0)
    except subprocess.TimeoutExpired:
        pass


def status_from_returncode(returncode):
    if returncode is None:
        return 1
    if returncode < 0:
        return 128 + (-returncode)
    return returncode


def main(argv):
    if len(argv) < 4 or argv[2] != "--":
        print(
            "usage: run-with-timeout.py <seconds> -- <command> [args...]",
            file=sys.stderr,
        )
        return 2
    try:
        timeout = float(argv[1])
    except ValueError:
        print(f"run-with-timeout: invalid timeout: {argv[1]}", file=sys.stderr)
        return 2
    command = argv[3:]
    if timeout < 0:
        print("run-with-timeout: timeout must be non-negative", file=sys.stderr)
        return 2

    def handler(signum, _frame):
        raise Interrupted(signum)

    old_handlers = {}
    for signum in (signal.SIGINT, signal.SIGTERM):
        try:
            old_handlers[signum] = signal.getsignal(signum)
            signal.signal(signum, handler)
        except (OSError, ValueError):
            pass

    popen_kwargs = {}
    if os.name != "nt":
        popen_kwargs["start_new_session"] = True
    else:
        creationflags = getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
        if creationflags:
            popen_kwargs["creationflags"] = creationflags

    try:
        process = subprocess.Popen(command, **popen_kwargs)
    except OSError as error:
        for signum, old in old_handlers.items():
            signal.signal(signum, old)
        print(f"run-with-timeout: cannot run {command[0]}: {error}", file=sys.stderr)
        return 127

    try:
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                stop_process(process)
                return 124
            try:
                return status_from_returncode(process.wait(timeout=remaining))
            except subprocess.TimeoutExpired:
                stop_process(process)
                return 124
    except Interrupted as interrupted:
        stop_process(process)
        return 128 + interrupted.signum
    finally:
        for signum, old in old_handlers.items():
            try:
                signal.signal(signum, old)
            except (OSError, ValueError):
                pass


if __name__ == "__main__":
    sys.exit(main(sys.argv))
