#!/usr/bin/env python3
"""Symbolize and summarize an M52 trace-pc coverage dump.

The kernel emits a versioned, checksummed text block on the serial console.
This tool parses the last complete block, verifies its checksum, maps normalized
program counters back to link-time addresses, and derives:

  * line coverage from the source lines that contain instrumented basic blocks;
  * branch coverage from direct conditional jumps whose two successors are
    instrumented blocks and whose (from, to) edges appear in the dump.

The universe of instrumented blocks is recovered from the COVERAGE=1 ELF by
locating every call to __sanitizer_cov_trace_pc; it is not guessed from the
observed set. Coverage therefore reflects the self-test paths that actually
executed, not the input space of the kernel.

Usage:
    coverage-report.py --log build/.../logs/bios-kvm-coverage.log \\
        --kernel build/.../kernel.elf \\
        --report m52-coverage.md --json m52-coverage.json \\
        --baseline docs/coverage-baseline.json

Exit status is 0 on success, 1 on malformed evidence, and 2 when a recorded
baseline regresses beyond the requested tolerance.
"""

import argparse
import bisect
import json
import os
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

REPORT_SCHEMA = 1
DEFAULT_TOLERANCE = 0.5

BEGIN_RE = re.compile(
    r"^\[COVERAGE\] BEGIN version=(\d+) magic=0x([0-9a-fA-F]+) "
    r"build=(\S*) base=0x([0-9a-fA-F]+) ranges=(\d+) pcs=(\d+) "
    r"edges=(\d+) lost_pcs=(\d+) lost_edges=(\d+)$")
RANGE_RE = re.compile(
    r"^\[COVERAGE\] R id=(\d+) name=(\S*) start=0x([0-9a-fA-F]+) "
    r"end=0x([0-9a-fA-F]+) pcs=(\d+) edges=(\d+) hits=(\d+)$")
PC_RE = re.compile(r"^\[COVERAGE\] P seq=(\d+)((?: [0-9a-fA-F]{16}:\d+)+)$")
EDGE_RE = re.compile(
    r"^\[COVERAGE\] E seq=(\d+)"
    r"((?: [0-9a-fA-F]{16}:[0-9a-fA-F]{16}:\d+)+)$")
END_RE = re.compile(
    r"^\[COVERAGE\] END version=(\d+) magic=0x([0-9a-fA-F]+) "
    r"chunks=(\d+) checksum=0x([0-9a-fA-F]+)$")
INSTRUCTION_RE = re.compile(
    r"^\s*([0-9a-fA-F]+):\s+([a-zA-Z0-9_.]+)\s*(.*)$")
FUNCTION_RE = re.compile(r"^([0-9a-fA-F]+) <([^>]+)>:$")
SECTION_RE = re.compile(r"^Disassembly of section (.+):$")
LOCATION_RE = re.compile(r"^(.*):(\d+)(?: \(discriminator \d+\))?$")

CALLBACK_SYMBOL = "__sanitizer_cov_trace_pc"
FNV_OFFSET = 0xCBF29CE484222325
FNV_PRIME = 0x100000001B3
OFFSET_MASK = (1 << 56) - 1


class ReportError(Exception):
    pass


def fail(message):
    raise ReportError(message)


def fnv_update(checksum, line):
    for byte in line.encode("utf-8"):
        checksum ^= byte
        checksum = (checksum * FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
    checksum ^= ord("\n")
    checksum = (checksum * FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
    return checksum


def parse_dump(path):
    lines = Path(path).read_text(encoding="utf-8", errors="replace").splitlines()
    blocks = []
    current = None

    for line in lines:
        if line.startswith("[COVERAGE] BEGIN "):
            match = BEGIN_RE.match(line)
            if not match:
                fail(f"{path}: malformed BEGIN line: {line}")
            current = {
                "begin": line,
                "version": int(match.group(1)),
                "magic": int(match.group(2), 16),
                "build_id": match.group(3),
                "runtime_base": int(match.group(4), 16),
                "range_count": int(match.group(5)),
                "pc_count": int(match.group(6)),
                "edge_count": int(match.group(7)),
                "lost_pcs": int(match.group(8)),
                "lost_edges": int(match.group(9)),
                "ranges": [],
                "pcs": [],
                "edges": [],
                "payload": [],
                "chunks": 0,
                "end": None,
            }
            continue
        if current is None:
            continue
        if line.startswith("[COVERAGE] R "):
            match = RANGE_RE.match(line)
            if not match:
                fail(f"{path}: malformed R line: {line}")
            current["ranges"].append({
                "id": int(match.group(1)),
                "name": match.group(2),
                "start": int(match.group(3), 16),
                "end": int(match.group(4), 16),
                "pcs": int(match.group(5)),
                "edges": int(match.group(6)),
                "hits": int(match.group(7)),
            })
            current["payload"].append(line)
            continue
        if line.startswith("[COVERAGE] P "):
            match = PC_RE.match(line)
            if not match:
                fail(f"{path}: malformed P line: {line}")
            if int(match.group(1)) != current["chunks"]:
                fail(f"{path}: P chunk sequence is not contiguous")
            for token in match.group(2).split():
                key_text, hits_text = token.split(":")
                current["pcs"].append((int(key_text, 16), int(hits_text)))
            current["payload"].append(line)
            current["chunks"] += 1
            continue
        if line.startswith("[COVERAGE] E "):
            match = EDGE_RE.match(line)
            if not match:
                fail(f"{path}: malformed E line: {line}")
            if int(match.group(1)) != current["chunks"]:
                fail(f"{path}: E chunk sequence is not contiguous")
            for token in match.group(2).split():
                from_text, to_text, hits_text = token.split(":")
                current["edges"].append(
                    (int(from_text, 16), int(to_text, 16), int(hits_text)))
            current["payload"].append(line)
            current["chunks"] += 1
            continue
        if line.startswith("[COVERAGE] END "):
            match = END_RE.match(line)
            if not match:
                fail(f"{path}: malformed END line: {line}")
            current["end"] = line
            current["end_version"] = int(match.group(1))
            current["end_magic"] = int(match.group(2), 16)
            current["end_chunks"] = int(match.group(3))
            current["end_checksum"] = int(match.group(4), 16)
            blocks.append(current)
            current = None

    if current is not None:
        fail(f"{path}: unterminated coverage block (last BEGIN has no END)")
    if not blocks:
        fail(f"{path}: no [COVERAGE] block found")
    block = blocks[-1]

    if block["version"] != 1:
        fail(f"unsupported coverage dump version {block['version']}")
    if block["end_version"] != block["version"]:
        fail("BEGIN/END version mismatch")
    if block["end_magic"] != block["magic"]:
        fail("BEGIN/END magic mismatch")
    if block["range_count"] != len(block["ranges"]):
        fail("range count mismatch")
    if block["pc_count"] != len(block["pcs"]):
        fail("PC count mismatch")
    if block["edge_count"] != len(block["edges"]):
        fail("edge count mismatch")
    if block["chunks"] != block["end_chunks"]:
        fail("chunk count mismatch")

    checksum = FNV_OFFSET
    for line in block["payload"]:
        checksum = fnv_update(checksum, line)
    if checksum != block["end_checksum"]:
        fail(f"checksum mismatch: computed 0x{checksum:016x}, "
             f"dump 0x{block['end_checksum']:016x}")

    if len(block["pcs"]) != len({key for key, _hits in block["pcs"]}):
        fail("duplicate PC record in dump")
    if len(block["edges"]) != len({(f, t) for f, t, _h in block["edges"]}):
        fail("duplicate edge record in dump")

    block["checksum"] = checksum
    block["block_count"] = len(blocks)
    return block


def decode_key(key):
    if key == 0 or (key & OFFSET_MASK) == 0:
        return None
    return (key >> 56, (key & OFFSET_MASK) - 1)


def run_command(argv, description):
    result = subprocess.run(
        argv,
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    if result.returncode != 0:
        fail(f"{description} failed: {result.stderr.strip()}")
    return result.stdout


def batch(sequence, size):
    for start in range(0, len(sequence), size):
        yield sequence[start:start + size]


def symbolize(elf, addresses):
    """Return {address: (function, file, line)} for a final-linked ELF."""
    result = {}
    unique = sorted(set(addresses))
    addr2line = os.environ.get("ADDR2LINE") or "addr2line"
    for chunk in batch(unique, 768):
        output = run_command(
            [addr2line, "-e", elf, "-f", "-C"]
            + [f"0x{address:x}" for address in chunk],
            f"addr2line {elf}",
        ).splitlines()
        if len(output) % 2 != 0:
            fail(f"addr2line {elf}: unexpected output length")
        for index, address in enumerate(chunk):
            function = output[index * 2].strip()
            location = output[index * 2 + 1].strip()
            if function == "??" or location.startswith("??"):
                result[address] = (function, "unknown", 0)
                continue
            match = LOCATION_RE.match(location)
            if not match:
                result[address] = (function, location, 0)
                continue
            result[address] = (function, match.group(1), int(match.group(2)))
    return result


def parse_objdump(elf, relocatable=False):
    objdump = os.environ.get("OBJDUMP") or "objdump"
    if relocatable:
        command = [objdump, "-dr", "--no-show-raw-insn", elf]
    else:
        command = [objdump, "-d", "--no-show-raw-insn", elf]
    output = run_command(command, f"objdump {elf}").splitlines()

    instructions = []
    callback_call_sites = set()
    section = None
    function = None
    function_start = 0
    last_instruction = None

    for line in output:
        section_match = SECTION_RE.match(line)
        if section_match:
            section = section_match.group(1)
            function = None
            function_start = 0
            last_instruction = None
            continue
        function_match = FUNCTION_RE.match(line)
        if function_match:
            function_start = int(function_match.group(1), 16)
            function = function_match.group(2)
            last_instruction = None
            continue
        if relocatable and "R_X86_64_" in line:
            if (last_instruction is not None and
                    CALLBACK_SYMBOL in line and
                    last_instruction["mnemonic"].startswith("call")):
                callback_call_sites.add(last_instruction["address"])
            continue
        instruction_match = INSTRUCTION_RE.match(line)
        if instruction_match and section is not None:
            address = int(instruction_match.group(1), 16)
            mnemonic = instruction_match.group(2)
            operands = instruction_match.group(3).strip()
            instruction = {
                "address": address,
                "mnemonic": mnemonic,
                "operands": operands,
                "section": section,
                "function": function,
                "function_id": function_start,
                "next": None,
            }
            instructions.append(instruction)
            if last_instruction is not None:
                last_instruction["next"] = address
            last_instruction = instruction
            if mnemonic.startswith("call") and CALLBACK_SYMBOL in operands:
                callback_call_sites.add(address)
            continue

    instructions.sort(key=lambda item: item["address"])
    call_to_block = {}
    for instruction in instructions:
        if instruction["address"] in callback_call_sites:
            if instruction["next"] is not None:
                call_to_block[instruction["address"]] = instruction["next"]
            else:
                call_to_block[instruction["address"]] = instruction["address"] + 5
    return instructions, call_to_block


def is_conditional_jump(mnemonic):
    if mnemonic in ("jmp", "jmpq"):
        return False
    if mnemonic.startswith("j"):
        return True
    return mnemonic in ("loop", "loope", "loopne", "jrcxz", "jecxz")


def direct_target(operands):
    if not operands or operands.startswith("*"):
        return None
    match = re.match(r"^([0-9a-fA-F]+)\b", operands)
    if not match:
        return None
    return int(match.group(1), 16)


def subsystem_for(path):
    normalized = path.replace("\\", "/")
    if normalized.startswith("./"):
        normalized = normalized[2:]
    position = -1
    for marker in ("/kernel/", "/user/", "/modules/"):
        candidate = normalized.rfind(marker)
        if candidate > position:
            position = candidate
    if position >= 0:
        normalized = normalized[position + 1:]
    if "/" not in normalized:
        return "other"
    if normalized.startswith("kernel/"):
        rest = normalized[len("kernel/"):]
        top = rest.split("/", 1)[0]
        if top == "tests":
            return "tests"
        if top in ("arch", "mm", "fs", "net", "drivers", "crypto", "lib",
                   "ipc", "debug"):
            return top
        if top in ("sched.c", "eevdf.c"):
            return "sched"
        if top in ("container.c", "ns.c"):
            return "namespaces"
        if top in ("secureboot.c", "audit.c", "lockdown.c", "cfi.c",
                   "speculation.c", "stack_protector.c", "module_signature.c",
                   "module_keyring.c", "revocation.c", "attest.c",
                   "keyseal.c", "tpm.c", "crypto/rsa.c", "crypto/sha256.c"):
            return "security"
        return "core"
    if normalized.startswith("user/"):
        return "user"
    if normalized.startswith("modules/"):
        return "modules"
    return "other"


def symbol_address(elf, symbol):
    nm = os.environ.get("NM") or "nm"
    output = run_command([nm, "-n", elf], f"nm {elf}")
    for line in output.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[-1] == symbol:
            try:
                return int(parts[0], 16)
            except ValueError:
                break
    return 0


def resolve_ranges(dump, kernel_elf, module_dir):
    """Map each dumped range id to an ELF and its offset-zero address."""
    resolved = {}
    missing = []
    for item in dump["ranges"]:
        range_id = item["id"]
        if range_id == 0:
            resolved[range_id] = (
                kernel_elf, False, symbol_address(kernel_elf, "__kernel_start"))
            continue
        if not module_dir:
            missing.append(item)
            continue
        candidates = [
            Path(module_dir) / item["name"],
            Path(module_dir) / (item["name"] + ".elf"),
        ]
        for candidate in candidates:
            if candidate.is_file():
                # Modules are linked with executable sections at VMA 0 and the
                # loader registers the minimum executable section address.
                resolved[range_id] = (str(candidate), True, 0)
                break
        else:
            missing.append(item)
    return resolved, missing


def analyze(elf, dump, module_dir=None):
    resolved, missing = resolve_ranges(dump, elf, module_dir)
    base_for = {range_id: base for range_id, (_p, _r, base)
                in resolved.items()}

    observed_pcs = set()
    observed_edges = set()
    for key, _hits in dump["pcs"]:
        decoded = decode_key(key)
        if decoded is not None:
            observed_pcs.add(decoded)
    for from_key, to_key, _hits in dump["edges"]:
        decoded_from = decode_key(from_key)
        decoded_to = decode_key(to_key)
        if decoded_from is not None and decoded_to is not None:
            observed_edges.add((decoded_from[0], decoded_from[1],
                                decoded_to[0], decoded_to[1]))

    block_source = {}
    branch_edges = {}
    blocks_total = 0
    range_details = []

    for range_id in sorted(resolved):
        elf_path, relocatable, link_base = resolved[range_id]
        instructions, call_to_block = parse_objdump(elf_path, relocatable)
        block_starts = sorted(set(call_to_block.values()))
        block_set = set(block_starts)
        blocks_total += len(block_starts)

        # Attribute each instrumented block to its source line.
        symbolized = symbolize(elf_path, block_starts)
        for start in block_starts:
            block_source[(range_id, start)] = symbolized[start]

        # Build the static branch universe. A conditional jump contributes each
        # successor whose entry is an instrumented block. This deliberately
        # leaves out indirect jumps, calls, and returns.
        function_blocks = defaultdict(list)
        for instruction in instructions:
            function_blocks[instruction["function_id"]].append(
                instruction["address"])
        for function_id in function_blocks:
            function_blocks[function_id] = sorted(
                address for address in function_blocks[function_id]
                if address in block_set)

        for instruction in instructions:
            if not is_conditional_jump(instruction["mnemonic"]):
                continue
            family = function_blocks.get(instruction["function_id"], [])
            position = bisect.bisect_right(family, instruction["address"]) - 1
            if position < 0:
                continue
            source = family[position]
            candidates = []
            fallthrough = instruction["next"]
            if fallthrough in call_to_block:
                candidates.append(call_to_block[fallthrough])
            elif fallthrough in block_set:
                candidates.append(fallthrough)
            target = direct_target(instruction["operands"])
            if target is not None:
                if target in call_to_block:
                    candidates.append(call_to_block[target])
                elif target in block_set:
                    candidates.append(target)
            for destination in candidates:
                edge = (range_id, source, destination)
                branch_edges.setdefault(edge, {
                    "source": source,
                    "destination": destination,
                    "function": instruction["function"],
                    "file": block_source.get(
                        (range_id, source), ("", "unknown", 0))[1],
                    "line": block_source.get(
                        (range_id, source), ("", "unknown", 0))[2],
                })

        range_details.append({
            "id": range_id,
            "name": next(item["name"] for item in dump["ranges"]
                         if item["id"] == range_id),
            "elf": elf_path,
            "relocatable": relocatable,
            "blocks": len(block_starts),
            "observed_pcs": sum(1 for range_key, _offset in observed_pcs
                                if range_key == range_id),
        })

    observed_addresses = set()
    for range_id, offset in observed_pcs:
        base = base_for.get(range_id)
        if base is not None:
            observed_addresses.add((range_id, base + offset))

    observed_edge_addresses = set()
    for from_range, from_offset, to_range, to_offset in observed_edges:
        from_base = base_for.get(from_range)
        to_base = base_for.get(to_range)
        if from_base is None or to_base is None:
            continue
        observed_edge_addresses.add((from_range, from_base + from_offset,
                                     to_range, to_base + to_offset))

    line_universe = set()
    line_covered = set()
    line_files = {}
    for (range_id, address), (_function, path, line) in block_source.items():
        if path == "unknown" or line == 0:
            continue
        key = (path, line)
        line_universe.add(key)
        line_files[key] = subsystem_for(path)
        if (range_id, address) in observed_addresses:
            line_covered.add(key)

    branch_subset = {}
    for edge, metadata in branch_edges.items():
        path = metadata["file"]
        if path == "unknown":
            continue
        metadata["subsystem"] = subsystem_for(path)
        branch_subset[edge] = metadata

    covered_branches = {
        edge for edge in branch_subset
        if (edge[0], edge[1], edge[0], edge[2]) in observed_edge_addresses
    }
    observed_pc_lines = set()
    for range_id, address in observed_addresses:
        source = block_source.get((range_id, address))
        if source is not None and source[1] != "unknown" and source[2] != 0:
            observed_pc_lines.add((source[1], source[2]))

    subsystems = {}
    for key, subsystem in line_files.items():
        entry = subsystems.setdefault(subsystem, {
            "lines_total": 0, "lines_covered": 0,
            "branches_total": 0, "branches_covered": 0,
        })
        entry["lines_total"] += 1
        if key in line_covered:
            entry["lines_covered"] += 1
    for edge, metadata in branch_subset.items():
        entry = subsystems.setdefault(metadata["subsystem"], {
            "lines_total": 0, "lines_covered": 0,
            "branches_total": 0, "branches_covered": 0,
        })
        entry["branches_total"] += 1
        if edge in covered_branches:
            entry["branches_covered"] += 1

    def percent(covered, total):
        return round((100.0 * covered) / total, 2) if total else 0.0

    for entry in subsystems.values():
        entry["line_percent"] = percent(entry["lines_covered"],
                                        entry["lines_total"])
        entry["branch_percent"] = percent(entry["branches_covered"],
                                          entry["branches_total"])

    return {
        "build_id": dump["build_id"],
        "runtime_base": f"0x{dump['runtime_base']:x}",
        "blocks": blocks_total,
        "lines_total": len(line_universe),
        "lines_covered": len(line_covered),
        "line_percent": percent(len(line_covered), len(line_universe)),
        "branches_total": len(branch_subset),
        "branches_covered": len(covered_branches),
        "branch_percent": percent(len(covered_branches), len(branch_subset)),
        "observed_pcs": len(observed_pcs),
        "observed_edges": len(observed_edges),
        "observed_edge_lines": len(observed_pc_lines),
        "dump_pcs": len(dump["pcs"]),
        "dump_edges": len(dump["edges"]),
        "lost_pcs": dump["lost_pcs"],
        "lost_edges": dump["lost_edges"],
        "checksum": f"0x{dump['checksum']:016x}",
        "ranges": dump["ranges"],
        "range_details": range_details,
        "unresolved_ranges": [item["name"] for item in missing],
        "subsystems": subsystems,
        "branch_edges": branch_subset,
        "covered_branches": covered_branches,
        "line_universe": line_universe,
        "line_covered": line_covered,
        "line_files": line_files,
        "observed_edges_set": observed_edge_addresses,
    }

def baseline_payload(analysis):
    return {
        "schema": REPORT_SCHEMA,
        "build_id": analysis["build_id"],
        "tolerance": DEFAULT_TOLERANCE,
        "totals": {
            "lines_total": analysis["lines_total"],
            "lines_covered": analysis["lines_covered"],
            "line_percent": analysis["line_percent"],
            "branches_total": analysis["branches_total"],
            "branches_covered": analysis["branches_covered"],
            "branch_percent": analysis["branch_percent"],
        },
        "subsystems": {
            name: {
                "lines_total": entry["lines_total"],
                "lines_covered": entry["lines_covered"],
                "line_percent": entry["line_percent"],
                "branches_total": entry["branches_total"],
                "branches_covered": entry["branches_covered"],
                "branch_percent": entry["branch_percent"],
            }
            for name, entry in sorted(analysis["subsystems"].items())
        },
    }


def compare_baseline(analysis, baseline_path, tolerance):
    try:
        baseline = json.loads(Path(baseline_path).read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        fail(f"cannot read baseline {baseline_path}: {error}")
    if baseline.get("schema") != REPORT_SCHEMA:
        fail(f"unsupported baseline schema in {baseline_path}")

    regressions = []
    baseline_totals = baseline.get("totals", {})
    for metric in ("line_percent", "branch_percent"):
        before = float(baseline_totals.get(metric, 0.0))
        now = float(analysis[metric])
        if now + tolerance < before:
            regressions.append(
                f"total {metric}: {now:.2f}% < baseline {before:.2f}% "
                f"(tolerance {tolerance:.2f} pp)")
    baseline_subsystems = baseline.get("subsystems", {})
    for name in sorted(analysis["subsystems"]):
        if name not in baseline_subsystems:
            continue
        entry = analysis["subsystems"][name]
        before = baseline_subsystems[name]
        for metric in ("line_percent", "branch_percent"):
            old = float(before.get(metric, 0.0))
            now = float(entry[metric])
            if now + tolerance < old:
                regressions.append(
                    f"{name} {metric}: {now:.2f}% < baseline {old:.2f}% "
                    f"(tolerance {tolerance:.2f} pp)")
    return regressions


def write_markdown(path, analysis, baseline_path=None, regressions=None):
    lines = [
        "# Branch and line coverage",
        "",
        "> Coverage reflects the paths executed by the self-test suite in the",
        "> recorded COVERAGE=1 build. It is not exhaustive path coverage, MC/DC,",
        "> proof of test adequacy, or a timing-neutral measurement.",
        "",
        "## Summary",
        "",
        "| Metric | Covered | Total | Percent |",
        "| --- | ---: | ---: | ---: |",
        f"| Lines | {analysis['lines_covered']} | {analysis['lines_total']} | "
        f"{analysis['line_percent']:.2f}% |",
        f"| Branch outcomes | {analysis['branches_covered']} | "
        f"{analysis['branches_total']} | {analysis['branch_percent']:.2f}% |",
        f"| Instrumented blocks | {analysis['observed_pcs']} | "
        f"{analysis['blocks']} | "
        f"{(100.0 * analysis['observed_pcs'] / analysis['blocks']):.2f}% |"
        if analysis["blocks"] else "| Instrumented blocks | 0 | 0 | 0.00% |",
        "",
        f"- Build id: `{analysis['build_id']}`",
        f"- Runtime PIE base: `{analysis['runtime_base']}`",
        f"- Dump records: {analysis['dump_pcs']} PCs, "
        f"{analysis['dump_edges']} edges; loss {analysis['lost_pcs']} PCs / "
        f"{analysis['lost_edges']} edges",
        f"- Dump checksum: `{analysis['checksum']}`",
        f"- Instrumented ranges: {len(analysis['ranges'])}",
    ]
    if baseline_path is not None:
        lines.extend(["", f"- Baseline: `{baseline_path}`"])
        if regressions:
            lines.append("- **Regression:** " + "; ".join(regressions))
        else:
            lines.append("- Regression gate: PASS")
    lines.extend([
        "",
        "## Per-subsystem coverage",
        "",
        "| Subsystem | Lines | Line % | Branch outcomes | Branch % |",
        "| --- | ---: | ---: | ---: | ---: |",
    ])
    for name, entry in sorted(analysis["subsystems"].items()):
        lines.append(
            f"| {name} | {entry['lines_covered']}/{entry['lines_total']} | "
            f"{entry['line_percent']:.2f}% | "
            f"{entry['branches_covered']}/{entry['branches_total']} | "
            f"{entry['branch_percent']:.2f}% |")
    lines.extend([
        "",
        "## Instrumented ranges",
        "",
        "| Id | Name | Start | End | PCs | Edges | Hits |",
        "| ---: | --- | --- | --- | ---: | ---: | ---: |",
    ])
    for item in sorted(analysis["ranges"], key=lambda value: value["id"]):
        lines.append(
            f"| {item['id']} | {item['name']} | 0x{item['start']:x} | "
            f"0x{item['end']:x} | {item['pcs']} | {item['edges']} | "
            f"{item['hits']} |")
    lines.extend([
        "",
        "## Method",
        "",
        "- Every C translation unit in the COVERAGE=1 build carries",
        "  `-fsanitize-coverage=trace-pc`; the collector stores normalized",
        "  `(range, offset)` keys and consecutive `(previous, current)` edges.",
        "- The universe of instrumented blocks is recovered from the final ELF",
        "  by locating each call to `__sanitizer_cov_trace_pc` and taking the",
        "  following instruction as the block entry.",
        "- Line coverage counts source lines that contain at least one",
        "  instrumented block. Branch coverage counts each direct conditional",
        "  jump successor whose entry is an instrumented block and whose edge",
        "  appears in the dump. Indirect jumps and call/return edges are",
        "  excluded from the branch denominator and are reported only as",
        "  observed edges.",
        "- `addr2line` and `objdump` from the recorded toolchain map addresses",
        "  and control flow. The recorded tolerance is a regression gate, not",
        "  a target.",
        "",
        "## Non-claims",
        "",
        "This report does not claim exhaustive path coverage, MC/DC, proof of",
        "test adequacy, or timing-neutral instrumentation. Code that never",
        "executed during the self-test run is not covered, and bounded collector",
        "tables can evict records; both loss counters are printed above.",
        "",
    ])
    Path(path).write_text("\n".join(lines), encoding="utf-8")


def json_payload(analysis, baseline_path=None, regressions=None):
    payload = baseline_payload(analysis)
    payload.update({
        "runtime_base": analysis["runtime_base"],
        "blocks": analysis["blocks"],
        "observed_pcs": analysis["observed_pcs"],
        "observed_edges": analysis["observed_edges"],
        "dump_pcs": analysis["dump_pcs"],
        "dump_edges": analysis["dump_edges"],
        "lost_pcs": analysis["lost_pcs"],
        "lost_edges": analysis["lost_edges"],
        "checksum": analysis["checksum"],
        "ranges": analysis["ranges"],
        "range_details": analysis["range_details"],
        "unresolved_ranges": analysis["unresolved_ranges"],
        "baseline": baseline_path,
        "regressions": regressions or [],
    })
    return payload


def main():
    parser = argparse.ArgumentParser(
        description="symbolize and summarize an M52 coverage dump")
    parser.add_argument("--log", required=True,
                        help="serial log containing the [COVERAGE] block")
    parser.add_argument("--kernel", required=True,
                        help="COVERAGE=1 kernel ELF with debug information")
    parser.add_argument("--module-dir",
                        help="optional directory of signed module ELFs")
    parser.add_argument("--report", help="write the Markdown report here")
    parser.add_argument("--json", help="write the JSON summary here")
    parser.add_argument("--baseline",
                        help="compare against a recorded baseline JSON")
    parser.add_argument("--update-baseline",
                        help="write/refresh the baseline JSON")
    parser.add_argument("--tolerance", type=float, default=DEFAULT_TOLERANCE,
                        help="allowed regression in percentage points")
    args = parser.parse_args()

    if args.tolerance < 0:
        fail("--tolerance must be non-negative")

    dump = parse_dump(args.log)
    analysis = analyze(args.kernel, dump, args.module_dir)
    if analysis["unresolved_ranges"]:
        print("coverage-report: warning: unsymbolized ranges: " +
              ", ".join(analysis["unresolved_ranges"]), file=sys.stderr)
    regressions = []
    if args.baseline:
        regressions = compare_baseline(analysis, args.baseline,
                                       args.tolerance)

    if args.report:
        write_markdown(args.report, analysis, args.baseline, regressions)
    if args.json:
        Path(args.json).write_text(
            json.dumps(json_payload(analysis, args.baseline, regressions),
                       indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
    if args.update_baseline:
        payload = baseline_payload(analysis)
        payload["tolerance"] = args.tolerance
        Path(args.update_baseline).write_text(
            json.dumps(payload, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")

    print(f"coverage: build={analysis['build_id']} "
          f"lines={analysis['lines_covered']}/{analysis['lines_total']} "
          f"({analysis['line_percent']:.2f}%) "
          f"branches={analysis['branches_covered']}/"
          f"{analysis['branches_total']} "
          f"({analysis['branch_percent']:.2f}%) "
          f"pcs={analysis['observed_pcs']} edges={analysis['observed_edges']} "
          f"lost={analysis['lost_pcs']}/{analysis['lost_edges']}")
    if regressions:
        for regression in regressions:
            print(f"coverage: regression: {regression}", file=sys.stderr)
        return 2
    if args.baseline:
        print("coverage: baseline gate PASS")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except ReportError as error:
        print(f"coverage-report: error: {error}", file=sys.stderr)
        sys.exit(1)
