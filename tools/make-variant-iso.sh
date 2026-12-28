#!/usr/bin/env bash
# Build a Limine ISO whose kernel command line is the repository default plus
# one or more extra tokens.  This exists for fail-closed boot-policy evidence,
# where the normal image must keep its canonical `cmdline: m4` line.
#
# Usage: make-variant-iso.sh <kernel.elf> <output.iso> <token>...
# Environment: BUILD_DIR, USER_ELF, USER_M6_ELF, USER_M7_ELF, USER_M11_ELF,
#              USER_M13_ELF, USER_M14_ELF, USER_M15_ELF, USER_M16_ELF,
#              USER_M17_ELF, USER_M20_ELF, MODULE_ELVES, INITRAMFS, LIMINE,
#              LIMINE_DIR, LIMINE_CONF, ISO_VARIANT

set -euo pipefail

if [[ $# -lt 3 ]]; then
    echo "usage: $0 <kernel.elf> <output.iso> <token>..." >&2
    exit 2
fi

kernel=$1
iso=$2
shift 2
tokens="$*"
build_dir=${BUILD_DIR:-build/selftest}
limine_conf=${LIMINE_CONF:-limine.conf}
variant=${ISO_VARIANT:-variant}
variant_conf=$build_dir/limine-${variant}.conf

fail() {
    echo "make-variant-iso: $*" >&2
    exit 1
}

[[ -f "$limine_conf" ]] || fail "configuration not found: $limine_conf"
for token in "$@"; do
    [[ "$token" =~ ^[A-Za-z0-9_=.,:+-]+$ ]] ||
        fail "token contains unsupported characters: $token"
done

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"

mkdir -p "$build_dir"
awk -v tokens="$tokens" '
    /^[[:space:]]*cmdline:/ {
        if (done) {
            print "make-variant-iso: duplicate cmdline entry" > "/dev/stderr"
            exit 1
        }
        print $0 " " tokens
        done = 1
        next
    }
    { print }
    END {
        if (!done) {
            print "make-variant-iso: missing cmdline entry" > "/dev/stderr"
            exit 1
        }
    }
' "$limine_conf" >"$variant_conf"

module_count=$(grep -c '^[[:space:]]*module_path:' "$variant_conf" || true)
[[ "$module_count" == "16" ]] ||
    fail "expected 16 module_path entries, found $module_count"
grep -q '^[[:space:]]*kaslr:[[:space:]]*yes[[:space:]]*$' "$variant_conf" ||
    fail "variant configuration does not enable KASLR"

LIMINE_CONF=$variant_conf BUILD_DIR=$build_dir \
    bash "$(dirname "$0")/make-iso.sh" "$kernel" "$iso"
