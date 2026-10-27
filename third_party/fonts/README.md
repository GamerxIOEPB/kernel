# 8×8 bitmap font

`font8x8_basic.h` is vendored so the framebuffer console does not depend on a
network fetch or a host-installed font package.

| Field | Value |
| --- | --- |
| Source | `https://github.com/dhepper/font8x8` |
| Commit | `8e279d2d864e79128e96188a6b9526cfa3fbfef9` |
| File | `font8x8_basic.h` |
| SHA-256 | `49d8df366296b203ca3211bc0672cf2a762135bf12710735b6292756b19dffd5` |
| Author | Daniel Hepper |
| License | Public Domain |
| Based on | Marcel Sondaar / IBM public-domain VGA fonts |

The file retains its original attribution header. It provides an 8×8 bitmap for
Unicode points U+0000–U+007F; the kernel renders ASCII 0x20–0x7E directly and
uses `?` for other characters.

The font is included through `third_party` in the compiler search path:

```c
#include <fonts/font8x8_basic.h>
```

To verify the pin:

```bash
sha256sum third_party/fonts/font8x8_basic.h
```

See [`../../THIRD_PARTY_NOTICES.md`](../../THIRD_PARTY_NOTICES.md) for the
consolidated notices.
