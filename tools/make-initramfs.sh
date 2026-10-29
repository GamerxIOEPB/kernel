#!/usr/bin/env bash
# Build a reproducible newc cpio initramfs from a staging directory.
#
# Usage: make-initramfs.sh <staging-directory> <output.cpio>
# The archive is consumed by the kernel as a Limine module; no user object is
# linked into kernel.elf.

set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 <staging-directory> <output.cpio>" >&2
    exit 2
fi

source_dir=$1
output=$2

if [[ ! -d "$source_dir" ]]; then
    echo "error: initramfs staging directory not found: $source_dir" >&2
    exit 1
fi

if ! command -v cpio >/dev/null 2>&1; then
    echo "error: cpio not found" >&2
    exit 1
fi

mkdir -p "$(dirname "$output")"
temporary=$(mktemp "${output}.XXXXXX")
trap 'rm -f "$temporary"' EXIT

(
    cd "$source_dir"
    find . -mindepth 1 -print | LC_ALL=C sort | \
        cpio -o -H newc --reproducible --quiet
) >"$temporary"

mv "$temporary" "$output"
trap - EXIT
echo "built $output"
