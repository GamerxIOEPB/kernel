# Release and hardening verification

Release persistence, boot-lockdown, signature, and framebuffer verification procedures retained from the recorded milestones. See the [testing overview](README.md).

## M32 signature gates

The M32 unsigned and tampered gates rebuild separate release-like ISOs from the
frozen M32 release tree and replace only `/boot/m12sample.elf` with
`tools/make-signature-gate.sh`. The repository `limine.conf` is used unchanged,
and the current M32 harness supports both gate modes directly.

```bash
tools/make-signature-gate.sh build/m32-final-release unsigned \
    build/m32-final-sig-unsigned
BUILD_DIR=build/m32-final-sig-unsigned \
    ISO=build/m32-final-sig-unsigned/kernel.iso \
    TIMEOUT=60 tools/test-qemu.sh bios tcg sig-unsigned

tools/make-signature-gate.sh build/m32-final-release tampered \
    build/m32-final-sig-tampered
BUILD_DIR=build/m32-final-sig-tampered \
    ISO=build/m32-final-sig-tampered/kernel.iso \
    TIMEOUT=60 tools/test-qemu.sh bios tcg sig-tampered
```

The unsigned image strips the 320-byte trailer; the tampered image changes one
byte inside `.kmod_info`'s description so the image is still structurally valid
and the signature check is the specific rejection under test. The harness
requires the exact failure text, no `kmod: loaded "m12sample"`, the M32
speculation policy lines, and the normal release idle exit.

```text
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[WARN] kmod: sample module load failed: module is not signed
...
[INFO] spec: policy spectre_v2=retpoline mds=unmitigated taa=not-affected l1tf=unmitigated ssb=unmitigated
...
[INFO] kernel: M32 boot complete; ... idling
```

The tampered run differs only in
`sample module load failed: module signature digest mismatch`. The unsigned
run boots at `0xfffffffff806c000` and the tampered run at
`0xffffffffe04c7000`. Evidence:
[`m32-sig-unsigned.log`](../evidence/stage1/m32-sig-unsigned.log), 22,117 bytes,
SHA-256
`df2b0fc96705bcced660dd640a3d7e98d455f93d3e63189de754c096458d4786`, and
[`m32-sig-tampered.log`](../evidence/stage1/m32-sig-tampered.log), 22,129 bytes,
SHA-256
`743652cc3df7d29f2112780a25663e153afa51d520c826b6ca7d065c462c2721`.
The gate ISO hashes are
`ef6d5375e6b0455ae5efcc9295ba66ae75d5b17acaa2c6b3744e29a39af5a5bc`
(unsigned, 17,721,344 bytes) and
`1301466f720c1b196e335a4dbe56b3a424b65f64ea7361792203f357df276663`
(tampered, 17,723,392 bytes).

## M25 signature gates

The unsigned and tampered gates build separate release-like ISOs from the
frozen M25 release tree and replace only `/boot/m12sample.elf` with
`tools/make-signature-gate.sh`. The repository `limine.conf` is used unchanged.
These retained steps require the M25 tree (commit `75df002`) and its matching
M25 `tools/test-qemu.sh`; the M26 harness expects M26 markers and the
relocated-PIE boot line.

```bash
tools/make-signature-gate.sh build/m25-release unsigned
BUILD_DIR=build/m25-signature-gate-unsigned \
    ISO=build/m25-signature-gate-unsigned/kernel.iso \
    TIMEOUT=90 tools/test-qemu.sh bios tcg sig-unsigned

tools/make-signature-gate.sh build/m25-release tampered
BUILD_DIR=build/m25-signature-gate-tampered \
    ISO=build/m25-signature-gate-tampered/kernel.iso \
    TIMEOUT=90 tools/test-qemu.sh bios tcg sig-tampered
```

The unsigned image strips the 320-byte trailer; the tampered image changes one
byte inside `.kmod_info`'s description so the image is still structurally valid
and the signature check is the specific rejection under test. The harness
requires the exact failure text, no `kmod: loaded "m12sample"`, and the normal
release idle exit.

```text
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[WARN] kmod: sample module load failed: module is not signed
...
[INFO] kernel: M25 boot complete; ... idling
```

The tampered run differs only in
`sample module load failed: module signature digest mismatch`. Evidence:
[`m25-gate-unsigned.log`](../evidence/stage1/m25-gate-unsigned.log), 20,279 bytes,
SHA-256
`ed2284a10c6f0c7a7a9001e217ce13e3c4dba28314da1ee903d63d3fbffe6d2c`, and
[`m25-gate-tampered.log`](../evidence/stage1/m25-gate-tampered.log), 20,291 bytes,
SHA-256
`4db17df59450675716cb13ef9b91cf871682183a3f6a369c5a1046e50fff78fb`.
The gate ISO hashes are
`cca04725da3a39184376ff6f41e57d2ba40849c2c7c6ad59722dbfe668326d5d`
(unsigned, 17,498,112 bytes) and
`88a43fe4f39c9dd613478aef51d0e03d534a68ecc4a0a5c931bf63d838821def`
(tampered, 17,500,160 bytes).

## M21 boot-lockdown gate

The dedicated gate uses the same frozen release ELF and a generated alternate
Limine configuration; the repository `limine.conf` remains `cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > /tmp/opencode/m21-limine-lockdown.conf
BUILD_DIR=build/m21-release \
    LIMINE_CONF=/tmp/opencode/m21-limine-lockdown.conf \
    tools/make-iso.sh build/m21-release/kernel.elf \
    build/m21-release/kernel-lockdown.iso
rm -f build/m21-release/virtio-blk-lockdown.img
BUILD_DIR=build/m21-release ISO=build/m21-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m21-release/virtio-blk-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit, the M21 banner, the 70-call ABI,
`lockdown: level=integrity transitions=1 denials=0 boot=integrity`, the
module-load denial message, the absence of `kmod: loaded "m12sample"`,
`audit: persist path=/mnt/audit.log boot=1 records=`, a fresh-KFS
`persistent counter=1`, and no failed-test marker. Observed:

```text
[INFO] lockdown: level=integrity transitions=1 denials=0 boot=integrity
[WARN] kmod: sample module load failed: lockdown denies module loading
[INFO] audit: persist path=/mnt/audit.log boot=1 records=5 syncs=1 errors=0 dropped=0 last=5
[INFO] kfs: persistent counter=1
[INFO] kernel: M21 boot complete; ... boot lockdown parameters and persistent audit log active; ... idling
```

The five records are BOOT, the initial LOCKDOWN_SET, the upward LOCKDOWN_SET,
LOCKDOWN_BOOT, and MODULE_DENIED; the denied module never reaches the loader.
Evidence: [`m21-lockdown.log`](../evidence/stage1/m21-lockdown.log), 19,865 bytes,
SHA-256
`ad1c382317cdad4b50dc34eb86014a56e19a33ba55db47398c436d671a35fbd7`; the
generated config
[`m21-limine-lockdown.conf`](../evidence/stage1/m21-limine-lockdown.conf), 1,169
bytes, SHA-256
`14888ad01d3cae0ce5c94a1c1c3ac0e5529017df7a4a857ffe95234ec7b56344`; and the
lockdown ISO SHA-256
`fb2d0661e2f25565a3f158b3350beb2249873dfc18d84f8db6a5cd260f93beae`. The
parsed 280-byte audit file (types 1/20/20/23/31) is in
[`m21-audit-image.txt`](../evidence/stage1/m21-audit-image.txt).

## M22 boot-lockdown gate

The dedicated gate uses the same frozen release ELF and a generated alternate
Limine configuration; the repository `limine.conf` remains `cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > /tmp/opencode/m22-limine-lockdown.conf
BUILD_DIR=build/m22-release \
    LIMINE_CONF=/tmp/opencode/m22-limine-lockdown.conf \
    tools/make-iso.sh build/m22-release/kernel.elf \
    build/m22-release/kernel-lockdown.iso
rm -f build/m22-release/virtio-blk-lockdown.img
BUILD_DIR=build/m22-release ISO=build/m22-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m22-release/virtio-blk-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit, the M22 banner, the 71-call ABI,
`lockdown: level=integrity transitions=1 denials=0 boot=integrity`, the
module-load denial message, the absence of `kmod: loaded "m12sample"`,
`audit: persist path=/mnt/audit.log boot=1 records=`, a fresh-KFS
`persistent counter=1`, and no failed-test marker. Observed:

```text
[INFO] audit: capacity=32 sequence=4 overwrites=0
[INFO] lockdown: level=integrity transitions=1 denials=0 boot=integrity
[WARN] kmod: sample module load failed: lockdown denies module loading
[INFO] audit: persist path=/mnt/audit.log boot=1 records=5 syncs=1 errors=0 dropped=0 last=5 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M22 boot complete; ... boot lockdown parameters and persistent audit log active; log rotation and streaming active; ... idling
```

The five records are BOOT, the initial LOCKDOWN_SET, the upward LOCKDOWN_SET,
LOCKDOWN_BOOT, and MODULE_DENIED; the denied module never reaches the loader.
Evidence: [`m22-lockdown.log`](../evidence/stage1/m22-lockdown.log), 19,922 bytes,
SHA-256
`9d0c65ed404573bd03456bc325b0b435a6e3750c1d1385fd1785c9a4a6fd35ed`; the
generated config
[`m22-limine-lockdown.conf`](../evidence/stage1/m22-limine-lockdown.conf), 1,157
bytes, SHA-256
`01158169d45bd5f7082d0aec699beda9d1138d7cb9737e4b78938383908688af`; and the
lockdown ISO SHA-256
`3b059ddc66b05165dc9053b63ad6d88004c78b7a29c90d2814a4d920fda2ee66`. The
extracted normal ISO configuration is `cmdline: m4` (1,138 bytes, SHA-256
`a76393d3086777b33120821073d481ae0c65077246188cc35aa2aeb84a7da7f0`); the
lockdown extraction is `cmdline: m4 lockdown=integrity`. The parsed 280-byte
audit file (types 1/20/20/23/31) is in
[`m22-audit-image.txt`](../evidence/stage1/m22-audit-image.txt).

## M23 boot-lockdown gate

The dedicated gate uses the same frozen release ELF and a generated alternate
Limine configuration; the repository `limine.conf` remains `cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > /tmp/opencode/m23-limine-lockdown.conf
BUILD_DIR=build/m23-release \
    LIMINE_CONF=/tmp/opencode/m23-limine-lockdown.conf \
    tools/make-iso.sh build/m23-release/kernel.elf \
    build/m23-release/kernel-lockdown.iso
rm -f build/m23-release/virtio-blk-lockdown.img
BUILD_DIR=build/m23-release ISO=build/m23-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m23-release/virtio-blk-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit, the M23 banner, the 71-call ABI, the
stack-canary marker, `lockdown: level=integrity transitions=1 denials=0
boot=integrity`, the module-load denial message, the absence of
`kmod: loaded "m12sample"`, `audit: persist path=/mnt/audit.log boot=1
records=`, a fresh-KFS `persistent counter=1`, and no failed-test marker.
Observed:

```text
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] audit: capacity=32 sequence=4 overwrites=0
[INFO] lockdown: level=integrity transitions=1 denials=0 boot=integrity
[WARN] kmod: sample module load failed: lockdown denies module loading
[INFO] audit: persist path=/mnt/audit.log boot=1 records=5 syncs=1 errors=0 dropped=0 last=5 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M23 boot complete; ... boot lockdown parameters and persistent audit log active; log rotation and streaming active; compiler stack canaries active; ... idling
```

The five records are BOOT, the initial LOCKDOWN_SET, the upward LOCKDOWN_SET,
LOCKDOWN_BOOT, and MODULE_DENIED; the denied module never reaches the loader.
Evidence: [`m23-lockdown.log`](../evidence/stage1/m23-lockdown.log), 20,022 bytes,
SHA-256
`4bcb778c5e6e1d325428a0f75d7acbd17078930f3733ffa09df25af80dc15729`; the
generated config
[`m23-limine-lockdown.conf`](../evidence/stage1/m23-limine-lockdown.conf), 1,143
bytes, SHA-256
`91e34db7b92c7c3d27b4115d12059df1730fe0bc0114b5eeb5db70299184c5a0`; and the
lockdown ISO SHA-256
`dcef6e6cbb7ef3a348f937006c35dbbf539d00579d3ae5c7fe36444f8aa40a7c`. The
extracted normal ISO configuration is `cmdline: m4` (1,124 bytes, SHA-256
`e18033881831be9ecb68bcbd54cc60ed91039a1cea47df458f0d16c35f2ed084`); the
lockdown extraction is `cmdline: m4 lockdown=integrity`. The parsed 280-byte
audit file (types 1/20/20/23/31) is in
[`m23-audit-image.txt`](../evidence/stage1/m23-audit-image.txt).

## M24 boot-lockdown gate

The dedicated gate uses the same frozen release ELF and a generated alternate
Limine configuration; the repository `limine.conf` remains `cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > /tmp/opencode/m24-limine-lockdown.conf
BUILD_DIR=build/m24-release \
    LIMINE_CONF=/tmp/opencode/m24-limine-lockdown.conf \
    tools/make-iso.sh build/m24-release/kernel.elf \
    build/m24-release/kernel-lockdown.iso
rm -f build/m24-release/virtio-blk-lockdown.img
BUILD_DIR=build/m24-release ISO=build/m24-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m24-release/virtio-blk-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit, the M24 banner, the 71-call ABI, both TLS
stack lines, `lockdown: level=integrity transitions=1 denials=0
boot=integrity`, the module-load denial message, the absence of
`kmod: loaded "m12sample"`, `audit: persist path=/mnt/audit.log boot=1
records=`, a fresh-KFS `persistent counter=1`, and no failed-test marker.
Observed:

```text
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] audit: capacity=32 sequence=4 overwrites=0
[INFO] lockdown: level=integrity transitions=1 denials=0 boot=integrity
[WARN] kmod: sample module load failed: lockdown denies module loading
[INFO] audit: persist path=/mnt/audit.log boot=1 records=5 syncs=1 errors=0 dropped=0 last=5 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M24 boot complete; ... TLS stack canaries with per-CPU/per-thread guards and userland instrumentation active; ... idling
```

The five records are BOOT, the initial LOCKDOWN_SET, the upward LOCKDOWN_SET,
LOCKDOWN_BOOT, and MODULE_DENIED; the denied module never reaches the loader.
Evidence: [`m24-lockdown.log`](../evidence/stage1/m24-lockdown.log), 20,210 bytes,
SHA-256
`dfbc63d55b764d53c6c910930333bd3400069656fdeb56055ac3e391fd657be5`; the
generated config
[`m24-limine-lockdown.conf`](../evidence/stage1/m24-limine-lockdown.conf), 1,143
bytes, SHA-256
`91e34db7b92c7c3d27b4115d12059df1730fe0bc0114b5eeb5db70299184c5a0`; and the
lockdown ISO SHA-256
`475f7af3172d47974b727244c6232d66e59fbbd286afc98679e987be1e6f93a9`. The
lockdown image is byte-identical to M23 because this gate never loads the
module. The parsed 280-byte audit file (types 1/20/20/23/31, denial status −1)
is in [`m24-audit-image.txt`](../evidence/stage1/m24-audit-image.txt).

## M25 boot-lockdown gate

The dedicated gate uses the same frozen release ELF and a generated alternate
Limine configuration; the repository `limine.conf` remains `cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > /tmp/opencode/m25-limine-lockdown.conf
BUILD_DIR=build/m25-release \
    LIMINE_CONF=/tmp/opencode/m25-limine-lockdown.conf \
    tools/make-iso.sh build/m25-release/kernel.elf \
    build/m25-release/kernel-lockdown.iso
rm -f build/m25-release/virtio-blk-lockdown.img
BUILD_DIR=build/m25-release ISO=build/m25-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m25-release/virtio-blk-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit, the M25 banner, the 71-call ABI, both TLS
stack lines, the signature policy line,
`lockdown: level=integrity transitions=1 denials=0 boot=integrity`, the
module-load denial message, the absence of `kmod: loaded "m12sample"`,
`audit: persist path=/mnt/audit.log boot=1 records=`, a fresh-KFS
`persistent counter=1`, and no failed-test marker. Observed:

```text
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] audit: capacity=32 sequence=4 overwrites=0
[INFO] lockdown: level=integrity transitions=1 denials=0 boot=integrity
[WARN] kmod: sample module load failed: lockdown denies module loading
[INFO] audit: persist path=/mnt/audit.log boot=1 records=5 syncs=1 errors=0 dropped=0 last=5 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M25 boot complete; ... RSA-2048/SHA-256 module signatures enforced; ... idling
```

The five records are BOOT, the initial LOCKDOWN_SET, the upward LOCKDOWN_SET,
LOCKDOWN_BOOT, and MODULE_DENIED; the denied module never reaches the signature
verifier. Evidence: [`m25-lockdown.log`](../evidence/stage1/m25-lockdown.log),
20,334 bytes, SHA-256
`373c2d89f909ef2ad3d57c89eac191bc85882022027d742d4f2e567866a9e051`; the
generated config
[`m25-limine-lockdown.conf`](../evidence/stage1/m25-limine-lockdown.conf), 1,143
bytes, SHA-256
`91e34db7b92c7c3d27b4115d12059df1730fe0bc0114b5eeb5db70299184c5a0`; and the
lockdown ISO SHA-256
`5866e1c7e8d5b8de162c6051203e0e9bbea77e8f7f520836e89ab39bce34d174`. The
lockdown virtio-blk image is 16,777,216 bytes, SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.

## M26 boot-lockdown gate

The dedicated gate uses the same frozen release ELF and a generated alternate
Limine configuration; the repository `limine.conf` remains `cmdline: m4` with
exactly sixteen `module_path` entries.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > /tmp/opencode/m26-limine-lockdown.conf
BUILD_DIR=build/m26-release \
    LIMINE_CONF=/tmp/opencode/m26-limine-lockdown.conf \
    tools/make-iso.sh build/m26-release/kernel.elf \
    build/m26-release/kernel-lockdown.iso
rm -f build/m26-release/virtio-blk-lockdown.img \
      build/m26-release/kfs-lockdown.img
BUILD_DIR=build/m26-release ISO=build/m26-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m26-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m26-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit, the M26 banner, the relocated-PIE boot
line, the 71-call ABI, both TLS stack lines, the signature policy line,
`lockdown: level=integrity transitions=1 denials=0 boot=integrity`, the
module-load denial message, the absence of `kmod: loaded "m12sample"`,
`audit: persist path=/mnt/audit.log boot=1 records=`, a fresh-KFS
`persistent counter=1`, and no failed-test marker. Observed:

```text
[INFO] kernel: M26 build m26-dev (2026-11-10T15:22:04Z)
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffd3f21000
[INFO] audit: capacity=32 sequence=4 overwrites=0
[INFO] lockdown: level=integrity transitions=1 denials=0 boot=integrity
[WARN] kmod: sample module load failed: lockdown denies module loading
[INFO] audit: persist path=/mnt/audit.log boot=1 records=5 syncs=1 errors=0 dropped=0 last=5 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M26 boot complete; KASLR-relocated PIE kernel active; ... RSA-2048/SHA-256 module signatures enforced; ... idling
```

The five records are BOOT, the initial LOCKDOWN_SET, the upward LOCKDOWN_SET,
LOCKDOWN_BOOT, and MODULE_DENIED; the denied module never reaches the signature
verifier. Evidence: [`m26-lockdown.log`](../evidence/stage1/m26-lockdown.log),
20,486 bytes, SHA-256
`52b101c208dd554fa41ccc212c4d92ccbd0efa5ecc0b7060d64a5a4c503f3e0e`; the
generated config
[`m26-limine-lockdown.conf`](../evidence/stage1/m26-limine-lockdown.conf), 1,124
bytes, SHA-256
`fa08aba4f7fe0839feefca15f1628cfd4f613bdc12a2132b9f5447cba6b7e626`; and the
lockdown ISO SHA-256
`cbcd4a10a8a102a4d2d4d9a72221abd68b2e01cbeb1dbefd4f39cb2f809f0435`
(17,561,600 bytes). The lockdown virtio-blk image is 16,777,216 bytes,
SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.
The generated config differs from `limine.conf` only by
`lockdown=integrity` and retains `kaslr: yes`.

## M27 boot-lockdown gate

The dedicated gate uses the same frozen release ELF and a generated alternate
Limine configuration; the repository `limine.conf` remains `cmdline: m4` with
exactly sixteen `module_path` entries.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > /tmp/opencode/m27-limine-lockdown.conf
BUILD_DIR=build/m27-release \
    LIMINE_CONF=/tmp/opencode/m27-limine-lockdown.conf \
    tools/make-iso.sh build/m27-release/kernel.elf \
    build/m27-release/kernel-lockdown.iso
rm -f build/m27-release/virtio-blk-lockdown.img \
      build/m27-release/kfs-lockdown.img
BUILD_DIR=build/m27-release ISO=build/m27-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m27-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m27-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit, the M27 banner, the KPTI line, the
relocated-PIE boot line, the 71-call ABI, both TLS stack lines, the signature
policy line,
`lockdown: level=integrity transitions=1 denials=0 boot=integrity`, the
module-load denial message, the absence of `kmod: loaded "m12sample"`,
`audit: persist path=/mnt/audit.log boot=1 records=`, a fresh-KFS
`persistent counter=1`, and no failed-test marker. Observed:

```text
[INFO] kernel: M27 build m27-dev (2026-11-11T11:34:15Z)
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xffffffffd9fb3000,0xffffffffd9fb4000) idt=0xffffffffda01c000
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffd9fb2000
[INFO] audit: capacity=32 sequence=4 overwrites=0
[INFO] lockdown: level=integrity transitions=1 denials=0 boot=integrity
[WARN] kmod: sample module load failed: lockdown denies module loading
[INFO] audit: persist path=/mnt/audit.log boot=1 records=5 syncs=1 errors=0 dropped=0 last=5 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M27 boot complete; KASLR-relocated PIE kernel active; kernel page-table isolation active; ... RSA-2048/SHA-256 module signatures enforced; ... idling
```

The five records are BOOT, the initial LOCKDOWN_SET, the upward LOCKDOWN_SET,
LOCKDOWN_BOOT, and MODULE_DENIED; the denied module never reaches the signature
verifier. Evidence: [`m27-lockdown.log`](../evidence/stage1/m27-lockdown.log),
20,488 bytes, SHA-256
`25eab626aa668ee1037d9d582fa7debe6341ac18eef8beee14156793e607bef9`; the
generated config
[`m27-limine-lockdown.conf`](../evidence/stage1/m27-limine-lockdown.conf), 1,122
bytes, SHA-256
`52d8ecf392020df7032f8d06630e5c69e14556509f7f41cf62c611219ec213ac`; and the
lockdown ISO SHA-256
`cf2ac478b4a43079c7ac63ec51db24657ec16c1da43ec50848d662a715e966de`
(17,577,984 bytes). The lockdown virtio-blk image is 16,777,216 bytes,
SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.
The generated config differs from `limine.conf` only by
`lockdown=integrity` and retains `kaslr: yes`.

## M28 boot-lockdown gate

The M28 lockdown gate uses a generated alternate Limine configuration that
changes only the command line to `lockdown=integrity`; `kaslr: yes` and all
sixteen module paths remain. The repository `limine.conf` stays at
`cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > /tmp/opencode/m28-limine-lockdown.conf
BUILD_DIR=build/m28-release \
    LIMINE_CONF=/tmp/opencode/m28-limine-lockdown.conf \
    tools/make-iso.sh build/m28-release/kernel.elf \
    build/m28-release/kernel-lockdown.iso
rm -f build/m28-release/virtio-blk-lockdown.img \
      build/m28-release/kfs-lockdown.img
BUILD_DIR=build/m28-release ISO=build/m28-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m28-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m28-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit (124), the M28 banner, the KPTI line, the
boot-time `pcid:` line, the relocated-PIE boot line, the 71-call ABI, both TLS
stack lines, the signature policy line, the applied `lockdown=integrity` level,
the `lockdown denies module loading` denial, and the absence of
`kmod: loaded "m12sample"`. The recorded run boots at
`0xffffffff91ac9000`, persists five records at audit boot 1, and reports
`lockdown: level=integrity transitions=1 denials=0 boot=integrity`. The
generated ISO is 17,594,368 bytes, SHA-256
`79242867a11ee9cb307630e18f79d977ba104f8246bdcc5138fd90cbe231a19f`.
Evidence: [`m28-lockdown.log`](../evidence/stage1/m28-lockdown.log), 20,777
bytes, SHA-256
`54719803fea1a6c458018388af5c8a328fb7f5d0f51fe858104f37f590ab8ef4`;
[`m28-limine-lockdown.conf`](../evidence/stage1/m28-limine-lockdown.conf),
SHA-256
`0cd8a3d83daee805e451456b70686c3fd44caf734ecdf425fa65d348a40d3b25`.

## M29 boot-lockdown gate

The M29 lockdown gate uses a generated alternate Limine configuration that
changes only the command line to `lockdown=integrity`; `kaslr: yes` and all
sixteen module paths remain. The repository `limine.conf` stays at
`cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > docs/evidence/stage1/m29-limine-lockdown.conf
BUILD_DIR=build/m29-release \
    LIMINE_CONF=docs/evidence/stage1/m29-limine-lockdown.conf \
    tools/make-iso.sh build/m29-release/kernel.elf \
    build/m29-release/kernel-lockdown.iso
rm -f build/m29-release/virtio-blk-lockdown.img \
      build/m29-release/kfs-lockdown.img
BUILD_DIR=build/m29-release ISO=build/m29-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m29-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m29-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit (124), the M29 banner, the KPTI line, the
boot-time `cet: ss=` fallback line, the relocated-PIE boot line, the 71-call
ABI, both TLS stack lines, the signature policy line, the applied
`lockdown=integrity` level, the `lockdown denies module loading` denial, and
the absence of `kmod: loaded "m12sample"`. The recorded run boots at
`0xffffffffa75f4000`, persists five records at audit boot 1, and reports
`lockdown: level=integrity transitions=1 denials=0 boot=integrity` plus
`cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no`. The generated ISO
is 17,639,424 bytes, SHA-256
`7bf5fceb2f6356487c05a07ad87c398c4deaaa1f067ed3d948139a555f410e5d`.
Evidence: [`m29-lockdown.log`](../evidence/stage1/m29-lockdown.log), 20,900
bytes, SHA-256
`f8c6712f0a848eb88a819263dc98d1a8c5f02efd37f5a5c51dd8059de1e1ac62`;
[`m29-limine-lockdown.conf`](../evidence/stage1/m29-limine-lockdown.conf), 1,122
bytes, SHA-256
`0cd8a3d83daee805e451456b70686c3fd44caf734ecdf425fa65d348a40d3b25`.

## M30 boot-lockdown gate

The M30 lockdown gate uses a generated alternate Limine configuration that
changes only the command line to `lockdown=integrity`; `kaslr: yes` and all
sixteen module paths remain. The repository `limine.conf` stays at
`cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > docs/evidence/stage1/m30-limine-lockdown.conf
BUILD_DIR=build/m30-release \
    LIMINE_CONF=docs/evidence/stage1/m30-limine-lockdown.conf \
    tools/make-iso.sh build/m30-release/kernel.elf \
    build/m30-release/kernel-lockdown.iso
rm -f build/m30-release/virtio-blk-lockdown.img \
      build/m30-release/kfs-lockdown.img
BUILD_DIR=build/m30-release ISO=build/m30-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m30-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m30-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit (124), the M30 banner, the KPTI line, the
boot-time `cet: ss=` fallback line, the relocated-PIE boot line, the 71-call
ABI, both TLS stack lines, the rotation report, the signature policy line, the
applied `lockdown=integrity` level, the `lockdown denies module loading`
denial, and the absence of `kmod: loaded "m12sample"`. The recorded run boots
at `0xffffffffcd155000`, persists five records at audit boot 1, reports
`stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`, and
reports `lockdown: level=integrity transitions=1 denials=0 boot=integrity`
plus `cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no`. The generated
ISO is 17,666,048 bytes, SHA-256
`f48bc1604c9e0346a0efd89368f491f5616c68df5048b71f258905c96ac59ebf`.
Evidence: [`m30-lockdown.log`](../evidence/stage1/m30-lockdown.log), 21,280
bytes, SHA-256
`fa6fecaf2c6e814d31e2d816fcdcd9f4e6e43e56a9c5f85de075f0ad0a4e7984`;
[`m30-limine-lockdown.conf`](../evidence/stage1/m30-limine-lockdown.conf), 1,122
bytes, SHA-256
`0cd8a3d83daee805e451456b70686c3fd44caf734ecdf425fa65d348a40d3b25`.

## M31 boot-lockdown gate

The M31 lockdown gate uses a generated alternate Limine configuration that
changes only the command line to `lockdown=integrity`; `kaslr: yes` and all
sixteen module paths remain. The repository `limine.conf` stays at
`cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > build/m31-final-release/m31-limine-lockdown.conf
BUILD_DIR=build/m31-final-release \
    LIMINE_CONF=build/m31-final-release/m31-limine-lockdown.conf \
    tools/make-iso.sh build/m31-final-release/kernel.elf \
    build/m31-final-release/kernel-lockdown.iso
rm -f build/m31-final-release/virtio-blk-lockdown.img \
      build/m31-final-release/kfs-lockdown.img
BUILD_DIR=build/m31-final-release ISO=build/m31-final-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m31-final-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m31-final-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit (124), the M31 banner, the KPTI line, the
boot-time `cet: ss=` fallback line, the relocated-PIE boot line, the 71-call
ABI, both TLS stack lines, the rotation report, the boot-anchor keyring line,
the signature policy line, the applied `lockdown=integrity` level, the
`lockdown denies module loading` denial, and the absence of
`kmod: loaded "m12sample"`. The recorded run boots at
`0xffffffffed465000`, prints
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0`, persists five records at audit boot
1, reports `stack: canary rotations=2034 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=0 irq_exit=0 initial=1 test=0 failures=0`, and
reports `lockdown: level=integrity transitions=1 denials=0 boot=integrity`
plus `cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no`. The generated
ISO is 17,702,912 bytes, SHA-256
`09606a04f72affe99ddcabf76d25f4e35ec11b59c5627a182880e6ff88e8223a`.
Evidence: [`m31-lockdown.log`](../evidence/stage1/m31-lockdown.log), 21,566
bytes, SHA-256
`cb74bc114ab5d1719721e7a333edbff9ac0653f95c952b77a32ad7b737bb0eaa`;
[`m31-limine-lockdown.conf`](../evidence/stage1/m31-limine-lockdown.conf), 1,122
bytes, SHA-256
`0cd8a3d83daee805e451456b70686c3fd44caf734ecdf425fa65d348a40d3b25`.

## M32 boot-lockdown gate

The M32 lockdown gate uses a generated alternate Limine configuration that
changes only the command line to `lockdown=integrity`; the entry title and
descriptive header identify the gate, while every boot directive, including
`kaslr: yes` and all sixteen module paths, remains identical. The repository
`limine.conf` stays at `cmdline: m4`.

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > build/m32-final-release/m32-limine-lockdown.conf
BUILD_DIR=build/m32-final-release \
    LIMINE_CONF=build/m32-final-release/m32-limine-lockdown.conf \
    tools/make-iso.sh build/m32-final-release/kernel.elf \
    build/m32-final-release/kernel-lockdown.iso
rm -f build/m32-final-release/virtio-blk-lockdown.img \
      build/m32-final-release/kfs-lockdown.img
BUILD_DIR=build/m32-final-release ISO=build/m32-final-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m32-final-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m32-final-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The harness requires the idle exit (124), the M32 banner, the KPTI line, the
boot-time `cet: ss=` fallback line, the relocated-PIE boot line, the 71-call
ABI, both TLS stack lines, the rotation report, the boot-anchor keyring line,
the signature policy line, the speculation policy/control lines, the applied
`lockdown=integrity` level, the `lockdown denies module loading` denial, and
the absence of `kmod: loaded "m12sample"`. The recorded run boots at
`0xffffffffa7dcf000`, prints
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0`, persists five records at audit boot
1, reports `stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`, and
reports `lockdown: level=integrity transitions=1 denials=0 boot=integrity`
plus `cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no`. The generated
ISO is 17,723,392 bytes, SHA-256
`593f2158a12038938ab31ac1d13141650ddc9eb831aa5df523625563edd782ab`.
Evidence: [`m32-lockdown.log`](../evidence/stage1/m32-lockdown.log), 22,031
bytes, SHA-256
`fa025f54150376898c4817495265023e617f378537d5405d2689a72aa6bcff8f`;
[`m32-limine-lockdown.conf`](../evidence/stage1/m32-limine-lockdown.conf), 1,149
bytes, SHA-256
`66fc9f0b2d3d642e773ec2c716d8f23b030fcff066c9fa79170fb10e81761474`.
The lockdown virtio-blk and KFS images are ephemeral and are not retained.

## M7 release and persistence verification (retained)

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M7
release path initializes the block layer and VFS, mounts the initramfs root,
formats `ata1` if needed, runs fsck, mounts KFS at `/mnt`, increments and
fsyncs `/mnt/persist`, starts the scheduler, runs init as pid 1, and
idles. Two BIOS/TCG boots with `-smp 4` and the **same** KFS image are the
persistence test:

```bash
make SELFTEST=0 -j"$(nproc)" iso
rm -f build/release/kfs-bios-tcg.img
TIMEOUT=90 BUILD_DIR=build/release \
    tools/test-qemu.sh bios tcg release
TIMEOUT=90 BUILD_DIR=build/release \
    tools/test-qemu.sh bios tcg release
```

Boot 1 formats the image and prints:

```text
[INFO] block: devices=4
[INFO] kfs: formatted ata1 (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] vfs: ready=1 mounts=2 inodes=8 dentries=8 files=0 superblocks=2
[INFO] vfs: lookups=0 opens=1 reads=0 writes=1 syncs=2 mounts=2 umounts=0 denials=0
[INFO] user: pid=1 tid=9 exited status=0
[INFO] kernel: M7 boot complete; ring-3 init exited status=0; VFS/KFS active; SMP scheduler active on 4 CPUs, idling
```

Boot 2 reuses the same image, does not format it, and prints
`kfs: fsck errors=0 fixed=0 free_blocks=4050 free_inodes=254` followed by
`kfs: persistent counter=2`. Timeout is the expected outcome (exit 124); the
kernel is intentionally idling in its per-CPU idle threads with interrupts
enabled and the LAPIC timers running. The release build does not run the M7
ring-3 test program. Evidence:
[`m7-release-boot1.log`](../evidence/stage1/m7-release-boot1.log), SHA-256
`77f5bccae28681400b8d58f49d73dd44ae443e423d945b0ddbc1b5189ff6df05`, and
[`m7-release-boot2.log`](../evidence/stage1/m7-release-boot2.log), SHA-256
`10e68f0142a996178ddc893aa9468d2d11bea0af3d3b39cc4c0019807261b7f5`.
The final KFS image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`.

### M7 secondary superblock fallback

A supplementary boot of the same frozen release build used a copy of the
persisted image with primary superblock copy 0 zeroed and copy 1 left intact.
The mount fell back to copy 1, fsck was clean, and the counter advanced to 3:

```bash
cp build/release/kfs-bios-tcg.img build/release/kfs-superblock-fallback.img
dd if=/dev/zero of=build/release/kfs-superblock-fallback.img \
    bs=4096 count=1 conv=notrunc
BUILD_DIR=build/m7-fallback ISO=build/release/kernel.iso \
    KFS_IMAGE=build/release/kfs-superblock-fallback.img TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
```

The log reports `kfs: fsck errors=0 fixed=0 free_blocks=4050 free_inodes=254`
and `kfs: persistent counter=3`. Evidence:
[`m7-superblock-fallback.log`](../evidence/stage1/m7-superblock-fallback.log),
SHA-256
`a152ae45f51920131ea6ce857de324b4ee276f67f40cc1a071fd19b0017c41a1`. The
recorded image `build/release/kfs-bios-tcg.img` was not modified.

The earlier M6 release/idle run (`m6-release-idle.log`, build `10:44:26Z`,
two-module snapshot) remains byte-for-byte unchanged as historical evidence.

## M8 release and persistence verification (retained)

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M8
release path initializes PCI, DMA, the block layer, the four drivers, and the
VFS; mounts the initramfs root; formats `vda` if needed; runs fsck; mounts KFS
at `/mnt`; increments and fsyncs `/mnt/persist`; starts the scheduler; runs init
as pid 1; and idles. If virtio-blk is absent, it falls back to `ata1`. Two
BIOS/TCG boots with `-smp 4` and the **same** virtio-blk image are the
persistence test:

```bash
make -j4 BUILD_DIR=build/m8-release SELFTEST=0 all iso
rm -f build/m8-release/virtio-blk-bios-tcg.img \
      build/m8-release/kfs-bios-tcg.img
BUILD_DIR=build/m8-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m8-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

Boot 1 formats the image and prints:

```text
[INFO] pci: devices=9 ecam=1 drivers=4
[INFO] driver: registered=4 bound=4
[INFO] display: devices=1
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] vfs: ready=1 mounts=2 inodes=8 dentries=8 files=0 superblocks=2
[INFO] vfs: lookups=0 opens=1 reads=0 writes=1 syncs=2 mounts=2 umounts=0 denials=0
[INFO] user: pid=1 tid=9 exited status=0
[INFO] kernel: M8 boot complete; ring-3 init exited status=0; VFS/KFS active; PCI/drivers active; SMP scheduler active on 4 CPUs, idling
```

Boot 2 reuses the same image, does not format it, and prints
`kfs: fsck errors=0 fixed=0 free_blocks=4050 free_inodes=254` followed by
`kfs: persistent counter=2`. Timeout is the expected outcome (exit 124); the
kernel is intentionally idling in its per-CPU idle threads with interrupts
enabled and the LAPIC timers running. The release build runs none of the
in-kernel self-tests. Evidence:
[`m8-release-boot1.log`](../evidence/stage1/m8-release-boot1.log), SHA-256
`8fe364748c6c76cb71360b65c76dedc70b69e6cb19c0d35810ba797393d8b526`, and
[`m8-release-boot2.log`](../evidence/stage1/m8-release-boot2.log), SHA-256
`5a99edd3f7ee3718f61f6f3191fbf6b4ad47bd052fc7c07a6e35a34aa3cc1032`.
The final virtio-blk image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`.

## M9 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M9
release build is `m9-dev (2026-10-30T09:46:52Z)`; it initializes PCI through
`driver_init()`, prints the bridge/resource report, mounts KFS on virtio-blk
`vda`, and reaches the M9 idle banner.

```bash
make -j4 BUILD_DIR=build/m9-release SELFTEST=0 all iso
rm -f build/m9-release/virtio-blk-bios-tcg.img \
      build/m9-release/kfs-bios-tcg.img
BUILD_DIR=build/m9-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m9-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M9 idle banner. Boot 1 must print:

```text
[INFO] pci: devices=12 ecam=1 drivers=4 buses=2 bridges=1
[INFO] pci: resources mmio=[0xc0000000-0xcfffffff] io=[0x1000-0xefff] buses=2 bridges=1
[INFO] pci: bridge [4] 00:04.0 secondary=1 subordinate=1 io=[0xc000-0xcfff] mem=[0xfe800000-0xfe8fffff] pref=[0xfe000000-0xfe0fffff]
[INFO] kfs: persistent storage device=vda
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] kernel: M9 boot complete; ring-3 init exited status=0; VFS/KFS active; PCI/drivers active; SMP scheduler active on 4 CPUs, idling
```

Boot 2 reuses `build/m9-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same idle
banner. Both boots report a clean fsck. The firmware bridge windows at
`0xfe800000`/`0xfe000000` already cover both children, so they are preserved;
the self-test path rebuilds windows from the root pools. Evidence:
[`m9-release-boot1.log`](../evidence/stage1/m9-release-boot1.log), SHA-256
`fd71b96f79c5a861957a83b9448509dbac5646c326e2f33a24c5020a698ead91`, and
[`m9-release-boot2.log`](../evidence/stage1/m9-release-boot2.log), SHA-256
`9ed64dab715e42466e484bd18e4246800d8a21731fd912487cd7dd6dafcc22df`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`.

## M10 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M10
release build is `m10-dev (2026-10-31T16:47:39Z)`; it initializes PCI through
`driver_init()`, enables the IOMMU, reports both bridges and the hotplug/AER
capabilities, mounts KFS on virtio-blk `vda`, and reaches the M10 idle banner.

```bash
make -j4 BUILD_DIR=build/m10-release SELFTEST=0 all iso
rm -f build/m10-release/virtio-blk-bios-tcg.img \
      build/m10-release/kfs-bios-tcg.img
BUILD_DIR=build/m10-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m10-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M10 idle banner. Boot 1 must print:

```text
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] pci: resources mmio=[0xc0000000-0xcfffffff] io=[0x1000-0xefff] buses=3 bridges=2
[INFO] pci: bridge [4] 00:04.0 secondary=1 subordinate=1 io=[0xd000-0xdfff] mem=[0xfe800000-0xfe8fffff] pref=[0xfe200000-0xfe2fffff]
[INFO] pci: bridge [9] 00:07.0 secondary=2 subordinate=2 io=[0xc000-0xcfff] mem=[0xfe600000-0xfe6fffff] pref=[0x0-0x0]
[INFO] iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0
[INFO] m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50
[INFO] m10: aer device 00:07.0 cap=0x100 severity=0x462030
[INFO] m10: aer device 00:08.0 cap=0x100 severity=0x462030
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] kernel: M10 boot complete; ring-3 init exited status=0; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; SMP scheduler active on 4 CPUs, idling
```

Boot 2 reuses `build/m10-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same idle
banner. Both boots report a clean fsck. The firmware bridge windows at
`0xfe800000`/`0xfe200000` (`br0`) and `0xfe600000` (`rp0`) already cover their
children, so they are preserved; the self-test path rebuilds windows from the
root pools. Evidence:
[`m10-release-boot1.log`](../evidence/stage1/m10-release-boot1.log), SHA-256
`e7917b3dc36c56f2ce1d422860cb0b4470cd3baf45dcb83b5f63864dca68f5b8`, and
[`m10-release-boot2.log`](../evidence/stage1/m10-release-boot2.log), SHA-256
`2f532629987e5b8cec13e219a7c88f4063f15c98033f741490fefb188f179974`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`.

## M11 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M11
release build is `m11-dev (2026-11-01T09:55:15Z)`; it initializes PCI through
`driver_init()`, enables the IOMMU, registers the e1000 driver in `net_init()`,
reports four network interfaces and two routes, mounts KFS on virtio-blk `vda`,
and reaches the M11 idle banner.

```bash
make -j4 BUILD_DIR=build/m11-release SELFTEST=0 all iso
rm -f build/m11-release/virtio-blk-bios-tcg.img \
      build/m11-release/kfs-bios-tcg.img
BUILD_DIR=build/m11-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m11-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M11 idle banner. Boot 1 must print:

```text
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] pci: resources mmio=[0xc0000000-0xcfffffff] io=[0x1000-0xefff] buses=3 bridges=2
[INFO] pci: bridge [4] 00:04.0 secondary=1 subordinate=1 io=[0xd000-0xdfff] mem=[0xfe800000-0xfe8fffff] pref=[0xfe200000-0xfe2fffff]
[INFO] pci: bridge [9] 00:07.0 secondary=2 subordinate=2 io=[0xc000-0xcfff] mem=[0xfe600000-0xfe6fffff] pref=[0x0-0x0]
[INFO] virtio-net: net0 mac=52:54:00:12:34:56 io=0xe0c0 irq=82
[INFO] e1000: eth1 mac=52:54:00:12:34:57 mmio=0xfe840000 rx=16 tx=16
[INFO] e1000: eth2 mac=52:54:00:12:34:58 mmio=0xfe640000 rx=16 tx=16
[INFO] net: stack ready interfaces=4 routes=2 default=eth0
[INFO] net: stats rx=0 tx=0 malformed=0 arp=0/0 ipv4=0/0 ipv6=0/0 udp=0/0 tcp=0/0 sockets=0/0
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] kernel: M11 boot complete; ring-3 init exited status=0; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; SMP scheduler active on 4 CPUs, idling
```

Boot 2 reuses `build/m11-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same idle
banner. Both boots report a clean fsck. The firmware bridge windows at
`0xfe800000`/`0xfe200000` (`br0`) and `0xfe600000` (`rp0`) already cover their
children, so they are preserved; the self-test path rebuilds windows from the
root pools. Because e1000 registration is deferred to `net_init()`, the PCI
device report lists the three Intel NICs as `driver=none`; they appear as
`eth1`/`eth2` after `net_init()` calls `pci_bind_all()`. Evidence:
[`m11-release-boot1.log`](../evidence/stage1/m11-release-boot1.log), SHA-256
`fead66f0ea24717e4e5d860aa1fbcbb1a21f0af2cef6bbc43b36d4ff0f1e172d`, and
[`m11-release-boot2.log`](../evidence/stage1/m11-release-boot2.log), SHA-256
`06b70ba765ff9a530370a300a856fb4f4d678fb7c8a5b37931cf37cf95584481`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`.

## M12 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M12
release build is `m12-dev (2026-11-01T16:47:21Z)`; it initializes PCI through
`driver_init()`, enables the IOMMU, registers the e1000 driver in `net_init()`,
reports four network interfaces and two routes, loads `/boot/m12sample.elf`
through the ET_REL loader, mounts KFS on virtio-blk `vda`, and reaches the M12
idle banner.

```bash
make -j4 BUILD_DIR=build/m12-release SELFTEST=0 all iso
rm -f build/m12-release/virtio-blk-bios-tcg.img \
      build/m12-release/kfs-bios-tcg.img
BUILD_DIR=build/m12-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m12-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M12 idle banner. Boot 1 must print:

```text
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] pci: resources mmio=[0xc0000000-0xcfffffff] io=[0x1000-0xefff] buses=3 bridges=2
[INFO] pci: bridge [4] 00:04.0 secondary=1 subordinate=1 io=[0xd000-0xdfff] mem=[0xfe800000-0xfe8fffff] pref=[0xfe200000-0xfe2fffff]
[INFO] pci: bridge [9] 00:07.0 secondary=2 subordinate=2 io=[0xc000-0xcfff] mem=[0xfe600000-0xfe6fffff] pref=[0x0-0x0]
[INFO] virtio-net: net0 mac=52:54:00:12:34:56 io=0xe0c0 irq=82
[INFO] e1000: eth1 mac=52:54:00:12:34:57 mmio=0xfe840000 rx=16 tx=16
[INFO] e1000: eth2 mac=52:54:00:12:34:58 mmio=0xfe640000 rx=16 tx=16
[INFO] net: stack ready interfaces=4 routes=2 default=eth0
[INFO] kmod: loader ABI=1 export_version=1 exports=5 slots=8
[INFO] kmod: m12 sample init
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0 relocations=23 calls=0
[INFO] kmod: [0] name="m12sample" version="1.0" base=0xffffffffa0001000 pages=6 text=0xffffffffa0001000-0xffffffffa000116b data=0xffffffffa0003000-0xffffffffa0004018 refs=0 faults=0
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] kernel: M12 boot complete; ring-3 init exited status=0; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; SMP scheduler active on 4 CPUs, idling
```

Boot 2 reuses `build/m12-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same module
load and idle banner. Both boots report a clean fsck. The module is loaded
after networking and before `vfs_boot_init()`; the loader report is followed by
the sample's only init-side output, `kmod: m12 sample init`. Because the sample
stays loaded in the release path, `active=1/8 loads=1 unloads=0` and the exit
callback is not invoked. Evidence:
[`m12-release-boot1.log`](../evidence/stage1/m12-release-boot1.log), SHA-256
`cd52ca82d8d272458a1bbc89ccde33c4c2f8e4c8edd6e47f9b462562292cf09f`, and
[`m12-release-boot2.log`](../evidence/stage1/m12-release-boot2.log), SHA-256
`7154b216dd78b2289a9228e98602526d6ef4b68594f9da497658ba30967b9896`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`.

## M13 release and persistence verification (retained)

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M13
release build is `m13-dev (2026-11-03T10:22:58Z)`; it creates the six initial
namespaces and IPC layer, initializes PCI through `driver_init()`, enables the
IOMMU, registers the e1000 driver in `net_init()`, reports four network
interfaces and two routes, loads `/boot/m12sample.elf` through the ET_REL
loader, mounts KFS on virtio-blk `vda`, and reaches the M13 idle banner.

```bash
make -j4 BUILD_DIR=build/release SELFTEST=0 all iso
rm -f build/release/virtio-blk-bios-tcg.img \
      build/release/kfs-bios-tcg.img
BUILD_DIR=build/release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M13 idle banner. Boot 1 must print:

```text
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] kernel: M13 boot complete; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; SMP scheduler active on 4 CPUs, idling
```

Boot 2 reuses `build/release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same
namespace/IPC lines, module load, and idle banner. Both boots report a clean
fsck and an eleven-module snapshot. Evidence:
[`m13-release-boot1.log`](../evidence/stage1/m13-release-boot1.log), SHA-256
`3346e6463f8b2bce40c389bc0744fe9ba9e766709aad8241116d6b25cff0b7e9`, and
[`m13-release-boot2.log`](../evidence/stage1/m13-release-boot2.log), SHA-256
`c45e1fde18b62bafb01bf40325d3347c8abd99d65c197fa428d298c33862ce75`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`, unchanged
from M12 because the release path performs the same KFS counter transaction and
does not use the queue table.

## M14 release and persistence verification (retained)

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M14
release build is `m14-dev (2026-11-04T09:02:45Z)`; it initializes the EEVDF
scheduler, creates the six initial namespaces and IPC layer, initializes PCI
through `driver_init()`, enables the IOMMU, registers the e1000 driver in
`net_init()`, reports four network interfaces and two routes, loads
`/boot/m12sample.elf` through the ET_REL loader, mounts KFS on virtio-blk
`vda`, and reaches the M14 idle banner.

```bash
make -j4 BUILD_DIR=build/release SELFTEST=0 all iso
rm -f build/release/virtio-blk-bios-tcg.img \
      build/release/kfs-bios-tcg.img
BUILD_DIR=build/release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M14 idle banner. Boot 1 must print:

```text
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] kernel: M14 boot complete; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; EEVDF scheduler active on 4 CPUs, idling
```

Boot 2 reuses `build/release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same
namespace/IPC lines, EEVDF startup, module load, and idle banner. Both boots
report a clean fsck and a twelve-module snapshot. Evidence:
[`m14-release-boot1.log`](../evidence/stage1/m14-release-boot1.log), SHA-256
`dc98d5285d6b95f49c33fc6cd83f522927af197881fefd80aa0bafde8f538907`, and
[`m14-release-boot2.log`](../evidence/stage1/m14-release-boot2.log), SHA-256
`fea70985e2d8033b030452fef8645e987878d296e6e074248e7bf4e7704817f7`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`, unchanged
from M13 because the release path performs the same KFS counter transaction and
does not touch the scheduler state.

## M15 release and persistence verification (retained)

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M15
release build is `m15-dev (2026-11-04T17:01:46Z)`; it initializes the EEVDF
scheduler, creates the six initial namespaces and IPC layer, initializes the
tracing facility disabled, initializes PCI
through `driver_init()`, enables the IOMMU, registers the e1000 driver in
`net_init()`, reports four network interfaces and two routes, loads
`/boot/m12sample.elf` through the ET_REL loader, mounts KFS on virtio-blk
`vda`, and reaches the M15 idle banner.

```bash
make -j4 BUILD_DIR=build/release SELFTEST=0 all iso
rm -f build/release/virtio-blk-bios-tcg.img \
      build/release/kfs-bios-tcg.img
BUILD_DIR=build/release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M15 idle banner. Boot 1 must print:

```text
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2711903992
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M15 boot complete; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; EEVDF scheduler active on 4 CPUs; tracing ready, idling
```

Boot 2 reuses `build/release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same
namespace/IPC lines, EEVDF startup, trace report with only the boot marker,
module load, and idle banner. Both boots
report a clean fsck and a thirteen-module snapshot. Evidence:
[`m15-release-boot1.log`](../evidence/stage1/m15-release-boot1.log), SHA-256
`b98533fa08762aede001d1eb4bd24888357e49f5bd38039cacd9b50ebe628404`, and
[`m15-release-boot2.log`](../evidence/stage1/m15-release-boot2.log), SHA-256
`d17caa18dda764cf539d4898e3a9a41db15cbddb0bef1818b64f95be957bbe3f`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`, unchanged
from M14 because the release path performs the same KFS counter transaction and
tracing remains disabled by default, so it does not touch persistent storage.

## M16 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M16
release build is `m16-dev (2026-11-05T10:12:11Z)`; it initializes the EEVDF
scheduler, creates the six initial namespaces and IPC layer, initializes the
container core with an empty pool, initializes the tracing facility disabled,
initializes PCI
through `driver_init()`, enables the IOMMU, registers the e1000 driver in
`net_init()`, reports four network interfaces and two routes, loads
`/boot/m12sample.elf` through the ET_REL loader, mounts KFS on virtio-blk
`vda`, and reaches the M16 idle banner.

```bash
make -j4 BUILD_DIR=build/m16-release SELFTEST=0 all iso
rm -f build/m16-release/virtio-blk-bios-tcg.img \
      build/m16-release/kfs-bios-tcg.img
BUILD_DIR=build/m16-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m16-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M16 idle banner. Boot 1 must print:

```text
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2712043394
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M16 boot complete; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; EEVDF scheduler active on 4 CPUs; container core ready; tracing ready, idling
```

Boot 2 reuses `build/m16-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same
namespace/IPC/container lines, EEVDF startup, trace report with only the boot
marker, module load, and idle banner. Both boots
report a clean fsck and a fourteen-module snapshot. Evidence:
[`m16-release-boot1.log`](../evidence/stage1/m16-release-boot1.log), SHA-256
`ae489c86d9c197f3cb9643fd5e3d2e42243e980367302401a07d6b85c54d5d61`, and
[`m16-release-boot2.log`](../evidence/stage1/m16-release-boot2.log), SHA-256
`75654e284654f410627901d209e826532a5518099ecc8746e2dd7fbc5c355c51`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`, unchanged
from M14/M15 because the release path performs the same KFS counter transaction
and container/tracing state is not persisted, so it does not touch persistent
storage.

## M17 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M17
release build is `m17-dev (2026-11-06T06:53:14Z)`; it initializes the EEVDF
scheduler, creates the six initial namespaces and IPC layer, initializes the
container core with an empty pool and zero rootfs counters, initializes the
tracing facility disabled, initializes PCI
through `driver_init()`, enables the IOMMU, registers the e1000 driver in
`net_init()`, reports four network interfaces and two routes, loads
`/boot/m12sample.elf` through the ET_REL loader, mounts KFS on virtio-blk
`vda`, and reaches the M17 idle banner.

```bash
make -j4 BUILD_DIR=build/m17-release SELFTEST=0 all iso
rm -f build/m17-release/virtio-blk-bios-tcg.img \
      build/m17-release/kfs-bios-tcg.img
BUILD_DIR=build/m17-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m17-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M17 idle banner. Boot 1 must print:

```text
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0 rootfs=0/0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2711801991
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M17 boot complete; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; EEVDF scheduler active on 4 CPUs; container core ready; per-process chroot and container rootfs seeding active; tracing ready, idling
```

Boot 2 reuses `build/m17-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same
namespace/IPC/container lines, EEVDF startup, trace report with only the boot
marker, module load, and idle banner. Both boots
report a clean fsck and a fifteen-module snapshot. Evidence:
[`m17-release-boot1.log`](../evidence/stage1/m17-release-boot1.log), SHA-256
`bb72276b721e6e2ad6d9071ed79922788588f271e2a1c1f55e2eb587ea15f67e`, and
[`m17-release-boot2.log`](../evidence/stage1/m17-release-boot2.log), SHA-256
`828a0fc4fddec71cf0acedf063f12b7e56cf049cd12186147df05f79e5d630ed`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`, unchanged
from M14–M16 because the release path performs the same KFS counter transaction
and chroot/container-rootfs/tracing state is not persisted, so it does not touch
persistent storage.

## M18 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M18
release build is `m18-dev (2026-11-06T16:45:46Z)`; it initializes the EEVDF
scheduler, creates the six initial namespaces and IPC layer, initializes the
container core with an empty pool and zero rootfs counters, initializes the
tracing facility disabled, detects VMX/EPT and initializes the virtualization
subsystem, initializes PCI
through `driver_init()`, enables the IOMMU, registers the e1000 driver in
`net_init()`, reports four network interfaces and two routes, loads
`/boot/m12sample.elf` through the ET_REL loader, mounts KFS on virtio-blk
`vda`, and reaches the M18 idle banner. The release path is BIOS/TCG, so the
capability line reports VMX unsupported even though the virtualization
subsystem initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m19-release SELFTEST=0 all iso
rm -f build/m19-release/virtio-blk-bios-tcg.img \
      build/m19-release/kfs-bios-tcg.img
BUILD_DIR=build/m19-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m19-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M18 idle banner. Boot 1 must print:

```text
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0 rootfs=0/0
[INFO] vmx: unsupported cpuid=0 locked=0 vmxon=0 ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2711801991
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M18 boot complete; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; EEVDF scheduler active on 4 CPUs; container core ready; per-process chroot and container rootfs seeding active; VMX/EPT virtualization initialized; tracing ready, idling
```

Boot 2 reuses `build/m19-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same
namespace/IPC/container/VMX lines, EEVDF startup, trace report with only the
boot marker, module load, and idle banner. Both boots
report a clean fsck and a fifteen-module snapshot. Evidence:
[`m18-release-boot1.log`](../evidence/stage1/m18-release-boot1.log), SHA-256
`100d15f974b814fb20653c94d69748842cabae8c67fdf4ee361943064027d130`, and
[`m18-release-boot2.log`](../evidence/stage1/m18-release-boot2.log), SHA-256
`3b038118b0226718c51132298363427beb9b8437d9b124ffd3be15e93eddb3e4`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`, unchanged
from M12–M17 because the release path performs the same KFS counter transaction
and VMX/guest state is not persisted, so it does not touch persistent storage.

## M19 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M19
release build is `m19-dev (2026-11-07T06:24:40Z)`; it initializes the EEVDF
scheduler, creates the six initial namespaces and IPC layer, initializes the
container core with an empty pool and zero rootfs counters, initializes the
tracing facility disabled, detects VMX/EPT and initializes the virtualization
subsystem, initializes the audit ring and monotonic lockdown policy at `NONE`,
initializes live patching with zero registered sites, initializes PCI
through `driver_init()`, enables the IOMMU, registers the e1000 driver in
`net_init()`, reports four network interfaces and two routes, loads
`/boot/m12sample.elf` through the ET_REL loader, mounts KFS on virtio-blk
`vda`, and reaches the M19 idle banner. The release path is BIOS/TCG, so the
capability line reports VMX unsupported even though the virtualization
subsystem initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m19-release SELFTEST=0 all iso
rm -f build/m19-release/virtio-blk-bios-tcg.img \
      build/m19-release/kfs-bios-tcg.img
BUILD_DIR=build/m19-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m19-release TIMEOUT=120 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 120 seconds; status 124 is the
expected result after the M19 idle banner. Boot 1 must print:

```text
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xffffffff80001000-0xffffffff8004861c
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0 rootfs=0/0
[INFO] vmx: unsupported cpuid=0 locked=0 vmxon=0 ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2711801991
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M19 boot complete; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; EEVDF scheduler active on 4 CPUs; container core ready; per-process chroot and container rootfs seeding active; VMX/EPT virtualization initialized; audit/lockdown policy active; live patching ready; tracing ready, idling
```

Boot 2 reuses `build/m19-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same
namespace/IPC/container/VMX/audit/lockdown/livepatch lines, EEVDF startup,
trace report with only the boot marker, module load, and idle banner. Both
boots report a clean fsck and a fifteen-module snapshot. Evidence:
[`m19-release-boot1.log`](../evidence/stage1/m19-release-boot1.log), 19,696 bytes,
SHA-256
`4f21053c74357a389d782dfaae083f125befe6f1605296fb01e605f2485c1679`, and
[`m19-release-boot2.log`](../evidence/stage1/m19-release-boot2.log), 19,655 bytes,
SHA-256
`56fe2092f8c885983749c4182818e8ef583524b80ecfaa11d9bccfdc2c211992`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`, unchanged
from M12–M18 because the release path performs the same KFS counter transaction
and audit/lockdown/live-patch state is not persisted.

## M20 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M20
release build is `m20-dev (2026-11-07T08:25:28Z)`; it initializes the EEVDF
scheduler, creates the six initial namespaces and IPC layer, initializes the
container core with an empty pool and zero rootfs counters, initializes the
tracing facility disabled, detects VMX/EPT and initializes the virtualization
subsystem, initializes the audit ring and monotonic lockdown policy at `NONE`,
initializes live patching with zero registered sites, initializes PCI
through `driver_init()`, enables the IOMMU, registers the e1000 driver in
`net_init()`, reports four network interfaces and two routes, loads
`/boot/m12sample.elf` through the ET_REL loader, mounts KFS on virtio-blk
`vda`, and reaches the M20 idle banner. The release path is BIOS/TCG, so the
capability line reports VMX unsupported even though the virtualization
subsystem initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m20-release SELFTEST=0 all iso
rm -f build/m20-release/virtio-blk-bios-tcg.img \
      build/m20-release/kfs-bios-tcg.img
BUILD_DIR=build/m20-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m20-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M20 idle banner. Boot 1 must print:

```text
[INFO] module: copied=16 capacity=16 arena=423584/2097152 bytes
[INFO] syscall: ABI=1..69 count=69 entry=0xffffffff80048730
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xffffffff80001000-0xffffffff8004891c
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0 rootfs=0/0
[INFO] vmx: unsupported cpuid=0 locked=0 vmxon=0 ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2711801991
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M20 boot complete; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; EEVDF scheduler active on 4 CPUs; container core ready; per-process chroot and container rootfs seeding active; VMX/EPT virtualization initialized; audit/lockdown policy active; user-visible audit/lockdown ABI active; live patching ready; tracing ready, idling
```

Boot 2 reuses `build/m20-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4050 free_inodes=254`, `persistent counter=2`, and the same
namespace/IPC/container/VMX/audit/lockdown/livepatch lines, EEVDF startup,
trace report with only the boot marker, module load, and idle banner. Both
boots report a clean fsck and a sixteen-module snapshot. Evidence:
[`m20-release-boot1.log`](../evidence/stage1/m20-release-boot1.log), 20,002 bytes,
SHA-256
`010fde1259dd21ddfecccd6517b2b09631a70f3453c24e2f05d1ce37fd28ad3f`, and
[`m20-release-boot2.log`](../evidence/stage1/m20-release-boot2.log), 19,961 bytes,
SHA-256
`99e944febb036c78cc978e07d4a5be82961f7250127dbcf696b15ad578d5f095`.
The persisted image is 16,777,216 bytes with SHA-256
`90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff`, unchanged
from M12–M19 because the release path performs the same KFS counter transaction
and audit/lockdown/live-patch state is not persisted.

## M21 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M21
release build is `m21-dev (2026-11-07T17:25:38Z)`; it initializes the EEVDF
scheduler, creates the six initial namespaces and IPC layer, initializes the
container core with an empty pool and zero rootfs counters, initializes the
tracing facility disabled, detects VMX/EPT and initializes the virtualization
subsystem, initializes the audit ring, monotonic lockdown policy at `NONE` with
`boot=default`, and persistent audit storage, initializes live patching with
zero registered sites, initializes PCI through `driver_init()`, enables the
IOMMU, registers the e1000 driver in `net_init()`, reports four network
interfaces and two routes, loads `/boot/m12sample.elf` through the ET_REL
loader, mounts KFS on virtio-blk `vda`, syncs the retained audit ring to
`/mnt/audit.log`, and reaches the M21 idle banner. The release path is
BIOS/TCG, so the capability line reports VMX unsupported even though the
virtualization subsystem initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m21-release SELFTEST=0 all iso
rm -f build/m21-release/virtio-blk-bios-tcg.img \
      build/m21-release/kfs-bios-tcg.img
BUILD_DIR=build/m21-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m21-release/logs/bios-tcg-release.log \
    /tmp/opencode/m21-release-boot1.log
BUILD_DIR=build/m21-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m21-release/logs/bios-tcg-release.log \
    /tmp/opencode/m21-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M21 idle banner. Boot 1 must print:

```text
[INFO] module: copied=16 capacity=16 arena=423888/2097152 bytes
[INFO] syscall: ABI=1..70 count=70 entry=0xffffffff80049230
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0 boot=default
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xffffffff80001000-0xffffffff8004941c
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0 rootfs=0/0
[INFO] vmx: unsupported cpuid=0 locked=0 vmxon=0 ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2711801991
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M21 boot complete; ... user-visible audit/lockdown ABI active; boot lockdown parameters and persistent audit log active; live patching ready; tracing ready, idling
```

Boot 2 reuses `build/m21-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4049 free_inodes=253`, `persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3`, and the same
namespace/IPC/container/VMX/audit/lockdown/livepatch lines, EEVDF startup,
trace report with only the boot marker, module load, and idle banner. Both
boots report a clean fsck and a sixteen-module snapshot. The boot id advancing
from 1 to 2 proves the release path read the prior header from the same image.
Evidence:
[`m21-release-boot1.log`](../evidence/stage1/m21-release-boot1.log), 20,168 bytes,
SHA-256
`7c47013f9d8685c4c20bdb1c58b16b4c2a4c5c23f92b95b313e4942fcaf2943e`, and
[`m21-release-boot2.log`](../evidence/stage1/m21-release-boot2.log), 20,127 bytes,
SHA-256
`1c48537bba2228c4f6bfdfc817199fe50440db686cd6424518b6f1037ca482e2`.
The persisted image is 16,777,216 bytes with SHA-256
`9c66774fe6b1ee4ed02b445459cc69718f96be6c7685cadbee031950bbafb54c`.
The on-disk audit log is 328 bytes (40-byte header plus six 48-byte entries)
with boot ids 1 and 2; the parsed dump is
[`m21-audit-image.txt`](../evidence/stage1/m21-audit-image.txt).

## M22 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M22
release build is `m22-dev (2026-11-08T08:52:09Z)`; it initializes the EEVDF
scheduler, the six initial namespaces and IPC layer, the container core, tracing,
VMX/EPT virtualization, the audit ring, monotonic lockdown at `NONE` with
`boot=default`, persistent audit storage with rotation/streaming, and live
patching, then initializes PCI through `driver_init()`, enables the IOMMU,
registers the e1000 driver, loads `/boot/m12sample.elf`, mounts KFS on
virtio-blk `vda`, syncs the retained audit ring to `/mnt/audit.log`, and reaches
the M22 idle banner. The release path is BIOS/TCG, so the capability line
reports VMX unsupported even though the virtualization subsystem initializes
cleanly.

```bash
make -j4 BUILD_DIR=build/m22-release SELFTEST=0 all iso
rm -f build/m22-release/virtio-blk-bios-tcg.img \
      build/m22-release/kfs-bios-tcg.img
BUILD_DIR=build/m22-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m22-release/logs/bios-tcg-release.log \
    /tmp/opencode/m22-release-boot1.log
BUILD_DIR=build/m22-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m22-release/logs/bios-tcg-release.log \
    /tmp/opencode/m22-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M22 idle banner. Boot 1 must print:

```text
[INFO] module: copied=16 capacity=16 arena=426736/2097152 bytes
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffff80049a30
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0 boot=default
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xffffffff80001000-0xffffffff80049c1c
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0 rootfs=0/0
[INFO] vmx: unsupported cpuid=0 locked=0 vmxon=0 ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2711801991
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M22 boot complete; ... boot lockdown parameters and persistent audit log active; log rotation and streaming active; live patching ready; tracing ready, idling
```

Boot 2 reuses `build/m22-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4049 free_inodes=253`, `persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`, and the same namespace/IPC/container/VMX/
audit/lockdown/livepatch lines, EEVDF startup, trace report, and idle banner.
Both boots report a clean fsck and a sixteen-module snapshot. The boot id
advancing from 1 to 2 proves the release path read the prior header from the
same image. The release audit path emits three records per boot and rotates
nothing, so the persisted image is byte-identical to the recorded M21 image.

Evidence:
[`m22-release-boot1.log`](../evidence/stage1/m22-release-boot1.log), 20,225 bytes,
SHA-256
`a90ec21e30ef6a0b9bcb748ef76ae58d11120e7d04415423985e7129385fd790`, and
[`m22-release-boot2.log`](../evidence/stage1/m22-release-boot2.log), 20,184 bytes,
SHA-256
`4734e5073a403fab833c347154118bb1d1123875e4a536c40a80b230be96f2e3`.
The persisted image is 16,777,216 bytes with SHA-256
`9c66774fe6b1ee4ed02b445459cc69718f96be6c7685cadbee031950bbafb54c`.
The on-disk audit log is 328 bytes (40-byte header plus six 48-byte entries)
with boot ids 1 and 2; the parsed dump is
[`m22-audit-image.txt`](../evidence/stage1/m22-audit-image.txt).

## M23 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M23
release build is `m23-dev (2026-11-08T15:11:21Z)`; it initializes the global
stack guard, the EEVDF scheduler, the six initial namespaces and IPC layer, the
container core, tracing, VMX/EPT virtualization, the audit ring, monotonic
lockdown at `NONE` with `boot=default`, persistent audit storage with
rotation/streaming, and live patching, then initializes PCI through
`driver_init()`, enables the IOMMU, registers the e1000 driver, loads
`/boot/m12sample.elf`, mounts KFS on virtio-blk `vda`, syncs the retained audit
ring to `/mnt/audit.log`, and reaches the M23 idle banner. The release path is
BIOS/TCG, so the capability line reports VMX unsupported even though the
virtualization subsystem initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m23-release SELFTEST=0 all iso
rm -f build/m23-release/virtio-blk-bios-tcg.img \
      build/m23-release/kfs-bios-tcg.img
BUILD_DIR=build/m23-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m23-release/logs/bios-tcg-release.log \
    /tmp/opencode/m23-release-boot1.log
BUILD_DIR=build/m23-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m23-release/logs/bios-tcg-release.log \
    /tmp/opencode/m23-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M23 idle banner. Boot 1 must print:

```text
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] module: copied=16 capacity=16 arena=426736/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffff8004bd30
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0 boot=default
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xffffffff80001000-0xffffffff8004bf1c
[INFO] ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0
[INFO] ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel
[INFO] ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0
[INFO] container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0 rootfs=0/0
[INFO] vmx: unsupported cpuid=0 locked=0 vmxon=0 ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0
[INFO] pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=23 exports=7
[INFO] kfs: persistent storage device=vda
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns nice0_weight=1024
[INFO] trace: events=1 overwritten=0 reads=0 clears=0 enabled=0 cpus=4 capacity=64 tsc_frequency=2711801991
[INFO] trace: categories boot=1 sched=0 irq=0 syscall=0 kmod=0 user=0
[INFO] kernel: M23 boot complete; ... boot lockdown parameters and persistent audit log active; log rotation and streaming active; compiler stack canaries active; live patching ready; tracing ready, idling
```

Boot 2 reuses `build/m23-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4049 free_inodes=253`, `persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`, and the same namespace/IPC/container/VMX/
audit/lockdown/livepatch lines, EEVDF startup, trace report, and idle banner.
Both boots report a clean fsck and a sixteen-module snapshot. The boot id
advancing from 1 to 2 proves the release path read the prior header from the
same image. The release audit path emits three records per boot and rotates
nothing, so the persisted image is byte-identical to the recorded M21/M22
image.

Evidence:
[`m23-release-boot1.log`](../evidence/stage1/m23-release-boot1.log), 20,325 bytes,
SHA-256
`16286fa2b1749e4a4ef918d95b420bbb144d555eaf73b01c4ea1eeacd24762ee`, and
[`m23-release-boot2.log`](../evidence/stage1/m23-release-boot2.log), 20,284 bytes,
SHA-256
`f4fac7f451b19d9a1620007c2e4e6c68ea4c43a849a201a59ffc09465ffd6042`.
The persisted image is 16,777,216 bytes with SHA-256
`9c66774fe6b1ee4ed02b445459cc69718f96be6c7685cadbee031950bbafb54c`.
The on-disk audit log is 328 bytes (40-byte header plus six 48-byte entries)
with boot ids 1 and 2; the parsed dump is
[`m23-audit-image.txt`](../evidence/stage1/m23-audit-image.txt).

## M24 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M24
release build is `m24-dev (2026-11-09T07:44:21Z)`; it initializes the TLS stack
protector, the EEVDF scheduler, the six initial namespaces and IPC layer, the
container core, tracing, VMX/EPT virtualization, the audit ring, monotonic
lockdown at `NONE` with `boot=default`, persistent audit storage with
rotation/streaming, and live patching, then initializes PCI through
`driver_init()`, enables the IOMMU, registers the e1000 driver, loads
`/boot/m12sample.elf`, mounts KFS on virtio-blk `vda`, syncs the retained audit
ring to `/mnt/audit.log`, and reaches the M24 idle banner. The release path is
BIOS/TCG, so the capability line reports VMX unsupported even though the
virtualization subsystem initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m24-release SELFTEST=0 all iso
rm -f build/m24-release/virtio-blk-bios-tcg.img \
      build/m24-release/kfs-bios-tcg.img
BUILD_DIR=build/m24-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m24-release/logs/bios-tcg-release.log \
    /tmp/opencode/m24-release-boot1.log
BUILD_DIR=build/m24-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m24-release/logs/bios-tcg-release.log \
    /tmp/opencode/m24-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M24 idle banner. Boot 1 must print:

```text
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] symbols: 1863 runtime symbols
[INFO] module: copied=16 capacity=16 arena=444464/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffff8004c640
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0 boot=default
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xffffffff80001000-0xffffffff8004c82c
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M24 boot complete; ... TLS stack canaries with per-CPU/per-thread guards and userland instrumentation active; live patching ready; tracing ready, idling
```

Boot 2 reuses `build/m24-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4049 free_inodes=253`, `persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`, and the same namespace/IPC/container/VMX/
audit/lockdown/livepatch lines, EEVDF startup, trace report, and idle banner.
Both boots report a clean fsck and a sixteen-module snapshot. The boot id
advancing from 1 to 2 proves the release path read the prior header from the
same image. The release audit path emits three records per boot and rotates
nothing. M24 changes the persisted image from M23 only because `m12sample` is
larger (ten exports and 25 relocations); the MODULE_LOAD detail is `0x19`.

Evidence:
[`m24-release-boot1.log`](../evidence/stage1/m24-release-boot1.log), 20,514 bytes,
SHA-256
`944229724576ee4d1555052bcc9c634929807ece42d97574dd7359e126ca2289`, and
[`m24-release-boot2.log`](../evidence/stage1/m24-release-boot2.log), 20,473 bytes,
SHA-256
`3a065e535636c66197c82ec4ff098ae605873cd3e9211b203ce2ad8dcec1bb4f`.
The persisted image is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`.
The on-disk audit log is 328 bytes (40-byte header plus six 48-byte entries)
with boot ids 1 and 2; the parsed dump is
[`m24-audit-image.txt`](../evidence/stage1/m24-audit-image.txt).

## M25 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M25
release build is `m25-dev (2026-11-09T16:53:51Z)`; it initializes the TLS stack
protector, the EEVDF scheduler, the six initial namespaces and IPC layer, the
container core, tracing, VMX/EPT virtualization, the audit ring, monotonic
lockdown at `NONE` with `boot=default`, persistent audit storage with
rotation/streaming, live patching, and mandatory module-signature policy, then
initializes PCI through `driver_init()`, enables the IOMMU, registers the
e1000 driver, verifies and loads `/boot/m12sample.elf`, mounts KFS on
virtio-blk `vda`, syncs the retained audit ring to `/mnt/audit.log`, and
reaches the M25 idle banner. The release path is BIOS/TCG, so the capability
line reports VMX unsupported even though the virtualization subsystem
initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m25-release SELFTEST=0 all iso
rm -f build/m25-release/virtio-blk-bios-tcg.img \
      build/m25-release/kfs-bios-tcg.img
BUILD_DIR=build/m25-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m25-release/logs/bios-tcg-release.log \
    /tmp/opencode/m25-release-boot1.log
BUILD_DIR=build/m25-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m25-release/logs/bios-tcg-release.log \
    /tmp/opencode/m25-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M25 idle banner. Boot 1 must print:

```text
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] symbols: 1881 runtime symbols
[INFO] module: copied=16 capacity=16 arena=446064/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffff8004d540
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0 boot=default
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xffffffff80001000-0xffffffff8004d72c
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M25 boot complete; ... RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling
```

Boot 1 also reports
`kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0
relocations=25 calls=0 signatures_verified=1 signature_failures=0`. Boot 2
reuses `build/m25-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4049 free_inodes=253`, `persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`, and the same signature policy, verified load,
`signatures_verified=1 signature_failures=0`, namespace/IPC/container/VMX/
audit/lockdown/livepatch lines, EEVDF startup, trace report, and idle banner.
Both boots report a clean fsck and a sixteen-module snapshot. The boot id
advancing from 1 to 2 proves the release path read the prior header from the
same image.

Evidence:
[`m25-release-boot1.log`](../evidence/stage1/m25-release-boot1.log), 20,680 bytes,
SHA-256
`6307003b26829ac1360d0dd62e057acbfddc35aa226d07aad08d66566a26aa79`, and
[`m25-release-boot2.log`](../evidence/stage1/m25-release-boot2.log), 20,639 bytes,
SHA-256
`d3fb2fcb87082b3bdd266523e9dfd37e32525a0748b4c589cabe743ebc818d4e`.
The persisted image is 16,777,216 bytes, SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
ATA KFS image is 16,777,216 bytes, SHA-256
`080acf35a507ac9849cfcba47dc2ad83e01b75663a516279c8b9d243b719643e`.

## M26 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M26
release build is `m26-dev (2026-11-10T15:22:04Z)`; it initializes the TLS stack
protector, the EEVDF scheduler, the six initial namespaces and IPC layer, the
container core, tracing, VMX/EPT virtualization, the audit ring, monotonic
lockdown at `NONE` with `boot=default`, persistent audit storage with
rotation/streaming, live patching, and mandatory module-signature policy, then
initializes PCI through `driver_init()`, enables the IOMMU, registers the
e1000 driver, verifies and loads `/boot/m12sample.elf`, mounts KFS on
virtio-blk `vda`, syncs the retained audit ring to `/mnt/audit.log`, and
reaches the M26 idle banner. The release path is BIOS/TCG, so the capability
line reports VMX unsupported even though the virtualization subsystem
initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m26-release SELFTEST=0 all iso
rm -f build/m26-release/virtio-blk-bios-tcg.img \
      build/m26-release/kfs-bios-tcg.img
BUILD_DIR=build/m26-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m26-release/logs/bios-tcg-release.log \
    /tmp/opencode/m26-release-boot1.log
BUILD_DIR=build/m26-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m26-release/logs/bios-tcg-release.log \
    /tmp/opencode/m26-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M26 idle banner. Boot 1 must print:

```text
[INFO] kernel: M26 build m26-dev (2026-11-10T15:22:04Z)
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] symbols: 1875 runtime symbols
[INFO] module: copied=16 capacity=16 arena=446096/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0xffffffffd3d86000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffb3d86000
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffffb3dd4550
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0 boot=default
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xffffffffb3d87000-0xffffffffb3dd473c
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M26 boot complete; KASLR-relocated PIE kernel active; ... RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling
```

Boot 1 also reports
`kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0
relocations=25 calls=0 signatures_verified=1 signature_failures=0`. Boot 2
reuses `build/m26-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4049 free_inodes=253`, `persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`, a different runtime base
`0xffffffff864d7000`, and the same signature policy, verified load,
`signatures_verified=1 signature_failures=0`, namespace/IPC/container/VMX/
audit/lockdown/livepatch lines, EEVDF startup, trace report, and idle banner.
Both boots report a clean fsck and a sixteen-module snapshot. The boot id
advancing from 1 to 2 proves the release path read the prior header from the
same image, and the two different runtime bases show KASLR also applies to the
release image.

Evidence:
[`m26-release-boot1.log`](../evidence/stage1/m26-release-boot1.log), 20,833 bytes,
SHA-256
`e432b3fc043a824c28669d81fb7edf1a7ba02408dc72b8b2742e3eaf83b922af`, and
[`m26-release-boot2.log`](../evidence/stage1/m26-release-boot2.log), 20,792 bytes,
SHA-256
`b9e0cdcc5a425feddd2df45dac12da1d9014d6833353c2b9683e0607166274a8`.
The persisted virtio-blk image is 16,777,216 bytes, SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
ATA KFS image is 16,777,216 bytes, SHA-256
`080acf35a507ac9849cfcba47dc2ad83e01b75663a516279c8b9d243b719643e`.
The release kernel is 12,772,160 bytes and the ISO is 17,561,600 bytes. The
M25 unsigned/tampered signature-gate evidence remains recorded and unchanged;
M26 re-exercises mandatory signature enforcement through the in-kernel
`module.enforce` test and the verified release load rather than rebuilding
those gate ISOs.

## M27 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M27
release build is `m27-dev (2026-11-11T11:34:15Z)`; it initializes the TLS stack
protector, the EEVDF scheduler, the six initial namespaces and IPC layer, the
container core, tracing, VMX/EPT virtualization, the audit ring, monotonic
lockdown at `NONE` with `boot=default`, persistent audit storage with
rotation/streaming, live patching, mandatory module-signature policy, and KPTI,
then initializes PCI through `driver_init()`, enables the IOMMU, registers the
e1000 driver, verifies and loads `/boot/m12sample.elf`, mounts KFS on
virtio-blk `vda`, syncs the retained audit ring to `/mnt/audit.log`, and
reaches the M27 idle banner. The release path is BIOS/TCG, so the capability
line reports VMX unsupported even though the virtualization subsystem
initializes cleanly.

```bash
make -j4 BUILD_DIR=build/m27-release SELFTEST=0 all iso
rm -f build/m27-release/virtio-blk-bios-tcg.img \
      build/m27-release/kfs-bios-tcg.img
BUILD_DIR=build/m27-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m27-release/logs/bios-tcg-release.log \
    /tmp/opencode/m27-release-boot1.log
BUILD_DIR=build/m27-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m27-release/logs/bios-tcg-release.log \
    /tmp/opencode/m27-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M27 idle banner. Boot 1 must print:

```text
[INFO] kernel: M27 build m27-dev (2026-11-11T11:34:15Z)
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] symbols: 1891 runtime symbols
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xfffffffff4551000,0xfffffffff4552000) idt=0xfffffffff45ba000
[INFO] module: copied=16 capacity=16 arena=446096/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0xffffffffd4550000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xfffffffff4550000
[INFO] syscall: ABI=1..71 count=71 entry=0xfffffffff4551ae0
[INFO] audit: capacity=32 sequence=2 overwrites=0
[INFO] lockdown: level=none transitions=0 denials=0 boot=default
[INFO] livepatch: sites=0 applied=0 capacity=4 text=0xfffffffff4551000-0xfffffffff459efec
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kfs: formatted vda (4096 blocks)
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M27 boot complete; KASLR-relocated PIE kernel active; kernel page-table isolation active; ... RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling
```

Boot 1 also reports
`kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0
relocations=25 calls=0 signatures_verified=1 signature_failures=0`. Boot 2
reuses `build/m27-release/virtio-blk-bios-tcg.img` and reports
`free_blocks=4049 free_inodes=253`, `persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`, a different runtime base
`0xffffffffacdd3000` with its own `kpti: kernel CR3=0x7f000` line, and the same
signature policy, verified load, `signatures_verified=1 signature_failures=0`,
namespace/IPC/container/VMX/audit/lockdown/livepatch lines, EEVDF startup,
trace report, and idle banner. Both boots report a clean fsck and a
sixteen-module snapshot. The boot id advancing from 1 to 2 proves the release
path read the prior header from the same image, and the two different runtime
bases show KASLR also applies to the release image.

Evidence:
[`m27-release-boot1.log`](../evidence/stage1/m27-release-boot1.log), 20,976 bytes,
SHA-256
`5f793fd3aae391c1e14f03f108d9865edbcedecba6d557507fccb74bb7a5cb9b`, and
[`m27-release-boot2.log`](../evidence/stage1/m27-release-boot2.log), 20,794 bytes,
SHA-256
`e7dd9bce421cd9e0b708b502999310759469b7439819c5504017dc0908d88d15`.
The persisted virtio-blk image is 16,777,216 bytes, SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
ATA KFS image is 16,777,216 bytes, SHA-256
`080acf35a507ac9849cfcba47dc2ad83e01b75663a516279c8b9d243b719643e`.
The release kernel is 12,789,496 bytes and the ISO is 17,577,984 bytes. The
M25 unsigned/tampered signature-gate evidence remains recorded and unchanged;
M27 re-exercises mandatory signature enforcement through the in-kernel
`module.enforce` test and the verified release load rather than rebuilding
those gate ISOs.

## M28 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M28
release build is `m28-dev (2026-11-11T13:29:56Z)`; it initializes PCID feature
detection, reports the boot-time `pcid:` line even when the CPU has neither
feature, and reaches the M28 idle banner. The recorded release path is
BIOS/TCG, so it exercises the untagged fallback while still proving the
diagnostics and the release ordering.

```bash
make -j4 BUILD_DIR=build/m28-release SELFTEST=0 all iso
rm -f build/m28-release/virtio-blk-bios-tcg.img \
      build/m28-release/kfs-bios-tcg.img
BUILD_DIR=build/m28-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m28-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m28-release-boot1.log
BUILD_DIR=build/m28-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m28-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m28-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M28 idle banner. Boot 1 must print:

```text
[INFO] kernel: M28 build m28-dev (2026-11-11T13:29:56Z)
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xffffffffbc97c000,0xffffffffbc97d000) idt=0xffffffffbc9e6000
[INFO] pcid: supported=no enabled=no kernel_pcid=0 active=0 allocations=0 releases=0 invalidations=0
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffbc97b000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0 relocations=25 calls=0 signatures_verified=1 signature_failures=0
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] kernel: M28 boot complete; KASLR-relocated PIE kernel active; kernel page-table isolation active; PCID/INVPCID tagging active where supported; ... idling
```

Boot 2 reuses `build/m28-release/virtio-blk-bios-tcg.img` and reports
`runtime_base=0xffffffff9dd7d000`, `kfs: persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3`, and the same verified
module load with `signatures_verified=1 signature_failures=0`. Both boots
report `kfs: fsck errors=0 fixed=0` and the sixteen-module snapshot. Evidence:
[`m28-release-boot1.log`](../evidence/stage1/m28-release-boot1.log), 21,124
bytes, SHA-256
`800133820d9eea0a5f9d5cd622b8609bfcd7d04ac8af024211014f1984586f07`;
[`m28-release-boot2.log`](../evidence/stage1/m28-release-boot2.log), 21,083
bytes, SHA-256
`50fe39194e6f61fb9d6b3f8eb219f481b84804b53a49e77f4ffc514d71932267`.
The persistent image after the second boot is 16,777,216 bytes. The release
ELF is `build/m28-release/kernel.elf`, 12,804,240 bytes, SHA-256
`7c191f3df9e57e434181019e1b3966c2e0048697e5dc9fcd472839c6e784b3ba`;
the ISO is 17,594,368 bytes, SHA-256
`cb01c60dafbc55992291b926725497af0e9549b4ef5bb87f4ac525c4c897f8e7`.

## M29 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M29
release build is `m29-dev (2026-11-11T17:56:33Z)`; it initializes CET
detection, reports the boot-time `cet:` fallback line even when the CPU has no
CET, reports `user_shstk=no`, and reaches the M29 idle banner. The recorded
release path is BIOS/TCG, so it exercises the no-CET fallback while still
proving the diagnostics and the release ordering.

```bash
make -j4 BUILD_DIR=build/m29-release SELFTEST=0 all iso
rm -f build/m29-release/virtio-blk-bios-tcg.img \
      build/m29-release/kfs-bios-tcg.img
BUILD_DIR=build/m29-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m29-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m29-release-boot1.log
BUILD_DIR=build/m29-release TIMEOUT=90 \
    tools/test-qemu.sh bios tcg release
cp build/m29-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m29-release-boot2.log
```

The release run is intentionally killed after 90 seconds; status 124 is the
expected result after the M29 idle banner. Boot 1 must print:

```text
[INFO] kernel: M29 build m29-dev (2026-11-11T17:56:33Z)
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xffffffffcf528000,0xffffffffcf529000) idt=0xffffffffcf594000
[INFO] pcid: supported=no enabled=no kernel_pcid=0 active=0 allocations=0 releases=0 invalidations=0
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffcf527000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0 relocations=25 calls=0 signatures_verified=1 signature_failures=0
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no
[INFO] kernel: M29 boot complete; KASLR-relocated PIE kernel active; kernel page-table isolation active; PCID/INVPCID tagging active where supported; supervisor CET-IBT and user CET shadow stacks active where supported; ... idling
```

Boot 2 reuses `build/m29-release/virtio-blk-bios-tcg.img` and reports
`runtime_base=0xfffffffff8bc4000`, `kfs: persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3`, and the same verified
module load with `signatures_verified=1 signature_failures=0`. Both boots
report `kfs: fsck errors=0 fixed=0`, the sixteen-module snapshot, and the
`cet: ss=no ibt=no ... user_shstk=no` fallback. Evidence:
[`m29-release-boot1.log`](../evidence/stage1/m29-release-boot1.log), 21,457
bytes, SHA-256
`16f09a81d833279e8852f557bdf10676102cce362f61893e2ee6fd2b5f501196`;
[`m29-release-boot2.log`](../evidence/stage1/m29-release-boot2.log), 21,275
bytes, SHA-256
`b2d96da4ef8489925330afa798f6d7a912305aa852e0b26a9ef67e289da41bb7`.
The persistent image after the second boot is 16,777,216 bytes. The release
ELF is `build/m29-release/kernel.elf`, 12,830,560 bytes, SHA-256
`ab482560ef777cf5d4c0bfc19f3d2b9e1f869f27e710fc839d4280ab0876fed7`;
the ISO is 17,639,424 bytes, SHA-256
`7d4b4a3a75708fcb41c16149a1e16781ae382819fbfad06fdae620922abd5190`.

## M30 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M30
release build is `m30-dev (2026-11-12T18:11:21Z)`; it initializes KPTI, PCID,
and CET detection, reports the boot-time fallbacks, prints the M30 rotation
report, and reaches the M30 idle banner. The recorded release path is BIOS/TCG,
so it exercises the no-PCID and no-CET fallbacks while proving the diagnostics,
rotation, and release ordering.

```bash
make -j4 BUILD_DIR=build/m30-release SELFTEST=0 all iso
rm -f build/m30-release/virtio-blk-bios-tcg.img \
      build/m30-release/kfs-bios-tcg.img
BUILD_DIR=build/m30-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
cp build/m30-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m30-release-boot1.log
BUILD_DIR=build/m30-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
cp build/m30-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m30-release-boot2.log
```

The release run is intentionally killed after 60 seconds; status 124 is the
expected result after the M30 idle banner. Boot 1 must print:

```text
[INFO] kernel: M30 build m30-dev (2026-11-12T18:11:21Z)
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xffffffff9f2e4000,0xffffffff9f2e5000) idt=0xffffffff9f351000
[INFO] pcid: supported=no enabled=no kernel_pcid=0 active=0 allocations=0 releases=0 invalidations=0
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffff9f2e3000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0 relocations=25 calls=0 signatures_verified=1 signature_failures=0
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no
[INFO] stack: canary rotations=2034 seeds=6 retires=0 syscall_entry=1017 syscall_exit=1016 irq_entry=0 irq_exit=0 initial=1 test=0 failures=0
[INFO] kernel: M30 boot complete; ... TLS stack canaries with per-CPU/per-thread guards, per-transition rotation, and userland instrumentation active; ... idling
```

Boot 2 reuses `build/m30-release/virtio-blk-bios-tcg.img` and reports
`runtime_base=0xffffffff97db5000`, `kfs: persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3`, and the same verified
module load with `signatures_verified=1 signature_failures=0`. Its rotation
report is `stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`; the
extra two rotations are one timer interrupt that crossed the user boundary.
Both boots report `kfs: fsck errors=0 fixed=0`, the sixteen-module snapshot
with `arena=486208/2097152 bytes`, the `cet: ss=no ibt=no ... user_shstk=no`
fallback, and the full M30 idle banner. Evidence:
[`m30-release-boot1.log`](../evidence/stage1/m30-release-boot1.log), 21,627
bytes, SHA-256
`d0b0addf4e0c340e73c2e0e267971c35a3ef902db54560364bc9682f9b7c79d4`;
[`m30-release-boot2.log`](../evidence/stage1/m30-release-boot2.log), 21,445
bytes, SHA-256
`62745395f84c01969f90d5f4208fa19efadb0d1bd85d48392dd5e90d51975214`.
The persistent image after the second boot is 16,777,216 bytes, SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`. The
release ELF is `build/m30-release/kernel.elf`, 12,838,528 bytes, SHA-256
`8309f5c3bc94eb4d3c7054c33e633ef75b5e36491b183fe616a2c5066831406d`;
the ISO is 17,666,048 bytes, SHA-256
`d2bdabb1f5a9e06dfb6bf3bdc9581375e95f6504ddf8e26c81cd7ab1039b0e71`.

## M31 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M31
release build is `m31-dev (2026-11-13T09:35:49Z)`; it initializes KPTI, PCID,
CET detection, and the module keyring, reports the boot-time fallbacks, prints
the M31 rotation report and the boot-anchor keyring line, and reaches the M31
idle banner. The recorded release path is BIOS/TCG, so it exercises the no-PCID
and no-CET fallbacks while proving the diagnostics, keyring, rotation, and
release ordering.

```bash
make -j4 BUILD_DIR=build/m31-final-release SELFTEST=0 all iso
rm -f build/m31-final-release/virtio-blk-bios-tcg.img \
      build/m31-final-release/kfs-bios-tcg.img
BUILD_DIR=build/m31-final-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
cp build/m31-final-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m31-release-boot1.log
BUILD_DIR=build/m31-final-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
cp build/m31-final-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m31-release-boot2.log
```

The release run is intentionally killed after 60 seconds; status 124 is the
expected result after the M31 idle banner. Boot 1 must print:

```text
[INFO] kernel: M31 build m31-dev (2026-11-13T09:35:49Z)
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xffffffffe7612000,0xffffffffe7613000) idt=0xffffffffe767f000
[INFO] pcid: supported=no enabled=no kernel_pcid=0 active=0 allocations=0 releases=0 invalidations=0
[INFO] module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0 revocations=0 verifications=0 failures=0
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffe7611000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0 relocations=25 calls=0 signatures_verified=1 signature_failures=0
[INFO] module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0 revocations=0 verifications=1 failures=0
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no
[INFO] stack: canary rotations=2034 seeds=6 retires=0 syscall_entry=1017 syscall_exit=1016 irq_entry=0 irq_exit=0 initial=1 test=0 failures=0
[INFO] kernel: M31 boot complete; ... RSA-2048/SHA-256 module signatures and key provisioning/rotation/revocation enforced; ... idling
```

Boot 2 reuses `build/m31-final-release/virtio-blk-bios-tcg.img` and reports
`runtime_base=0xffffffffb387e000`, `kfs: persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3`, and the same verified
module load with `signatures_verified=1 signature_failures=0`. Both boots
re-provision only the compiled-in key-id-1 anchor and report
`capacity=8 trusted=1 revoked=0 provisions=1 rotations=0 revocations=0`
with `verifications=0` before and `verifications=1` after the signed load; no
rotation or revocation occurs. Boot 2's rotation
report is `stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`; the
extra two rotations are one timer interrupt that crossed the user boundary.
Both boots report `kfs: fsck errors=0 fixed=0`, the sixteen-module snapshot
with `arena=488768/2097152 bytes`, the `cet: ss=no ibt=no ... user_shstk=no`
fallback, and the full M31 idle banner. Evidence:
[`m31-release-boot1.log`](../evidence/stage1/m31-release-boot1.log), 22,158
bytes, SHA-256
`e969b8d9fc3c2cb080da8ddac469e0b00174b091b34f10367eceee64400a52bd`;
[`m31-release-boot2.log`](../evidence/stage1/m31-release-boot2.log), 22,117
bytes, SHA-256
`76efad7dfabf76b0720cd12d1279238fbcec98cb8ff28adf3b26888ddaf47cea`.
The persistent image after the second boot is 16,777,216 bytes, SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`. The
release ELF is `build/m31-final-release/kernel.elf`, 12,871,424 bytes, SHA-256
`6e0e7a6db9f74c93d66a09c460d6f3b5d6cd3c45636405a0ca97aa39afc24b34`;
the ISO is 17,702,912 bytes, SHA-256
`e9809f04e0d5cb8c55674cb7e50de3fa3a57b29a8d1d502a4c78434b66e4452c`.

## M32 release and persistence verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. The M32
release build is `m32-dev (2026-11-13T15:41:54Z)`; it initializes KPTI, PCID,
CET detection, the module keyring, and the speculation policy, reports the
boot-time fallbacks, prints the M32 rotation report, keyring line, and
speculation policy, and reaches the M32 idle banner. The recorded release path
is BIOS/TCG, so it exercises the no-PCID, no-CET, and no-optional-MSR
fallbacks while proving the diagnostics, keyring, rotation, speculation, and
release ordering.

```bash
make -j4 BUILD_DIR=build/m32-final-release SELFTEST=0 all iso
rm -f build/m32-final-release/virtio-blk-bios-tcg.img \
      build/m32-final-release/kfs-bios-tcg.img
BUILD_DIR=build/m32-final-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
cp build/m32-final-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m32-release-boot1.log
BUILD_DIR=build/m32-final-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
cp build/m32-final-release/logs/bios-tcg-release.log \
    docs/evidence/stage1/m32-release-boot2.log
```

The release run is intentionally killed after 60 seconds; status 124 is the
expected result after the M32 idle banner. Boot 1 must print:

```text
[INFO] kernel: M32 build m32-dev (2026-11-13T15:41:54Z)
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xffffffffe92a1000,0xffffffffe92a2000) idt=0xffffffffe930f000
[INFO] pcid: supported=no enabled=no kernel_pcid=0 active=0 allocations=0 releases=0 invalidations=0
[INFO] module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0 revocations=0 verifications=0 failures=0
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffe92a0000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] spec: policy spectre_v2=retpoline mds=unmitigated taa=not-affected l1tf=unmitigated ssb=unmitigated
[INFO] spec: controls ibrs=no stibp=no ssbd=no ibpb=no tsx_disable=no verw=no l1d_flush=no cpus=4
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] kmod: active=1/8 loads=1 unloads=0 failures=0 init_failures=0 faults=0 relocations=25 calls=0 signatures_verified=1 signature_failures=0
[INFO] module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0 revocations=0 verifications=1 failures=0
[INFO] kfs: fsck errors=0 fixed=0 free_blocks=4051 free_inodes=255
[INFO] audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0 last=3 rotations=0 retired=0
[INFO] kfs: persistent counter=1
[INFO] cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no
[INFO] stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017 syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0
[INFO] kernel: M32 boot complete; ... RSA-2048/SHA-256 module signatures and key provisioning/rotation/revocation enforced; speculative-execution mitigations active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline indirect branches, MDS/TAA/L1TF policy); ... idling
```

Boot 2 reuses `build/m32-final-release/virtio-blk-bios-tcg.img` and reports
`runtime_base=0xffffffff96d81000`, `kfs: persistent counter=2`,
`audit: persist path=/mnt/audit.log boot=2 records=3`, and the same verified
module load with `signatures_verified=1 signature_failures=0`. Both boots
re-provision only the compiled-in key-id-1 anchor and report
`capacity=8 trusted=1 revoked=0 provisions=1 rotations=0 revocations=0`
with `verifications=0` before and `verifications=1` after the signed load; no
rotation or revocation occurs. Boot 2's rotation
report is `stack: canary rotations=2038 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=2 irq_exit=2 initial=1 test=0 failures=0`; the
extra two rotations are one timer interrupt that crossed the user boundary.
Both boots report `kfs: fsck errors=0 fixed=0`, the sixteen-module snapshot
with `arena=488768/2097152 bytes`, the `cet: ss=no ibt=no ... user_shstk=no`
fallback, the TCG retpoline/fallback speculation policy, and the full M32 idle
banner. Evidence:
[`m32-release-boot1.log`](../evidence/stage1/m32-release-boot1.log), 22,764
bytes, SHA-256
`126a489a4b3c2c556c0101894f370fbb56ca056e088afe613482f917e4dd297f`;
[`m32-release-boot2.log`](../evidence/stage1/m32-release-boot2.log), 22,723
bytes, SHA-256
`62809200390a76da08471f44840b0c23811a783076dcc6809b33e96ce37cadd0`.
The release ELF is `build/m32-final-release/kernel.elf`, 12,890,808 bytes,
SHA-256
`d7839302e9aa4cfcfe49c7b6311cac3d0ad08e3fee918c78986651cfb76c389b`;
the ISO is 17,723,392 bytes, SHA-256
`743d31fc69d01bd18d6b0bcd1c330fa9819d86feca4519ce70a4f316390096c2`.
The release logs are truncated by the expected 60-second timeout during the
`M32 boot complete` line; that is the normal path, not a test failure.

## M32 framebuffer screenshot

`m32-framebuffer.png` is a 1280×800 PNG captured from the M32 release build
with QEMU's HMP `screendump` command. The visible screen shows the M32 build
banner, the `kpti: kernel CR3=...` line, the `pcid: supported=...` line, the
`cet: ss=no ibt=no ...` fallback line, the relocated-PIE boot line, the keyring
summary and boot-anchor slot lines, the signature policy line,
`kmod: loaded "m12sample"`, the kmod active report with `signatures_verified=1`,
the KFS/audit startup, the speculation policy/control lines, the rotation
report, and the M32 idle banner with `RSA-2048/SHA-256 module signatures and
key provisioning/rotation/revocation enforced; speculative-execution
mitigations active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline indirect
branches, MDS/TAA/L1TF policy)`, ending in `live patching ready; tracing ready,
idling`. The serial
capture is `m32-framebuffer-serial.log`; it records
build `15:41:54Z`,
`kpti: kernel CR3=0x7f000 entry_text=[0xffffffffd47e5000,0xffffffffd47e6000)
idt=0xffffffffd4853000`, `module: copied=16 capacity=16
arena=488768/2097152 bytes`, `boot: relocatable PIE link_base=0x0
runtime_base=0xffffffffd47e4000`, the keyring line before and after the signed
load, the signature policy, the verified module load, KFS `persistent counter=1`,
`spec: policy spectre_v2=retpoline mds=unmitigated taa=not-affected
l1tf=unmitigated ssb=unmitigated`,
`stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`, and the
complete idle banner. The full command is recorded in
[`evidence/stage1/m32-environment.txt`](../evidence/stage1/m32-environment.txt);
it used `build/m32-final-release/kernel.iso`, a fresh virtio-blk image under
`build/m32-final-framebuffer`, the `/tmp/opencode/m32-framebuffer*` paths, and
a wait for `M32 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m32-framebuffer.ppm'; sleep 2) | \
    timeout 15 socat - \
    UNIX-CONNECT:build/m32-final-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m32-framebuffer.ppm \
    docs/evidence/stage1/m32-framebuffer.png
```

The PNG was checked as non-black before being copied into evidence
(`ffprobe` signalstats: YMIN=0, YAVG=49.0282, YMAX=255).
It is 39,022 bytes, SHA-256
`e59d9370a8af25b261f060483f62ccbdb464246184473669ee02e70cea3c41ba`; the
serial log is 22,624 bytes, SHA-256
`81a142bc1706d14d7d415a29cac60a2fbd6dfba12870479d29608658d02470e3`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line, the no-PCID
fallback, the no-CET fallback, and the retpoline-only speculation policy; VMX,
PCID, and the optional speculation MSRs are exercised by the KVM self-test
matrix.

## M31 framebuffer screenshot

`m31-framebuffer.png` is a 1280×800 PNG captured from the M31 release build
with QEMU's HMP `screendump` command. The visible screen shows the M31 build
banner, the `kpti: kernel CR3=...` line, the `pcid: supported=...` line, the
`cet: ss=no ibt=no ...` fallback line, the relocated-PIE boot line, the keyring
summary and boot-anchor slot lines, the signature policy line,
`kmod: loaded "m12sample"`, the kmod active report with `signatures_verified=1`,
the KFS/audit startup, the rotation report, and the M31 idle banner with
`RSA-2048/SHA-256 module signatures and key provisioning/rotation/revocation
enforced`, ending in `live patching ready; tracing ready, idling`. The serial
capture is `m31-framebuffer-serial.log`; it records
build `09:35:49Z`,
`kpti: kernel CR3=0x7f000 entry_text=[0xffffffffbe137000,0xffffffffbe138000)
idt=0xffffffffbe1a4000`, `module: copied=16 capacity=16
arena=488768/2097152 bytes`, `boot: relocatable PIE link_base=0x0
runtime_base=0xffffffffbe136000`, the keyring line before and after the signed
load, the signature policy, the verified module load, KFS `persistent counter=1`,
`stack: canary rotations=2034 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=0 irq_exit=0 initial=1 test=0 failures=0`, and the
complete idle banner. The full command is recorded in
[`evidence/stage1/m31-environment.txt`](../evidence/stage1/m31-environment.txt);
it used `build/m31-final-release/kernel.iso`, a fresh virtio-blk image under
`build/m31-final-framebuffer`, the `/tmp/opencode/m31-framebuffer*` paths, and
a wait for `M31 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m31-framebuffer.ppm'; sleep 2) | \
    timeout 15 socat - \
    UNIX-CONNECT:build/m31-final-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m31-framebuffer.ppm \
    docs/evidence/stage1/m31-framebuffer.png
```

The PNG was checked as non-black before being copied into evidence
(`ffprobe` signalstats: YMIN=0, YLOW=0, YAVG=51.8327, YHIGH=255, YMAX=255).
It is 40,185 bytes, SHA-256
`f224023e1fe9c8784a8bf06aa70dfa02ec6e5f59a04a7961f673b4fe84dad8f8`; the
serial log is 22,158 bytes, SHA-256
`dae699c31c853b1d90fa8dbaa2a3d29757c03e9e2ccdc5238083b0050772f79b`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line, the no-PCID
fallback, and the no-CET fallback; VMX and PCID execution evidence is the KVM
self-test matrix, and rotation/key-lifecycle behavior is exercised on both
accelerators.

## M30 framebuffer screenshot

`m30-framebuffer.png` is a 1280×800 PNG captured from the M30 release build
with QEMU's HMP `screendump` command. The visible screen shows the M30 build
banner, the `kpti: kernel CR3=...` line, the `pcid: supported=...` line, the
`cet: ss=no ibt=no ...` fallback line, the relocated-PIE boot line, the
signature policy line, `kmod: loaded "m12sample"`, the kmod active report with
`signatures_verified=1`, the KFS/audit startup, the rotation report, and the
M30 idle banner with `TLS stack canaries with per-CPU/per-thread guards,
per-transition rotation, and userland instrumentation active`, ending in
`RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing
ready, idling`. The serial capture is `m30-framebuffer-serial.log`; it records
build `18:11:21Z`,
`kpti: kernel CR3=0x7f000 entry_text=[0xffffffffc798d000,0xffffffffc798e000)
idt=0xffffffffc79fa000`, `module: copied=16 capacity=16
arena=486208/2097152 bytes`, `boot: relocatable PIE link_base=0x0
runtime_base=0xffffffffc798c000`, the signature policy, the verified module
load, KFS `persistent counter=1`, `stack: canary rotations=2036 seeds=6
retires=0 syscall_entry=1017 syscall_exit=1016 irq_entry=1 irq_exit=1
initial=1 test=0 failures=0`, and the complete idle banner. The full command is
recorded in
[`evidence/stage1/m30-environment.txt`](../evidence/stage1/m30-environment.txt);
it used `build/m30-release/kernel.iso`, a fresh virtio-blk image under
`build/m30-framebuffer`, the `/tmp/opencode/m30-framebuffer*` paths, and a wait
for `M30 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m30-framebuffer.ppm'; sleep 2) | \
    timeout 15 socat - \
    UNIX-CONNECT:build/m30-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m30-framebuffer.ppm \
    docs/evidence/stage1/m30-framebuffer.png
```

The PNG was checked as non-black before being copied into evidence
(`ffprobe` signalstats: YMIN=0, YLOW=0, YAVG=51.1723, YHIGH=255, YMAX=255).
It is 39,793 bytes, SHA-256
`11cb04c84f8859946b88b13a9a6ff5b3f23b922c451b4dc4d6ada856224219f7`; the
serial log is 21,486 bytes, SHA-256
`f1745048e79591fbd3d074799b9d0250ec2ce26dd7d4d59615750600f411f993`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line, the no-PCID
fallback, and the no-CET fallback; VMX and PCID execution evidence is the KVM
self-test matrix, and rotation is exercised on both accelerators.

## M29 framebuffer screenshot

`m29-framebuffer.png` is a 1280×800 PNG captured from the M29 release build
with QEMU's HMP `screendump` command. The visible screen shows the M29 build
banner, the `kpti: kernel CR3=...` line, the `cet: ss=no ibt=no ...` fallback
line, the relocated-PIE boot line, the signature policy line,
`kmod: loaded "m12sample"`, the kmod active report with
`signatures_verified=1`, the KFS/audit startup, and the M29 idle banner with
`kernel page-table isolation active`, `PCID/INVPCID tagging active where
supported`, and `supervisor CET-IBT and user CET shadow stacks active where
supported`, ending in `RSA-2048/SHA-256 module signatures enforced; live
patching ready; tracing ready, idling`. The serial capture is
`m29-framebuffer-serial.log`; it records build `17:56:33Z`,
`kpti: kernel CR3=0x7f000 entry_text=[0xffffffffd0036000,0xffffffffd0037000)
idt=0xffffffffd00a2000`, `cet: ss=no ibt=no cr4_cet=no kernel_ibt=no
user_shstk=no`,
`boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffd0035000`,
`module: copied=16`, `arena=467232/2097152 bytes`, the signature policy, the
verified module load, KFS `persistent counter=1`, and the complete idle
banner. The full command is recorded in
[`evidence/stage1/m29-environment.txt`](../evidence/stage1/m29-environment.txt);
it used `build/m29-release/kernel.iso`, a fresh virtio-blk image under
`build/m29-framebuffer`, the `/tmp/opencode/m29-framebuffer*` paths, and a wait
for `M29 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m29-framebuffer.ppm'; sleep 2) | \
    timeout 15 socat - \
    UNIX-CONNECT:build/m29-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m29-framebuffer.ppm \
    docs/evidence/stage1/m29-framebuffer.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YLOW=16, YAVG=59.8411, YHIGH=235, YMAX=235).
It is 39,743 bytes, SHA-256
`875296d43e981ddb1a70efaa08f4c80e3fdfa11e96b85d1031fbb54768c49e54`; the
serial log is 21,457 bytes, SHA-256
`0f3630185605622f8fe5822fd02e798a5c9784cbe326055bcb58a9917e8628fa`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line, the no-PCID
fallback, and the no-CET fallback; VMX, PCID, and CET execution evidence is
the KVM self-test matrix, with the CET hardware limitation recorded above.

## M28 framebuffer screenshot

`m28-framebuffer.png` is a 1280×800 PNG captured from the M28 release build
with QEMU's HMP `screendump` command. The visible screen shows the M28 build
banner, the `kpti: kernel CR3=...` line, the `pcid: supported=...` line, the
relocated-PIE boot line, the signature policy line,
`kmod: loaded "m12sample"`, the kmod active report with
`signatures_verified=1`, the KFS/audit startup, and the M28 idle banner with
`kernel page-table isolation active` and `PCID/INVPCID tagging active where
supported`, ending in `RSA-2048/SHA-256 module signatures enforced; live
patching ready; tracing ready, idling`. The serial capture is
`m28-framebuffer-serial.log`; it records build `13:29:56Z`,
`kpti: kernel CR3=0x7f000 entry_text=[0xffffffffbe5b4000,0xffffffffbe5b5000)
idt=0xffffffffbe61e000`, `pcid: supported=no enabled=no kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffbe5b3000`,
`module: copied=16`, the signature policy, the verified module load, KFS
`persistent counter=1`, and the complete idle banner. The full command is
recorded in
[`evidence/stage1/m28-environment.txt`](../evidence/stage1/m28-environment.txt);
it used `build/m28-release/kernel.iso`, a fresh virtio-blk image under
`build/m28-framebuffer`, the `/tmp/opencode/m28-framebuffer*` paths, and a wait
for `M28 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m28-framebuffer.ppm'; sleep 2) | \
    timeout 15 socat - \
    UNIX-CONNECT:build/m28-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m28-framebuffer.ppm \
    docs/evidence/stage1/m28-framebuffer.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=0, YLOW=0, YAVG=50.9323, YHIGH=255, YMAX=255).
It is 39,791 bytes, SHA-256
`c78a014fb42d3afecd31f60f86183dad4251321c849ca5a92c826ed6d26e57a5`; the
serial log is 20,983 bytes, SHA-256
`94f24f490ec56ec404355ec7102fd21bfb1cc8aa83f96424b4a4ca32e7b6ccad`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line and the no-PCID
fallback; VMX and PCID execution evidence is the KVM self-test matrix.

## M27 framebuffer screenshot

`m27-framebuffer.png` is a 1280×800 PNG captured from the M27 release build
with QEMU's HMP `screendump` command. The visible screen shows the M27 build
banner, the `kpti: kernel CR3=...` line, the relocated-PIE boot line, the
signature policy line, `kmod: loaded "m12sample"`, the kmod active report with
`signatures_verified=1`, the KFS/audit startup, and the M27 idle banner with
`kernel page-table isolation active` and a tail ending in `RSA-2048/SHA-256
module signatures enforced; live patching ready; tracing ready, idling`. The
serial capture is `m27-framebuffer-serial.log`; it records build `11:34:15Z`,
`kpti: kernel CR3=0x7f000 ...`, `boot: relocatable PIE link_base=0x0
runtime_base=0x...`, `module: copied=16`, the signature policy, the verified
module load, KFS `persistent counter=1`, and the complete idle banner. The full
command is recorded in
[`evidence/stage1/m27-environment.txt`](../evidence/stage1/m27-environment.txt);
it used `build/m27-release/kernel.iso`, a fresh virtio-blk image under
`build/m27-framebuffer`, the `/tmp/opencode/m27-framebuffer*` paths, and a wait
for `M27 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m27-framebuffer.ppm'; sleep 2) | \
    timeout 15 socat - \
    UNIX-CONNECT:build/m27-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m27-framebuffer.ppm \
    docs/evidence/stage1/m27-framebuffer.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YLOW=16, YAVG=59.0027, YHIGH=235, YMAX=235).
It is 39,291 bytes, SHA-256
`58ab53a8c93ada9df981cf74abc7c63cdc088d32903a3a18c4e5c86a9d58eeba`; the
serial log is 20,835 bytes, SHA-256
`0f60d2adac3ded46b6361a60684fb4d6b9e2ea3ff7020047e9c7ee2bb5c62e8c`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M26 framebuffer screenshot

`m26-framebuffer.png` is a 1280×800 PNG captured from the M26 release build
with QEMU's HMP `screendump` command. The visible screen shows the M26 build
banner, the relocated-PIE boot line, the signature policy line,
`kmod: loaded "m12sample"`, the kmod active report with
`signatures_verified=1`, the KFS/audit startup, and the M26 idle banner ending
in `RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing
ready, idling`. The serial capture is `m26-framebuffer-serial.log`; it records
build `15:22:04Z`, `boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`module: copied=16`, the signature policy, the verified module load, KFS
`persistent counter=1`, and the complete idle banner. The full command is
recorded in
[`evidence/stage1/m26-environment.txt`](../evidence/stage1/m26-environment.txt);
it used `build/m26-release/kernel.iso`, a fresh virtio-blk image under
`build/m26-framebuffer`, the `/tmp/opencode/m26-framebuffer*` paths, and a wait
for `M26 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m26-framebuffer.ppm'; sleep 2) | \
    timeout 15 socat - \
    UNIX-CONNECT:build/m26-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m26-framebuffer.ppm \
    docs/evidence/stage1/m26-framebuffer.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YLOW=16, YAVG=59.1096, YHIGH=235, YMAX=235).
It is 39,475 bytes, SHA-256
`567cefb8b4ed0276df3e6072078ca4be4150c1b7a0b4a238fa8e85c2c99b184e`; the
serial log is 20,833 bytes, SHA-256
`8eeae89783d7fb047eac1ca8158b9b90394406c31afb19436810f53c07140911`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M25 framebuffer screenshot

`m25-framebuffer.png` is a 1280×800 PNG captured from the M25 release build
with QEMU's HMP `screendump` command. The visible screen shows the M25 build
banner, the signature policy line, `kmod: loaded "m12sample"`, the kmod
active report with `signatures_verified=1`, the KFS/audit startup, and the M25
idle banner ending in `RSA-2048/SHA-256 module signatures enforced; live
patching ready; tracing ready, idling`. The serial capture is
`m25-framebuffer-serial.log`; it records build `16:53:51Z`, `module: copied=16`,
the signature policy, the verified module load, KFS `persistent counter=1`,
and the complete idle banner. The full command is recorded in
[`evidence/stage1/m25-environment.txt`](../evidence/stage1/m25-environment.txt);
it used `build/m25-release/kernel.iso`, a fresh virtio-blk image under
`build/m25-framebuffer`, the `/tmp/m25shot*` paths, and a wait for
`M25 boot complete` before:

```bash
(echo 'screendump /tmp/m25shot.ppm'; sleep 3) | \
    timeout 15 socat - UNIX-CONNECT:build/m25-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/m25shot.ppm \
    docs/evidence/stage1/m25-framebuffer.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YAVG=59.7179, YMAX=235). It is 39,333 bytes,
SHA-256
`7cd60e925ee9663fc2336cf6735211a20517113b63dc990fb02cf40ee99e6eee`; the
serial log is 20,611 bytes, SHA-256
`593d24dcd31ffbf04d80dd587eb3c9f80f2bb95005287d7c5e53d22d3108ca9a`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M24 framebuffer screenshot

`m24-framebuffer.png` is a 1280×800 PNG captured from the M24 release build
with QEMU's HMP `screendump` command. The visible screen shows the build
banner, both TLS stack-canary startup lines, the audit/lockdown/livepatch
startup lines, `audit: persist path=/mnt/audit.log boot=1 records=3 ...
rotations=0 retired=0`, the container state with `rootfs=0/0`, the KFS/VFS
output, the EEVDF startup and per-CPU scheduler report, the ring-3 `init:`
output, the trace report, and the M24 idle banner ending in `TLS stack canaries
with per-CPU/per-thread guards and userland instrumentation active; live
patching ready; tracing ready, idling`. The serial capture is
`m24-framebuffer-serial.log`; it records build `07:44:21Z`, `module: copied=16`,
both stack lines, the audit/lockdown/livepatch startup lines, KFS `persistent
counter=1`, the ring-3 init output, and the complete idle banner. The full
command is recorded in
[`evidence/stage1/m24-environment.txt`](../evidence/stage1/m24-environment.txt);
it used `build/m24-release/kernel.iso`, fresh virtio-blk/swap/KFS images under
`build/m24-framebuffer`, the `/tmp/opencode/m24shot*` paths, and a wait for
`M24 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m24shot.ppm'; sleep 3) | \
    timeout 15 socat - UNIX-CONNECT:build/m24-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m24shot.ppm \
    /tmp/opencode/m24shot.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YAVG=59.0309, YMAX=235). It is 38,899 bytes,
SHA-256
`5c13ab40cc290b3d896ad4d3df1ec2600eeb2a90128a35674dcc6123bdca044b`; the
serial log is 20,514 bytes, SHA-256
`71a15c2985a436503acad521cfd11c6da57fdbc9b7e0d12adbb74a22b231f526`.
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M23 framebuffer screenshot

`m23-framebuffer.png` is a 1280×800 PNG captured from the M23 release build
with QEMU's HMP `screendump` command. The visible screen shows the build
banner, the stack-canary startup line, the audit/lockdown/livepatch startup
lines, `audit: persist path=/mnt/audit.log boot=1 records=3 ... rotations=0
retired=0`, the container state with `rootfs=0/0`, the KFS/VFS output, the
EEVDF startup and per-CPU scheduler report, the ring-3 `init:` output, the
trace report, and the M23 idle banner ending in `boot lockdown parameters and
persistent audit log active; log rotation and streaming active; compiler
stack canaries active; live patching ready; tracing ready, idling`. The serial
capture is `m23-framebuffer-serial.log`; it records build `15:11:21Z`,
`module: copied=16`, the stack-canary marker, the audit/lockdown/livepatch
startup lines, KFS `persistent counter=1`, the ring-3 init output, and the
complete idle banner. The full command is recorded in
[`evidence/stage1/m23-environment.txt`](../evidence/stage1/m23-environment.txt);
it used `build/m23-release/kernel.iso`, fresh virtio-blk/swap/KFS images under
`build/m23-framebuffer`, the `/tmp/opencode/m23shot*` paths, and a wait for
`M23 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m23shot.ppm'; sleep 3) | \
    timeout 15 socat - UNIX-CONNECT:build/m23-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m23shot.ppm \
    /tmp/opencode/m23shot.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YAVG=57.9359, YMAX=235). SHA-256:
`917ad0f399fcc29547b03ac6cfe0b6252d8715e30ed903c351452d4b30acd260` (PNG) and
`8ceb9183c2f444cc6b669846de79cb51c15a30edcb278a72cadc52ad5b7cb502` (serial).
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M22 framebuffer screenshot

`m22-framebuffer.png` is a 1280×800 PNG captured from the M22 release build
with QEMU's HMP `screendump` command. The visible screen shows the build
banner, the audit/lockdown/livepatch startup lines, `audit: persist
path=/mnt/audit.log boot=1 records=3 ... rotations=0 retired=0`, the container
state with `rootfs=0/0`, the KFS/VFS output, the EEVDF startup and per-CPU
scheduler report, the ring-3 `init:` output, the trace report, and the M22 idle
banner ending in `boot lockdown parameters and persistent audit log active;
log rotation and streaming active; live patching ready; tracing ready,
idling`. The serial capture is `m22-framebuffer-serial.log`; it records build
`08:52:09Z`, `module: copied=16`, the audit/lockdown/livepatch startup lines,
KFS `persistent counter=1`, the ring-3 init output, and the complete idle
banner. The full command is recorded in
[`evidence/stage1/m22-environment.txt`](../evidence/stage1/m22-environment.txt);
it used `build/m22-release/kernel.iso`, fresh virtio-blk/swap/KFS images under
`build/m22-framebuffer`, the `/tmp/opencode/m22shot*` paths, and a wait for
`M22 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m22shot.ppm'; sleep 3) | \
    timeout 15 socat - UNIX-CONNECT:build/m22-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m22shot.ppm \
    /tmp/opencode/m22shot.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YAVG=57.305, YMAX=235). SHA-256:
`2b061e2729fc03438a91fc36961f19a5c53f7c04c92fcbe35236c6474a56d952` (PNG) and
`5091f7631d36a95194de23f342e5f62232d0c4b9d32f6e3d3587ba4cda3d6485` (serial).
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M21 framebuffer screenshot

`m21-framebuffer.png` is a 1280×800 PNG captured from the M21 release build
with QEMU's HMP `screendump` command. The visible screen shows the build
banner, the audit/lockdown/livepatch startup lines, `audit: persist
path=/mnt/audit.log boot=1 records=3`, the container state with `rootfs=0/0`,
the KFS/VFS output, the EEVDF startup and per-CPU scheduler report, the ring-3
`init:` output, the trace report, and the M21 idle banner ending in `boot
lockdown parameters and persistent audit log active; live patching ready;
tracing ready, idling`. The serial capture is `m21-framebuffer-serial.log`; it
records build `17:25:38Z`, `module: copied=16`, the
audit/lockdown/livepatch startup lines, KFS `persistent counter=1`, the ring-3
init output, and the complete idle banner. The full command is recorded in
[`evidence/stage1/m21-environment.txt`](../evidence/stage1/m21-environment.txt);
it used `build/m21-release/kernel.iso`, fresh virtio-blk/swap/KFS images under
`build/m21-framebuffer`, the `/tmp/opencode/m21shot*` paths, and a wait for
`M21 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m21shot.ppm'; sleep 3) | \
    timeout 15 socat - UNIX-CONNECT:build/m21-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m21shot.ppm \
    /tmp/opencode/m21shot.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YAVG=56.6861, YMAX=235). SHA-256:
`9429e9980002ee026185b5e8a002604f8966ea79388105ac2dcd2648de0c5ab5` (PNG) and
`917bbe4914a0b67683ac8396cbeea38513ab0a9e1e059d4541dafde0708a7b51` (serial).
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M20 framebuffer screenshot

`m20-framebuffer.png` is a 1280×800 PNG captured from the M20 release build
with QEMU's HMP `screendump` command. The visible screen shows the build
banner, the audit/lockdown/livepatch startup lines, the container state with
`rootfs=0/0`, the KFS/VFS output, the EEVDF startup and per-CPU scheduler
report, the ring-3 `init:` output, the trace report, and the M20 idle banner
ending in `audit/lockdown policy active; user-visible audit/lockdown ABI
active; live patching ready; tracing ready, idling`. The serial capture is
`m20-framebuffer-serial.log`; it records build `08:25:28Z`, `module:
copied=16`, the audit/lockdown/livepatch startup lines, KFS
`persistent counter=1`, the ring-3 init output, and the complete idle banner.
The full command is recorded in
[`evidence/stage1/m20-environment.txt`](../evidence/stage1/m20-environment.txt);
it used `build/m20-release/kernel.iso`, fresh virtio-blk/swap/KFS images under
`build/m20-framebuffer`, the `/tmp/opencode/m20shot*` paths, and a wait for
`M20 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m20shot.ppm'; sleep 3) | \
    timeout 15 socat - UNIX-CONNECT:build/m20-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m20shot.ppm \
    /tmp/opencode/m20shot.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YAVG=57.7238, YMAX=235). SHA-256:
`7b22e686529e4df9cd5069edfddc39b1a1ac8f4698389ba381753205f2fc1038` (PNG) and
`ef466671db5b74d2f031a6e57c8c87bebde545ffbb2dd74f5a03c058d3c332dc` (serial).
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M19 framebuffer screenshot

`m19-framebuffer.png` is a 1280×800 PNG captured from the M19 release build
with QEMU's HMP `screendump` command. The visible screen shows the build
banner, the audit/lockdown/livepatch startup lines, the container state with
`rootfs=0/0`, the KFS/VFS output, the EEVDF startup and per-CPU scheduler
report, the ring-3 `init:` output, the trace report, and the M19 idle banner
ending in `audit/lockdown policy active; live patching ready; tracing ready,
idling`. The serial capture is `m19-framebuffer-serial.log`; it records build
`06:24:40Z`, `module: copied=15`, the audit/lockdown/livepatch startup lines,
KFS `persistent counter=1`, the ring-3 init output, and the complete idle
banner. The full command is recorded in
[`evidence/stage1/m19-environment.txt`](../evidence/stage1/m19-environment.txt);
it used `build/m19-release/kernel.iso`, fresh virtio-blk/swap/KFS images under
`build/m19-framebuffer`, the `/tmp/opencode/m19shot*` paths, and a wait for
`M19 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m19shot.ppm'; sleep 3) | \
    timeout 15 socat - UNIX-CONNECT:build/m19-framebuffer/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m19shot.ppm \
    /tmp/opencode/m19shot.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YAVG=58.2892, YMAX=235). SHA-256:
`87c1e9c8b6e0025220d717a1261f2895b32fc3e104dfdf97e47bda87899d8ddf` (PNG) and
`aa9f29841fe809e23b4523ed6c30bb3e79ae0160435be8a0a31f2ef1f408e409` (serial).
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M18 framebuffer screenshot

`m18-framebuffer.png` is a 1280×800 PNG captured from the M18 release build
with QEMU's HMP `screendump` command. The visible screen shows the build
banner, the VMX capability line, the container state with `rootfs=0/0`, the
KFS/VFS output, the EEVDF startup and per-CPU scheduler report, the ring-3
`init:` output, and the M18 idle banner ending in
`VMX/EPT virtualization initialized; tracing ready, idling`. The serial
capture is `m18-framebuffer-serial.log`; it records build `16:45:46Z`,
`module: copied=15`, the unsupported VMX capability line, KFS
`persistent counter=1`, the ring-3 init output, and the complete idle banner.
The
full command is recorded in
[`evidence/stage1/m18-environment.txt`](../evidence/stage1/m18-environment.txt);
it used `build/m19-release/kernel.iso`, fresh virtio-blk/swap/KFS images, the
`/tmp/opencode/m18shot*` paths, and a wait for `M18 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m18shot.ppm'; sleep 3) | \
    timeout 15 socat - UNIX-CONNECT:build/m19-release/logs/monitor-bios-tcg-release.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m18shot.ppm \
    /tmp/opencode/m18shot.png
```

The PNG was checked as non-black before being copied into evidence
(`ffmpeg` signalstats: YMIN=16, YAVG=57.5929, YMAX=235). SHA-256:
`70f80c7ad214bbc439df5d3dc32c1b3ee95141639b7246a2406ea9ed21d26ae3` (PNG) and
`a3262f29a95445a4caaa3142930780fc41f10d7245193a9fb7f0573ac949a2b1` (serial).
The in-kernel `fb.pixels`, `fb.console`, and `display.vga` tests satisfy the
framebuffer gate independently in all four configurations. The screenshot is a
BIOS/TCG release boot, so it shows the unsupported VMX line; VMX execution
evidence is the KVM self-test matrix.

## M17 framebuffer screenshot

`m17-framebuffer.png` is a 1280×800 PNG captured from the M17 release build
with QEMU's HMP `screendump` command. The visible screen shows the build
banner, the container state with `rootfs=0/0`, the KFS/VFS output, the EEVDF
startup and per-CPU scheduler report, the ring-3 `init:` output, and the M17
idle banner ending in `per-process chroot and container rootfs seeding active;
tracing ready, idling`. The serial capture is
`m17-framebuffer-serial.log`; it records build `06:53:14Z`,
`module: copied=15`, `container: ready objects=8 ... rootfs=0/0`, KFS
`persistent counter=1`, the ring-3 init output, and the complete idle banner.
The
full command is recorded in
[`evidence/stage1/m17-environment.txt`](../evidence/stage1/m17-environment.txt);
it reuses the M14 topology with `build/m17-release/kernel.iso`, fresh
virtio-blk/swap/KFS images, the `/tmp/opencode/m17shot2.*` paths, and a wait for
`M17 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m17shot2.ppm'; sleep 2; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m17shot2.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m17shot2.ppm \
    /tmp/opencode/m17shot2.png
```

SHA-256: `beb6fe62c447adf5695e3839ea9a88b7d9b46fd9f5fe56e858eda6cc6b530524`
(PNG) and
`834a9e2ac23ce993fc6b6108cc975ba345eae398e423ee27b51eb5ee2baefe3c`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M16 framebuffer screenshot

`m16-framebuffer.png` is a 1280×800 PNG captured from the M16 release build
with QEMU's HMP `screendump` command. The boot output is longer than the screen,
so the build banner and the `container: ready` line scrolled off; the visible
screen shows the module load, KFS/VFS output, EEVDF startup and per-CPU
scheduler report, the ring-3 `init:` output, the M16 trace report (`events=1`,
category `boot=1`), and the M16 idle banner ending in
`container core ready; tracing ready, idling`. The serial capture is
`m16-framebuffer-serial.log`; it records build `10:12:11Z`,
`container: ready objects=8`, KFS `persistent counter=1`, the ring-3 init
output, and the complete idle banner. The
full command is recorded in
[`evidence/stage1/m16-environment.txt`](../evidence/stage1/m16-environment.txt);
it reuses the M14 topology with `build/m16-release/kernel.iso`, fresh
virtio-blk/swap/KFS images, the `/tmp/opencode/m16shot.*` paths, and a wait for
`M16 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m16shot.ppm'; sleep 2; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m16shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m16shot.ppm \
    /tmp/opencode/m16shot.png
```

SHA-256: `7738a4d55735d39d54f26a2883ecdb99dcb9757aca9c9000ac542f6796c33ba3`
(PNG) and
`96df78c84052218a5d10bf4f243a8186afc9c1bf769141a6031b7332c0ef432e`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M15 framebuffer screenshot (retained)

`m15-framebuffer.png` is a 1280×800 PNG captured from the M15 release build
with QEMU's HMP `screendump` command. The boot output is longer than the screen,
so the build banner scrolled off; the visible screen shows the module load,
KFS/VFS output, EEVDF startup and per-CPU scheduler report, the ring-3 `init:`
output, the M15 trace report (`events=1`, category `boot=1`), and the M15 idle
banner ending in `tracing ready, idling`. The serial capture is
`m15-framebuffer-serial.log`; it records build `17:01:46Z`, the M15 trace
report, the module load, KFS `persistent counter=1`, and the complete idle
banner. The
full command is recorded in
[`evidence/stage1/m15-environment.txt`](../evidence/stage1/m15-environment.txt);
it reuses the M14 topology with `build/release/kernel.iso`, the
`/tmp/opencode/m15shot.*` paths, and a wait for `M15 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m15shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m15shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m15shot.ppm \
    /tmp/opencode/m15-framebuffer.png
```

SHA-256: `7be862576f08a577f469299efdd4b3dc3e173dfc86325d6500d9e23c2cac9631`
(PNG) and
`8936abbe387e1d13dd11684c0fc066534b33828e9fb47f5049cb11fcef442557`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M14 framebuffer screenshot (retained)

`m14-framebuffer.png` is a 1280×800 PNG captured from the M14 release build
with QEMU's HMP `screendump` command. The boot output is longer than the screen,
so the build banner scrolled off; the visible screen shows the EEVDF startup and
scheduler report, the M12 module load, the KFS/VFS output, the ring-3 `init:`
output, and the M14 idle banner ending in
`EEVDF scheduler active on 4 CPUs, idling`. The serial capture is
`m14-framebuffer-serial.log`; it records build `09:02:45Z`, the EEVDF lines,
the module load, KFS `persistent counter=1`, and the complete idle banner. The
full command is recorded in
[`evidence/stage1/m14-environment.txt`](../evidence/stage1/m14-environment.txt);
it reuses the M13 topology with `build/release/kernel.iso`, the
`/tmp/opencode/m14shot.*` paths, and a wait for `M14 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m14shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m14shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m14shot.ppm \
    /tmp/opencode/m14-framebuffer.png
```

SHA-256: `f76085400b018900714bfc0c637d33eab794f8cefccd784c179723fb22c22652`
(PNG) and
`e4ada4795b663ef46d06330cf80fc5ca914b1e0dd356dda2470a89e1208eeffd`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M13 framebuffer screenshot (retained)

`m13-framebuffer.png` is a 1280×800 PNG captured from the M13 release build
with QEMU's HMP `screendump` command. The boot output is longer than the screen,
so the build banner scrolled off; the visible screen shows the namespace/IPC
initialization lines, the M12 module load, the KFS/VFS report, scheduler
startup, the ring-3 `init:` output, and the M13 idle banner ending in
`user/mount/PID/network/UTS/IPC namespaces active`. The serial capture is
`m13-framebuffer-serial.log`; it records build `10:22:58Z`, the namespace/IPC
lines, the module load, KFS `persistent counter=1`, and the complete idle
banner. The full command is recorded in
[`evidence/stage1/m13-environment.txt`](../evidence/stage1/m13-environment.txt);
it is the M12 topology with `build/release/kernel.iso`, the
`/tmp/opencode/m13shot.*` paths, and a wait for `M13 boot complete` before:

```bash
(echo 'screendump /tmp/opencode/m13shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m13shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m13shot.ppm \
    /tmp/opencode/m13-framebuffer.png
```

SHA-256: `00c951718b09242706df056d0f4cf33f6283efd16cb4365a1d5eeceda7162667`
(PNG) and
`f225e6dbdc25341d9ac221cd746cbf9c17afda4441f7137da690ce466b3a0adb`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M12 framebuffer screenshot

`m12-framebuffer.png` is a 1280×800 PNG captured from the M12 release build
with QEMU's HMP `screendump` command. The boot output is longer than the
screen, so the build banner scrolled off; the visible screen starts in the
network-device report and shows `kmod: m12 sample init`, the
`kmod: loaded "m12sample"` line, the loader `active=1/8` report, the per-module
base/text/data ranges, the KFS/VFS report, scheduler startup, the ring-3
`init:` lines, and the M12 idle banner ending in `loadable modules active`.
The serial capture is `m12-framebuffer-serial.log`; it records build
`16:47:21Z`, the loader report, KFS `persistent counter=1`, and the idle
banner. The full command is recorded in
[`evidence/stage1/m12-environment.txt`](../evidence/stage1/m12-environment.txt);
the essential sequence is:

```bash
rm -f /tmp/opencode/m12shot.sock /tmp/opencode/m12shot.ppm \
      /tmp/opencode/m12shot-serial.log /tmp/opencode/m12shot-swap.img \
      /tmp/opencode/m12shot-kfs.img /tmp/opencode/m12shot-vblk.img
truncate -s 16M /tmp/opencode/m12shot-swap.img
truncate -s 16M /tmp/opencode/m12shot-kfs.img
truncate -s 16M /tmp/opencode/m12shot-vblk.img
qemu-system-x86_64 -accel tcg,thread=single -cpu max -M q35 -m 512M \
    -smp 4 -display none \
    -monitor unix:/tmp/opencode/m12shot.sock,server=on,wait=off \
    -serial file:/tmp/opencode/m12shot-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -device piix3-ide,id=ide \
    -drive id=swap,if=none,format=raw,file=/tmp/opencode/m12shot-swap.img \
    -device ide-hd,drive=swap,bus=ide.0,unit=0 \
    -drive id=kfs,if=none,format=raw,file=/tmp/opencode/m12shot-kfs.img \
    -device ide-hd,drive=kfs,bus=ide.0,unit=1 \
    -drive id=vblk,if=none,format=raw,file=/tmp/opencode/m12shot-vblk.img \
    -device virtio-blk-pci,drive=vblk,addr=3.0 \
    -device pci-bridge,chassis_nr=1,id=br0,addr=4.0 \
    -device virtio-keyboard-pci,addr=5.0 \
    -netdev user,id=net0 \
    -device virtio-net-pci,netdev=net0,mac=52:54:00:12:34:56,addr=6.0 \
    -netdev user,id=net1 \
    -device e1000,bus=br0,addr=1.0,netdev=net1 \
    -object memory-backend-ram,size=1M,id=ivsh0 \
    -device ivshmem-plain,memdev=ivsh0,bus=br0,addr=2.0 \
    -device intel-iommu,intremap=on \
    -global ICH9-LPC.acpi-pci-hotplug-with-bridge-support=off \
    -device pcie-root-port,id=rp0,addr=7.0,hotplug=on \
    -netdev user,id=net2 \
    -device e1000,id=hot0,netdev=net2,bus=rp0,addr=0 \
    -netdev user,id=net3 \
    -device e1000e,id=eth3,netdev=net3,addr=8.0 \
    -cdrom build/m12-release/kernel.iso -boot order=d &
# wait for "M12 boot complete", then:
(echo 'screendump /tmp/opencode/m12shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m12shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m12shot.ppm \
    /tmp/opencode/m12-framebuffer.png
```

SHA-256: `295eb8cf6db231c206307f0367b1f9e371c4deec8ffd600178ed7b9a3dc47068`
(PNG) and
`b4f0632e50db1800b3d8f7f225c8dc3adf261e8317902a0d5f6b39b2988f46e8`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M11 framebuffer screenshot

`m11-framebuffer.png` is a 1280×800 PNG captured from the M11 release build
with QEMU's HMP `screendump` command. The boot output is longer than the
screen, so the build banner and earliest PCI lines scrolled off; the visible
screen starts below them and shows the e1000 `eth1`/`eth2` lines, the
`net: stack ready` report, the KFS/VFS report, scheduler startup, the ring-3
`init:` lines, and the M11 idle banner ending in
`Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active`. The serial capture is
`m11-framebuffer-serial.log`; it records the build banner, the M10
hotplug/AER/IOMMU lines, the e1000 and net stack lines, and KFS
`persistent counter=1` (some of those lines scrolled off the screen).

The full command is recorded in
[`evidence/stage1/m11-environment.txt`](../evidence/stage1/m11-environment.txt);
the essential sequence is:

```bash
rm -f /tmp/opencode/m11shot.sock /tmp/opencode/m11shot.ppm \
      /tmp/opencode/m11shot-serial.log /tmp/opencode/m11shot-swap.img \
      /tmp/opencode/m11shot-kfs.img /tmp/opencode/m11shot-vblk.img
truncate -s 16M /tmp/opencode/m11shot-swap.img
truncate -s 16M /tmp/opencode/m11shot-kfs.img
truncate -s 16M /tmp/opencode/m11shot-vblk.img
qemu-system-x86_64 -accel tcg,thread=single -cpu max -M q35 -m 512M \
    -smp 4 -display none \
    -monitor unix:/tmp/opencode/m11shot.sock,server=on,wait=off \
    -serial file:/tmp/opencode/m11shot-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -device piix3-ide,id=ide \
    -drive id=swap,if=none,format=raw,file=/tmp/opencode/m11shot-swap.img \
    -device ide-hd,drive=swap,bus=ide.0,unit=0 \
    -drive id=kfs,if=none,format=raw,file=/tmp/opencode/m11shot-kfs.img \
    -device ide-hd,drive=kfs,bus=ide.0,unit=1 \
    -drive id=vblk,if=none,format=raw,file=/tmp/opencode/m11shot-vblk.img \
    -device virtio-blk-pci,drive=vblk,addr=3.0 \
    -device pci-bridge,chassis_nr=1,id=br0,addr=4.0 \
    -device virtio-keyboard-pci,addr=5.0 \
    -netdev user,id=net0 \
    -device virtio-net-pci,netdev=net0,mac=52:54:00:12:34:56,addr=6.0 \
    -netdev user,id=net1 \
    -device e1000,bus=br0,addr=1.0,netdev=net1 \
    -object memory-backend-ram,size=1M,id=ivsh0 \
    -device ivshmem-plain,memdev=ivsh0,bus=br0,addr=2.0 \
    -device intel-iommu,intremap=on \
    -global ICH9-LPC.acpi-pci-hotplug-with-bridge-support=off \
    -device pcie-root-port,id=rp0,addr=7.0,hotplug=on \
    -netdev user,id=net2 \
    -device e1000,id=hot0,netdev=net2,bus=rp0,addr=0 \
    -netdev user,id=net3 \
    -device e1000e,id=eth3,netdev=net3,addr=8.0 \
    -cdrom build/m11-release/kernel.iso -boot order=d &
# wait for "M11 boot complete", then:
(echo 'screendump /tmp/opencode/m11shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m11shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m11shot.ppm \
    /tmp/opencode/m11-framebuffer.png
```

SHA-256: `8f2d2a543403d92d55f1800037c612ca8c084c5297bf7dfb7866c9d3931e080e`
(PNG) and
`0c89f5463e7ca5831801437e2855ddb181a6d0484323b1b8e7b86a1a70cdc4a1`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M10 framebuffer screenshot

`m10-framebuffer.png` is a 1280×800 PNG captured from the M10 release build
with QEMU's HMP `screendump` command. It shows the M10 banner, the PCI device
list with both bridges, the driver report, the KFS/VFS report, scheduler
startup, the ring-3 `init:` lines, and the M10 idle banner ending in
`IOMMU/hotplug/AER active`. The serial capture is
`m10-framebuffer-serial.log`; it records the DMAR/DRHD lines, the IOMMU
`DMA translation=1 ... ir=1` report, the hotplug port, both AER devices, and
KFS `persistent counter=1` (the IOMMU lines scrolled off the visible screen).

The full command is recorded in
[`evidence/stage1/m10-environment.txt`](../evidence/stage1/m10-environment.txt);
the essential sequence is:

```bash
rm -f /tmp/opencode/m10shot.sock /tmp/opencode/m10shot.ppm \
      /tmp/opencode/m10shot-serial.log /tmp/opencode/m10shot-swap.img \
      /tmp/opencode/m10shot-kfs.img /tmp/opencode/m10shot-vblk.img
truncate -s 16M /tmp/opencode/m10shot-swap.img
truncate -s 16M /tmp/opencode/m10shot-kfs.img
truncate -s 16M /tmp/opencode/m10shot-vblk.img
qemu-system-x86_64 -accel tcg,thread=single -cpu max -M q35 -m 512M \
    -smp 4 -display none \
    -monitor unix:/tmp/opencode/m10shot.sock,server=on,wait=off \
    -serial file:/tmp/opencode/m10shot-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -device piix3-ide,id=ide \
    -drive id=swap,if=none,format=raw,file=/tmp/opencode/m10shot-swap.img \
    -device ide-hd,drive=swap,bus=ide.0,unit=0 \
    -drive id=kfs,if=none,format=raw,file=/tmp/opencode/m10shot-kfs.img \
    -device ide-hd,drive=kfs,bus=ide.0,unit=1 \
    -drive id=vblk,if=none,format=raw,file=/tmp/opencode/m10shot-vblk.img \
    -device virtio-blk-pci,drive=vblk,addr=3.0 \
    -device pci-bridge,chassis_nr=1,id=br0,addr=4.0 \
    -device virtio-keyboard-pci,addr=5.0 \
    -netdev user,id=net0 \
    -device virtio-net-pci,netdev=net0,mac=52:54:00:12:34:56,addr=6.0 \
    -netdev user,id=net1 \
    -device e1000,bus=br0,addr=1.0,netdev=net1 \
    -object memory-backend-ram,size=1M,id=ivsh0 \
    -device ivshmem-plain,memdev=ivsh0,bus=br0,addr=2.0 \
    -device intel-iommu,intremap=on \
    -global ICH9-LPC.acpi-pci-hotplug-with-bridge-support=off \
    -device pcie-root-port,id=rp0,addr=7.0,hotplug=on \
    -netdev user,id=net2 \
    -device e1000,id=hot0,netdev=net2,bus=rp0,addr=0 \
    -netdev user,id=net3 \
    -device e1000e,id=eth3,netdev=net3,addr=8.0 \
    -cdrom build/m10-release/kernel.iso -boot order=d &
# wait for "M10 boot complete", then:
(echo 'screendump /tmp/opencode/m10shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m10shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m10shot.ppm \
    /tmp/opencode/m10shot.png
```

SHA-256: `69f551a3ea8deb918327f1120f3b2237f37ab44c02d9d448b72c0b4f8c997d1a`
(PNG) and
`781f9ee8a9dd1bccb4d58cafd65d87f8c6e28848aabdd5af187c8a10b64a4787`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M9 framebuffer screenshot

`m9-framebuffer.png` is a 1280×800 PNG captured from the M9 release build with
QEMU's HMP `screendump` command. It shows the M9 banner, the `pci: bridge [4]`
line with the preserved I/O/memory/prefetchable windows, the driver report, the
ring-3 `init:` lines, and the M9 idle banner. The serial capture is
`m9-framebuffer-serial.log`.

The full command is recorded in
[`evidence/stage1/m9-environment.txt`](../evidence/stage1/m9-environment.txt);
the essential sequence is:

```bash
rm -f /tmp/opencode/m9shot.sock /tmp/opencode/m9shot.ppm \
      /tmp/opencode/m9shot-serial.log /tmp/opencode/m9shot-swap.img \
      /tmp/opencode/m9shot-kfs.img /tmp/opencode/m9shot-vblk.img
truncate -s 16M /tmp/opencode/m9shot-swap.img
truncate -s 16M /tmp/opencode/m9shot-kfs.img
truncate -s 16M /tmp/opencode/m9shot-vblk.img
qemu-system-x86_64 -accel tcg,thread=single -cpu max -M q35 -m 512M \
    -smp 4 -display none \
    -monitor unix:/tmp/opencode/m9shot.sock,server=on,wait=off \
    -serial file:/tmp/opencode/m9shot-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -device piix3-ide,id=ide \
    -drive id=swap,if=none,format=raw,file=/tmp/opencode/m9shot-swap.img \
    -device ide-hd,drive=swap,bus=ide.0,unit=0 \
    -drive id=kfs,if=none,format=raw,file=/tmp/opencode/m9shot-kfs.img \
    -device ide-hd,drive=kfs,bus=ide.0,unit=1 \
    -drive id=vblk,if=none,format=raw,file=/tmp/opencode/m9shot-vblk.img \
    -device virtio-blk-pci,drive=vblk,addr=3.0 \
    -device pci-bridge,chassis_nr=1,id=br0,addr=4.0 \
    -device virtio-keyboard-pci,addr=5.0 \
    -netdev user,id=net0 \
    -device virtio-net-pci,netdev=net0,mac=52:54:00:12:34:56,addr=6.0 \
    -netdev user,id=net1 \
    -device e1000,bus=br0,addr=1.0,netdev=net1 \
    -object memory-backend-ram,size=1M,id=ivsh0 \
    -device ivshmem-plain,memdev=ivsh0,bus=br0,addr=2.0 \
    -cdrom build/m9-release/kernel.iso -boot order=d &
# wait for "M9 boot complete", then:
(echo 'screendump /tmp/opencode/m9shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m9shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m9shot.ppm \
    /tmp/opencode/m9shot.png
```

SHA-256: `b8508eb55036183d74e7097e9802c3bb35ca64e55f681ae29b279485096acef2`
(PNG) and
`f0aa01a6c8d2dd20c7c365dd5b359197879d1a4613a7890e6f22c9bcf61a7631`
(serial). The in-kernel `fb.pixels` and `fb.console` tests satisfy the
framebuffer gate independently in all four configurations.

## M8 framebuffer screenshot (retained)

The framebuffer gate is the in-kernel `fb.pixels`, `fb.console`, and
`display.vga` tests. A screenshot is supplementary visual evidence captured
from the M8 release build with QEMU's HMP `screendump` command.

```bash
rm -f /tmp/opencode/m8shot.sock /tmp/opencode/m8shot.ppm \
      /tmp/opencode/m8shot-serial.log /tmp/opencode/m8shot-swap.img \
      /tmp/opencode/m8shot-kfs.img /tmp/opencode/m8shot-vblk.img
truncate -s 16M /tmp/opencode/m8shot-swap.img
truncate -s 16M /tmp/opencode/m8shot-kfs.img
truncate -s 16M /tmp/opencode/m8shot-vblk.img
qemu-system-x86_64 -accel tcg,thread=single -cpu max -M q35 -m 512M \
    -smp 4 -display none \
    -monitor unix:/tmp/opencode/m8shot.sock,server=on,wait=off \
    -serial file:/tmp/opencode/m8shot-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -device piix3-ide,id=ide \
    -drive id=swap,if=none,format=raw,file=/tmp/opencode/m8shot-swap.img \
    -device ide-hd,drive=swap,bus=ide.0,unit=0 \
    -drive id=kfs,if=none,format=raw,file=/tmp/opencode/m8shot-kfs.img \
    -device ide-hd,drive=kfs,bus=ide.0,unit=1 \
    -drive id=vblk,if=none,format=raw,file=/tmp/opencode/m8shot-vblk.img \
    -device virtio-blk-pci,drive=vblk \
    -device virtio-keyboard-pci \
    -netdev user,id=net0 \
    -device virtio-net-pci,netdev=net0,mac=52:54:00:12:34:56 \
    -cdrom build/m8-release/kernel.iso -boot order=d &
qpid=$!

for i in $(seq 1 480); do
    if grep -q 'M8 boot complete' /tmp/opencode/m8shot-serial.log 2>/dev/null; then
        break
    fi
    sleep 0.25
done
grep -q 'M8 boot complete' /tmp/opencode/m8shot-serial.log

(echo 'screendump /tmp/opencode/m8shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/opencode/m8shot.sock
ffmpeg -y -loglevel error -i /tmp/opencode/m8shot.ppm \
    /tmp/opencode/m8shot.png
sha256sum /tmp/opencode/m8shot.png
kill "$qpid" 2>/dev/null || true
wait "$qpid" 2>/dev/null || true
```

The recorded image is
[`m8-framebuffer.png`](../evidence/stage1/m8-framebuffer.png), 1280×800, SHA-256
`32c4150e5b8044d94a59a7bc5ce6e5443efe7b75555704e36fa880c63cb0d370`. It shows
the PCI device list, the four bound drivers, the display report, the KFS
format/fsck and `persistent counter=1`, the VFS report, ring-3 init, and the M8
idle banner. The matching serial capture is
[`m8-framebuffer-serial.log`](../evidence/stage1/m8-framebuffer-serial.log),
SHA-256 `4739ce7af8c00237d4f141a54eaa2045ee9a5c4a4924a582207cf24d60f3bf18`.
It is a separate release boot on a fresh virtio-blk image, not a byte-for-byte
copy of either persistence log.

The earlier M7 screenshot procedure and image remain in the M7 evidence record
as historical material; the M7 image is not overwritten.

## M7 framebuffer screenshot (retained)

The framebuffer gate is the in-kernel `fb.pixels` and `fb.console` readback
tests. A screenshot is supplementary visual evidence captured from the M7
release build with QEMU's HMP `screendump` command.

```bash
rm -f /tmp/m7shot.sock /tmp/m7shot.ppm /tmp/m7shot-serial.log \
      /tmp/m7shot-swap.img /tmp/m7shot-kfs.img
truncate -s 16M /tmp/m7shot-swap.img
truncate -s 16M /tmp/m7shot-kfs.img
qemu-system-x86_64 -accel tcg,thread=single -cpu max -M q35 -m 512M \
    -smp 4 -display none \
    -monitor unix:/tmp/m7shot.sock,server=on,wait=off \
    -serial file:/tmp/m7shot-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -device piix3-ide,id=ide \
    -drive id=swap,if=none,format=raw,file=/tmp/m7shot-swap.img \
    -device ide-hd,drive=swap,bus=ide.0,unit=0 \
    -drive id=kfs,if=none,format=raw,file=/tmp/m7shot-kfs.img \
    -device ide-hd,drive=kfs,bus=ide.0,unit=1 \
    -cdrom build/release/kernel.iso -boot order=d -net none &
qpid=$!

for i in $(seq 1 240); do
    if grep -q 'M7 boot complete' /tmp/m7shot-serial.log 2>/dev/null; then
        break
    fi
    sleep 0.25
done
grep -q 'M7 boot complete' /tmp/m7shot-serial.log

(echo 'screendump /tmp/m7shot.ppm'; sleep 3; echo 'quit') | \
    timeout 15 socat - UNIX-CONNECT:/tmp/m7shot.sock
ffmpeg -y -loglevel error -i /tmp/m7shot.ppm /tmp/m7shot.png
sha256sum /tmp/m7shot.png
kill "$qpid" 2>/dev/null || true
wait "$qpid" 2>/dev/null || true
```

The HMP path was used after a QMP attempt timed out without producing the PPM.
The recorded image is
[`m7-framebuffer.png`](../evidence/stage1/m7-framebuffer.png), 1280×800, SHA-256
`baaef846c4d2fe14900d73a84505b42167d91a70a1efe8f2c1b61d878464375d`. It shows
the four-module snapshot, block devices, KFS fsck and
`persistent counter=1`, the VFS report, ring-3 init, and the M7 banner. The
matching serial capture is
[`m7-framebuffer-serial.log`](../evidence/stage1/m7-framebuffer-serial.log),
SHA-256 `83c50d730b358c8084b09bf9924ac2391c1f895ace142b71d066ae13e5fef95b`.
It is a separate release boot on a fresh KFS image, not a byte-for-byte copy of
either persistence log.

The earlier M6 screenshot procedure and image remain in the M6 evidence record
as historical material; the M6 image is not overwritten.
