#!/usr/bin/env bash
# Boot the hybrid ISO in QEMU and validate the kernel self-test result.
#
# Usage: test-qemu.sh <bios|uefi> <tcg|kvm> [normal|panic|canary|canary-module|release|lockdown|sig-unsigned|sig-tampered|secureboot|secureboot-require|tpm|attest|tpm-require|keyseal-seal|keyseal-unseal|keyseal-fallback|keyseal-require|keyseal-tamper|keyseal-pcr|keyseal-pcr-require|microcode-require|microcode-require-ok|revocation-seed|revocation-unseal|revocation-nobundle|coverage|fuzz]
# Environment:
#   BUILD_DIR   build kind directory (default: build/selftest)
#   ISO         ISO path (default: $BUILD_DIR/kernel.iso)
#   TIMEOUT     seconds before the run is killed (default: 180)
#   OVMF_FD     combined OVMF firmware image for UEFI
#   OVMF_CODE   split Secure Boot firmware code image (secureboot expectation)
#   OVMF_VARS   split Secure Boot variable-store template (secureboot expectation)
#   SMP_CPUS    application-processor count (default: 4)
#   SWAP_IMAGE  ATA swap image path (default: $BUILD_DIR/swap-<mode>-<accel>-<expect>.img)
#   SWAP_SIZE   swap image size passed to truncate (default: 16M)
#   KFS_IMAGE   persistent ATA primary-slave image (default: $BUILD_DIR/kfs-<mode>-<accel>.img)
#   KFS_SIZE    size used when creating KFS_IMAGE (default: 16M)
#   VIRTIO_BLK_IMAGE  virtio-blk image (default: $BUILD_DIR/virtio-blk-<mode>-<accel>.img)
#   VIRTIO_BLK_SIZE   size used when creating VIRTIO_BLK_IMAGE (default: 16M)
#   M11_PEER          host network peer script (default: tools/m11-peer.py)
#   M11_TCP_ECHO_PORT host TCP echo port (default: 39001)
#   M11_UDP_ECHO_PORT host UDP echo port (default: 39002)
#   M11_DNS_PORT      host DNS port (default: 39003)
#   M11_TCP_GUEST_PORT host-forwarded guest TCP port (default: 39004)
#   M11_UDP_GUEST_PORT host-forwarded guest UDP port (default: 39005)
#   QEMU_CPU          QEMU -cpu model/options (default: max for TCG, host for KVM)
#   QEMU_TCG_THREAD   TCG thread mode, single or multi (default: single)
#   QEMU_TCG_TB_SIZE  optional TCG translation-block cache size in MiB
#
# Exit status: 0 on PASS, 1 on failure, 2 on invalid arguments, 77 if KVM is
# requested but unavailable.

set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 ]]; then
    echo "usage: $0 <bios|uefi> <tcg|kvm> [normal|panic|canary|canary-module|release|lockdown|sig-unsigned|sig-tampered|secureboot|secureboot-require|secureboot-prod|secureboot-prod-release|secureboot-prod-reject|secureboot-rotation|secureboot-rotation-old|tpm|attest|tpm-require|keyseal-seal|keyseal-unseal|keyseal-fallback|keyseal-require|keyseal-tamper|keyseal-pcr|keyseal-pcr-require|microcode-require|microcode-require-ok|revocation-seed|revocation-unseal|revocation-nobundle|coverage|fuzz]" >&2
    exit 2
fi

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"

mode=$1
accel=$2
expect=${3:-normal}
build_dir=${BUILD_DIR:-build/selftest}
case "${3:-normal}" in
    secureboot) iso=${ISO:-$build_dir/kernel-secureboot.iso} ;;
    secureboot-require) iso=${ISO:-$build_dir/kernel-require.iso} ;;
    secureboot-prod) iso=${ISO:-$build_dir/kernel-prod-secureboot.iso} ;;
    secureboot-prod-release) iso=${ISO:-$build_dir/kernel-prod-release.iso} ;;
    secureboot-prod-reject) iso=${ISO:-$build_dir/kernel-prod-reject.iso} ;;
    secureboot-rotation) iso=${ISO:-$build_dir/kernel-prod-rotation.iso} ;;
    secureboot-rotation-old) iso=${ISO:-$build_dir/kernel-prod-old-reject.iso} ;;
    tpm-require) iso=${ISO:-$build_dir/kernel-tpm-require.iso} ;;
    keyseal-require) iso=${ISO:-$build_dir/kernel-keyseal-require.iso} ;;
    keyseal-pcr) iso=${ISO:-$build_dir/kernel-keyseal-pcr.iso} ;;
    keyseal-pcr-require) iso=${ISO:-$build_dir/kernel-keyseal-pcr-require.iso} ;;
    microcode-require|microcode-require-ok)
        iso=${ISO:-$build_dir/kernel-microcode-require.iso} ;;
    revocation-seed|revocation-unseal)
        iso=${ISO:-$build_dir/kernel-revocation-seed.iso} ;;
    *) iso=${ISO:-$build_dir/kernel.iso} ;;
esac
secureboot_cell=0
case "$expect" in
    secureboot|secureboot-prod|secureboot-prod-release|secureboot-prod-reject|secureboot-rotation|secureboot-rotation-old)
        secureboot_cell=1 ;;
esac
timeout_seconds=${TIMEOUT:-180}
ovmf_fd=${OVMF_FD:-}
ovmf_code=${OVMF_CODE:-}
ovmf_vars=${OVMF_VARS:-}
smp_cpus=${SMP_CPUS:-4}
swap_image=${SWAP_IMAGE:-$build_dir/swap-${mode}-${accel}-${expect}.img}
swap_size=${SWAP_SIZE:-16M}
kfs_image=${KFS_IMAGE:-$build_dir/kfs-${mode}-${accel}.img}
kfs_size=${KFS_SIZE:-16M}
virtio_blk_image=${VIRTIO_BLK_IMAGE:-$build_dir/virtio-blk-${mode}-${accel}.img}
virtio_blk_size=${VIRTIO_BLK_SIZE:-16M}
m11_peer=${M11_PEER:-$HOST_TOOLS_DIR/m11-peer.py}
m11_tcp_echo_port=${M11_TCP_ECHO_PORT:-39001}
m11_udp_echo_port=${M11_UDP_ECHO_PORT:-39002}
m11_dns_port=${M11_DNS_PORT:-39003}
m11_tcp_guest_port=${M11_TCP_GUEST_PORT:-39004}
m11_udp_guest_port=${M11_UDP_GUEST_PORT:-39005}

if ! [[ "$smp_cpus" =~ ^[1-9][0-9]*$ ]]; then
    echo "error: SMP_CPUS must be a positive integer" >&2
    exit 2
fi

case "$mode" in
    bios|uefi) ;;
    *) echo "error: mode must be bios or uefi" >&2; exit 2 ;;
esac

case "$accel" in
    tcg)
        tcg_accel="tcg,thread=${QEMU_TCG_THREAD:-single}"
        if [[ -n "${QEMU_TCG_TB_SIZE:-}" ]]; then
            tcg_accel+=",tb-size=${QEMU_TCG_TB_SIZE}"
        fi
        accel_args=(-accel "$tcg_accel" -cpu "${QEMU_CPU:-max}")
        machine_args=(-M q35)
        ;;
    kvm)
        if [[ ! -r /dev/kvm || ! -w /dev/kvm ]]; then
            echo "SKIP: /dev/kvm is not readable and writable" >&2
            exit 77
        fi
        accel_args=(-accel kvm -cpu "${QEMU_CPU:-host}")
        # VT-d interrupt remapping requires a split irqchip under KVM.
        machine_args=(-M q35,kernel-irqchip=split)
        ;;
    *)
        echo "error: acceleration must be tcg or kvm" >&2
        exit 2
        ;;
esac

if [[ "$secureboot_cell" -eq 1 ]]; then
    if [[ "$accel" == "kvm" ]]; then
        machine_args=(-M q35,smm=on,kernel-irqchip=split)
    else
        machine_args=(-M q35,smm=on)
    fi
fi

case "$expect" in
    normal) log_suffix="" ;;
    panic) log_suffix="-panic" ;;
    canary) log_suffix="-canary" ;;
    canary-module) log_suffix="-canary-module" ;;
    release) log_suffix="-release" ;;
    lockdown) log_suffix="-lockdown" ;;
    sig-unsigned) log_suffix="-sig-unsigned" ;;
    sig-tampered) log_suffix="-sig-tampered" ;;
    secureboot) log_suffix="-secureboot" ;;
    secureboot-require) log_suffix="-secureboot-require" ;;
    secureboot-prod) log_suffix="-secureboot-prod" ;;
    secureboot-prod-release) log_suffix="-secureboot-prod-release" ;;
    secureboot-prod-reject) log_suffix="-secureboot-prod-reject" ;;
    secureboot-rotation) log_suffix="-secureboot-rotation" ;;
    secureboot-rotation-old) log_suffix="-secureboot-rotation-old" ;;
    coverage) log_suffix="-coverage" ;;
    fuzz) log_suffix="-fuzz" ;;
    tpm) log_suffix="-tpm" ;;
    attest) log_suffix="-attest" ;;
    tpm-require) log_suffix="-tpm-require" ;;
    keyseal-seal) log_suffix="-keyseal-seal" ;;
    keyseal-unseal) log_suffix="-keyseal-unseal" ;;
    keyseal-fallback) log_suffix="-keyseal-fallback" ;;
    keyseal-require) log_suffix="-keyseal-require" ;;
    keyseal-tamper) log_suffix="-keyseal-tamper" ;;
    keyseal-pcr) log_suffix="-keyseal-pcr" ;;
    keyseal-pcr-require) log_suffix="-keyseal-pcr-require" ;;
    microcode-require) log_suffix="-microcode-require" ;;
    microcode-require-ok) log_suffix="-microcode-require-ok" ;;
    revocation-seed) log_suffix="-revocation-seed" ;;
    revocation-unseal) log_suffix="-revocation-unseal" ;;
    revocation-nobundle) log_suffix="-revocation-nobundle" ;;
    *) echo "error: expectation must be normal, panic, canary, canary-module, release, lockdown, sig-unsigned, sig-tampered, secureboot, secureboot-require, secureboot-prod, secureboot-prod-release, secureboot-prod-reject, secureboot-rotation, secureboot-rotation-old, tpm, attest, tpm-require, keyseal-seal, keyseal-unseal, keyseal-fallback, keyseal-require, keyseal-tamper, keyseal-pcr, keyseal-pcr-require, microcode-require, microcode-require-ok, revocation-seed, revocation-unseal, revocation-nobundle, coverage, or fuzz" >&2
       exit 2 ;;
esac
monitor_socket=""
monitor_endpoint=""
monitor_client=""
monitor_port=""

# The keyseal seal/unseal pair shares one persistent disk set and one swtpm
# state directory. The fallback and require-denial cells get fresh media and
# never share the sealed-store state.
keyseal_media=${KEYSEAL_MEDIA:-$build_dir/keyseal-${mode}-${accel}}
revocation_media=${REVOCATION_MEDIA:-$build_dir/revocation-${mode}-${accel}}
case "$expect" in
    attest)
        kfs_image=${KFS_IMAGE:-$build_dir/kfs-attest-${mode}-${accel}.img}
        tpm_dir=${ATTEST_TPM_DIR:-$build_dir/tpm-attest-${mode}-${accel}}
        ;;
    keyseal-seal|keyseal-unseal|keyseal-tamper|keyseal-pcr|keyseal-pcr-require)
        kfs_image=${KFS_IMAGE:-$keyseal_media-ata1.img}
        virtio_blk_image=${VIRTIO_BLK_IMAGE:-$keyseal_media-vda.img}
        tpm_dir=${KEYSEAL_TPM_DIR:-$build_dir/keyseal-tpm-${mode}-${accel}}
        ;;
    revocation-seed|revocation-unseal)
        kfs_image=${KFS_IMAGE:-$revocation_media-ata1.img}
        virtio_blk_image=${VIRTIO_BLK_IMAGE:-$revocation_media-vda.img}
        tpm_dir=${REVOCATION_TPM_DIR:-$build_dir/revocation-tpm-${mode}-${accel}}
        ;;
    revocation-nobundle)
        kfs_image=${KFS_IMAGE:-$revocation_media-ata1.img}
        virtio_blk_image=${VIRTIO_BLK_IMAGE:-$revocation_media-vda.img}
        ;;
esac

if [[ "$secureboot_cell" -eq 1 ||
      "$expect" == "tpm" || "$expect" == "attest" ||
      "$expect" == "tpm-require" ||
      "$expect" == "keyseal-seal" || "$expect" == "keyseal-unseal" ||
      "$expect" == "keyseal-fallback" ||
      "$expect" == "keyseal-require" ||
      "$expect" == "keyseal-tamper" ||
      "$expect" == "keyseal-pcr" ||
      "$expect" == "keyseal-pcr-require" ||
      "$expect" == "revocation-seed" ||
      "$expect" == "revocation-unseal" ||
      "$expect" == "revocation-nobundle" ]] &&
   [[ "$mode" != "uefi" ]]; then
    echo "error: $expect requires uefi mode" >&2
    exit 2
fi

if [[ ! -f "$iso" ]]; then
    echo "error: ISO not found: $iso (run make iso first)" >&2
    exit 1
fi

# Reject a non-PIE or non-relocatable kernel before spending time in QEMU.
# This gate is deliberately independent of the boot log: it proves the ELF
# carries the PT_DYNAMIC/RELATIVE metadata Limine needs to apply a slide.
kernel_elf=${KERNEL_ELF:-$build_dir/kernel.elf}
if [[ "${KASLR_ELF_GATE:-1}" == "1" ]]; then
    if [[ ! -f "$kernel_elf" ]]; then
        echo "FAIL: kernel ELF not found for KASLR gate: $kernel_elf" >&2
        exit 1
    fi
    if ! "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/check-kaslr.py")" \
            "$(host_path "$kernel_elf")"; then
        echo "FAIL: KASLR ELF gate rejected $kernel_elf" >&2
        exit 1
    fi
fi

mkdir -p "$build_dir/logs"
log="$build_dir/logs/${mode}-${accel}${log_suffix}.log"

if ! qemu_resolved=$(command -v "$QEMU" 2>/dev/null || true); then
    qemu_resolved=""
fi
if [[ -z "$qemu_resolved" && -f "$QEMU" ]]; then
    qemu_resolved=$QEMU
fi
if [[ -z "$qemu_resolved" ]]; then
    echo "error: QEMU binary not found: $QEMU (set QEMU)" >&2
    exit 1
fi
qemu_exe=$(host_path "$qemu_resolved")

# MSYS2/Homebrew QEMU builds omit the Linux-only ivshmem devices.  Probe the
# device implementation itself: QEMU exits 0 even for unknown -device names,
# so only the help banner proves support.  Ordinary QEMU TCG cells can boot
# without the shared-memory device, but full self-test cells exercise M9 and
# must fail clearly rather than silently skipping coverage.
ivshmem_supported=0
ivshmem_help=$("$qemu_exe" -device ivshmem-plain,help 2>&1 || true)
if grep -q 'ivshmem-plain options:' <<<"$ivshmem_help"; then
    ivshmem_supported=1
fi
case "$expect" in
    normal|panic|canary|canary-module|secureboot|secureboot-prod|secureboot-rotation|tpm|attest|coverage|fuzz)
        if [[ "$ivshmem_supported" -ne 1 ]]; then
            echo "error: $expect runs M9 shared-memory self-tests, but QEMU does not provide ivshmem-plain: $qemu_exe" >&2
            echo "hint: install a QEMU build with ivshmem-plain support (Linux packages normally include it)" >&2
            exit 1
        fi
        ;;
    *)
        if [[ "$ivshmem_supported" -ne 1 ]]; then
            echo "note: QEMU lacks ivshmem-plain; omitting the shared-memory device for $expect"
        fi
        ;;
esac

# The M6 swap backend writes a fresh header and expects blank slots. Recreate
# the image for every boot so evidence never depends on a previous run.
mkdir -p "$(dirname "$swap_image")"
rm -f "$swap_image"
host_truncate "$swap_image" "$swap_size"

# The KFS image is deliberately persistent. Release evidence boots the same
# image twice and expects the on-disk counter to advance. The boot-lockdown
# gate starts from a blank image so its audit log is deterministic.
mkdir -p "$(dirname "$kfs_image")"
case "$expect" in
    lockdown|attest|keyseal-seal|keyseal-fallback|keyseal-require|revocation-seed|revocation-nobundle)
        rm -f "$kfs_image" ;;
    keyseal-unseal|keyseal-tamper|keyseal-pcr|keyseal-pcr-require|revocation-unseal)
        if [[ ! -f "$kfs_image" ]]; then
            echo "error: $expect requires the sealed ATA image from keyseal-seal: $kfs_image" >&2
            exit 1
        fi
        ;;
esac
if [[ ! -f "$kfs_image" ]]; then
    host_truncate "$kfs_image" "$kfs_size"
fi

# The virtio-blk image is fresh for self-test runs so the block tests always
# start from a known blank device. Release and keyseal boots keep it
# persistent; keyseal-seal starts from blank media.
mkdir -p "$(dirname "$virtio_blk_image")"
case "$expect" in
    release)
        if [[ ! -f "$virtio_blk_image" ]]; then
            host_truncate "$virtio_blk_image" "$virtio_blk_size"
        fi
        ;;
    keyseal-seal|keyseal-fallback|keyseal-require|revocation-seed|revocation-nobundle)
        rm -f "$virtio_blk_image"
        host_truncate "$virtio_blk_image" "$virtio_blk_size"
        ;;
    keyseal-unseal|keyseal-tamper|keyseal-pcr|keyseal-pcr-require|revocation-unseal)
        if [[ ! -f "$virtio_blk_image" ]]; then
            echo "error: $expect requires the sealed virtio image from keyseal-seal: $virtio_blk_image" >&2
            exit 1
        fi
        ;;
    *)
        rm -f "$virtio_blk_image"
        host_truncate "$virtio_blk_image" "$virtio_blk_size"
        ;;
esac

if [[ "$expect" == "keyseal-tamper" ]]; then
    if ! host_command_exists "$PYTHON"; then
        echo "error: Python is required to tamper with the sealed envelope (set PYTHON)" >&2
        exit 1
    fi
    "$PYTHON" - "$(host_path "$virtio_blk_image")" <<'PY'
import struct
import sys
from pathlib import Path

path = Path(sys.argv[1])
image = bytearray(path.read_bytes())
offset = image.find(b"KSEAL001")
if offset < 0:
    raise SystemExit("tamper: sealed envelope magic not found")
magic, version, flags, generation, policy, sealed, ciphertext = \
    struct.unpack_from("<QHHIIII", image, offset)
if magic != 0x3130304C4145534B or version != 1:
    raise SystemExit("tamper: sealed envelope header is invalid")
size = 80 + sealed + ciphertext + 16
if offset + size > len(image):
    raise SystemExit("tamper: sealed envelope is truncated")
image[offset + size - 1] ^= 0x01
path.write_bytes(image)
print(f"tamper: envelope offset={offset} size={size} tag_flipped=1")
PY
fi

if [[ -n "$monitor_socket" ]]; then
    rm -f "$monitor_socket"
fi
rm -f "$log"

# Cells that only idle (release and keyseal/revocation restart cells) do not
# need input/hotplug monitor commands.  Other cells need a live HMP monitor:
# TCP on Windows where Unix sockets are not portable, Unix socket elsewhere.
monitor_needed=1
case "$expect" in
    release|keyseal-*|revocation-*) monitor_needed=0 ;;
esac
monitor_args=(-monitor none)
if [[ "$monitor_needed" -eq 1 ]]; then
    if [[ "$HOST_OS" == "windows" ]]; then
        monitor_port=$("$PYTHON" \
            "$(host_path "$HOST_TOOLS_DIR/qemu-monitor.py")" free-port)
        if ! [[ "$monitor_port" =~ ^[0-9]+$ ]]; then
            echo "error: could not allocate a QEMU monitor TCP port" >&2
            exit 1
        fi
        monitor_endpoint="tcp:127.0.0.1:$monitor_port"
        monitor_client=python
        monitor_args=(-monitor "tcp:127.0.0.1:${monitor_port},server=on,wait=off")
    else
        monitor_socket=$build_dir/logs/monitor-${mode}-${accel}${log_suffix}.sock
        monitor_endpoint="unix:$monitor_socket"
        if host_command_exists "$SOCAT"; then
            monitor_client=socat
        else
            monitor_client=python
        fi
        monitor_args=(-monitor "unix:$monitor_socket,server=on,wait=off")
    fi
fi

qemu_args=(
    "${machine_args[@]}"
    -m 512M
    -smp "$smp_cpus"
    -display none
    "${monitor_args[@]}"
    -serial stdio
    -no-reboot
    -device isa-debug-exit,iobase=0x501,iosize=4
    -device piix3-ide,id=ide
    -drive "id=swap,if=none,format=raw,file=$(host_path "$swap_image")"
    -device ide-hd,drive=swap,bus=ide.0,unit=0
    -drive "id=kfs,if=none,format=raw,file=$(host_path "$kfs_image")"
    -device ide-hd,drive=kfs,bus=ide.0,unit=1
    -drive "id=vblk,if=none,format=raw,file=$(host_path "$virtio_blk_image")"
    -device virtio-blk-pci,drive=vblk,addr=3.0
    -device pci-bridge,chassis_nr=1,id=br0,addr=4.0
    -device virtio-keyboard-pci,addr=5.0
    -netdev user,id=net0
    -device virtio-net-pci,netdev=net0,mac=52:54:00:12:34:56,addr=6.0
    -netdev "user,id=net1,hostfwd=tcp::${m11_tcp_guest_port}-:${m11_tcp_guest_port},hostfwd=udp::${m11_udp_guest_port}-:${m11_udp_guest_port}"
    -device e1000,bus=br0,addr=1.0,netdev=net1
    -device intel-iommu,intremap=on
    # Use the root port's native PCIe slot registers for hotplug. Q35 otherwise
    # installs the ACPI PCI hotplug handler on cold-plugged bridge buses, which
    # bypasses the PCIe slot status bits exercised by the M10 tests.
    -global ICH9-LPC.acpi-pci-hotplug-with-bridge-support=off
    -device pcie-root-port,id=rp0,addr=7.0,hotplug=on
    -netdev user,id=net2
    -device e1000,id=hot0,netdev=net2,bus=rp0,addr=0
    -netdev user,id=net3
    -device e1000e,id=eth3,netdev=net3,addr=8.0
    -cdrom "$(host_path "$iso")"
    -boot order=d
)
if [[ "$ivshmem_supported" -eq 1 ]]; then
    qemu_args+=(
        -object memory-backend-ram,size=1M,id=ivsh0
        -device ivshmem-plain,memdev=ivsh0,bus=br0,addr=2.0
    )
fi

tpm_pid=""
tpm_socket=""
monitor_pid=""
peer_pid=""
cleanup_background() {
    if [[ -n "${monitor_pid:-}" ]]; then
        kill "$monitor_pid" 2>/dev/null || true
        wait "$monitor_pid" 2>/dev/null || true
        monitor_pid=""
    fi
    if [[ -n "${peer_pid:-}" ]]; then
        kill "$peer_pid" 2>/dev/null || true
        wait "$peer_pid" 2>/dev/null || true
        peer_pid=""
    fi
    if [[ -n "$tpm_pid" ]]; then
        kill "$tpm_pid" 2>/dev/null || true
        wait "$tpm_pid" 2>/dev/null || true
        tpm_pid=""
    fi
    if [[ -n "${monitor_socket:-}" ]]; then
        rm -f "$monitor_socket"
        monitor_socket=""
    fi
}
trap cleanup_background EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if [[ "$expect" == "tpm" || "$expect" == "attest" ||
      "$expect" == "keyseal-seal" ||
      "$expect" == "keyseal-unseal" ||
      "$expect" == "keyseal-tamper" ||
      "$expect" == "keyseal-pcr" ||
      "$expect" == "keyseal-pcr-require" ||
      "$expect" == "revocation-seed" ||
      "$expect" == "revocation-unseal" ]]; then
    if ! host_command_exists "$SWTPM"; then
        echo "error: swtpm is required for the $expect expectation (set SWTPM)" >&2
        exit 1
    fi
    if [[ "$expect" == "tpm" ]]; then
        tpm_dir="$build_dir/tpm-${mode}-${accel}"
    fi
    if [[ "$expect" != "tpm" && "$expect" != "attest" &&
          "$expect" != "keyseal-seal" && "$expect" != "revocation-seed" ]]; then
        if [[ ! -f "$tpm_dir/state/tpm2-00.permall" ]]; then
            echo "error: $expect requires swtpm state from a prior seed boot: $tpm_dir/state" >&2
            exit 1
        fi
    else
        rm -rf "$tpm_dir"
    fi
    mkdir -p "$tpm_dir/state"
    tpm_socket="$tpm_dir/swtpm.sock"
    "$SWTPM" socket --tpm2 \
        --tpmstate "dir=$(host_path "$tpm_dir/state")" \
        --ctrl "type=unixio,path=$(host_path "$tpm_socket")" \
        --log "file=$(host_path "$tpm_dir/swtpm.log"),level=5" &
    tpm_pid=$!
    tpm_ready=0
    for ((attempt = 0; attempt < 100; attempt++)); do
        if [[ -S "$tpm_socket" || ( "$HOST_OS" == "windows" && -e "$tpm_socket" ) ]]; then
            tpm_ready=1
            break
        fi
        if ! kill -0 "$tpm_pid" 2>/dev/null; then
            echo "error: swtpm exited during startup" >&2
            cat "$tpm_dir/swtpm.log" >&2 2>/dev/null || true
            exit 1
        fi
        sleep 0.05
    done
    if [[ "$tpm_ready" -ne 1 ]]; then
        echo "error: swtpm socket did not appear: $tpm_socket" >&2
        cat "$tpm_dir/swtpm.log" >&2 2>/dev/null || true
        exit 1
    fi
    qemu_args+=(
        -chardev "socket,id=chrtpm,path=$(host_path "$tpm_socket")"
        -tpmdev "emulator,id=tpm0,chardev=chrtpm"
        -device "tpm-crb,tpmdev=tpm0"
    )
fi

ovmf_uefi_help() {
    echo "error: $1" >&2
    echo "hint: install OVMF/edk2 firmware or set OVMF_FD (combined image) or OVMF_CODE/OVMF_VARS (split images)" >&2
    exit 1
}

if [[ "$mode" == "uefi" ]]; then
    if [[ "$secureboot_cell" -eq 1 ]]; then
        if [[ -z "$ovmf_code" && -z "$ovmf_vars" ]]; then
            ovmf_pair=$(host_find_ovmf_split secureboot || true)
            if [[ -z "$ovmf_pair" ]]; then
                ovmf_uefi_help "split OVMF Secure Boot firmware not found"
            fi
            ovmf_code=${ovmf_pair%%|*}
            ovmf_vars=${ovmf_pair#*|}
        fi
        if [[ ! -f "$ovmf_code" || ! -f "$ovmf_vars" ]]; then
            ovmf_uefi_help "split OVMF Secure Boot firmware not found: ${ovmf_code:-<unset>} or ${ovmf_vars:-<unset>}"
        fi
        # Always start from the pristine variable store so the bootstrap sees
        # SetupMode=1 and the enrollment sequence is reproducible.
        firmware_vars="$build_dir/ovmf-vars-secureboot-${accel}.fd"
        cp "$ovmf_vars" "$firmware_vars"
        qemu_args+=(
            -drive "if=pflash,format=raw,unit=0,readonly=on,file=$(host_path "$ovmf_code")"
            -drive "if=pflash,format=raw,unit=1,file=$(host_path "$firmware_vars")"
            -global driver=cfi.pflash01,property=secure,value=on
        )
    else
        if [[ -z "$ovmf_fd" ]]; then
            if [[ -n "$ovmf_code" && -n "$ovmf_vars" ]]; then
                ovmf_split=1
            else
                ovmf_fd=$(host_find_ovmf_combined || true)
                if [[ -n "$ovmf_fd" ]]; then
                    ovmf_split=0
                else
                    ovmf_pair=$(host_find_ovmf_split plain || true)
                    if [[ -z "$ovmf_pair" ]]; then
                        ovmf_uefi_help "OVMF firmware image not found"
                    fi
                    ovmf_code=${ovmf_pair%%|*}
                    ovmf_vars=${ovmf_pair#*|}
                    ovmf_split=1
                fi
            fi
        else
            if [[ ! -f "$ovmf_fd" ]]; then
                ovmf_uefi_help "OVMF firmware image not found: $ovmf_fd"
            fi
            ovmf_split=0
        fi
        if [[ "$ovmf_split" -eq 1 ]]; then
            if [[ ! -f "$ovmf_code" || ! -f "$ovmf_vars" ]]; then
                ovmf_uefi_help "split OVMF firmware image not found: ${ovmf_code:-<unset>} or ${ovmf_vars:-<unset>}"
            fi
            firmware_vars="$build_dir/ovmf-vars-${accel}.fd"
            cp "$ovmf_vars" "$firmware_vars"
            qemu_args+=(
                -drive "if=pflash,format=raw,unit=0,readonly=on,file=$(host_path "$ovmf_code")"
                -drive "if=pflash,format=raw,unit=1,file=$(host_path "$firmware_vars")"
            )
        else
            firmware_copy="$build_dir/ovmf-${accel}.fd"
            cp "$ovmf_fd" "$firmware_copy"
            qemu_args+=(-drive "if=pflash,format=raw,file=$(host_path "$firmware_copy")")
        fi
    fi
fi

# The M8/M9 input test waits for a physical 'a' key press. The M10 tests ask
# the harness to remove and re-add the hotplug e1000 and to inject AER errors.
# Watch the serial log and drive each request through the QEMU monitor. The
# watch loop must live at least as long as the QEMU timeout, even on slow
# single-threaded TCG coverage/fuzz boots.
monitor_command() {
    local command=$1
    local attempt
    for ((attempt = 0; attempt < 100; attempt++)); do
        if [[ "$monitor_client" == "socat" ]]; then
            if [[ -S "$monitor_socket" ]]; then
                { sleep 0.1; printf '%s\n' "$command"; sleep 0.3; } \
                    | "$SOCAT" - "UNIX-CONNECT:$monitor_socket" \
                        >/dev/null 2>&1 && return 0
            fi
        else
            if "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/qemu-monitor.py")" \
                    command "$monitor_endpoint" "$command" \
                    >/dev/null 2>&1; then
                return 0
            fi
        fi
        sleep 0.1
    done
    return 1
}
if [[ "$monitor_needed" -eq 1 ]]; then
    monitor_ticks=$(((timeout_seconds + 60) * 10))
    (
        trap - EXIT INT TERM
        input_sent=0
        remove_sent=0
        add_sent=0
        correctable_sent=0
        uncorrectable_sent=0
        while [[ $monitor_ticks -gt 0 ]]; do
            monitor_ticks=$((monitor_ticks - 1))
            if [[ $input_sent -eq 0 ]] &&
               grep -q 'm8: input waiting' "$log" 2>/dev/null; then
                monitor_command 'sendkey a' && input_sent=1
            fi
            if [[ $remove_sent -eq 0 ]] &&
               grep -q 'm10: hotplug remove request' "$log" 2>/dev/null; then
                monitor_command 'device_del hot0' && remove_sent=1
            fi
            if [[ $add_sent -eq 0 ]] &&
               grep -q 'm10: hotplug add waiting' "$log" 2>/dev/null; then
                monitor_command \
                    'device_add e1000,id=hot0,netdev=net2,bus=rp0,addr=0' &&
                    add_sent=1
            fi
            if [[ $correctable_sent -eq 0 ]] &&
               grep -q 'm10: aer correctable request' "$log" 2>/dev/null; then
                monitor_command 'pcie_aer_inject_error -c rp0 0x1' &&
                    correctable_sent=1
            fi
            if [[ $uncorrectable_sent -eq 0 ]] &&
               grep -q 'm10: aer uncorrectable request' "$log" 2>/dev/null; then
                monitor_command 'pcie_aer_inject_error rp0 0x10000' &&
                    uncorrectable_sent=1
            fi
            sleep 0.1
        done
    ) &
    monitor_pid=$!
fi

peer_log="$build_dir/logs/m11-peer-${mode}-${accel}.log"
if [[ "$expect" != "release" && "$expect" != keyseal-* && "$expect" != revocation-* ]]; then
    if ! host_command_exists "$PYTHON"; then
        echo "error: Python is required for the M11 network peer (set PYTHON)" >&2
        exit 1
    fi
    rm -f "$peer_log"
    "$PYTHON" "$(host_path "$m11_peer")" \
        --duration "$((timeout_seconds + 15))" \
        --tcp-echo-port "$m11_tcp_echo_port" \
        --udp-echo-port "$m11_udp_echo_port" \
        --dns-port "$m11_dns_port" \
        --tcp-guest-port "$m11_tcp_guest_port" \
        --udp-guest-port "$m11_udp_guest_port" \
        >"$peer_log" 2>&1 &
    peer_pid=$!
    peer_ready=0
    for ((attempt = 0; attempt < 100; attempt++)); do
        if grep -q 'm11-peer: ready' "$peer_log" 2>/dev/null; then
            peer_ready=1
            break
        fi
        if ! kill -0 "$peer_pid" 2>/dev/null; then
            echo "error: M11 network peer exited during startup" >&2
            cat "$peer_log" >&2 || true
            exit 1
        fi
        sleep 0.05
    done
    if [[ "$peer_ready" -ne 1 ]]; then
        echo "error: M11 network peer did not become ready" >&2
        cat "$peer_log" >&2 || true
        exit 1
    fi
fi

echo "boot: mode=$mode accel=$accel expect=$expect smp=$smp_cpus iso=$iso"
echo "disks: swap=$swap_image kfs=$kfs_image virtio_blk=$virtio_blk_image"
set +e
"$PYTHON" "$(host_path "$HOST_TOOLS_DIR/run-with-timeout.py")" \
    "$timeout_seconds" -- "$qemu_exe" "${accel_args[@]}" "${qemu_args[@]}" \
    >"$log" 2>&1
rc=$?
set -e

# Stop swtpm before inspecting its log so buffered records are flushed, and
# tear down the monitor watcher and M11 peer on every path.
cleanup_background

if [[ "$expect" == "release" || "$expect" == "secureboot-prod-release" ||
      "$expect" == "sig-unsigned" ||
      "$expect" == "sig-tampered" || "$expect" == "microcode-require-ok" ||
      "$expect" == "keyseal-seal" || "$expect" == "keyseal-unseal" ||
      "$expect" == "keyseal-fallback" || "$expect" == "keyseal-tamper" ||
      "$expect" == "keyseal-pcr" ||
      "$expect" == "revocation-seed" || "$expect" == "revocation-unseal" ||
      "$expect" == "revocation-nobundle" ]]; then
    if [[ $rc -ne 124 ]]; then
        echo "FAIL: release boot exited $rc instead of idling; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] kernel: M54 boot complete' "$log"; then
        echo "FAIL: release idle banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] kernel: M54 boot complete.*calibrated-TSC performance budgets with cell-specific baselines and a shared CI contract active' "$log"; then
        echo "FAIL: release M54 banner sentence missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] cet: ss=' "$log"; then
        echo "FAIL: release CET report missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] boot: relocatable PIE link_base=0x0 runtime_base=' "$log"; then
        echo "FAIL: release KASLR relocation marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1' "$log"; then
        echo "FAIL: module signature policy marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] stack: canary armed source=' "$log"; then
        echo "FAIL: release stack-canary marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] stack: guards tls=fs:0x28 ' "$log"; then
        echo "FAIL: release TLS stack-guard topology marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] syscall: ABI=1..85 count=85 ' "$log"; then
        echo "FAIL: release syscall ABI marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] cfi: targets=' "$log"; then
        echo "FAIL: release CFI report missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] spec: features ' "$log"; then
        echo "FAIL: release speculation feature report missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] spec: policy spectre_v2=retpoline' "$log"; then
        echo "FAIL: release retpoline policy marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] spec: controls ' "$log"; then
        echo "FAIL: release speculation control report missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] spec: rsb ' "$log"; then
        echo "FAIL: release RSB report missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] spec: bhi ' "$log"; then
        echo "FAIL: release BHI report missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] microcode: vendor=' "$log"; then
        echo "FAIL: release microcode report missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if [[ "$expect" == "microcode-require-ok" ]]; then
        if ! grep -q '^\[INFO\] microcode: supported=yes model_known=yes status=ok policy=require ' "$log"; then
            echo "FAIL: microcode=require boot did not report a satisfied policy; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    fi
    if ! grep -q '^\[INFO\] audit: capacity=' "$log"; then
        echo "FAIL: audit ring marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] audit: persist path=/mnt/audit.log boot=' "$log"; then
        echo "FAIL: persistent audit marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if [[ "$expect" == "secureboot-prod-release" ]]; then
        if ! grep -q '^\[INFO\] lockdown: level=integrity transitions=1 denials=0 ' "$log"; then
            echo "FAIL: production release did not enter integrity lockdown; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    elif ! grep -q '^\[INFO\] lockdown: level=none' "$log"; then
        echo "FAIL: lockdown policy marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] livepatch: sites=0' "$log"; then
        echo "FAIL: live-patch readiness marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] vmx: ' "$log"; then
        echo "FAIL: virtualization marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if [[ "$expect" == "secureboot-prod-release" ]]; then
        for marker in \
            '^bootstrap: M34 enroll/chainload' \
            '^bootstrap: SetupMode=0x0000000000000000 SecureBoot=0x0000000000000001' \
            '^bootstrap: starting signed limine' \
            '^\[INFO\] secureboot: firmware=UEFI64 state=active active=1 setup=0 .* policy=production .* anchor=production kind=production '; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: production release marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        if grep -q '^\[TEST\]' "$log"; then
            echo "FAIL: release image unexpectedly ran self-tests; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    fi

    if [[ "$expect" == "release" ]]; then
        if ! grep -q '^\[INFO\] kmod: loaded "m12sample"' "$log"; then
            echo "FAIL: loadable module marker missing; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        if ! grep -q 'signatures_verified=1 signature_failures=0' "$log"; then
            echo "FAIL: module signature success accounting missing; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        if ! grep -q '^\[INFO\] module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0 revocations=0 verifications=1 failures=0' "$log"; then
            echo "FAIL: module key lifecycle accounting missing; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    fi
    if ! grep -q '^\[INFO\] net: stack ready interfaces=' "$log"; then
        echo "FAIL: network stack marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] ns: initial user=' "$log"; then
        echo "FAIL: namespace initialization marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] ipc: ready=1' "$log"; then
        echo "FAIL: IPC initialization marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] e1000: eth' "$log"; then
        echo "FAIL: e1000 driver marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] pci: devices=' "$log"; then
        echo "FAIL: PCI enumeration marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] driver: registered=' "$log"; then
        echo "FAIL: driver registration marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] iommu: DMA translation=1' "$log"; then
        echo "FAIL: IOMMU translation marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] m10: hotplug port ' "$log"; then
        echo "FAIL: hotplug port marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] m10: aer device ' "$log"; then
        echo "FAIL: AER device marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] display: devices=' "$log"; then
        echo "FAIL: display marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] kfs: persistent storage device=vda' "$log"; then
        echo "FAIL: KFS did not use virtio-blk; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q 'init: ring 3 syscall checks passed' "$log"; then
        echo "FAIL: release ring-3 init did not finish; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] kfs: persistent counter=' "$log"; then
        echo "FAIL: KFS persistence marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\].*FAIL' "$log"; then
        echo "FAIL: release log contains a failed test marker; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if [[ "$expect" == "sig-unsigned" ]]; then
        if ! grep -q 'kmod: sample module load failed: module is not signed' "$log"; then
            echo "FAIL: unsigned module was not denied; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        if grep -q '^\[INFO\] kmod: loaded "m12sample"' "$log"; then
            echo "FAIL: unsigned module loaded; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel unsigned module denied"
        grep -E '^\[(INFO|WARN)\] (kernel|kmod|audit|kfs)' "$log" | tail -n 30 || true
        exit 0
    fi
    if [[ "$expect" == "sig-tampered" ]]; then
        if ! grep -q 'kmod: sample module load failed: module signature digest mismatch' "$log"; then
            echo "FAIL: tampered module was not denied; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        if grep -q '^\[INFO\] kmod: loaded "m12sample"' "$log"; then
            echo "FAIL: tampered module loaded; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel tampered module denied"
        grep -E '^\[(INFO|WARN)\] (kernel|kmod|audit|kfs)' "$log" | tail -n 30 || true
        exit 0
    fi
    if [[ "$expect" == "keyseal-seal" ]]; then
        for marker in \
            '^\[INFO\] keyseal: mode=auto state=sealed policy=pcr7_10 backend=tpm generation=1 ' \
            '^\[INFO\] keyseal: stats seals=1 unseals=0 seal_failures=0 open_failures=0 envelope_reads=0 envelope_writes=1 fallbacks=0 denials=0'; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: keyseal seal marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        echo "PASS: $mode/$accel keyseal seal"
        grep -E '^\[INFO\] (keyseal|kfs|kernel):' "$log" | tail -n 20 || true
        exit 0
    fi
    if [[ "$expect" == "keyseal-unseal" ]]; then
        for marker in \
            '^\[INFO\] keyseal: mode=auto state=sealed policy=pcr7_10 backend=tpm generation=1 ' \
            '^\[INFO\] keyseal: stats seals=0 unseals=1 seal_failures=0 open_failures=0 envelope_reads=1 envelope_writes=0 fallbacks=0 denials=0'; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: keyseal unseal marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        if grep -q '^\[WARN\] keyseal: sealed store rejected' "$log"; then
            echo "FAIL: keyseal unseal rejected the persistent envelope; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel keyseal unseal"
        grep -E '^\[INFO\] (keyseal|kfs|kernel):' "$log" | tail -n 20 || true
        exit 0
    fi
    if [[ "$expect" == "keyseal-fallback" ]]; then
        for marker in \
            '^\[INFO\] keyseal: mode=auto state=unsealed policy=pcr7_10 backend=none generation=0 ' \
            '^\[INFO\] keyseal: stats seals=0 unseals=0 seal_failures=0 open_failures=0 envelope_reads=0 envelope_writes=0 fallbacks=1 denials=0'; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: keyseal fallback marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        if grep -q '^\[INFO\] keyseal: .*state=sealed' "$log"; then
            echo "FAIL: no-TPM fallback claimed a sealed state; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel keyseal no-TPM fallback"
        grep -E '^\[INFO\] (keyseal|kfs|kernel):' "$log" | tail -n 20 || true
        exit 0
    fi
    if [[ "$expect" == "keyseal-tamper" ]]; then
        if ! grep -q '^\[WARN\] keyseal: sealed store rejected: keyseal: envelope authentication failed' "$log"; then
            echo "FAIL: tampered envelope was not rejected; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        for marker in \
            '^\[INFO\] keyseal: mode=auto state=unsealed policy=pcr7_10 backend=none generation=0 ' \
            'fallbacks=1 denials=0'; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: keyseal tamper fallback marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        if grep -q '^\[INFO\] keyseal: .*state=sealed' "$log"; then
            echo "FAIL: tampered envelope still claimed a sealed state; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel keyseal tamper rejection"
        grep -E '^\[(INFO|WARN)\] (keyseal|kfs|kernel):' "$log" | tail -n 20 || true
        exit 0
    fi
    if [[ "$expect" == "keyseal-pcr" ]]; then
        if ! grep -q '^\[WARN\] keyseal: sealed store rejected: keyseal: policy digest mismatch' "$log"; then
            echo "FAIL: PCR policy mismatch was not rejected; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        for marker in \
            '^\[INFO\] keyseal: mode=auto state=unsealed policy=pcr7_10 backend=none generation=0 ' \
            'fallbacks=1 denials=1'; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: keyseal PCR fallback marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        if grep -q '^\[INFO\] keyseal: .*state=sealed' "$log"; then
            echo "FAIL: PCR mismatch still claimed a sealed state; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel keyseal PCR-policy fallback"
        grep -E '^\[(INFO|WARN)\] (keyseal|kfs|kernel):' "$log" | tail -n 20 || true
        exit 0
    fi
    if [[ "$expect" == "revocation-seed" ]]; then
        for marker in \
            '^\[INFO\] revocation: seeded /mnt/revocations.bundle from /etc/revocations.bundle bytes=' \
            '^\[INFO\] revocation: serial=1 applied=1 denied=0 entries=1 seeds=1 version=1' \
            '^\[INFO\] keyseal: mode=auto state=sealed policy=pcr7_10 backend=tpm generation=1 ' \
            '^\[WARN\] kmod: sample module load failed: module signing key is revoked'; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: revocation seed marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        if ! grep -Eq '^\[INFO\] revocation: public key sha256=[0-9a-f]{64}' "$log"; then
            echo "FAIL: revocation public-key fingerprint missing; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        if grep -q '^\[INFO\] kmod: loaded "m12sample"' "$log"; then
            echo "FAIL: revoked module loaded on the seed boot; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel revocation seed"
        grep -E '^\[INFO\] (revocation|keyseal|kmod|module-key):' "$log" | tail -n 20 || true
        exit 0
    fi
    if [[ "$expect" == "revocation-unseal" ]]; then
        for marker in \
            '^\[INFO\] keyseal: mode=auto state=sealed policy=pcr7_10 backend=tpm generation=2 ' \
            '^\[WARN\] revocation: boot bundle denied: revocation bundle serial is stale' \
            '^\[INFO\] revocation: serial=1 applied=0 denied=1 entries=0 seeds=0 version=1' \
            '^\[WARN\] kmod: sample module load failed: module signing key is revoked'; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: revocation unseal marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        if grep -q '^\[INFO\] kmod: loaded "m12sample"' "$log"; then
            echo "FAIL: revoked module loaded after reboot; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel revocation survives reboot"
        grep -E '^\[INFO\] (revocation|keyseal|kmod|module-key):' "$log" | tail -n 20 || true
        exit 0
    fi
    if [[ "$expect" == "revocation-nobundle" ]]; then
        for marker in \
            '^\[INFO\] revocation: no bundle path=/mnt/revocations.bundle serial=0' \
            '^\[INFO\] kmod: loaded "m12sample"' \
            '^\[INFO\] module-key: keyring capacity=8 trusted=1 revoked=0'; do
            if ! grep -q "$marker" "$log"; then
                echo "FAIL: revocation no-bundle marker missing: $marker; log: $log" >&2
                tail -n 100 "$log" >&2 || true
                exit 1
            fi
        done
        if grep -q 'revocation: boot bundle denied' "$log"; then
            echo "FAIL: no-bundle boot reported a revocation denial; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        echo "PASS: $mode/$accel revocation no-bundle"
        grep -E '^\[INFO\] (revocation|keyseal|kmod|module-key):' "$log" | tail -n 20 || true
        exit 0
    fi
    echo "PASS: $mode/$accel release idle"
    grep -E '^\[INFO\] (kernel|vfs|kfs|user|smp|pci|driver|display|virtio|audit|lockdown|livepatch|vmx)|^init:|^m7test:' "$log" \
        | tail -n 40 || true
    exit 0
fi

if [[ $rc -eq 124 && "$expect" == "fuzz" ]]; then
    # A hanging corpus input is an expected fuzz-runner outcome: the host
    # watchdog kills QEMU and the runner re-boots from the saved corpus.
    echo "TIMEOUT: $mode/$accel fuzz boot exceeded ${timeout_seconds}s; log: $log" >&2
    exit 124
fi

if [[ $rc -eq 124 && "$expect" != "lockdown" &&
      "$expect" != "keyseal-require" &&
      "$expect" != "keyseal-pcr-require" &&
      "$expect" != "secureboot-rotation-old" ]]; then
    echo "FAIL: QEMU timed out after ${timeout_seconds}s; log: $log" >&2
    tail -n 100 "$log" >&2 || true
    exit 1
fi

if [[ "$expect" == "canary" ]]; then
    if [[ $rc -ne 35 ]]; then
        echo "FAIL: expected QEMU exit 35 for the stack-canary panic, got $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] \[TEST\] panic.canary ... ARMED' "$log"; then
        echo "FAIL: canary panic probe marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[TEST\] stack.canary ... PASS' "$log" ||
       ! grep -q '^\[TEST\] stack.instrumentation ... PASS' "$log"; then
        echo "FAIL: stack-canary tests did not pass before the probe; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] stack: canary armed source=' "$log"; then
        echo "FAIL: stack-canary initialization marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\*\*\* KERNEL PANIC \*\*\*' "$log"; then
        echo "FAIL: kernel panic banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^detail: stack canary corrupted ' "$log"; then
        echo "FAIL: stack-canary panic reason missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[TRACE\]' "$log"; then
        echo "FAIL: canary panic stack trace missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q 'm23_canary_overflow_probe' "$log"; then
        echo "FAIL: canary panic trace did not resolve the overflow probe; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\].*FAIL' "$log"; then
        echo "FAIL: a self-test failed before the canary probe; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi

    echo "PASS: $mode/$accel deliberate stack-canary panic"
    grep -E '^\[TEST\]|^detail:|^\[TRACE\]|^\*\*\* KERNEL PANIC' "$log" \
        | tail -n 30 || true
    exit 0
fi

if [[ "$expect" == "canary-module" ]]; then
    if [[ $rc -ne 35 ]]; then
        echo "FAIL: expected QEMU exit 35 for the module stack-canary panic, got $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] \[TEST\] panic.canary_module ... ARMED' "$log"; then
        echo "FAIL: module canary panic probe marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    for marker in \
        '^\[TEST\] stack.percpu ... PASS' \
        '^\[TEST\] stack.task ... PASS' \
        '^\[TEST\] stack.module ... PASS'; do
        if ! grep -q "$marker" "$log"; then
            echo "FAIL: stack test did not pass before the module probe: $marker; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    done
    if ! grep -q '^\[INFO\] m24: module stack guard verified ' "$log"; then
        echo "FAIL: module stack-guard test marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\*\*\* KERNEL PANIC \*\*\*' "$log"; then
        echo "FAIL: kernel panic banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^detail: stack canary corrupted .*module=m12sample ' "$log"; then
        echo "FAIL: module canary panic detail missing module name; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[TRACE\]' "$log"; then
        echo "FAIL: module canary panic stack trace missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\].*FAIL' "$log"; then
        echo "FAIL: a self-test failed before the module canary probe; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi

    echo "PASS: $mode/$accel deliberate module stack-canary panic"
    grep -E '^\[TEST\]|^detail:|^\[TRACE\]|^\*\*\* KERNEL PANIC' "$log" \
        | tail -n 30 || true
    exit 0
fi

if [[ "$expect" == "panic" ]]; then
    if [[ $rc -ne 35 ]]; then
        echo "FAIL: expected QEMU exit 35 for the deliberate panic, got $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[TEST\] panic.injection ... ARMED' "$log"; then
        echo "FAIL: panic injection marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\*\*\* KERNEL PANIC \*\*\*' "$log"; then
        echo "FAIL: kernel panic banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[EXC\] fatal vector=14 (page fault)' "$log"; then
        echo "FAIL: structured page-fault exception report missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^page-fault flags:' "$log"; then
        echo "FAIL: page-fault error-code decode missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[TRACE\]' "$log"; then
        echo "FAIL: panic stack trace missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q 'panic_fault_leaf' "$log"; then
        echo "FAIL: panic stack trace did not resolve panic_fault_leaf; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\].*FAIL' "$log"; then
        echo "FAIL: a self-test failed before the panic injection; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi

    echo "PASS: $mode/$accel deliberate page-fault panic"
    grep -E '^\[TEST\]|^\[EXC\] fatal|^page-fault|^\[TRACE\]|^\*\*\* KERNEL PANIC' "$log" \
        | tail -n 30 || true
    exit 0
fi

if [[ "$expect" == "lockdown" ]]; then
    if [[ $rc -ne 124 ]]; then
        echo "FAIL: lockdown boot exited $rc instead of idling; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] kernel: M54 boot complete' "$log"; then
        echo "FAIL: lockdown idle banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] boot: relocatable PIE link_base=0x0 runtime_base=' "$log"; then
        echo "FAIL: lockdown KASLR relocation marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] kmod: signature policy=enforce ' "$log"; then
        echo "FAIL: lockdown module signature policy marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] module-key: keyring capacity=8 trusted=1 revoked=0' "$log"; then
        echo "FAIL: lockdown module keyring marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] stack: canary armed source=' "$log"; then
        echo "FAIL: lockdown stack-canary marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] stack: guards tls=fs:0x28 ' "$log"; then
        echo "FAIL: lockdown TLS stack-guard topology marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] syscall: ABI=1..85 count=85 ' "$log"; then
        echo "FAIL: lockdown syscall ABI marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] lockdown: level=integrity transitions=1 denials=0 boot=integrity' "$log"; then
        echo "FAIL: boot lockdown policy not applied; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q 'lockdown denies module loading' "$log"; then
        echo "FAIL: lockdown did not deny module loading; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[INFO\] kmod: loaded "m12sample"' "$log"; then
        echo "FAIL: module loaded despite boot lockdown; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] audit: persist path=/mnt/audit.log boot=1 records=' "$log"; then
        echo "FAIL: persistent audit log missing on lockdown boot; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[INFO\] kfs: persistent counter=1' "$log"; then
        echo "FAIL: lockdown KFS image was not blank; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\].*FAIL' "$log"; then
        echo "FAIL: lockdown log contains a failed test marker; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    echo "PASS: $mode/$accel boot lockdown"
    grep -E '^\[INFO\] (kernel|kmod|audit|lockdown|kfs)|^\[WARN\] kmod' "$log" \
        | tail -n 20 || true
    exit 0
fi

if [[ "$expect" == "secureboot-require" ]]; then
    if [[ $rc -ne 35 ]]; then
        echo "FAIL: expected QEMU exit 35 for the secureboot=require panic, got $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[ERROR\] secureboot: denied policy=require state=inactive active=0 setup=' "$log"; then
        echo "FAIL: ordinary OVMF was not detected as Secure Boot inactive; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q 'policy=require ' "$log"; then
        echo "FAIL: require policy was not recorded; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\*\*\* KERNEL PANIC \*\*\*' "$log"; then
        echo "FAIL: fail-closed panic banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^detail: secureboot: require policy but firmware is not in Secure Boot user mode' "$log"; then
        echo "FAIL: secureboot=require panic reason missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\] exit: PASS' "$log"; then
        echo "FAIL: secureboot=require boot reached the self-test PASS marker; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    echo "PASS: $mode/$accel secureboot=require fail-closed panic"
    grep -E '^\[INFO\] (kernel|secureboot|boot)|^\*\*\* KERNEL PANIC|^detail:' "$log" \
        | tail -n 20 || true
    exit 0
fi

if [[ "$expect" == "secureboot-prod-reject" ]]; then
    if [[ $rc -ne 35 ]]; then
        echo "FAIL: expected QEMU exit 35 for the production-anchor rejection, got $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[ERROR\] secureboot: denied policy=production state=active active=1 setup=0 .* anchor=unknown kind=production' "$log"; then
        echo "FAIL: production policy did not reject the test anchor; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\*\*\* KERNEL PANIC \*\*\*' "$log"; then
        echo "FAIL: production-anchor rejection panic banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^detail: secureboot: production policy but the platform anchor is not the production certificate' "$log"; then
        echo "FAIL: production-anchor panic reason missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\]' "$log"; then
        echo "FAIL: test-signed chain reached the self-test phase; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    echo "PASS: $mode/$accel production anchor rejects a test-signed chain"
    grep -E '^\[INFO\] (kernel|secureboot|boot)|^\*\*\* KERNEL PANIC|^detail:' "$log" \
        | tail -n 20 || true
    exit 0
fi

if [[ "$expect" == "secureboot-rotation-old" ]]; then
    if [[ $rc -ne 124 ]]; then
        echo "FAIL: expected the firmware to reject the old-key image (timeout), got exit $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q 'kernel: M54 boot complete' "$log" ||
       grep -q '^\[TEST\] exit: PASS' "$log"; then
        echo "FAIL: old-key image reached the kernel after old db entry removal; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -Eq 'Security Violation|Access Denied|BdsDxe|No bootable option' "$log"; then
        echo "FAIL: no firmware rejection marker for the old-key image; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    echo "PASS: $mode/$accel old-key image rejected after db removal"
    grep -Ei 'security violation|access denied|bdsdxe|no bootable|image' "$log" \
        | tail -n 20 || true
    exit 0
fi

if [[ "$expect" == "microcode-require" ]]; then
    if [[ $rc -ne 35 ]]; then
        echo "FAIL: expected QEMU exit 35 for the microcode=require panic, got $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[ERROR\] microcode: require policy denied revision=' "$log"; then
        echo "FAIL: microcode=require denial reason missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^detail: microcode: require policy but the revision is unknown or below the recorded floor' "$log"; then
        echo "FAIL: microcode=require panic detail missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\*\*\* KERNEL PANIC \*\*\*' "$log"; then
        echo "FAIL: microcode fail-closed panic banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\] exit: PASS' "$log"; then
        echo "FAIL: microcode=require boot reached the self-test PASS marker; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    echo "PASS: $mode/$accel microcode=require fail-closed panic"
    grep -E '^\[INFO\] (kernel|microcode)|^\[ERROR\] microcode|^\*\*\* KERNEL PANIC|^detail:' "$log" \
        | tail -n 20 || true
    exit 0
fi

if [[ "$expect" == "tpm-require" ]]; then
    if [[ $rc -ne 35 ]]; then
        echo "FAIL: expected QEMU exit 35 for the tpm=require panic, got $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\[ERROR\] tpm: denied policy=require state=unsupported acpi=0 crb=0 started=0' "$log"; then
        echo "FAIL: tpm=require denial marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\] tpm\.' "$log"; then
        echo "FAIL: tpm=require boot reached the TPM self-tests; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\*\*\* KERNEL PANIC \*\*\*' "$log"; then
        echo "FAIL: fail-closed panic banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^detail: tpm: require policy but no usable TPM 2.0 CRB was found' "$log"; then
        echo "FAIL: tpm=require panic reason missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\] exit: PASS' "$log"; then
        echo "FAIL: tpm=require boot reached the self-test PASS marker; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    echo "PASS: $mode/$accel tpm=require fail-closed panic"
    grep -E '^\[INFO\] (kernel|tpm|secureboot|boot)|^\*\*\* KERNEL PANIC|^detail:' "$log" \
        | tail -n 20 || true
    exit 0
fi

if [[ "$expect" == "keyseal-require" ||
      "$expect" == "keyseal-pcr-require" ]]; then
    # The release fail-closed path halts on the panic and is stopped by the
    # harness timeout (124). A panic-test selftest build exits 35 instead.
    keyseal_tpm_label=unavailable
    if [[ "$expect" != "keyseal-require" ]]; then
        keyseal_tpm_label=rejected
    fi
    if [[ $rc -ne 124 && $rc -ne 35 ]]; then
        echo "FAIL: expected QEMU halt or exit 35 for the $expect denial, got $rc; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q "^\[ERROR\] keyseal: denied mode=require policy=pcr7_10 state=denied tpm=$keyseal_tpm_label" "$log"; then
        echo "FAIL: $expect denial marker missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if [[ "$expect" == "keyseal-pcr-require" ]] &&
       ! grep -q '^\[WARN\] keyseal: sealed store rejected: keyseal: policy digest mismatch' "$log"; then
        echo "FAIL: $expect did not report a PCR policy mismatch; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^\*\*\* KERNEL PANIC \*\*\*' "$log"; then
        echo "FAIL: keyseal=require fail-closed panic banner missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if ! grep -q '^detail: keyseal: require policy but the sealed key store could not be authenticated' "$log"; then
        echo "FAIL: keyseal=require panic reason missing; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[INFO\] keyseal: .*state=sealed' "$log"; then
        echo "FAIL: keyseal=require claimed a sealed state without a TPM; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    if grep -q '^\[TEST\] exit: PASS' "$log"; then
        echo "FAIL: keyseal=require boot reached the self-test PASS marker; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    echo "PASS: $mode/$accel $expect fail-closed panic"
    grep -E '^\[(INFO|ERROR)\] (kernel|keyseal|kfs)|^\*\*\* KERNEL PANIC|^detail:' "$log" \
        | tail -n 20 || true
    exit 0
fi

if [[ $rc -eq 35 ]]; then
    echo "FAIL: kernel reported a self-test failure (QEMU exit 35); log: $log" >&2
    tail -n 100 "$log" >&2 || true
    exit 1
fi

if [[ $rc -ne 33 ]]; then
    echo "FAIL: QEMU exit status $rc (expected 33 for kernel PASS); log: $log" >&2
    tail -n 100 "$log" >&2 || true
    exit 1
fi

if ! grep -q '^\[TEST\] exit: PASS' "$log"; then
    echo "FAIL: QEMU reported success but the kernel log has no PASS marker; log: $log" >&2
    tail -n 100 "$log" >&2 || true
    exit 1
fi

if [[ "$expect" == "coverage" ]]; then
    for marker in \
        '^\[TEST\] coverage\.collect \.\.\. PASS' \
        '^\[TEST\] coverage\.edge_unique \.\.\. PASS' \
        '^\[TEST\] coverage\.dump \.\.\. PASS' \
        '^\[TEST\] coverage\.module \.\.\. PASS' \
        '^\[TEST\] coverage\.normalize \.\.\. PASS' \
        '^\[TEST\] syscall\.m52_table \.\.\. PASS' \
        '^\[COVERAGE\] BEGIN version=1 ' \
        '^\[COVERAGE\] END version=1 '; do
        if ! grep -q "$marker" "$log"; then
            echo "FAIL: coverage evidence marker missing: $marker; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    done
fi

if [[ "$expect" == "fuzz" ]]; then
    for marker in \
        '^\[TEST\] fuzz\.corpus_replay \.\.\. PASS' \
        '^\[TEST\] fuzz\.coverage_feedback \.\.\. PASS' \
        '^\[TEST\] fuzz\.syscall_bounds \.\.\. PASS' \
        '^\[TEST\] fuzz\.parser_seed \.\.\. PASS' \
        '^\[TEST\] fuzz\.timeout \.\.\. PASS' \
        '^\[TEST\] fuzz\.crash_triage \.\.\. PASS' \
        '^\[TEST\] syscall\.m53_table \.\.\. PASS' \
        '^\[TEST\] perf\.getpid \.\.\. PASS' \
        '^\[TEST\] perf\.fork \.\.\. PASS' \
        '^\[TEST\] perf\.vfs \.\.\. PASS' \
        '^\[TEST\] perf\.futex \.\.\. PASS' \
        '^\[TEST\] perf\.report \.\.\. PASS' \
        '^\[TEST\] ci\.contract \.\.\. PASS' \
        '^\[TEST\] syscall\.m54_table \.\.\. PASS' \
        '^\[INFO\] m54: report probes=7 ' \
        '^\[PERF\] ' \
        '^perf: schema=1 cell=.* probes=8 ' \
        '^\[TEST\] summary: 403 passed, 0 failed' \
        '^\[INFO\] \[FUZZ\] PARSER SUMMARY entries=[1-9][0-9]* mismatches=0' \
        '^\[FUZZ\] DRIVER exit status=0' \
        '^\[INFO\] \[FUZZ\] BOOT exit status=0 parser_mismatches=0 abi=85 view=1'; do
        if ! grep -q "$marker" "$log"; then
            echo "FAIL: fuzz evidence marker missing: $marker; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    done
fi

if [[ "$expect" == "secureboot" ]]; then
    for marker in \
        '^bootstrap: M34 enroll/chainload' \
        '^bootstrap: SetupMode=0x0000000000000000 SecureBoot=0x0000000000000001' \
        '^bootstrap: starting signed limine' \
        '^\[INFO\] secureboot: firmware=UEFI64 state=active active=1 setup=0 ' \
        '^\[INFO\] secureboot: firmware=UEFI64 state=active .* policy=detect ' \
        '^\[INFO\] lockdown: level=integrity transitions='; do
        if ! grep -q "$marker" "$log"; then
            echo "FAIL: Secure Boot evidence marker missing: $marker; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    done
fi

if [[ "$expect" == "secureboot-prod" || "$expect" == "secureboot-rotation" ]]; then
    for marker in \
        '^bootstrap: M34 enroll/chainload' \
        '^bootstrap: SetupMode=0x0000000000000000 SecureBoot=0x0000000000000001' \
        '^bootstrap: starting signed limine' \
        '^\[INFO\] secureboot: firmware=UEFI64 state=active active=1 setup=0 .* policy=detect .* anchor=production kind=production ' \
        '^\[TEST\] secureboot\.prod_anchor \.\.\. PASS' \
        '^\[TEST\] secureboot\.test_reject \.\.\. PASS' \
        '^\[TEST\] secureboot\.rotation \.\.\. PASS' \
        '^\[TEST\] secureboot\.key_policy \.\.\. PASS' \
        '^\[TEST\] syscall\.m46_table \.\.\. PASS' \
        '^\[TEST\] exec\.basic \.\.\. PASS' \
        '^\[TEST\] exec\.argv_env \.\.\. PASS' \
        '^\[TEST\] exec\.fd_cloexec \.\.\. PASS' \
        '^\[TEST\] exec\.failure_atomic \.\.\. PASS' \
        '^\[TEST\] exec\.permissions \.\.\. PASS' \
        '^\[TEST\] syscall\.m47_table \.\.\. PASS' \
        '^\[TEST\] signal\.delivery \.\.\. PASS' \
        '^\[TEST\] signal\.mask \.\.\. PASS' \
        '^\[TEST\] signal\.default \.\.\. PASS' \
        '^\[TEST\] signal\.kill \.\.\. PASS' \
        '^\[TEST\] signal\.fault \.\.\. PASS' \
        '^\[TEST\] signal\.exec_reset \.\.\. PASS' \
        '^\[TEST\] syscall\.m48_table \.\.\. PASS' \
        '^\[TEST\] thread\.clone \.\.\. PASS' \
        '^\[TEST\] thread\.shared_vm \.\.\. PASS' \
        '^\[TEST\] thread\.futex \.\.\. PASS' \
        '^\[TEST\] thread\.exit \.\.\. PASS' \
        '^\[TEST\] smp\.user_run \.\.\. PASS' \
        '^\[INFO\] m49: tlb ok online=' \
        '^\[TEST\] smp\.tlb \.\.\. PASS' \
        '^\[TEST\] syscall\.m49_table \.\.\. PASS' \
        '^\[INFO\] m49: clone ok ' \
        '^\[INFO\] m49: shared vm ok ' \
        '^\[INFO\] m49: futex ok ' \
        '^\[INFO\] m49: exit ok ' \
        '^\[INFO\] m49: smp user run ok ' \
        '^\[INFO\] m49: syscall table count=85 abi=85 ' \
        '^\[TEST\] mount\.bind_dir \.\.\. PASS' \
        '^\[TEST\] mount\.bind_file \.\.\. PASS' \
        '^\[TEST\] mount\.bind_ns \.\.\. PASS' \
        '^\[TEST\] mount\.overlay_read \.\.\. PASS' \
        '^\[TEST\] mount\.overlay_copyup \.\.\. PASS' \
        '^\[TEST\] mount\.overlay_whiteout \.\.\. PASS' \
        '^\[TEST\] syscall\.m50_table \.\.\. PASS' \
        '^\[INFO\] m50: refs mounts=' \
        '^\[INFO\] m50: leak deltas ' \
        '^\[INFO\] m50: syscall table count=85 abi=85 ' \
        '^\[TEST\] irq\.affinity_set \.\.\. PASS' \
        '^\[TEST\] irq\.affinity_delivery \.\.\. PASS' \
        '^\[TEST\] irq\.msi_affinity \.\.\. PASS' \
        '^\[TEST\] acpi\.bridge_prt \.\.\. PASS' \
        '^\[TEST\] acpi\.prt_fallback \.\.\. PASS' \
        '^\[TEST\] syscall\.m51_table \.\.\. PASS' \
        '^\[INFO\] irq: route source=' \
        '^\[INFO\] irq: msi source=' \
        '^\[INFO\] m51: affinity set ' \
        '^\[INFO\] m51: affinity delivery ' \
        '^\[INFO\] m51: msi affinity ' \
        '^\[INFO\] m51: msix affinity ' \
        '^\[INFO\] m51: bridge prt ' \
        '^\[INFO\] m51: prt fallback root ' \
        '^\[INFO\] m51: prt fallback swizzle ' \
        '^\[INFO\] m51: syscall table count=85 abi=85 ' \
        '^\[INFO\] m52: collect ' \
        '^\[INFO\] m52: edge unique ' \
        '^\[INFO\] m52: dump ' \
        '^\[INFO\] m52: module coverage ' \
        '^\[INFO\] m52: normalize ' \
        '^\[INFO\] m52: syscall table count=85 ' \
        '^\[TEST\] fuzz\.corpus_replay \.\.\. PASS' \
        '^\[TEST\] fuzz\.coverage_feedback \.\.\. PASS' \
        '^\[TEST\] fuzz\.syscall_bounds \.\.\. PASS' \
        '^\[TEST\] fuzz\.parser_seed \.\.\. PASS' \
        '^\[TEST\] fuzz\.timeout \.\.\. PASS' \
        '^\[TEST\] fuzz\.crash_triage \.\.\. PASS' \
        '^\[TEST\] syscall\.m53_table \.\.\. PASS' \
        '^\[INFO\] m53: corpus replay ' \
        '^\[INFO\] m53: coverage feedback ' \
        '^\[INFO\] m53: syscall bounds ' \
        '^\[INFO\] m53: parser seed ' \
        '^\[INFO\] m53: watchdog ' \
        '^\[INFO\] m53: crash triage ' \
        '^\[INFO\] m53: syscall table count=85 ' \
        '^\[TEST\] perf\.getpid \.\.\. PASS' \
        '^\[TEST\] perf\.fork \.\.\. PASS' \
        '^\[TEST\] perf\.vfs \.\.\. PASS' \
        '^\[TEST\] perf\.futex \.\.\. PASS' \
        '^\[TEST\] perf\.report \.\.\. PASS' \
        '^\[TEST\] ci\.contract \.\.\. PASS' \
        '^\[TEST\] syscall\.m54_table \.\.\. PASS' \
        '^\[INFO\] m54: getpid ' \
        '^\[INFO\] m54: fork ' \
        '^\[INFO\] m54: vfs ' \
        '^\[INFO\] m54: futex ' \
        '^\[INFO\] m54: report probes=7 ' \
        '^\[INFO\] m54: ci contract ' \
        '^\[INFO\] m54: syscall table count=85 ' \
        '^\[PERF\] ' \
        '^perf: schema=1 cell=' \
        '^\[INFO\] cpu: hypervisor=' \
        '^\[TEST\] summary: 403 passed, 0 failed'; do
        if ! grep -q "$marker" "$log"; then
            echo "FAIL: production Secure Boot evidence marker missing: $marker; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    done
    if [[ "$expect" == "secureboot-rotation" ]]; then
        if ! grep -q 'anchor=production kind=production .* db=1 entries=2' "$log"; then
            echo "FAIL: rotation boot did not observe both db certificates; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
        if ! grep -q '^\[INFO\] m46: rotation anchor=production next-anchor=production ' "$log"; then
            echo "FAIL: rotation anchor report missing; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    else
        if ! grep -q 'anchor=production kind=production .* db=1 entries=1' "$log"; then
            echo "FAIL: production boot did not observe exactly one db certificate; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    fi
fi

if [[ "$expect" == "tpm" ]]; then
    for marker in \
        '^\[INFO\] tpm: state=ready policy=auto acpi=1 crb=1 started=1 selftest=1 ' \
        '^\[INFO\] tpm: .* event_log=[1-9][0-9]* records=[1-9][0-9]* replay=ok pcr8=1 pcr9=1 ' \
        '^\[INFO\] tpm: .* measurements=[3-9][0-9]* modules=5 pcr10=ok errors=0 denials=0' \
        '^\[TEST\] tpm\.acpi \.\.\. PASS' \
        '^\[TEST\] tpm\.startup \.\.\. PASS' \
        '^\[TEST\] tpm\.pcr \.\.\. PASS' \
        '^\[TEST\] tpm\.measure \.\.\. PASS' \
        '^\[TEST\] tpm\.extend \.\.\. PASS' \
        '^\[TEST\] tpm\.policy \.\.\. PASS' \
        '^\[TEST\] syscall\.m35_table \.\.\. PASS'; do
        if ! grep -q "$marker" "$log"; then
            echo "FAIL: TPM evidence marker missing: $marker; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    done
    if ! grep -q '^\[INFO\] m35: measurements=.* modules=5 tpm=1 pcr10_match=1 ' "$log"; then
        echo "FAIL: TPM measurement log did not report a TPM-backed PCR 10 match; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    # swtpm at level 5 traces every TPM2 command, so the log is direct evidence
    # that the CRB driver talked to an emulated TPM rather than to software.
    swtpm_log="$build_dir/tpm-${mode}-${accel}/swtpm.log"
    if [[ ! -f "$swtpm_log" ]]; then
        echo "FAIL: swtpm command log missing: $swtpm_log" >&2
        exit 1
    fi
    if ! grep -q '80 01 00 00 00 0C 00 00 01 44' "$swtpm_log"; then
        echo "FAIL: swtpm log does not show TPM2_Startup; log: $swtpm_log" >&2
        exit 1
    fi
    if ! grep -q '80 02 00 00 00 41 00 00 01 82' "$swtpm_log"; then
        echo "FAIL: swtpm log does not show a password-session PCR_Extend; log: $swtpm_log" >&2
        exit 1
    fi
    if [[ ! -f "$build_dir/tpm-${mode}-${accel}/state/tpm2-00.permall" ]]; then
        echo "FAIL: swtpm persistent state was not created" >&2
        exit 1
    fi
fi

if [[ "$expect" == "attest" ]]; then
    for marker in \
        'attestprobe: bundle written' \
        '^\[INFO\] m44: attestprobe status=0' \
        '^\[INFO\] m44: quote backend=tpm ' \
        '^\[INFO\] m44: pcr binding changed=1 replay_stable=1 tpm=1' \
        '^\[INFO\] m44: nonce sizes=1..64 replay_rejected=1 ' \
        '^\[INFO\] m44: log entries=' \
        '^\[INFO\] m44: denial no_tpm=0 ' \
        '^\[INFO\] m44: syscall table count=85 abi=85 frozen=71 ' \
        '^\[TEST\] attest\.quote_shape \.\.\. PASS' \
        '^\[TEST\] attest\.pcr_binding \.\.\. PASS' \
        '^\[TEST\] attest\.nonce \.\.\. PASS' \
        '^\[TEST\] attest\.log_replay \.\.\. PASS' \
        '^\[TEST\] attest\.denial \.\.\. PASS' \
        '^\[TEST\] syscall\.m44_table \.\.\. PASS'; do
        if ! grep -q "$marker" "$log"; then
            echo "FAIL: attestation evidence marker missing: $marker; log: $log" >&2
            tail -n 100 "$log" >&2 || true
            exit 1
        fi
    done
    if ! grep -q '^\[INFO\] m44: log entries=.* replay=ok' "$log"; then
        echo "FAIL: attestation log replay did not reach the quoted PCRs; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
    swtpm_log="$tpm_dir/swtpm.log"
    if [[ ! -f "$swtpm_log" ]]; then
        echo "FAIL: attestation swtpm command log missing: $swtpm_log" >&2
        exit 1
    fi
    if ! grep -q '00 00 01 31' "$swtpm_log"; then
        echo "FAIL: swtpm log does not show TPM2_CreatePrimary for the AK; log: $swtpm_log" >&2
        exit 1
    fi
    if ! grep -q '00 00 01 58' "$swtpm_log"; then
        echo "FAIL: swtpm log does not show TPM2_Quote; log: $swtpm_log" >&2
        exit 1
    fi
    if [[ ! -f "$tpm_dir/state/tpm2-00.permall" ]]; then
        echo "FAIL: attestation swtpm persistent state was not created" >&2
        exit 1
    fi

    if ! host_command_exists "$PYTHON"; then
        echo "error: Python is required for the attestation verifier (set PYTHON)" >&2
        exit 1
    fi
    bundle_info=$("$PYTHON" - "$(host_path "$kfs_image")" <<'PY'
import struct
import sys
from pathlib import Path

data = Path(sys.argv[1]).read_bytes()
start = 0
while True:
    offset = data.find(b"M44B", start)
    if offset < 0:
        raise SystemExit("attest: M44B bundle not found in the KFS image")
    if offset + 112 <= len(data):
        magic, version, header_size = struct.unpack_from("<IHH", data, offset)
        total = struct.unpack_from("<I", data, offset + 8)[0]
        nonce_size = struct.unpack_from("<I", data, offset + 24)[0]
        mask = struct.unpack_from("<I", data, offset + 28)[0]
        if (magic == 0x4234344D and version == 1 and header_size == 112 and
                1 <= nonce_size <= 64 and total <= len(data) - offset and
                mask != 0):
            nonce = data[offset + 36:offset + 36 + nonce_size]
            index = (mask & -mask).bit_length() - 1
            print(nonce.hex(), index)
            break
    start = offset + 1
PY
)
    read -r nonce pcr_index <<<"$bundle_info"
    if [[ -z "${nonce:-}" || -z "${pcr_index:-}" ]]; then
        echo "FAIL: attestation bundle header could not be decoded" >&2
        exit 1
    fi
    wrong_nonce=$("$PYTHON" - "$nonce" <<'PY'
import sys
value = bytes.fromhex(sys.argv[1])
first = bytes([value[0] ^ 0x01])
print((first + value[1:]).hex())
PY
)
    zero_pcr=$(printf '00%.0s' {1..32})
    verify_prefix="$build_dir/logs/m44-${mode}-${accel}-verify"
    mkdir -p "$build_dir/logs"
    if ! "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/verify-quote.py")" \
            --image "$(host_path "$kfs_image")" --nonce "$nonce" \
            >"$verify_prefix-success.txt" 2>&1; then
        echo "FAIL: host verifier rejected a fresh quote; log: $verify_prefix-success.txt" >&2
        cat "$verify_prefix-success.txt" >&2 || true
        exit 1
    fi
    if "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/verify-quote.py")" \
            --image "$(host_path "$kfs_image")" \
            --nonce "$wrong_nonce" >"$verify_prefix-nonce.txt" 2>&1; then
        echo "FAIL: host verifier accepted a replayed nonce; log: $verify_prefix-nonce.txt" >&2
        cat "$verify_prefix-nonce.txt" >&2 || true
        exit 1
    fi
    if ! grep -q 'FAIL: nonce: challenge mismatch' "$verify_prefix-nonce.txt"; then
        echo "FAIL: replayed-nonce rejection reason missing; log: $verify_prefix-nonce.txt" >&2
        cat "$verify_prefix-nonce.txt" >&2 || true
        exit 1
    fi
    if "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/verify-quote.py")" \
            --image "$(host_path "$kfs_image")" \
            --pcr-override "${pcr_index}=${zero_pcr}" \
            >"$verify_prefix-pcr.txt" 2>&1; then
        echo "FAIL: host verifier accepted an altered PCR value; log: $verify_prefix-pcr.txt" >&2
        cat "$verify_prefix-pcr.txt" >&2 || true
        exit 1
    fi
    if ! grep -q 'FAIL: digest: quoted PCR values do not match the PCR digest' \
            "$verify_prefix-pcr.txt"; then
        echo "FAIL: altered-PCR rejection reason missing; log: $verify_prefix-pcr.txt" >&2
        cat "$verify_prefix-pcr.txt" >&2 || true
        exit 1
    fi
    cat "$verify_prefix-success.txt"
    cat "$verify_prefix-nonce.txt"
    cat "$verify_prefix-pcr.txt"
fi

for marker in \
    '^\[INFO\] m10: iommu dmar ' \
    '^\[INFO\] m10: iommu dma ' \
    '^\[INFO\] m10: iommu fault ' \
    '^\[INFO\] m10: iommu ir ' \
    '^\[INFO\] m10: hotplug removed ' \
    '^\[INFO\] m10: hotplug added ' \
    '^\[INFO\] m10: aer status ' \
    '^\[INFO\] m10: aer recovered ' \
    '^\[INFO\] m11: pbuf ' \
    '^\[INFO\] m11: checksums verified ' \
    '^\[INFO\] m11: stack devices=' \
    '^\[INFO\] m11: loopback icmp/udp/tcp ' \
    '^\[INFO\] m11: ipv6 icmp/udp/tcp ' \
    '^\[INFO\] m11: fuzz ' \
    '^\[INFO\] m11: dhcp eth' \
    '^\[INFO\] m11: routing longest-prefix ' \
    '^\[INFO\] m11: live udp/tcp echo ' \
    '^\[INFO\] m11: dns A=' \
    '^\[INFO\] m11: host-forwarded tcp/udp ' \
    '^\[INFO\] m11: socket exhaustion ' \
    '^\[INFO\] m11: syscall ABI extended ' \
    '^\[INFO\] m11: ring-3 socket program ' \
    '^\[INFO\] m20: ring-3 audit/lockdown workload ' \
    '^\[INFO\] m21: boot lockdown policy parser verified ' \
    '^\[INFO\] m21: persistent audit log boot=' \
    '^\[INFO\] m21: syscall audit_sync validated ' \
    '^\[INFO\] m21: ring-3 audit-sync privilege probe ' \
    '^\[INFO\] m22: audit log rotation verified ' \
    '^\[INFO\] m22: audit stream verified ' \
    '^\[INFO\] m22: syscall audit_stream validated ' \
    '^\[INFO\] m22: ring-3 audit-stream privilege probe ' \
    '^\[INFO\] m23: stack canary verified ' \
    '^\[INFO\] m23: stack canary instrumentation verified ' \
    '^\[INFO\] stack: guards tls=fs:0x28 ' \
    '^\[INFO\] m24: per-CPU stack guards verified ' \
    '^\[INFO\] m24: per-task stack canaries verified ' \
    '^\[INFO\] m24: module stack guard verified ' \
    '^\[INFO\] m24: syscall table unchanged ' \
    '^\[INFO\] m24: ring-3 stack canary probe ' \
    '^\[INFO\] m25: SHA-256 vectors verified ' \
    '^\[INFO\] m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified ' \
    '^\[INFO\] m25: signature trailer verified ' \
    '^\[INFO\] m25: signature enforcement verified ' \
    '^\[INFO\] m25: syscall table unchanged ' \
    '^\[INFO\] boot: relocatable PIE link_base=0x0 runtime_base=' \
    '^\[INFO\] m26: kernel ASLR base verified ' \
    '^\[INFO\] m26: RELATIVE relocations applied ' \
    '^\[INFO\] m26: symbol table rebased ' \
    '^\[INFO\] m26: module arena ' \
    '^\[INFO\] m26: HHDM fixed ' \
    '^\[INFO\] m26: syscall table unchanged ' \
    '^\[INFO\] kpti: kernel CR3=' \
    '^\[INFO\] m27: KPTI entry layout ' \
    '^\[INFO\] m27: user root=' \
    '^\[INFO\] m27: user/kernel isolation ' \
    '^\[INFO\] m27: user transitions ' \
    '^\[INFO\] m27: HHDM mappings non-global ' \
    '^\[INFO\] m27: syscall table unchanged ' \
    '^\[INFO\] m28: PCID feature gating ' \
    '^\[INFO\] m28: PCID allocation ' \
    '^\[INFO\] m28: PCID CR3 ' \
    '^\[INFO\] m28: PCID transitions ' \
    '^\[INFO\] m28: PCID invalidation ' \
    '^\[INFO\] m28: syscall table unchanged ' \
    '^\[INFO\] m29: CET CPUID ' \
    '^\[INFO\] m29: CET controls ' \
    '^\[INFO\] m29: #CP decode ' \
    '^\[INFO\] m29: shadow-stack mapping primitive ' \
    '^\[INFO\] m29: shadow stack fork deep-copied ' \
    '^\[INFO\] m29: software vector 21 terminated ' \
    '^\[INFO\] m29: user shadow-stack workload ' \
    '^\[INFO\] m29: IBT ' \
    '^\[INFO\] m29: syscall table unchanged ' \
    '^\[INFO\] m30: safe rotation probe ' \
    '^\[INFO\] m30: ring-3 syscall rotation ' \
    '^\[INFO\] m30: ring-3 IRQ rotation ' \
    '^\[INFO\] m30: thread canary lifecycle ' \
    '^\[INFO\] m30: syscall table unchanged ' \
    '^\[INFO\] m31: key provisioning ' \
    '^\[INFO\] m31: multi-key verification ' \
    '^\[INFO\] m31: tampered key-2 module denied ' \
    '^\[INFO\] m31: key rotation ' \
    '^\[INFO\] m31: key revocation ' \
    '^\[INFO\] m31: syscall table unchanged ' \
    '^\[INFO\] module-key: keyring capacity=8 ' \
    '^\[INFO\] m32: detection ' \
    '^\[INFO\] m32: retpoline thunks=15 ' \
    '^\[INFO\] m32: controls ' \
    '^\[INFO\] m32: ibpb ' \
    '^\[INFO\] m32: buffers ' \
    '^\[INFO\] m32: syscall table unchanged ' \
    '^\[INFO\] m33: typed targets ' \
    '^\[INFO\] m33: syscall targets typed=85 ' \
    '^\[INFO\] m33: livepatch replacements typed=' \
    '^\[INFO\] m33: module targets typed=' \
    '^\[INFO\] m33: syscall table unchanged ' \
    '^\[INFO\] m34: policy tokens off/detect/require parsed, malformed rejected' \
    '^\[INFO\] m34: policy matrix evaluations=15 required-denials=4' \
    '^\[INFO\] m34: firmware=' \
    '^\[INFO\] m34: secureboot state audited; require fail-closed path exercised' \
    '^\[INFO\] m34: syscall table unchanged count=85 abi=85 cfi-denials=0' \
    '^\[INFO\] m35: acpi=' \
    '^\[INFO\] m35: startup ' \
    '^\[INFO\] m35: pcr events=' \
    '^\[INFO\] m35: measurements=' \
    '^\[INFO\] m35: extend software=' \
    '^\[INFO\] m35: policy parse=' \
    '^\[INFO\] m35: syscall table unchanged count=85 abi=85 cfi-denials=0' \
    '^\[INFO\] m36: certificate import ' \
    '^\[INFO\] m36: certificate chain ' \
    '^\[INFO\] m36: key expiry ' \
    '^\[INFO\] m36: key store persist ' \
    '^\[INFO\] m36: keyring final ' \
    '^\[INFO\] m36: key store validation ' \
    '^\[INFO\] m36: syscall table unchanged ' \
    '^\[INFO\] instrumentation: functions=' \
    '^\[INFO\] m37: leaf canaries ' \
    '^\[INFO\] m37: coverage growth ' \
    '^\[INFO\] m37: key subsystem ' \
    '^\[INFO\] m37: recursion ' \
    '^\[INFO\] m37: per-cpu ' \
    '^\[INFO\] m37: module coverage ' \
    '^\[INFO\] m37: syscall table unchanged ' \
    '^\[INFO\] m38: map isolation ' \
    '^\[INFO\] m38: transitions ' \
    '^\[INFO\] m38: retpoline ' \
    '^\[INFO\] m38: nospec masks ' \
    '^\[INFO\] m38: nospec dispatch ' \
    '^\[INFO\] m38: user probe ' \
    '^\[INFO\] m38: cache timing ' \
    '^\[INFO\] m39: microcode discovery ' \
    '^\[INFO\] m39: microcode policy ' \
    '^\[INFO\] m39: microcode minimum ' \
    '^\[INFO\] m39: microcode report ' \
    '^\[INFO\] m39: syscall table unchanged ' \
    '^\[INFO\] m40: rsb shape ' \
    '^\[INFO\] m40: rsb accounting ' \
    '^\[INFO\] m40: bhi decode ' \
    '^\[INFO\] m40: bhi controls ' \
    '^\[INFO\] m40: syscall table unchanged ' \
    '^\[INFO\] m41: harness control ' \
    '^\[INFO\] m41: spectre v1 ' \
    '^\[INFO\] m41: spectre v2 ' \
    '^\[INFO\] m41: contract ' \
    '^\[INFO\] m42: info ' \
    '^\[INFO\] m42: control ' \
    '^\[INFO\] m42: switch ' \
    '^\[INFO\] m42: report ' \
    '^\[INFO\] m42: syscall table ' \
    '^\[INFO\] m43: keyseal roundtrip ' \
    '^\[INFO\] m43: keyseal policy ' \
    '^\[INFO\] m43: keyseal tamper ' \
    '^\[INFO\] m43: keyseal pcr_mismatch ' \
    '^\[INFO\] m43: keyseal require ' \
    '^\[INFO\] m43: syscall table count=85 abi=85 frozen=71 modules=16 ' \
    '^\[INFO\] m44: quote backend=' \
    '^\[INFO\] m44: pcr binding ' \
    '^\[INFO\] m44: nonce sizes=' \
    '^\[INFO\] m44: log entries=' \
    '^\[INFO\] m44: denial ' \
    '^\[INFO\] m44: syscall table count=85 abi=85 frozen=71 ' \
    '^\[INFO\] m45: import serial=' \
    '^\[INFO\] m45: replay serial=' \
    '^\[INFO\] m45: signature denials=' \
    '^\[INFO\] m45: persist serial=' \
    '^\[INFO\] m45: syscall table count=85 abi=85 frozen=71 revocation=76 ' \
    '^\[INFO\] m52: collect ' \
    '^\[INFO\] m52: edge unique ' \
    '^\[INFO\] m52: dump ' \
    '^\[INFO\] m52: module coverage ' \
    '^\[INFO\] m52: normalize ' \
    '^\[INFO\] m52: syscall table count=85 ' \
    '^\[INFO\] m53: corpus replay ' \
    '^\[INFO\] m53: coverage feedback ' \
    '^\[INFO\] m53: syscall bounds ' \
    '^\[INFO\] m53: parser seed ' \
    '^\[INFO\] m53: watchdog ' \
    '^\[INFO\] m53: crash triage ' \
    '^\[INFO\] m53: syscall table count=85 ' \
    '^\[INFO\] m54: getpid ' \
    '^\[INFO\] m54: fork ' \
    '^\[INFO\] m54: vfs ' \
    '^\[INFO\] m54: futex ' \
    '^\[INFO\] m54: report probes=7 ' \
    '^\[INFO\] m54: ci contract ' \
    '^\[INFO\] m54: syscall table count=85 ' \
    '^\[PERF\] ' \
    '^perf: schema=1 cell=' \
    '^\[INFO\] cpu: hypervisor=' \
    '^\[INFO\] spec: ssbd ' \
    '^\[INFO\] microcode: vendor=' \
    '^\[INFO\] tpm: state=' \
    '^\[INFO\] secureboot: firmware=' \
    '^\[INFO\] cfi: targets=' \
    '^\[INFO\] spec: features ' \
    '^\[INFO\] spec: policy spectre_v2=retpoline' \
    '^\[INFO\] spec: controls ' \
    '^\[INFO\] spec: rsb ' \
    '^\[INFO\] spec: bhi ' \
    '^\[INFO\] stack: canary rotations=' \
    '^\[INFO\] cet: ss=' \
    '^\[INFO\] kpti: roots created=' \
    '^\[INFO\] pcid: supported='; do
    if ! grep -q "$marker" "$log"; then
        echo "FAIL: evidence marker missing: $marker; log: $log" >&2
        tail -n 100 "$log" >&2 || true
        exit 1
    fi
done

echo "PASS: $mode/$accel"
grep -E '^\[(INFO|WARN|ERROR|FATAL)\] (boot|kernel|cpu|arch|fb|symbols|selftest)|^\[TEST\]' "$log" \
    | tail -n 40 || true
