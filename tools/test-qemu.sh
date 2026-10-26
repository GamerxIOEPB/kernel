#!/usr/bin/env bash
# Boot the hybrid ISO in QEMU and validate the kernel self-test result.
#
# Usage: test-qemu.sh <bios|uefi> <tcg|kvm>
# Environment:
#   BUILD_DIR   build kind directory (default: build/selftest)
#   ISO         ISO path (default: $BUILD_DIR/kernel.iso)
#   TIMEOUT     seconds before the run is killed (default: 180)
#   OVMF_FD     combined OVMF firmware image for UEFI
#
# Exit status: 0 on PASS, 1 on failure, 2 on invalid arguments, 77 if KVM is
# requested but unavailable.

set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 <bios|uefi> <tcg|kvm>" >&2
    exit 2
fi

mode=$1
accel=$2
build_dir=${BUILD_DIR:-build/selftest}
iso=${ISO:-$build_dir/kernel.iso}
timeout_seconds=${TIMEOUT:-180}
ovmf_fd=${OVMF_FD:-/usr/share/edk2/x64/OVMF.4m.fd}

case "$mode" in
    bios|uefi) ;;
    *) echo "error: mode must be bios or uefi" >&2; exit 2 ;;
esac

case "$accel" in
    tcg)
        accel_args=(-accel tcg,thread=single -cpu max)
        ;;
    kvm)
        if [[ ! -r /dev/kvm || ! -w /dev/kvm ]]; then
            echo "SKIP: /dev/kvm is not readable and writable" >&2
            exit 77
        fi
        accel_args=(-accel kvm -cpu host)
        ;;
    *)
        echo "error: acceleration must be tcg or kvm" >&2
        exit 2
        ;;
esac

if [[ ! -f "$iso" ]]; then
    echo "error: ISO not found: $iso (run make iso first)" >&2
    exit 1
fi

mkdir -p "$build_dir/logs"
log="$build_dir/logs/${mode}-${accel}.log"

qemu_args=(
    -M q35
    -m 512M
    -smp 1
    -display none
    -monitor none
    -serial stdio
    -no-reboot
    -device isa-debug-exit,iobase=0x501,iosize=4
    -cdrom "$iso"
    -boot order=d
    -net none
)

if [[ "$mode" == "uefi" ]]; then
    if [[ ! -f "$ovmf_fd" ]]; then
        echo "error: OVMF firmware image not found: $ovmf_fd" >&2
        exit 1
    fi
    firmware_copy="$build_dir/ovmf-${accel}.fd"
    cp "$ovmf_fd" "$firmware_copy"
    qemu_args+=(-drive "if=pflash,format=raw,file=$firmware_copy")
fi

echo "boot: mode=$mode accel=$accel iso=$iso"
set +e
timeout --foreground "$timeout_seconds" \
    qemu-system-x86_64 "${accel_args[@]}" "${qemu_args[@]}" \
    >"$log" 2>&1
rc=$?
set -e

if [[ $rc -eq 124 ]]; then
    echo "FAIL: QEMU timed out after ${timeout_seconds}s; log: $log" >&2
    tail -n 80 "$log" >&2 || true
    exit 1
fi

if [[ $rc -eq 35 ]]; then
    echo "FAIL: kernel reported a self-test failure (QEMU exit 35); log: $log" >&2
    tail -n 80 "$log" >&2 || true
    exit 1
fi

if [[ $rc -ne 33 ]]; then
    echo "FAIL: QEMU exit status $rc (expected 33 for kernel PASS); log: $log" >&2
    tail -n 80 "$log" >&2 || true
    exit 1
fi

if ! grep -q '^\[TEST\] exit: PASS' "$log"; then
    echo "FAIL: QEMU reported success but the kernel log has no PASS marker; log: $log" >&2
    tail -n 80 "$log" >&2 || true
    exit 1
fi

echo "PASS: $mode/$accel"
grep -E '^\[(INFO|WARN|ERROR|FATAL)\] (boot|kernel|cpu|selftest)|^\[TEST\]' "$log" \
    | tail -n 25 || true
