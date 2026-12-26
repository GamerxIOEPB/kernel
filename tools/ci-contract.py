#!/usr/bin/env python3
"""Generate and check the M54 shared CI contract.

``docs/ci-contract.json`` is the authoritative record of CI jobs, required
checks, artifact names, fuzz smoke/full limits, performance budget settings,
and the local/remote parity entry points.  This tool validates that JSON,
renders ``include/kernel/ci_contract.h`` so the kernel's ``ci.contract`` test
checks the same values, and checks that ``.github/workflows/ci.yml`` references
every job, required check, and uploaded artifact.

Usage:
    tools/ci-contract.py --generate
    tools/ci-contract.py --check
    tools/ci-contract.py --self-test
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONTRACT = ROOT / "docs" / "ci-contract.json"
HEADER = ROOT / "include" / "kernel" / "ci_contract.h"
WORKFLOW = ROOT / ".github" / "workflows" / "ci.yml"

SCHEMA = 1
MILESTONE = "M54"
EXPECTED_JOB_IDS = [
    "build",
    "docs",
    "tcg-matrix",
    "coverage",
    "fuzz-smoke",
    "evidence-hashes",
    "nightly-kvm",
]
EXPECTED_JOB_WORKFLOWS = {
    "build": "ci.yml",
    "docs": "ci.yml",
    "tcg-matrix": "ci.yml",
    "coverage": "ci.yml",
    "fuzz-smoke": "nightly-fuzz.yml",
    "evidence-hashes": "ci.yml",
    "nightly-kvm": "ci.yml",
}
EXPECTED_REQUIRED = ["build", "docs", "tcg-matrix", "coverage"]
EXPECTED_ARTIFACTS = [
    "ci-logs",
    "ci-coverage",
    "ci-fuzz-corpus",
    "ci-perf",
]


class ContractError(Exception):
    """The contract, generated header, or workflow is inconsistent."""


def fail(message: str) -> None:
    raise ContractError(message)


def load_json(path: Path) -> dict:
    try:
        payload = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        fail(f"cannot read {path}: {error}")
    if not isinstance(payload, dict):
        fail(f"{path} is not a JSON object")
    return payload


def validate_contract(contract: dict) -> dict:
    if contract.get("schema") != SCHEMA:
        fail(f"unsupported schema {contract.get('schema')!r}")
    if contract.get("milestone") != MILESTONE:
        fail(f"milestone is not {MILESTONE}")
    timeout = contract.get("timeout_seconds")
    if not isinstance(timeout, int) or isinstance(timeout, bool) or timeout <= 0:
        fail("timeout_seconds must be a positive integer")
    jobs = contract.get("jobs")
    if not isinstance(jobs, list) or not jobs:
        fail("jobs must be a non-empty list")
    job_ids = []
    required_from_jobs = []
    for job in jobs:
        if not isinstance(job, dict):
            fail("each job must be an object")
        job_id = job.get("id")
        if not isinstance(job_id, str) or not job_id:
            fail("job id must be a non-empty string")
        if job_id in job_ids:
            fail(f"duplicate job id {job_id!r}")
        if not isinstance(job.get("required"), bool):
            fail(f"job {job_id} must declare boolean required")
        if not isinstance(job.get("runner"), str) or not job["runner"]:
            fail(f"job {job_id} must declare a runner")
        workflow = job.get("workflow")
        if not isinstance(workflow, str) or not workflow:
            fail(f"job {job_id} must declare a workflow")
        if workflow != EXPECTED_JOB_WORKFLOWS.get(job_id):
            fail(f"job {job_id} workflow {workflow!r} != "
                 f"{EXPECTED_JOB_WORKFLOWS.get(job_id)!r}")
        job_ids.append(job_id)
        if job["required"]:
            required_from_jobs.append(job_id)
    if job_ids != EXPECTED_JOB_IDS:
        fail(f"job order/ids {job_ids} != {EXPECTED_JOB_IDS}")
    required = contract.get("required_checks")
    if required != EXPECTED_REQUIRED:
        fail(f"required_checks {required!r} != {EXPECTED_REQUIRED!r}")
    if required_from_jobs != required:
        fail("required checks do not match required jobs in order")
    artifacts = contract.get("artifacts")
    if artifacts != EXPECTED_ARTIFACTS:
        fail(f"artifacts {artifacts!r} != {EXPECTED_ARTIFACTS!r}")
    if len(set(artifacts)) != len(artifacts):
        fail("duplicate artifact name")

    fuzz = contract.get("fuzz")
    if not isinstance(fuzz, dict):
        fail("missing fuzz object")
    smoke = fuzz.get("smoke")
    full = fuzz.get("full")
    if not isinstance(smoke, dict) or not isinstance(full, dict):
        fail("missing fuzz smoke/full object")
    for key in ("ops", "seed", "boots"):
        value = smoke.get(key)
        if not isinstance(value, int) or isinstance(value, bool) or value <= 0:
            fail(f"fuzz.smoke.{key} must be a positive integer")
    for key in ("budget_seconds", "boots"):
        value = full.get(key)
        if not isinstance(value, int) or isinstance(value, bool) or value <= 0:
            fail(f"fuzz.full.{key} must be a positive integer")

    perf = contract.get("perf")
    if not isinstance(perf, dict):
        fail("missing perf object")
    for key in ("tool", "baseline"):
        if not isinstance(perf.get(key), str) or not perf[key]:
            fail(f"perf.{key} must be a non-empty string")
    tolerance = perf.get("tolerance")
    if not isinstance(tolerance, (int, float)) or isinstance(tolerance, bool):
        fail("perf.tolerance must be numeric")
    if tolerance < 0:
        fail("perf.tolerance must be non-negative")

    local = contract.get("local")
    if not isinstance(local, dict):
        fail("missing local object")
    for key in ("script", "target", "required_mode", "nightly_fuzz_mode",
                "nightly_kvm_mode"):
        if not isinstance(local.get(key), str) or not local[key]:
            fail(f"local.{key} must be a non-empty string")
    hosted = contract.get("hosted_kvm")
    if not isinstance(hosted, str) or "/dev/kvm" not in hosted:
        fail("hosted_kvm must record the /dev/kvm limitation")
    return contract


def format_number(value: float) -> str:
    if float(value).is_integer():
        return f"{int(value)}.0"
    return f"{value:g}"


def c_string(value: str) -> str:
    return json.dumps(value)


def render_header(contract: dict) -> str:
    validate_contract(contract)
    jobs = contract["jobs"]
    job_ids = [job["id"] for job in jobs]
    required = contract["required_checks"]
    mask = 0
    for index, job in enumerate(job_ids):
        if job in required:
            mask |= 1 << index
    fuzz = contract["fuzz"]
    perf = contract["perf"]
    local = contract["local"]
    artifacts = contract["artifacts"]

    def job_macro(job_id: str) -> str:
        return "CI_CONTRACT_JOB_" + re.sub(r"[^A-Za-z0-9]", "_", job_id).upper()

    def artifact_macro(name: str) -> str:
        trimmed = name[3:] if name.startswith("ci-") else name
        return "CI_CONTRACT_ARTIFACT_" + re.sub(
            r"[^A-Za-z0-9]", "_", trimmed).upper()

    lines = [
        "#ifndef KERNEL_CI_CONTRACT_H",
        "#define KERNEL_CI_CONTRACT_H",
        "",
        "/*",
        " * Generated from docs/ci-contract.json by tools/ci-contract.py.",
        " * Do not edit by hand; update the JSON contract and regenerate.",
        " */",
        f"#define CI_CONTRACT_SCHEMA {contract['schema']}u",
        f"#define CI_CONTRACT_MILESTONE {c_string(contract['milestone'])}",
        f"#define CI_CONTRACT_TIMEOUT_SECONDS {contract['timeout_seconds']}u",
        f"#define CI_CONTRACT_JOB_COUNT {len(jobs)}u",
        f"#define CI_CONTRACT_REQUIRED_COUNT {len(required)}u",
        f"#define CI_CONTRACT_ARTIFACT_COUNT {len(artifacts)}u",
        f"#define CI_CONTRACT_FUZZ_SMOKE_OPS {fuzz['smoke']['ops']}u",
        f"#define CI_CONTRACT_FUZZ_SMOKE_SEED {fuzz['smoke']['seed']}u",
        f"#define CI_CONTRACT_FUZZ_SMOKE_BOOTS {fuzz['smoke']['boots']}u",
        "#define CI_CONTRACT_FULL_FUZZ_BUDGET_SECONDS "
        f"{fuzz['full']['budget_seconds']}u",
        f"#define CI_CONTRACT_FULL_FUZZ_BOOTS {fuzz['full']['boots']}u",
        "#define CI_CONTRACT_PERF_TOLERANCE "
        f"{format_number(perf['tolerance'])}",
    ]
    for job_id in job_ids:
        lines.append(
            f"#define {job_macro(job_id)} {c_string(job_id)}")
    lines.append("#define CI_CONTRACT_JOB_NAMES { \\")
    for index in range(0, len(job_ids), 2):
        pair = job_ids[index:index + 2]
        names = ", ".join(job_macro(job_id) for job_id in pair)
        if index + len(pair) < len(job_ids):
            lines.append(f"    {names}, \\")
        else:
            lines.append(f"    {names} \\")
    lines.append("}")
    for artifact in artifacts:
        lines.append(
            f"#define {artifact_macro(artifact)} {c_string(artifact)}")
    lines.append("#define CI_CONTRACT_ARTIFACT_NAMES { \\")
    for index in range(0, len(artifacts), 2):
        pair = artifacts[index:index + 2]
        names = ", ".join(artifact_macro(name) for name in pair)
        if index + len(pair) < len(artifacts):
            lines.append(f"    {names}, \\")
        else:
            lines.append(f"    {names} \\")
    lines.append("}")
    lines.extend([
        f"#define CI_CONTRACT_REQUIRED_CHECKS 0x{mask:x}u",
        f"#define CI_CONTRACT_LOCAL_SCRIPT {c_string(local['script'])}",
        f"#define CI_CONTRACT_LOCAL_TARGET {c_string(local['target'])}",
        f"#define CI_CONTRACT_LOCAL_REQUIRED_MODE "
        f"{c_string(local['required_mode'])}",
        f"#define CI_CONTRACT_LOCAL_NIGHTLY_FUZZ_MODE "
        f"{c_string(local['nightly_fuzz_mode'])}",
        f"#define CI_CONTRACT_LOCAL_NIGHTLY_MODE "
        f"{c_string(local['nightly_kvm_mode'])}",
        f"#define CI_CONTRACT_PERF_TOOL {c_string(perf['tool'])}",
        f"#define CI_CONTRACT_PERF_BASELINE {c_string(perf['baseline'])}",
        f"#define CI_CONTRACT_HOSTED_KVM {c_string(contract['hosted_kvm'])}",
        "",
        "#endif /* KERNEL_CI_CONTRACT_H */",
        "",
    ])
    return "\n".join(lines)


def workflow_has_job(text: str, job_id: str) -> bool:
    return re.search(rf"^  {re.escape(job_id)}:\s*$", text,
                     re.MULTILINE) is not None


def check_workflows(contract: dict, root: Path) -> None:
    workflow_dir = root / ".github" / "workflows"
    paths = sorted(set(workflow_dir.glob("*.yml")) |
                   set(workflow_dir.glob("*.yaml")))
    if not paths:
        fail(f"no workflows found in {workflow_dir}")
    workflows: dict[str, str] = {}
    for path in paths:
        try:
            workflows[path.name] = path.read_text(encoding="utf-8")
        except OSError as error:
            fail(f"cannot read workflow {path}: {error}")

    for job in contract["jobs"]:
        job_id = job["id"]
        workflow = job["workflow"]
        if workflow not in workflows:
            fail(f"workflow {workflow!r} for job {job_id!r} is missing")
        if not workflow_has_job(workflows[workflow], job_id):
            fail(f"workflow {workflow!r} is missing job {job_id!r}")
        for name, text in workflows.items():
            if name != workflow and workflow_has_job(text, job_id):
                fail(f"job {job_id!r} must only be defined in {workflow!r}, "
                     f"found in {name!r}")

    combined = "\n".join(workflows.values())
    ci_text = workflows.get("ci.yml", "")
    for artifact in contract["artifacts"]:
        if not any(re.search(rf"\bname:\s*{re.escape(artifact)}\b", text)
                   for text in workflows.values()):
            fail(f"workflows are missing artifact {artifact!r}")
    for check in contract["required_checks"]:
        if not workflow_has_job(ci_text, check):
            fail(f"required check {check!r} is not a ci.yml job")
    local = contract["local"]
    for value in (local["script"], local["target"], local["required_mode"],
                  local["nightly_fuzz_mode"], local["nightly_kvm_mode"]):
        if value not in combined:
            fail(f"workflows do not reference local parity value {value!r}")
    if "/dev/kvm" not in ci_text or "77" not in ci_text:
        fail("ci.yml does not record the hosted /dev/kvm skip path")
    perf = contract["perf"]
    for value in (perf["tool"], perf["baseline"]):
        if value not in ci_text:
            fail(f"ci.yml does not reference perf value {value!r}")

    fuzz_job = next(job for job in contract["jobs"]
                    if job["id"] == "fuzz-smoke")
    fuzz_text = workflows[fuzz_job["workflow"]]
    smoke = contract["fuzz"]["smoke"]
    for key in ("ops", "seed", "boots"):
        if str(smoke[key]) not in fuzz_text:
            fail(f"nightly fuzz workflow does not reference fuzz.smoke.{key}")
    full = contract["fuzz"]["full"]
    if str(full["budget_seconds"]) not in ci_text or \
            str(full["boots"]) not in ci_text:
        fail("ci.yml does not reference the full fuzz limits")

    nightly_workflows = sorted({job["workflow"] for job in contract["jobs"]
                                if job["workflow"] != "ci.yml"})
    for name in nightly_workflows:
        text = workflows[name]
        if not re.search(r"^on:\s*$", text, re.MULTILINE):
            fail(f"nightly workflow {name!r} is missing on:")
        if not re.search(r"^\s+schedule:\s*$", text, re.MULTILINE):
            fail(f"nightly workflow {name!r} is missing schedule:")
        if not re.search(r"^\s+workflow_dispatch:\s*$", text, re.MULTILINE):
            fail(f"nightly workflow {name!r} is missing workflow_dispatch:")
        if re.search(r"^\s+(push|pull_request):", text, re.MULTILINE):
            fail(f"nightly workflow {name!r} must not run on push/pull_request")
        if not re.search(r"^\s+- cron:\s*['\"]?[^'\"\n]+['\"]?\s*$", text,
                         re.MULTILINE):
            fail(f"nightly workflow {name!r} is missing a cron schedule")


def check_tree(root: Path) -> None:
    contract = validate_contract(load_json(root / "docs" / "ci-contract.json"))
    expected = render_header(contract)
    header_path = root / "include" / "kernel" / "ci_contract.h"
    try:
        actual = header_path.read_text(encoding="utf-8")
    except OSError as error:
        fail(f"cannot read {header_path}: {error}")
    if actual != expected:
        fail(f"{header_path} is stale; run tools/ci-contract.py --generate")
    check_workflows(contract, root)


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "docs").mkdir()
        (root / "include" / "kernel").mkdir(parents=True)
        (root / ".github" / "workflows").mkdir(parents=True)
        contract = load_json(CONTRACT)
        (root / "docs" / "ci-contract.json").write_text(
            json.dumps(contract, indent=2) + "\n", encoding="utf-8")
        header = render_header(contract)
        (root / "include" / "kernel" / "ci_contract.h").write_text(
            header, encoding="utf-8")
        workflows = {}
        for path in sorted(WORKFLOW.parent.glob("*.yml")):
            content = path.read_text(encoding="utf-8")
            workflows[path.name] = content
            (root / ".github" / "workflows" / path.name).write_text(
                content, encoding="utf-8")
        workflow = workflows["ci.yml"]
        nightly_workflow = workflows["nightly-fuzz.yml"]
        check_tree(root)

        broken = json.loads(json.dumps(contract))
        broken["jobs"][0]["id"] = "build"
        broken["jobs"].append(dict(broken["jobs"][0]))
        try:
            validate_contract(broken)
        except ContractError:
            pass
        else:
            raise AssertionError("duplicate job did not fail")

        broken = json.loads(json.dumps(contract))
        broken["required_checks"] = ["build"]
        try:
            validate_contract(broken)
        except ContractError:
            pass
        else:
            raise AssertionError("mismatched required checks did not fail")

        (root / "include" / "kernel" / "ci_contract.h").write_text(
            header.replace("3600u", "1u"), encoding="utf-8")
        try:
            check_tree(root)
        except ContractError:
            pass
        else:
            raise AssertionError("stale header did not fail")

        (root / "include" / "kernel" / "ci_contract.h").write_text(
            header, encoding="utf-8")
        (root / ".github" / "workflows" / "ci.yml").write_text(
            workflow.replace("  nightly-kvm:\n", "  nightly:\n"),
            encoding="utf-8")
        try:
            check_tree(root)
        except ContractError:
            pass
        else:
            raise AssertionError("workflow missing job did not fail")

        (root / ".github" / "workflows" / "ci.yml").write_text(
            workflow, encoding="utf-8")
        nightly_path = root / ".github" / "workflows" / "nightly-fuzz.yml"
        nightly_path.write_text(
            nightly_workflow.replace("  fuzz-smoke:\n", "  nightly-fuzz:\n"),
            encoding="utf-8")
        try:
            check_tree(root)
        except ContractError:
            pass
        else:
            raise AssertionError("nightly workflow missing job did not fail")

        nightly_path.write_text(nightly_workflow, encoding="utf-8")
        (root / ".github" / "workflows" / "ci.yml").write_text(
            workflow.replace("  evidence-hashes:\n",
                             "  fuzz-smoke:\n    runs-on: ubuntu-latest\n"
                             "  evidence-hashes:\n"),
            encoding="utf-8")
        try:
            check_tree(root)
        except ContractError:
            pass
        else:
            raise AssertionError("fuzz job in push workflow did not fail")

        (root / ".github" / "workflows" / "ci.yml").write_text(
            workflow, encoding="utf-8")
        nightly_path.write_text(
            nightly_workflow.replace("  workflow_dispatch:\n", "  push:\n"),
            encoding="utf-8")
        try:
            check_tree(root)
        except ContractError:
            pass
        else:
            raise AssertionError("nightly push trigger did not fail")

    print("ci-contract: self-test PASS (render, header, workflow, "
          "duplicate job, required mismatch, stale header, missing job, "
          "nightly job/trigger)")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--generate", action="store_true",
                       help="regenerate include/kernel/ci_contract.h")
    group.add_argument("--check", action="store_true",
                       help="verify the JSON contract, header, and workflow")
    group.add_argument("--self-test", action="store_true",
                       help="run synthetic contract checks")
    args = parser.parse_args(argv)
    try:
        if args.self_test:
            return self_test()
        if args.generate:
            contract = validate_contract(load_json(CONTRACT))
            HEADER.write_text(render_header(contract), encoding="utf-8")
            print(f"ci-contract: wrote {HEADER.relative_to(ROOT)}")
            return 0
        check_tree(ROOT)
        contract = load_json(CONTRACT)
        print(
            f"ci-contract: PASS schema={contract['schema']} "
            f"jobs={len(contract['jobs'])} "
            f"required={len(contract['required_checks'])} "
            f"artifacts={len(contract['artifacts'])} "
            f"timeout={contract['timeout_seconds']}")
        return 0
    except ContractError as error:
        print(f"ci-contract: error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
