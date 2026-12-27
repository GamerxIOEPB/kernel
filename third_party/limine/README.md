# Limine protocol header

`limine.h` is vendored from the Limine boot protocol repository so that kernel
builds do not depend on a network fetch or a host-installed protocol header.

| Field | Value |
| --- | --- |
| Source | `https://github.com/Limine-Bootloader/limine-protocol` |
| Commit | `3a0526b700e356f0eac1b71a77697b3fd1c707a3` |
| Vendored file | `third_party/limine/limine.h` |
| Upstream file | `include/limine.h` |
| SHA-256 | `0aadf2633c85d8cb145344c968add158aeb1deb68af567d55ba8431c492b6d4c` |
| License | 0BSD (SPDX header preserved) |
| Requested base revision | 6 |

The header is unmodified. The kernel's base revision tag, request layout, and
request IDs are validated against Limine 12.12.0 at boot. The bootloader binaries
are **not** vendored; ISO creation uses the host-installed Limine 12.12.0 assets.

To verify the pin:

```bash
sha256sum third_party/limine/limine.h
```
