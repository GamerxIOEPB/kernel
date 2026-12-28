#!/usr/bin/env bash
# Local parity runner for the M54 CI contract.
#
# Usage:
#   tools/ci-local.sh required       # all four required checks (make ci)
#   tools/ci-local.sh nightly-fuzz   # scheduled bounded FUZZ=1 smoke campaign
#   tools/ci-local.sh nightly-kvm    # KVM matrix, perf budgets, full fuzz
#   tools/ci-local.sh <stage>        # build|docs|tcg-matrix|coverage|fuzz-smoke|evidence-hashes
#
# The contract lives in docs/ci-contract.json and is checked by
# tools/ci-contract.py.  Artifacts are collected under build/ci/artifacts by
# default (override CI_ROOT or CI_ARTIFACT_ROOT).  The required mode runs the
# same checks as the hosted push/PR CI jobs; nightly-fuzz runs the scheduled
# fuzz workflow locally, and nightly-kvm exits 77 when /dev/kvm is not readable
# and writable, matching tools/test-qemu.sh.

set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$ROOT"
source "$ROOT/tools/lib/host.sh"

CI_ROOT=${CI_ROOT:-build/ci}
ARTIFACT_ROOT=${CI_ARTIFACT_ROOT:-$CI_ROOT/artifacts}
LOG_DIR=$ARTIFACT_ROOT/ci-logs
COV_DIR=$ARTIFACT_ROOT/ci-coverage
FUZZ_DIR=$ARTIFACT_ROOT/ci-fuzz-corpus
PERF_DIR=$ARTIFACT_ROOT/ci-perf
JOBS=${CI_JOBS:-$(host_cpu_count)}
FUZZ_SMOKE_OPS=${CI_FUZZ_SMOKE_OPS:-200}
FUZZ_SMOKE_SEED=${CI_FUZZ_SMOKE_SEED:-1}
FUZZ_SMOKE_BOOTS=${CI_FUZZ_SMOKE_BOOTS:-1}
# FUZZ=1 forces COVERAGE=1, so the full 403-test boot is instrumented and
# slow under TCG; keep the smoke budget inside the 3600 s contract timeout.
FUZZ_SMOKE_BUDGET_SECONDS=${CI_FUZZ_SMOKE_BUDGET_SECONDS:-3000}
FUZZ_SMOKE_BOOT_TIMEOUT=${CI_FUZZ_SMOKE_BOOT_TIMEOUT:-3000}
FUZZ_FULL_BUDGET_SECONDS=${CI_FUZZ_FULL_BUDGET_SECONDS:-900}
FUZZ_FULL_BOOTS=${CI_FUZZ_FULL_BOOTS:-2}
# The trace-pc collector is lossy, so a fresh run can differ by a branch in a
# small subsystem (for example crypto 36/73 vs 37/73).  Keep the recorded
# evidence gate at 0.5 pp and allow 3.0 pp in CI parity so one or two evicted
# branches do not fail an otherwise unchanged coverage run.
COVERAGE_TOLERANCE=${CI_COVERAGE_TOLERANCE:-3.0}
SELFTEST_DIR=$CI_ROOT/selftest
RELEASE_DIR=$CI_ROOT/release
COVERAGE_DIR=$CI_ROOT/coverage
FUZZ_DIR_BUILD=$CI_ROOT/fuzz
MODE=${1:-required}

if [[ $# -gt 1 ]]; then
    echo "usage: $0 [required|nightly-fuzz|nightly-kvm|build|docs|tcg-matrix|coverage|fuzz-smoke|evidence-hashes]" >&2
    exit 2
fi

mkdir -p "$LOG_DIR" "$COV_DIR" "$FUZZ_DIR" "$PERF_DIR"

log() {
    echo "ci-local[$MODE]: $*"
}

collect_artifacts() {
    # Preserve serial logs and partial campaign output even when a QEMU stage
    # fails, so uploaded artifacts contain the full log instead of only the
    # tail printed by tools/test-qemu.sh.
    set +e
    if [[ -d "$SELFTEST_DIR/logs" ]]; then
        for name in bios-tcg.log uefi-tcg.log; do
            if [[ -f "$SELFTEST_DIR/logs/$name" ]]; then
                cp "$SELFTEST_DIR/logs/$name" "$LOG_DIR/$name"
            fi
        done
    fi
    if [[ -d "$COVERAGE_DIR/logs" ]]; then
        for name in bios-kvm-coverage.log bios-tcg-coverage.log; do
            if [[ -f "$COVERAGE_DIR/logs/$name" ]]; then
                cp "$COVERAGE_DIR/logs/$name" "$COV_DIR/$name"
            fi
        done
    fi
    if [[ -d "$CI_ROOT/fuzz-smoke" ]]; then
        for name in campaign.json corpus.bin boot-01.log triage-boot-01.txt; do
            if [[ -f "$CI_ROOT/fuzz-smoke/$name" ]]; then
                cp "$CI_ROOT/fuzz-smoke/$name" "$FUZZ_DIR/$name"
            fi
        done
    fi
    return 0
}

trap collect_artifacts EXIT

run_logged() {
    local logfile=$1
    shift
    log "run: $*"
    set +e
    "$@" 2>&1 | tee "$logfile"
    local status=${PIPESTATUS[0]}
    set -e
    if [[ $status -ne 0 ]]; then
        echo "ci-local[$MODE]: FAIL: command exited $status: $*" >&2
        return "$status"
    fi
    return 0
}

accel_auto() {
    if [[ -r /dev/kvm && -w /dev/kvm ]]; then
        echo kvm
    else
        echo tcg
    fi
}

stage_docs() {
    run_logged "$LOG_DIR/docs.log" "$PYTHON" tools/check-docs.py
    run_logged "$LOG_DIR/ci-contract-check.log" "$PYTHON" tools/ci-contract.py --check
    run_logged "$LOG_DIR/ci-contract-selftest.log" "$PYTHON" tools/ci-contract.py --self-test
    run_logged "$LOG_DIR/perf-budget-selftest.log" "$PYTHON" tools/perf-budget.py --self-test
    run_logged "$LOG_DIR/evidence-selftest.log" "$PYTHON" tools/check-evidence-hashes.py --self-test
    run_logged "$LOG_DIR/docs-check.log" make docs-check
}

stage_build() {
    run_logged "$LOG_DIR/build-selftest.log" \
        make -j"$JOBS" SELFTEST=1 BUILD_DIR="$SELFTEST_DIR" iso
    run_logged "$LOG_DIR/build-release.log" \
        make -j"$JOBS" SELFTEST=0 BUILD_DIR="$RELEASE_DIR" iso
    test -f "$SELFTEST_DIR/kernel.elf"
    test -f "$SELFTEST_DIR/kernel.iso"
    test -f "$RELEASE_DIR/kernel.elf"
    test -f "$RELEASE_DIR/kernel.iso"
    for kind in selftest release; do
        if [[ "$kind" == "selftest" ]]; then
            dir=$SELFTEST_DIR
        else
            dir=$RELEASE_DIR
        fi
        run_logged "$LOG_DIR/verify-${kind}-elf.log" \
            "$PYTHON" tools/verify-elf.py all --build-dir "$dir"
        run_logged "$LOG_DIR/verify-${kind}-iso.log" \
            "$PYTHON" tools/verify-iso.py "$dir/kernel.iso" --build-dir "$dir"
    done
    {
        echo "build stage PASS"
        echo "selftest_dir=$SELFTEST_DIR"
        echo "release_dir=$RELEASE_DIR"
        for file in "$SELFTEST_DIR/kernel.elf" "$SELFTEST_DIR/kernel.iso" \
                    "$RELEASE_DIR/kernel.elf" "$RELEASE_DIR/kernel.iso"; do
            printf '%s  %s\n' "$(host_hash "$file" sha256)" "$file"
        done
    } > "$LOG_DIR/build-summary.txt"
    log "build PASS"
}

stage_tcg_matrix() {
    run_logged "$LOG_DIR/tcg-matrix-build.log" \
        make -j"$JOBS" SELFTEST=1 BUILD_DIR="$SELFTEST_DIR" iso
    local timeout=${CI_TCG_TIMEOUT:-1200}
    for firmware in bios uefi; do
        run_logged "$LOG_DIR/tcg-${firmware}-tcg-run.log" \
            env BUILD_DIR="$SELFTEST_DIR" TIMEOUT="$timeout" \
            bash "$ROOT/tools/test-qemu.sh" "$firmware" tcg normal
        cp "$SELFTEST_DIR/logs/${firmware}-tcg.log" \
            "$LOG_DIR/tcg-${firmware}-tcg.log"
    done
    log "tcg-matrix PASS (bios, uefi)"
}

stage_coverage() {
    run_logged "$LOG_DIR/coverage-build.log" \
        make -j"$JOBS" COVERAGE=1 SELFTEST=1 BUILD_DIR="$COVERAGE_DIR" iso
    run_logged "$LOG_DIR/verify-coverage-elf.log" \
        "$PYTHON" tools/verify-elf.py all --build-dir "$COVERAGE_DIR"
    run_logged "$LOG_DIR/verify-coverage-iso.log" \
        "$PYTHON" tools/verify-iso.py "$COVERAGE_DIR/kernel.iso" \
        --build-dir "$COVERAGE_DIR"
    local accel
    accel=$(accel_auto)
    local baseline=docs/coverage-baseline.json
    if [[ "$accel" == "tcg" ]]; then
        # Emulated TCG CPUs lack host-only arch paths such as PCID/INVPCID,
        # so the hosted coverage cell uses its own recorded baseline.
        baseline=docs/coverage-baseline-tcg.json
    fi
    local timeout=${CI_COVERAGE_TIMEOUT:-5400}
    run_logged "$LOG_DIR/coverage-run.log" \
        env BUILD_DIR="$COVERAGE_DIR" TIMEOUT="$timeout" \
        bash "$ROOT/tools/test-qemu.sh" bios "$accel" coverage
    cp "$COVERAGE_DIR/logs/bios-${accel}-coverage.log" \
        "$COV_DIR/bios-${accel}-coverage.log"
    run_logged "$LOG_DIR/coverage-report.log" \
        "$PYTHON" tools/coverage-report.py \
        --log "$COVERAGE_DIR/logs/bios-${accel}-coverage.log" \
        --kernel "$COVERAGE_DIR/kernel.elf" \
        --module-dir "$COVERAGE_DIR/modules" \
        --report "$COV_DIR/coverage-report.md" \
        --json "$COV_DIR/coverage.json" \
        --baseline "$baseline" \
        --tolerance "$COVERAGE_TOLERANCE"
    log "coverage PASS (bios/$accel)"
}

stage_fuzz_smoke() {
    run_logged "$LOG_DIR/fuzz-build.log" \
        make -j"$JOBS" FUZZ=1 BUILD_DIR="$FUZZ_DIR_BUILD" iso
    run_logged "$LOG_DIR/verify-fuzz-elf.log" \
        "$PYTHON" tools/verify-elf.py all --build-dir "$FUZZ_DIR_BUILD"
    run_logged "$LOG_DIR/verify-fuzz-iso.log" \
        "$PYTHON" tools/verify-iso.py "$FUZZ_DIR_BUILD/kernel.iso" \
        --build-dir "$FUZZ_DIR_BUILD"
    local accel
    accel=$(accel_auto)
    local work=$CI_ROOT/fuzz-smoke
    run_logged "$LOG_DIR/fuzz-smoke.log" \
        "$PYTHON" tools/fuzz-run.py campaign \
        --mode bios --accel "$accel" \
        --build-dir "$FUZZ_DIR_BUILD" --work "$work" \
        --seed "$FUZZ_SMOKE_SEED" --max-inputs "$FUZZ_SMOKE_OPS" \
        --max-mutations 4 \
        --budget "$FUZZ_SMOKE_BUDGET_SECONDS" --boots "$FUZZ_SMOKE_BOOTS" \
        --boot-timeout "$FUZZ_SMOKE_BOOT_TIMEOUT" --min-boot-seconds 30
    cp "$work/campaign.json" "$FUZZ_DIR/campaign.json"
    cp "$work/corpus.bin" "$FUZZ_DIR/corpus.bin"
    cp "$work/boot-01.log" "$FUZZ_DIR/boot-01.log"
    log "fuzz-smoke PASS (seed=1 ops=200 boots=1 accel=$accel)"
}

stage_evidence_hashes() {
    run_logged "$LOG_DIR/evidence-hashes.log" \
        "$PYTHON" tools/check-evidence-hashes.py \
        --manifest docs/evidence/stage1/m54-manifest.txt \
        --require-prefix m54-
    log "evidence-hashes PASS"
}

run_perf_cell() {
    local cell=$1
    local phase=$2
    local logfile=$3
    run_logged "$LOG_DIR/perf-${cell}-${phase}.log" \
        "$PYTHON" tools/perf-budget.py --log "$logfile" \
        --baseline docs/perf-baseline.json \
        --report "$PERF_DIR/${cell}-${phase}.md" \
        --json "$PERF_DIR/${cell}-${phase}.json"
}

stage_nightly_kvm() {
    if [[ ! -r /dev/kvm || ! -w /dev/kvm ]]; then
        echo "ci-local[nightly-kvm]: SKIP: /dev/kvm is not readable and writable (harness exit 77)" >&2
        return 77
    fi
    stage_build
    local timeout=${CI_KVM_TIMEOUT:-1200}
    for firmware in bios uefi; do
        run_logged "$LOG_DIR/kvm-${firmware}-kvm-run.log" \
            env BUILD_DIR="$SELFTEST_DIR" TIMEOUT="$timeout" \
            bash "$ROOT/tools/test-qemu.sh" "$firmware" kvm normal
        cp "$SELFTEST_DIR/logs/${firmware}-kvm.log" \
            "$LOG_DIR/kvm-${firmware}-kvm.log"
        run_perf_cell "${firmware}-kvm" selftest \
            "$SELFTEST_DIR/logs/${firmware}-kvm.log"

        run_logged "$LOG_DIR/kvm-${firmware}-release-run.log" \
            env BUILD_DIR="$RELEASE_DIR" TIMEOUT=120 \
            bash "$ROOT/tools/test-qemu.sh" "$firmware" kvm release
        cp "$RELEASE_DIR/logs/${firmware}-kvm-release.log" \
            "$LOG_DIR/kvm-${firmware}-release.log"
        run_perf_cell "${firmware}-kvm" boot \
            "$RELEASE_DIR/logs/${firmware}-kvm-release.log"
    done

    local work=$CI_ROOT/fuzz-full
    run_logged "$LOG_DIR/fuzz-full.log" \
        "$PYTHON" tools/fuzz-run.py campaign \
        --mode bios --accel kvm \
        --build-dir "$FUZZ_DIR_BUILD" --work "$work" \
        --seed 1 --max-inputs 64 --max-mutations 4 \
        --budget "$FUZZ_FULL_BUDGET_SECONDS" --boots "$FUZZ_FULL_BOOTS" \
        --boot-timeout 420 --min-boot-seconds 60
    cp "$work/campaign.json" "$FUZZ_DIR/full-campaign.json"
    cp "$work/corpus.bin" "$FUZZ_DIR/full-corpus.bin"
    log "nightly-kvm PASS"
}

case "$MODE" in
    build) stage_build ;;
    docs) stage_docs ;;
    tcg-matrix) stage_tcg_matrix ;;
    coverage) stage_coverage ;;
    fuzz-smoke | nightly-fuzz) stage_fuzz_smoke ;;
    evidence-hashes) stage_evidence_hashes ;;
    nightly-kvm) stage_nightly_kvm ;;
    required)
        stage_docs
        stage_build
        stage_tcg_matrix
        stage_coverage
        log "required PASS (docs, build, tcg-matrix, coverage)"
        ;;
    *)
        echo "error: unknown mode '$MODE'" >&2
        exit 2
        ;;
esac
