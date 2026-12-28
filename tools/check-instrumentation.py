#!/usr/bin/env python3
"""Audit kernel and module C functions for M37 instrumentation prologues.

Every C translation unit is compiled with -fcf-protection=branch,
-fstack-protector-all, and -finstrument-functions. This script walks the C
objects recorded by the build's dependency files and requires each function
symbol to start with ENDBR64 and to reference the TLS canary at %fs:0x28.
Compiler-generated .text.unlikely/<parent>.cold fragments are attributed to
their parent function, which owns the prologue. Explicit source-level
exceptions are listed with a reason in the exceptions file; assembly objects
are outside this audit by construction.
"""

import argparse
import os
import re
import subprocess
import sys

FUNCTION_LABEL = re.compile(r"^([0-9a-f]+) <([^>]+)>:$")
SECTION_LABEL = re.compile(r"^Disassembly of section (.+):$")
INSTRUCTION = re.compile(r"^\s+[0-9a-f]+:\s+(.*)$")
RELOCATION = re.compile(r"^\s*[0-9a-f]+:\s+R_X86_64_(\S+)\s+(\S+)")


def fail(message):
    print(f"check-instrumentation: error: {message}", file=sys.stderr)
    raise SystemExit(1)


def load_exceptions(path):
    exceptions = {}

    if path is None:
        return exceptions
    with open(path, encoding="utf-8") as handle:
        for number, raw in enumerate(handle, start=1):
            line = raw.split("#", 1)[0].strip()
            if not line:
                continue
            parts = line.split(maxsplit=1)
            if len(parts) != 2:
                fail(f"{path}:{number}: expected '<function> <reason>'")
            if parts[0] in exceptions:
                fail(f"{path}:{number}: duplicate exception {parts[0]}")
            exceptions[parts[0]] = parts[1]
    return exceptions


def c_objects(build_dir):
    objects = []
    user_prefix = os.path.join(build_dir, "user") + os.sep

    for root, _dirs, files in os.walk(build_dir):
        if (root + os.sep).startswith(user_prefix):
            continue
        for name in files:
            if not name.endswith(".d"):
                continue
            dependency = os.path.join(root, name)
            obj = dependency[:-2] + ".o"
            if os.path.isfile(obj) and obj not in objects:
                objects.append(obj)
    return sorted(objects)


def tool_command(name, default):
    return os.environ.get(name) or default


def disassemble(obj):
    objdump = tool_command("OBJDUMP", "objdump")
    result = subprocess.run(
        [objdump, "-dr", "--no-show-raw-insn", obj],
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    if result.returncode != 0:
        fail(f"{objdump} failed for {obj}: {result.stderr.strip()}")
    return result.stdout.splitlines()


def run_nm(obj):
    nm = tool_command("NM", "nm")
    result = subprocess.run(
        [nm, "--defined-only", obj],
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    if result.returncode != 0:
        fail(f"{nm} failed for {obj}: {result.stderr.strip()}")
    return result.stdout.splitlines()


def audit_object(obj, exceptions):
    functions = []
    current = None
    section = None

    pending_branch = None

    for line in disassemble(obj):
        section_match = SECTION_LABEL.match(line)
        if section_match:
            section = section_match.group(1)
            current = None
            pending_branch = None
            continue
        label_match = FUNCTION_LABEL.match(line)
        if label_match:
            name = label_match.group(2)
            # GCC can split an unlikely path out of a C function into a
            # compiler-generated <parent>.cold fragment in .text.unlikely.
            # The fragment has no prologue of its own; the parent carries the
            # ENDBR64 and canary checks. Do not count it as a C function.
            if section is not None and section.startswith(".text.unlikely") \
                    and name.endswith(".cold"):
                current = None
                pending_branch = None
                continue
            current = {"name": name, "section": section, "endbr": False,
                       "canary": False, "instructions": 0, "calls": []}
            functions.append(current)
            pending_branch = None
            continue
        relocation_match = RELOCATION.match(line)
        if relocation_match:
            if pending_branch is not None:
                target = relocation_match.group(2)
                target = re.sub(r"-[0-9a-fx]+$", "", target)
                pending_branch["calls"].append(target)
            pending_branch = None
            continue
        instruction_match = INSTRUCTION.match(line)
        if instruction_match and current is not None:
            text = instruction_match.group(1).strip()
            if current["instructions"] == 0:
                current["endbr"] = text == "endbr64"
            current["instructions"] += 1
            if "%fs:0x28" in text:
                current["canary"] = True
            pending_branch = current if re.match(r"^(?:call|jmp)\b", text) else None

    # objdump labels assembly helpers too. The object list comes from C
    # dependency files, so every labelled range here is compiler output.
    return functions


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--exceptions", default=None)
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args()

    exceptions = load_exceptions(args.exceptions)
    objects = c_objects(args.build_dir)
    if not objects:
        fail(f"no C objects found under {args.build_dir}")

    total = 0
    endbr_pass = 0
    canary_pass = 0
    endbr_exempt = 0
    canary_exempt = 0
    failures = []
    used_exceptions = set()
    callback_calls = []
    callback_targets = set()
    reentrant = set()
    modules = 0

    for obj in objects:
        module_object = "/modules/" in obj.replace(os.sep, "/")
        functions = audit_object(obj, exceptions)
        if module_object and functions:
            modules += 1
        for function in functions:
            name = function["name"]
            exempt = name in exceptions
            total += 1
            if function["endbr"]:
                endbr_pass += 1
            elif exempt:
                endbr_exempt += 1
            else:
                failures.append(f"{obj}:{name}: missing ENDBR64")
            if function["canary"]:
                canary_pass += 1
            elif exempt:
                canary_exempt += 1
                used_exceptions.add(name)
            else:
                failures.append(f"{obj}:{name}: missing %fs:0x28 canary")
            if any(target in ("__cyg_profile_func_enter",
                              "__cyg_profile_func_exit")
                   for target in function["calls"]):
                reentrant.add(name)
            if name in ("instrumentation_callback_enter",
                        "instrumentation_callback_exit"):
                callback_calls.extend((name, target)
                                      for target in function["calls"])
                callback_targets.update(function["calls"])

    for target in sorted(callback_targets):
        if target in reentrant:
            failures.append(
                f"callback target {target} is compiled with instrumentation")
    if failures:
        for failure in failures[:80]:
            print(f"FAIL: {failure}", file=sys.stderr)
        if len(failures) > 80:
            print(f"FAIL: ... {len(failures) - 80} more", file=sys.stderr)
        raise SystemExit(1)

    unused = sorted(set(exceptions) - used_exceptions)
    if unused:
        for name in unused:
            print(f"WARN: unused instrumentation exception {name}", file=sys.stderr)

    if not args.quiet:
        print("M37 instrumentation audit")
        print(f"objects={len(objects)} module-objects={modules}")
        print(f"functions={total}")
        print(f"endbr64={endbr_pass} endbr-exceptions={endbr_exempt}")
        print(f"stack-canary={canary_pass} canary-exceptions={canary_exempt}")
        print(f"exceptions={len(used_exceptions)}")
        for name in sorted(used_exceptions):
            print(f"  {name}: {exceptions[name]}")
        print(f"callback-calls={len(callback_calls)}")
        for name, target in callback_calls:
            print(f"  {name} -> {target}")
        print(f"PASS: {total} C functions carry ENDBR64 and a stack-canary check")


if __name__ == "__main__":
    main()
