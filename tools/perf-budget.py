#!/usr/bin/env python3
"""Validate M54 performance reports against the versioned cell baseline.

The kernel emits one ``[PERF] {json}`` line per probe and one aggregate
``perf: ...`` line.  This tool verifies the schema, sample counts, statistics
ordering, cell identity, and aggregate consistency, then compares boot/self-test
phase budgets and microbenchmark budgets against ``docs/perf-baseline.json``.

Budgets are cell-specific (firmware plus accelerator, for example ``bios-kvm``
or ``uefi-tcg``).  A baseline entry records the measured reference median and
p95 in nanoseconds and the cell's allowed tolerance ratio; the effective limit
is ``ceil(reference * (1 + tolerance))``.  Missing baselines, missing cells,
and missing probe budgets fail closed with exit status 1.  A measured value over
budget exits with status 2.

Usage:
    perf-budget.py --log build/.../logs/bios-kvm.log \\
        --baseline docs/perf-baseline.json \\
        --report m54-perf.md --json m54-perf.json
    perf-budget.py --log build/.../logs/bios-kvm.log \\
        --baseline docs/perf-baseline.json --cell bios-kvm \\
        --update-baseline docs/perf-baseline.json
    perf-budget.py --self-test

Exit status: 0 pass, 1 malformed evidence or missing baseline/cell budget,
2 measured regression beyond the effective budget.
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
import tempfile
from pathlib import Path

SCHEMA = 1
MILESTONE = "M54"
DEFAULT_BASELINE = "docs/perf-baseline.json"
DEFAULT_TOLERANCES = {"tcg": 0.5, "kvm": 0.25}

PROBE_SAMPLES = {
    "boot_to_idle": 1,
    "selftest": 1,
    "getpid": 32,
    "fork": 8,
    "futex": 16,
    "vfs": 16,
    "tmpfs": 16,
    "tcp": 8,
    "block": 8,
}
PHASE_PROBES = ("boot_to_idle", "selftest")
MICROBENCHMARKS = ("getpid", "fork", "futex", "vfs", "tmpfs", "tcp", "block")
PROBE_KEYS = (
    "cell",
    "max_ns",
    "median_ns",
    "min_ns",
    "p95_ns",
    "probe",
    "samples",
    "schema",
    "source",
    "unit",
)
AGGREGATE_KEYS = (
    "schema",
    "cell",
    "source",
    "freq_hz",
    "probes",
    "boot_to_idle_ns",
    "selftest_ns",
)


class BudgetError(Exception):
    """Malformed evidence or unusable baseline."""


def fail(message: str) -> None:
    raise BudgetError(message)


def parse_aggregate(line: str) -> dict:
    tokens = line.split()
    if not tokens or tokens[0] != "perf:":
        fail(f"malformed aggregate line: {line}")
    values = {}
    for token in tokens[1:]:
        if "=" not in token:
            fail(f"malformed aggregate token: {token}")
        key, value = token.split("=", 1)
        if key in values:
            fail(f"duplicate aggregate key: {key}")
        values[key] = value
    for key in AGGREGATE_KEYS:
        if key not in values:
            fail(f"aggregate line missing {key}")
    if set(values) != set(AGGREGATE_KEYS):
        fail("aggregate line has unexpected keys")
    try:
        return {
            "schema": int(values["schema"], 10),
            "cell": values["cell"],
            "source": values["source"],
            "freq_hz": int(values["freq_hz"], 10),
            "probes": int(values["probes"], 10),
            "boot_to_idle_ns": int(values["boot_to_idle_ns"], 10),
            "selftest_ns": int(values["selftest_ns"], 10),
        }
    except ValueError as error:
        fail(f"aggregate line has non-integer field: {error}")


def parse_log(path: Path) -> dict:
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError as error:
        fail(f"cannot read log {path}: {error}")

    probes = {}
    aggregate = None
    for line in lines:
        if line.startswith("[PERF] "):
            text = line[len("[PERF] "):]
            try:
                payload = json.loads(text)
            except json.JSONDecodeError as error:
                fail(f"{path}: malformed [PERF] JSON: {error}")
            if not isinstance(payload, dict):
                fail(f"{path}: [PERF] payload is not an object")
            if tuple(payload.keys()) != PROBE_KEYS:
                fail(f"{path}: [PERF] keys are not in the recorded order")
            probe = payload.get("probe")
            if probe not in PROBE_SAMPLES:
                fail(f"{path}: unknown probe {probe!r}")
            if probe in probes:
                fail(f"{path}: duplicate probe {probe}")
            if payload.get("schema") != SCHEMA:
                fail(f"{path}: unsupported probe schema {payload.get('schema')!r}")
            if payload.get("unit") != "ns":
                fail(f"{path}: probe {probe} unit is not ns")
            if not isinstance(payload.get("cell"), str) or not payload["cell"]:
                fail(f"{path}: probe {probe} has an empty cell")
            if not isinstance(payload.get("source"), str) or not payload["source"]:
                fail(f"{path}: probe {probe} has an empty TSC source")
            for key in ("min_ns", "median_ns", "p95_ns", "max_ns", "samples"):
                value = payload.get(key)
                if not isinstance(value, int) or isinstance(value, bool) or value < 0:
                    fail(f"{path}: probe {probe} field {key} is not a non-negative integer")
            if payload["samples"] != PROBE_SAMPLES[probe]:
                fail(
                    f"{path}: probe {probe} samples={payload['samples']} "
                    f"expected {PROBE_SAMPLES[probe]}")
            if payload["samples"] == 0:
                fail(f"{path}: probe {probe} has zero samples")
            if not (
                payload["min_ns"]
                <= payload["median_ns"]
                <= payload["p95_ns"]
                <= payload["max_ns"]
            ):
                fail(f"{path}: probe {probe} statistics are not ordered")
            probes[probe] = payload
        elif line.startswith("perf:"):
            if aggregate is not None:
                fail(f"{path}: duplicate aggregate line")
            aggregate = parse_aggregate(line)

    if not probes:
        fail(f"{path}: no [PERF] records found")
    if aggregate is None:
        fail(f"{path}: aggregate perf: line missing")
    if aggregate["schema"] != SCHEMA:
        fail(f"{path}: unsupported aggregate schema {aggregate['schema']}")
    cells = {record["cell"] for record in probes.values()}
    sources = {record["source"] for record in probes.values()}
    if len(cells) != 1:
        fail(f"{path}: mixed cells in one report: {sorted(cells)}")
    cell = next(iter(cells))
    if len(sources) != 1:
        fail(f"{path}: mixed TSC sources in one report: {sorted(sources)}")
    if aggregate["cell"] != cell:
        fail(f"{path}: aggregate cell {aggregate['cell']} != probe cell {cell}")
    if aggregate["source"] != next(iter(sources)):
        fail(f"{path}: aggregate TSC source does not match probes")
    if aggregate["freq_hz"] <= 0:
        fail(f"{path}: aggregate frequency is not positive")
    if aggregate["probes"] != len(probes):
        fail(
            f"{path}: aggregate probes={aggregate['probes']} "
            f"but found {len(probes)} probe records")
    for phase in PHASE_PROBES:
        expected = probes[phase]["median_ns"] if phase in probes else 0
        if aggregate[f"{phase}_ns"] != expected:
            fail(
                f"{path}: aggregate {phase}_ns={aggregate[f'{phase}_ns']} "
                f"does not match probe median {expected}")
    return {"probes": probes, "aggregate": aggregate, "cell": cell}


def phase_mode(probes: dict, requested: str) -> str:
    has_boot = "boot_to_idle" in probes
    has_selftest = "selftest" in probes
    has_micro = any(name in probes for name in MICROBENCHMARKS)
    if requested == "auto":
        if has_boot and has_selftest:
            mode = "both"
        elif has_boot:
            mode = "boot"
        elif has_selftest:
            mode = "selftest"
        else:
            fail("log has neither boot_to_idle nor selftest phase records")
    else:
        mode = requested
    if mode in ("selftest", "both"):
        if not has_selftest:
            fail("selftest phase requested but selftest probe is missing")
        missing = [name for name in MICROBENCHMARKS if name not in probes]
        if missing:
            fail(f"selftest report missing microbenchmarks: {', '.join(missing)}")
    if mode in ("boot", "both") and not has_boot:
        fail("boot phase requested but boot_to_idle probe is missing")
    if has_micro and not has_selftest and mode == "boot":
        fail("microbenchmark records present without a selftest phase")
    return mode


def load_baseline(path: Path, allow_missing: bool = False) -> dict:
    if not path.exists():
        if allow_missing:
            return {
                "schema": SCHEMA,
                "milestone": MILESTONE,
                "build_id": default_build_id(),
                "tolerances": dict(DEFAULT_TOLERANCES),
                "cells": {},
            }
        fail(f"missing baseline {path} (fail closed until recorded)")
    try:
        baseline = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        fail(f"cannot read baseline {path}: {error}")
    if not isinstance(baseline, dict):
        fail(f"baseline {path} is not an object")
    if baseline.get("schema") != SCHEMA:
        fail(f"baseline {path} has unsupported schema {baseline.get('schema')!r}")
    if baseline.get("milestone") != MILESTONE:
        fail(f"baseline {path} milestone is not {MILESTONE}")
    tolerances = baseline.get("tolerances")
    if not isinstance(tolerances, dict):
        fail(f"baseline {path} has no tolerances object")
    for accelerator in ("tcg", "kvm"):
        value = tolerances.get(accelerator)
        if not isinstance(value, (int, float)) or isinstance(value, bool) or value < 0:
            fail(f"baseline {path} has invalid {accelerator} tolerance")
    cells = baseline.get("cells")
    if not isinstance(cells, dict):
        fail(f"baseline {path} has no cells object")
    return baseline


def default_build_id() -> str:
    config = Path("include/kernel/config.h")
    try:
        text = config.read_text(encoding="utf-8")
    except OSError:
        return "m54-dev"
    match = re.search(r'#define\s+KERNEL_BUILD_ID\s+"([^"]+)"', text)
    return match.group(1) if match else "m54-dev"


def cell_metadata(cell: str) -> dict:
    if "-" not in cell:
        fail(f"cell {cell!r} is not firmware-accelerator")
    firmware, accelerator = cell.rsplit("-", 1)
    if accelerator not in ("tcg", "kvm"):
        fail(f"cell {cell!r} does not end in tcg or kvm")
    if not firmware:
        fail(f"cell {cell!r} has no firmware part")
    return {"firmware": firmware, "accelerator": accelerator}


def effective_limit(base: int, tolerance: float) -> int:
    return int(math.ceil(base * (1.0 + tolerance)))


def evaluate_probe(measured: dict, reference: dict, tolerance: float,
                   group: str, probe: str) -> dict:
    if not isinstance(reference, dict):
        fail(f"baseline missing {group} budget for {probe}")
    base_median = reference.get("median_ns")
    base_p95 = reference.get("p95_ns")
    for label, value in (("median_ns", base_median), ("p95_ns", base_p95)):
        if not isinstance(value, int) or isinstance(value, bool) or value <= 0:
            fail(f"baseline {group} budget for {probe} has invalid {label}")
    limit_median = effective_limit(base_median, tolerance)
    limit_p95 = effective_limit(base_p95, tolerance)
    status = (
        "pass"
        if measured["median_ns"] <= limit_median
        and measured["p95_ns"] <= limit_p95
        else "over_budget"
    )
    return {
        "group": group,
        "probe": probe,
        "samples": measured["samples"],
        "measured": {
            "min_ns": measured["min_ns"],
            "median_ns": measured["median_ns"],
            "p95_ns": measured["p95_ns"],
            "max_ns": measured["max_ns"],
        },
        "baseline": {"median_ns": base_median, "p95_ns": base_p95},
        "tolerance": tolerance,
        "limit": {"median_ns": limit_median, "p95_ns": limit_p95},
        "status": status,
    }


def evaluate(log_path: Path, baseline_path: Path, requested_phase: str,
             tolerance_override: float | None, extract_only: bool) -> tuple[int, dict, str]:
    parsed = parse_log(log_path)
    probes = parsed["probes"]
    mode = phase_mode(probes, requested_phase)
    baseline = load_baseline(baseline_path)
    cell = parsed["cell"]
    cell_entry = baseline["cells"].get(cell)
    if not isinstance(cell_entry, dict):
        fail(f"baseline {baseline_path} has no cell {cell!r}")
    metadata = cell_metadata(cell)
    if cell_entry.get("accelerator") != metadata["accelerator"]:
        fail(f"baseline cell {cell} accelerator does not match its name")
    if cell_entry.get("firmware") != metadata["firmware"]:
        fail(f"baseline cell {cell} firmware does not match its name")
    cell_tolerance = cell_entry.get("tolerance")
    if not isinstance(cell_tolerance, (int, float)) or isinstance(cell_tolerance, bool):
        fail(f"baseline cell {cell} has no numeric tolerance")
    tolerance = (
        float(tolerance_override)
        if tolerance_override is not None
        else float(cell_tolerance)
    )
    if tolerance < 0:
        fail("--tolerance must be non-negative")

    phases = {}
    micros = {}
    if mode in ("boot", "both"):
        reference = cell_entry.get("phases", {}).get("boot_to_idle")
        phases["boot_to_idle"] = evaluate_probe(
            probes["boot_to_idle"], reference, tolerance, "phase", "boot_to_idle")
    if mode in ("selftest", "both"):
        reference = cell_entry.get("phases", {}).get("selftest")
        phases["selftest"] = evaluate_probe(
            probes["selftest"], reference, tolerance, "phase", "selftest")
        for name in MICROBENCHMARKS:
            reference = cell_entry.get("microbenchmarks", {}).get(name)
            micros[name] = evaluate_probe(
                probes[name], reference, tolerance, "microbenchmark", name)

    checks = list(phases.values()) + list(micros.values())
    over = [check for check in checks if check["status"] != "pass"]
    payload = {
        "schema": SCHEMA,
        "milestone": MILESTONE,
        "baseline": str(baseline_path),
        "cell": cell,
        "firmware": metadata["firmware"],
        "accelerator": metadata["accelerator"],
        "tsc_source": parsed["aggregate"]["source"],
        "freq_hz": parsed["aggregate"]["freq_hz"],
        "phase_mode": mode,
        "tolerance": tolerance,
        "extract_only": extract_only,
        "phases": phases,
        "microbenchmarks": micros,
        "over_budget": [f"{check['group']}:{check['probe']}" for check in over],
        "status": "regression" if over else "pass",
    }
    report = format_report(payload)
    if over and not extract_only:
        return 2, payload, report
    return 0, payload, report


def format_report(payload: dict) -> str:
    lines = [
        "# M54 performance budget report",
        "",
        f"- Cell: `{payload['cell']}` (firmware `{payload['firmware']}`, "
        f"accelerator `{payload['accelerator']}`)",
        f"- TSC source: `{payload['tsc_source']}` at {payload['freq_hz']} Hz",
        f"- Baseline: `{payload['baseline']}`",
        f"- Tolerance: {payload['tolerance']:.3f}",
        f"- Phase mode: `{payload['phase_mode']}`",
        f"- Result: **{payload['status'].upper()}**",
    ]
    if payload["extract_only"] and payload["status"] != "pass":
        lines.append("- Extract-only mode: over-budget checks are recorded, not enforced")
    lines.extend([
        "",
        "## Boot and self-test phases",
        "",
        "| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |",
        "| --- | ---: | ---: | ---: | ---: | ---: | --- |",
    ])
    for name in PHASE_PROBES:
        check = payload["phases"].get(name)
        if check is None:
            continue
        lines.append(
            f"| `{name}` | {check['samples']} | "
            f"{check['measured']['median_ns']} | {check['limit']['median_ns']} | "
            f"{check['measured']['p95_ns']} | {check['limit']['p95_ns']} | "
            f"{check['status']} |")
    lines.extend([
        "",
        "## Microbenchmarks",
        "",
        "| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |",
        "| --- | ---: | ---: | ---: | ---: | ---: | --- |",
    ])
    for name in MICROBENCHMARKS:
        check = payload["microbenchmarks"].get(name)
        if check is None:
            continue
        lines.append(
            f"| `{name}` | {check['samples']} | "
            f"{check['measured']['median_ns']} | {check['limit']['median_ns']} | "
            f"{check['measured']['p95_ns']} | {check['limit']['p95_ns']} | "
            f"{check['status']} |")
    lines.extend([
        "",
        "## Method and non-claims",
        "",
        "- Each probe reports min/median/p95/max in nanoseconds converted from the",
        "  calibrated TSC; samples are bounded by the kernel probe and checked by",
        "  this tool.",
        "- Effective limits are `ceil(reference * (1 + tolerance))` per cell.",
        "  Boot-to-idle and self-test phase budgets are kept separate from",
        "  microbenchmarks, and missing baselines or cells fail closed.",
        "- These budgets are regression alarms for the recorded tree and host",
        "  cell, not a universal performance guarantee or hardware benchmark.",
        "",
    ])
    return "\n".join(lines)


def update_baseline(log_path: Path, baseline_path: Path, cell: str,
                    requested_phase: str) -> dict:
    parsed = parse_log(log_path)
    if parsed["cell"] != cell:
        fail(f"log cell {parsed['cell']!r} does not match --cell {cell!r}")
    mode = phase_mode(parsed["probes"], requested_phase)
    baseline = load_baseline(baseline_path, allow_missing=True)
    metadata = cell_metadata(cell)
    entry = baseline["cells"].get(cell)
    if not isinstance(entry, dict):
        entry = {
            "accelerator": metadata["accelerator"],
            "firmware": metadata["firmware"],
            "tolerance": baseline["tolerances"][metadata["accelerator"]],
            "phases": {},
            "microbenchmarks": {},
        }
        baseline["cells"][cell] = entry
    entry["accelerator"] = metadata["accelerator"]
    entry["firmware"] = metadata["firmware"]
    entry.setdefault("tolerance", baseline["tolerances"][metadata["accelerator"]])
    entry.setdefault("phases", {})
    entry.setdefault("microbenchmarks", {})
    probes = parsed["probes"]
    if mode in ("boot", "both"):
        entry["phases"]["boot_to_idle"] = {
            "median_ns": probes["boot_to_idle"]["median_ns"],
            "p95_ns": probes["boot_to_idle"]["p95_ns"],
        }
    if mode in ("selftest", "both"):
        entry["phases"]["selftest"] = {
            "median_ns": probes["selftest"]["median_ns"],
            "p95_ns": probes["selftest"]["p95_ns"],
        }
        for name in MICROBENCHMARKS:
            entry["microbenchmarks"][name] = {
                "median_ns": probes[name]["median_ns"],
                "p95_ns": probes[name]["p95_ns"],
            }
    baseline_path.parent.mkdir(parents=True, exist_ok=True)
    baseline_path.write_text(
        json.dumps(baseline, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return baseline


def synthetic_log(cell: str, phase: str, values: dict,
                  p95_overrides: dict | None = None) -> str:
    lines = []
    probes = {}
    p95_overrides = p95_overrides or {}
    if phase == "boot":
        probes["boot_to_idle"] = {
            "cell": cell,
            "max_ns": values["boot_to_idle"],
            "median_ns": values["boot_to_idle"],
            "min_ns": values["boot_to_idle"],
            "p95_ns": values["boot_to_idle"],
            "probe": "boot_to_idle",
            "samples": 1,
            "schema": SCHEMA,
            "source": "limine",
            "unit": "ns",
        }
    else:
        probes["selftest"] = {
            "cell": cell,
            "max_ns": values["selftest"],
            "median_ns": values["selftest"],
            "min_ns": values["selftest"],
            "p95_ns": values["selftest"],
            "probe": "selftest",
            "samples": 1,
            "schema": SCHEMA,
            "source": "limine",
            "unit": "ns",
        }
        for name in MICROBENCHMARKS:
            value = values[name]
            samples = PROBE_SAMPLES[name]
            probes[name] = {
                "cell": cell,
                "max_ns": max(value + 10, p95_overrides.get(name, value + 5)),
                "median_ns": value,
                "min_ns": max(0, value - 10),
                "p95_ns": p95_overrides.get(name, value + 5),
                "probe": name,
                "samples": samples,
                "schema": SCHEMA,
                "source": "limine",
                "unit": "ns",
            }
    for name in PROBE_SAMPLES:
        if name not in probes:
            continue
        payload = probes[name]
        lines.append("[PERF] " + json.dumps(payload, separators=(",", ":")))
    boot_ns = probes.get("boot_to_idle", {}).get("median_ns", 0)
    selftest_ns = probes.get("selftest", {}).get("median_ns", 0)
    lines.append(
        f"perf: schema={SCHEMA} cell={cell} source=limine freq_hz=1000000000 "
        f"probes={len(probes)} boot_to_idle_ns={boot_ns} "
        f"selftest_ns={selftest_ns}")
    return "\n".join(lines) + "\n"


def synthetic_baseline(cell: str, phase: str, value: int) -> dict:
    metadata = cell_metadata(cell)
    tolerance = DEFAULT_TOLERANCES[metadata["accelerator"]]
    entry = {
        "accelerator": metadata["accelerator"],
        "firmware": metadata["firmware"],
        "tolerance": tolerance,
        "phases": {},
        "microbenchmarks": {},
    }
    if phase == "boot":
        entry["phases"]["boot_to_idle"] = {
            "median_ns": value, "p95_ns": value}
    else:
        entry["phases"]["selftest"] = {
            "median_ns": value, "p95_ns": value + 5}
        for name in MICROBENCHMARKS:
            entry["microbenchmarks"][name] = {
                "median_ns": value, "p95_ns": value + 5}
    return {
        "schema": SCHEMA,
        "milestone": MILESTONE,
        "build_id": "m54-dev",
        "tolerances": dict(DEFAULT_TOLERANCES),
        "cells": {cell: entry},
    }


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        baseline_path = root / "baseline.json"
        baseline = synthetic_baseline("bios-kvm", "selftest", 1000)
        baseline_path.write_text(
            json.dumps(baseline, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        values = {"selftest": 1000}
        for name in MICROBENCHMARKS:
            values[name] = 1000
        log_path = root / "selftest.log"
        log_path.write_text(synthetic_log("bios-kvm", "selftest", values),
                            encoding="utf-8")

        code, payload, report = evaluate(log_path, baseline_path, "auto", None, False)
        assert code == 0 and payload["status"] == "pass", "under-budget failed"
        assert "Microbenchmarks" in report

        over_median = dict(values)
        over_median["getpid"] = 2000
        log_path.write_text(
            synthetic_log("bios-kvm", "selftest", over_median), encoding="utf-8")
        code, payload, _ = evaluate(log_path, baseline_path, "auto", None, False)
        assert code == 2 and payload["status"] == "regression", \
            "over-median budget did not exit 2"
        code, payload, _ = evaluate(log_path, baseline_path, "auto", None, True)
        assert code == 0 and payload["status"] == "regression", \
            "extract-only did not record over-budget"

        p95_log = synthetic_log(
            "bios-kvm", "selftest", values,
            p95_overrides={"futex": 2000})
        log_path.write_text(p95_log, encoding="utf-8")
        code, payload, _ = evaluate(log_path, baseline_path, "auto", 0.0, False)
        assert code == 2 and payload["over_budget"] == [
            "microbenchmark:futex"], \
            "over-p95 budget did not isolate the p95 regression"

        baseline_path.write_text(
            json.dumps(baseline, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        missing = root / "missing.json"
        try:
            evaluate(log_path, missing, "auto", None, False)
        except BudgetError:
            pass
        else:
            raise AssertionError("missing baseline did not fail closed")
        other = synthetic_baseline("bios-tcg", "selftest", 1000)
        baseline_path.write_text(
            json.dumps(other, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        try:
            evaluate(log_path, baseline_path, "auto", None, False)
        except BudgetError:
            pass
        else:
            raise AssertionError("missing cell did not fail closed")

        baseline_path.write_text(
            json.dumps(baseline, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        log_path.write_text(
            synthetic_log("bios-kvm", "selftest", values).replace(
                '"median_ns":1000', '"median_ns":900', 1), encoding="utf-8")
        try:
            evaluate(log_path, baseline_path, "auto", None, False)
        except BudgetError:
            pass
        else:
            raise AssertionError("malformed statistics did not fail closed")

        log_path.write_text(
            synthetic_log("bios-kvm", "selftest", values), encoding="utf-8")
        code, _, _ = evaluate(log_path, baseline_path, "auto", 0.0, False)
        assert code == 0, "zero-tolerance exact budget should pass"
        log_path.write_text(
            synthetic_log("bios-kvm", "selftest", {
                **values, "getpid": 1001}), encoding="utf-8")
        code, _, _ = evaluate(log_path, baseline_path, "auto", 0.0, False)
        assert code == 2, "zero-tolerance over-budget did not fail"

        new_baseline = root / "new.json"
        log_path.write_text(
            synthetic_log("bios-kvm", "selftest", values), encoding="utf-8")
        update_baseline(log_path, new_baseline, "bios-kvm", "auto")
        code, _, _ = evaluate(log_path, new_baseline, "auto", None, False)
        assert code == 0, "recorded baseline did not pass"
        boot_values = {"boot_to_idle": 5000000}
        boot_log = root / "boot.log"
        boot_log.write_text(
            synthetic_log("uefi-tcg", "boot", boot_values), encoding="utf-8")
        update_baseline(boot_log, new_baseline, "uefi-tcg", "boot")
        code, payload, _ = evaluate(boot_log, new_baseline, "auto", None, False)
        assert code == 0 and payload["phases"]["boot_to_idle"]["status"] == "pass", \
            "boot phase baseline failed"

    print("perf-budget: self-test PASS (under, over-median, over-p95, "
          "extract-only, missing baseline, missing cell, malformed, tolerance, "
          "update-baseline, boot phase)")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description="validate M54 cell-specific performance budgets")
    parser.add_argument("--log", help="serial log containing [PERF] records")
    parser.add_argument("--baseline", default=DEFAULT_BASELINE,
                        help=f"versioned baseline JSON (default {DEFAULT_BASELINE})")
    parser.add_argument("--report", help="write a Markdown report here")
    parser.add_argument("--json", help="write the JSON summary here")
    parser.add_argument("--phase", choices=("auto", "boot", "selftest", "both"),
                        default="auto", help="phase records to check")
    parser.add_argument("--tolerance", type=float, default=None,
                        help="override the cell tolerance ratio")
    parser.add_argument("--extract-only", action="store_true",
                        help="validate and record over-budget checks without exit 2")
    parser.add_argument("--cell", help="cell name for --update-baseline")
    parser.add_argument("--update-baseline", action="store_true",
                        help="record the log's measured values into --baseline")
    parser.add_argument("--self-test", action="store_true",
                        help="run synthetic budget checks")
    args = parser.parse_args(argv)

    if args.self_test:
        return self_test()
    if not args.log:
        parser.error("--log is required unless --self-test is used")
    log_path = Path(args.log)
    baseline_path = Path(args.baseline)
    try:
        if args.update_baseline:
            if not args.cell:
                parser.error("--update-baseline requires --cell")
            update_baseline(log_path, baseline_path, args.cell, args.phase)
            print(f"perf-budget: recorded cell {args.cell} into {baseline_path}")
            return 0
        code, payload, report = evaluate(
            log_path, baseline_path, args.phase, args.tolerance,
            args.extract_only)
    except BudgetError as error:
        print(f"perf-budget: error: {error}", file=sys.stderr)
        return 1

    if args.json:
        Path(args.json).parent.mkdir(parents=True, exist_ok=True)
        Path(args.json).write_text(
            json.dumps(payload, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
    if args.report:
        Path(args.report).parent.mkdir(parents=True, exist_ok=True)
        Path(args.report).write_text(report, encoding="utf-8")
    print(
        f"perf-budget: cell={payload['cell']} phase={payload['phase_mode']} "
        f"status={payload['status']} checks="
        f"{len(payload['phases']) + len(payload['microbenchmarks'])} "
        f"over={len(payload['over_budget'])}")
    if payload["over_budget"]:
        print("perf-budget: over budget: " +
              ", ".join(payload["over_budget"]), file=sys.stderr)
    return code


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except BudgetError as error:
        print(f"perf-budget: error: {error}", file=sys.stderr)
        sys.exit(1)
