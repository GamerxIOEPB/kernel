# Third-Party Notices

This project contains two vendored third-party source/assets. Host-installed
build dependencies are not vendored and are listed separately below.

## Limine protocol header

- File: `third_party/limine/limine.h`
- Source: <https://github.com/Limine-Bootloader/limine-protocol>
- Commit: `3a0526b700e356f0eac1b71a77697b3fd1c707a3`
- File upstream: `include/limine.h`
- SHA-256: `0aadf2633c85d8cb145344c968add158aeb1deb68af567d55ba8431c492b6d4c`
- License: 0BSD (SPDX header preserved)

The header is unmodified. Its license text follows:

```text
Copyright (C) 2022-2026 Mintsuki and contributors.

Permission to use, copy, modify, and/or distribute this software for any
purpose with or without fee is hereby granted.

THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES WITH
REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF MERCHANTABILITY
AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT,
INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM
LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
PERFORMANCE OF THIS SOFTWARE.
```

## 8×8 bitmap font

- File: `third_party/fonts/font8x8_basic.h`
- Source: <https://github.com/dhepper/font8x8>
- Commit: `8e279d2d864e79128e96188a6b9526cfa3fbfef9`
- File upstream: `font8x8_basic.h`
- SHA-256: `49d8df366296b203ca3211bc0672cf2a762135bf12710735b6292756b19dffd5`
- License: Public Domain
- Author: Daniel Hepper
- Based on: Marcel Sondaar / IBM public-domain VGA fonts

The file retains its original attribution header. The font data is public
domain; no warranty is provided.

## Host-installed build dependencies (not vendored)

The build and test workflows use host-installed tools, toolchains, and
firmware discovered or overridden through `mk/toolchain.mk` and
`tools/lib/host.sh`:

- Limine 12.12.0 boot assets (`limine-bios.sys`, `limine-bios-cd.bin`,
  `limine-uefi-cd.bin`, `BOOTX64.EFI`) and the `limine`/`limine.exe` host
  utility. On Linux these may come from a system install such as
  `/usr/bin/limine` and `/usr/share/limine/*`; on Linux, macOS, and MSYS2
  `tools/setup-limine.sh` can instead download the pinned upstream
  `limine-binary` release archive and prepare the assets and utility under the
  untracked `build/limine` directory (compiling `limine.c` with the host C
  compiler on Linux/macOS or installing the archive's `limine.exe` on
  Windows). The upstream `LICENSE` file is copied alongside the prepared
  assets. Current builds require 12.12.0, while historical evidence records the
  versions used for earlier runs;
- OVMF/edk2 UEFI firmware images discovered from system, QEMU, Homebrew,
  MSYS2, or repository `build/ovmf` locations, or supplied via `OVMF_FD`,
  `OVMF_CODE`, and `OVMF_VARS`;
- a GNU GCC/binutils x86-64 ELF target toolchain (native GCC/binutils on
  Linux, or an `x86_64-elf-` cross toolchain on macOS/Windows), NASM, GNU make,
  `xorriso`, QEMU, Python 3, and the OpenSSL command-line tool;
- optional GNU `cpio` for initramfs generation (the repository's
  standard-library `tools/make-newc-cpio.py` is used when GNU cpio is absent
  or unsuitable and is project code, not a third-party component);
- optional test facilities: `socat` for HMP monitor injection (the
  repository's `tools/qemu-monitor.py` Python standard-library fallback works
  without it), `swtpm`/`swtpm_setup` for TPM cells, and the specialized
  Secure Boot/image tooling (`clang`, `lld-link`, `mtools`, `b2sum`,
  `mkfs.fat`, `cert-to-efi-sig-list`, `sign-efi-sig-list`) for Secure Boot and
  production-key targets.

These files are **not** committed to this repository and are not redistributed
by it. Their licenses and notices are provided by the host packages or upstream
projects. Exact versions, sizes, and hashes used for the recorded M54 evidence
are in
[`docs/evidence/stage1/m54-environment.txt`](docs/evidence/stage1/m54-environment.txt)
and [`docs/evidence/stage1/m54-manifest.txt`](docs/evidence/stage1/m54-manifest.txt);
earlier recorded environments (including M1) are retained under
[`docs/evidence/stage1/`](docs/evidence/stage1/README.md).

## No Linux source

This is not Linux. No Linux source code is copied into this tree, and the
project does not implement or claim the Linux ABI, Linux syscall interface, or
Linux data structures.
