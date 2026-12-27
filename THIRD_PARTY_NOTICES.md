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

The ISO build uses host-installed tools and bootloader assets:

- Limine 12.12.0 (`/usr/bin/limine`, `/usr/share/limine/*`); current
  builds require 12.12.0, while the frozen M1 evidence environment records
  the version used for those historical runs;
- OVMF (`/usr/share/edk2/x64/OVMF.4m.fd`);
- `xorriso`, NASM, GCC, GNU ld, GNU make, QEMU, and Python 3.

These files are **not** committed to this repository and are not redistributed
by it. Their licenses and notices are provided by the host packages or upstream
projects. Exact versions, sizes, and hashes used for the recorded M1 evidence
are in [`docs/evidence/stage1/m1-environment.txt`](docs/evidence/stage1/m1-environment.txt).

## No Linux source

This is not Linux. No Linux source code is copied into this tree, and the
project does not implement or claim the Linux ABI, Linux syscall interface, or
Linux data structures.
