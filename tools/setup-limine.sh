#!/usr/bin/env bash
# Prepare the pinned Limine 12.12.0 bootloader assets and host utility.
#
# Usage: tools/setup-limine.sh [--force] [--dir DIR]
#
# Downloads the official limine-binary release archive by default. On Linux
# and macOS the small host utility is compiled locally with HOST_CC; on
# Windows/MSYS2 the official PE32 limine.exe from the archive is installed.
# The default destination is build/limine, which the makefiles and shell
# helpers prefer over system-installed Limine.
#
# Environment:
#   HOST_CC     host C compiler used on Linux/macOS (default: cc)
#   LIMINE_URL  release tarball URL override (default: pinned v12.12.0 asset)
#   PYTHON      Python interpreter used for download/extraction fallbacks

set -euo pipefail

LIMINE_VERSION=12.12.0
LIMINE_URL=${LIMINE_URL:-https://github.com/Limine-Bootloader/Limine/releases/download/v${LIMINE_VERSION}/limine-binary.tar.gz}

usage() {
    echo "usage: $0 [--force] [--dir DIR]" >&2
}

fail() {
    echo "setup-limine: $*" >&2
    exit 1
}

force=0
target=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --force)
            force=1
            shift
            ;;
        --dir)
            [[ $# -ge 2 ]] || { usage; exit 2; }
            target=$2
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "setup-limine: unknown argument: $1" >&2
            usage
            exit 2
            ;;
    esac
done

source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lib/host.sh"

if [[ -z "$target" ]]; then
    target=$HOST_REPO_ROOT/build/limine
fi
target=${target%/}
[[ -n "$target" ]] || fail "refusing to use an empty destination directory"

if [[ "$HOST_OS" == "windows" ]]; then
    tool_name=limine.exe
else
    tool_name=limine
fi
required_assets="limine-bios.sys limine-bios-cd.bin limine-uefi-cd.bin BOOTX64.EFI"

version_matches() {
    local binary=$1
    local output
    if [[ ! -f "$binary" ]]; then
        return 1
    fi
    if [[ "$HOST_OS" != "windows" && ! -x "$binary" ]]; then
        return 1
    fi
    output=$("$binary" --version 2>&1) || return 1
    case "$output" in
        *"Limine $LIMINE_VERSION"*) return 0 ;;
        *) return 1 ;;
    esac
}

complete_install() {
    local asset
    for asset in $required_assets; do
        [[ -f "$target/$asset" ]] || return 1
    done
    version_matches "$target/$tool_name"
}

if [[ "$force" -eq 0 ]] && complete_install; then
    echo "Limine $LIMINE_VERSION already prepared in $target"
    exit 0
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/limine-setup.XXXXXX")
cleanup() {
    rm -rf "$work"
}
trap cleanup EXIT

archive=$work/limine-binary.tar.gz
extract=$work/extract
stage=$work/stage
mkdir -p "$extract" "$stage"

download_with_python() {
    host_command_exists "$PYTHON" || return 1
    "$PYTHON" - "$(host_path "$archive")" "$LIMINE_URL" <<'PY'
import sys
import urllib.request

out, url = sys.argv[1], sys.argv[2]
with urllib.request.urlopen(url, timeout=60) as response, open(out, "wb") as handle:
    while True:
        chunk = response.read(1024 * 1024)
        if not chunk:
            break
        handle.write(chunk)
PY
}

echo "setup-limine: downloading Limine $LIMINE_VERSION"
if host_command_exists curl; then
    curl -fsSL --retry 3 -o "$(host_path "$archive")" "$LIMINE_URL" ||
        fail "curl download failed: $LIMINE_URL"
elif host_command_exists wget; then
    wget -q -O "$(host_path "$archive")" "$LIMINE_URL" ||
        fail "wget download failed: $LIMINE_URL"
elif ! download_with_python; then
    fail "cannot download $LIMINE_URL (install curl, wget, or Python)"
fi

extract_with_python() {
    host_command_exists "$PYTHON" || return 1
    "$PYTHON" - "$(host_path "$archive")" "$(host_path "$extract")" <<'PY'
import pathlib
import sys
import tarfile

archive, destination = sys.argv[1], sys.argv[2]
with tarfile.open(archive, "r:gz") as bundle:
    for member in bundle.getmembers():
        name = pathlib.PurePosixPath(member.name)
        if name.is_absolute() or ".." in name.parts:
            raise SystemExit(f"unsafe path in Limine archive: {member.name}")
    bundle.extractall(destination)
PY
}

if host_command_exists tar &&
   tar -xzf "$(host_path "$archive")" -C "$(host_path "$extract")" \
       >/dev/null 2>&1; then
    :
elif ! extract_with_python; then
    fail "failed to extract $archive (install tar or Python)"
fi

src=$extract/limine-binary
[[ -d "$src" ]] || fail "unexpected Limine archive layout (missing limine-binary/)"
for asset in $required_assets; do
    [[ -f "$src/$asset" ]] || fail "Limine archive is missing $asset"
done

for asset in $required_assets; do
    cp "$src/$asset" "$stage/$asset"
done
if [[ -f "$src/LICENSE" ]]; then
    cp "$src/LICENSE" "$stage/LICENSE"
fi

if [[ "$HOST_OS" == "windows" ]]; then
    [[ -f "$src/limine-tool-windows-x86/limine.exe" ]] ||
        fail "Limine archive is missing limine-tool-windows-x86/limine.exe"
    cp "$src/limine-tool-windows-x86/limine.exe" "$stage/limine.exe"
else
    host_command_exists "$HOST_CC" ||
        fail "host C compiler not found: $HOST_CC (set HOST_CC)"
    [[ -f "$src/limine.c" ]] || fail "Limine archive is missing limine.c"
    echo "setup-limine: compiling limine host utility with $HOST_CC"
    "$HOST_CC" -g -O2 -pipe -std=c99 -D_FILE_OFFSET_BITS=64 \
        -I "$(host_path "$src")" "$(host_path "$src/limine.c")" \
        -o "$(host_path "$stage/limine")" ||
        fail "failed to compile Limine host utility"
    chmod 0755 "$stage/limine"
fi

staged_tool=$stage/$tool_name
if ! version_matches "$staged_tool"; then
    reported=$("$staged_tool" --version 2>&1 || true)
    fail "prepared Limine utility did not report version $LIMINE_VERSION: ${reported:-no output from $staged_tool}"
fi

parent=$(dirname "$target")
mkdir -p "$parent"
tmp_target=$(mktemp -d "$parent/.limine-stage.XXXXXX")
chmod 0755 "$tmp_target"
cleanup_target() {
    rm -rf "$tmp_target"
}
trap 'cleanup_target; cleanup' EXIT
cp -R "$stage/." "$tmp_target/"
rm -rf "$target"
mv "$tmp_target" "$target"
tmp_target=""
trap cleanup EXIT

if ! complete_install; then
    reported=$("$target/$tool_name" --version 2>&1 || true)
    fail "installed Limine failed verification in $target: ${reported:-no output from $target/$tool_name}"
fi
echo "Limine $LIMINE_VERSION prepared in $target"
