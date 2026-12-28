#!/usr/bin/env bash
# Build a reproducible newc cpio initramfs from a staging directory.
#
# Usage: make-initramfs.sh <staging-directory> <output.cpio>
# Environment: INITRAMFS_EXECUTABLES (staging-relative executable paths)
#
# GNU cpio with --reproducible is used on Linux/macOS when it passes a quick
# probe. Windows/MSYS2, hosts without cpio, and non-GNU cpio fall back to the
# repository's standard-library Python writer, which emits the same archive
# layout and honours the explicit executable list.

set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 <staging-directory> <output.cpio>" >&2
    exit 2
fi

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"

source_dir=$1
output=$2
executables=${INITRAMFS_EXECUTABLES:-}

if [[ ! -d "$source_dir" ]]; then
    echo "error: initramfs staging directory not found: $source_dir" >&2
    exit 1
fi

if ! host_command_exists "$PYTHON"; then
    echo "error: Python interpreter not found (set PYTHON)" >&2
    exit 1
fi

use_python=0
if [[ "$HOST_OS" == "windows" ]]; then
    use_python=1
elif ! host_command_exists "$CPIO"; then
    use_python=1
else
    probe_dir=$(mktemp -d "${TMPDIR:-/tmp}/initramfs-probe.XXXXXX")
    mkdir -p "$probe_dir/dir"
    printf 'probe\n' >"$probe_dir/dir/file"
    if ! (
        cd "$probe_dir"
        printf '%s\n' ./dir ./dir/file | LC_ALL=C sort | \
            "$CPIO" -o -H newc --reproducible --quiet >/dev/null 2>&1
    ); then
        use_python=1
    fi
    rm -rf "$probe_dir"
fi

mkdir -p "$(dirname "$output")"
temporary=$(mktemp "${output}.XXXXXX")
trap 'rm -f "$temporary"' EXIT

if [[ "$use_python" -eq 1 ]]; then
    INITRAMFS_EXECUTABLES="$executables" \
        "$PYTHON" "$(host_path "$HOST_TOOLS_DIR/make-newc-cpio.py")" \
        "$(host_path "$source_dir")" "$(host_path "$temporary")"
else
    if [[ -n "$executables" ]]; then
        for rel in $executables; do
            if [[ -f "$source_dir/$rel" ]]; then
                chmod 0755 "$source_dir/$rel"
            fi
        done
    fi
    (
        cd "$source_dir"
        find . ! -name . -print | LC_ALL=C sort | \
            "$CPIO" -o -H newc --reproducible --quiet
    ) >"$temporary"
fi

mv "$temporary" "$output"
trap - EXIT
echo "built $output"
