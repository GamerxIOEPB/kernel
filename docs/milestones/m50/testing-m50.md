## M50 test cases

M50 adds tests 371–377. Tests 1–370 and their assertions are unchanged at the
behavior level, with retained live-ABI bound checks updated to the 85-call
table; the M49 bound remains 85, the M48 bound 82, the M47 bound 77, the
M45/M46 bounds 76, the M44 bound 75, the M42/M43 bounds 73, and the M24–M41
bounds 71. The seven M50 tests run in all four ordinary cells and the Secure
Boot self-test cell. M50 keeps the ABI at 85: `mount` remains 27 and `umount`
remains 28, with `MS_RDONLY`, `MS_BIND`, and `MS_REC` selecting the new
semantics. It adds no Limine module (16), no module path, and no kernel-linked
user bytes, and keeps `VFS_MAX_MOUNTS` at 32. `/bin/mounttest` is
initramfs-only and drives six scenarios plus the ABI/leak check.

| # | Test | Coverage |
| --- | --- | --- |
| 371 | `mount.bind_dir` | Runs `m50-bind-dir` on a fresh tmpfs at `/m50-run`. Mounts a source directory onto a target, checks inode identity, observes a source update through the bind, keeps an open file readable after a bind-only unmount, and confirms the original target reappears while the source stays mounted. A read-only bind rejects writable open, unlink, and mkdir with `-EROFS`. A recursive bind exposes a nested source tmpfs, and repeated directory binds exhaust the mount table with at least eight successes followed by `-ENOSPC`. |
| 372 | `mount.bind_file` | Runs `m50-bind-file`. A file bind preserves inode identity and size, reads the source contents, keeps an open descriptor valid after unbinding, restores the target, and routes a write through the bind back to the source inode. A read-only file bind permits reads and rejects writable open, truncate, and chmod with `-EROFS`. |
| 373 | `mount.bind_ns` | Runs `m50-bind-ns`. The parent creates a bind, forks, and the child unshares a mount namespace. The child inherits the bind, removes it without affecting the parent, remounts its own view, and reads through the source references; the parent still sees its bind and can remount after the child exits. The test checks namespace isolation, source-reference validity, IPC coordination, and balanced syscall counters at teardown. |
| 374 | `mount.overlay_read` | Runs `m50-overlay-read` with two lower directories and an upper/work pair on one tmpfs. An upper file shadows both lowers, the first lower wins when only lowers overlap, each layer contributes unique files, and the merged directory has exactly five entries. The lower layer is unchanged. Rejections cover a bind into the overlay's own subtree, five lowers, an overlay used as a lower, the same directory for upper and work, and an upper/work pair split across two superblocks. |
| 375 | `mount.overlay_copyup` | Runs `m50-overlay-copyup`. Opening a lower file for write with `O_TRUNC` copies it and its missing parent directory into the upper layer before the write; the merged read sees the new data, the upper path exists, and the lower file still contains its original bytes. Creating a new file through the overlay lands in the upper layer and is absent from the lower. |
| 376 | `mount.overlay_whiteout` | Runs `m50-overlay-whiteout`. A lower file is visible before unlink; unlink hides it, creates `/up/.wh.hide`, and leaves the lower and unrelated upper files intact. A pre-seeded `.wh..wh..opq` in the upper subdirectory hides both lower children while an upper child remains visible. Merged listings exclude whiteout and opaque marker names. |
| 377 | `syscall.m50_table` | Pins `UAPI_SYSCALL_MAX == UAPI_SYSCALL_M50_MAX == 85`, the M49/M48/M47/M46/M45/M44/M41/M24 bounds, `mount == 27`, `umount == 28`, and the `MS_RDONLY`/`MS_BIND`/`MS_REC` values, then checks handler addresses, names, and two kernel-context `-EPERM` invocations. It requires exact zero mount, superblock, inode, dentry, and file deltas; unchanged reference counts; balanced open/close and mount/umount deltas; and balanced mapped/unmapped and page-allocation/free deltas across the section. |

The M50 section prints:

```text
[INFO] m50: refs mounts=... superblocks=... inodes=... dentries=... files=... sb_refs=... inode_refs=... dentry_refs=... file_refs=...
[INFO] m50: leak deltas mounts=0 superblocks=0 inodes=0 dentries=0 files=0 opens=... closes=... mounts=... umounts=... pages_alloc=... pages_free=...
[INFO] m50: syscall table count=85 abi=85 mount=27 umount=28 flags=1/4096/16384
```

Each scenario also prints a one-line ring-3 result such as
`m50: bind-dir ok recursive=1 readonly=1 exhaustion=<n>`,
`m50: bind-file ok identity=1 readonly=1 unbind=open-safe`,
`m50: bind-ns ok inherited=1 isolated=1 source-refs=1`,
`m50: overlay-read ok lowers=2 merged=5 shadows=1 order=1`,
`m50: overlay-copyup ok file=1 parents=1 lower=stable`, and
`m50: overlay-whiteout ok file=1 opaque=1 upper=stable`.

The leak check captures its baseline after `/m50-run` is created. Every
scenario mounts a fresh tmpfs there and unmounts it at the end, so all of its
files, dentries, and inodes disappear with the superblock. The exact-zero
mount, superblock, inode, dentry, and file deltas and the unchanged reference
counts are stronger than the M49 open/close balance alone; they catch a bind
or overlay that leaks a mount record or holds a temporary inode/dentry ref.

### Running the M50 matrix

The four ordinary cells and the test-anchor Secure Boot cell share one frozen
self-test build:

```bash
make -j4 BUILD_DIR=build/m50-final-selftest SELFTEST=1 all iso secureboot-iso
BUILD_DIR=build/m50-final-selftest TIMEOUT=300 \
    tools/test-qemu.sh bios tcg normal
BUILD_DIR=build/m50-final-selftest TIMEOUT=300 \
    tools/test-qemu.sh bios kvm normal
BUILD_DIR=build/m50-final-selftest TIMEOUT=300 \
    tools/test-qemu.sh uefi tcg normal
BUILD_DIR=build/m50-final-selftest TIMEOUT=300 \
    tools/test-qemu.sh uefi kvm normal
BUILD_DIR=build/m50-final-selftest TIMEOUT=900 \
    ISO=build/m50-final-selftest/kernel-secureboot.iso \
    tools/test-qemu.sh uefi kvm secureboot
```

Every 377-test cell must report `[TEST] summary: 377 passed, 0 failed`,
`[TEST] exit: PASS`, all seven M50 PASS lines, the `m50: refs` line, the
`m50: leak deltas` line, and no FAIL. The release tree is separate:

```bash
make -j4 BUILD_DIR=build/m50-final-release SELFTEST=0 all iso
BUILD_DIR=build/m50-final-release TIMEOUT=360 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m50-final-release TIMEOUT=240 \
    tools/test-qemu.sh uefi kvm release
```

The release cells must reach the M50 banner with `ABI=1..85 count=85`, the
complete thread-group sentence, and the start of the bind-mount/overlay
sentence (the kernel log record is capped at 1,023 bytes), with no `[TEST]`
marker. M50 adds no boot-time device or module dependency.

| Gate item | Result | Evidence |
| --- | --- | --- |
| Bind directory and recursive view | **PASS** | `mount.bind_dir`; inode identity, source-update visibility, nested-tmpfs recursion, bind-only unmount with an open file, target restoration, and at least eight successful binds before `-ENOSPC`. |
| Bind file identity and permissions | **PASS** | `mount.bind_file`; shared inode/size, write-through to the source, open-file survival across unbind, and `-EROFS` for writable open, truncate, and chmod on a read-only bind. |
| Cross-namespace bind | **PASS** | `mount.bind_ns`; child inherits, removes, and remounts without changing the parent view, and source references remain usable after the child exits. |
| Overlay read and order | **PASS** | `mount.overlay_read`; upper shadows lowers, first lower wins, merged listing is deterministic, lower bytes are unchanged, and layer-limit, self-layer, same-directory, split-superblock, and bind-cycle cases are rejected. |
| Overlay copy-up | **PASS** | `mount.overlay_copyup`; file and parent copy-up, `O_TRUNC` ordering, upper visibility, lower stability, and new-file placement in the upper layer. |
| Overlay whiteout and opacity | **PASS** | `mount.overlay_whiteout`; `.wh.` hides one lower file, `.wh..wh..opq` hides lower children, upper entries survive, and listings exclude marker names. |
| Leak accounting | **PASS** | `syscall.m50_table`; exact zero mount/superblock/inode/dentry/file deltas, unchanged refs, balanced opens/closes and mounts/umounts, and balanced VM counters. |
| ABI and configuration | **PASS** | `syscall.m50_table`; 85 calls, frozen M24–M49 bounds, `mount`/`umount` at 27/28, flags 1/4096/16384, 16 Limine modules, 32 mounts, `cmdline: m4`, `kaslr: yes`, and `measured_boot: yes`. |
| Full matrix | **PASS** | 377/377 in four ordinary cells and the Secure Boot cell; two release cells idle at the M50 banner with ABI 85; artifacts and hashes in [`evidence/stage1/m50-manifest.txt`](evidence/stage1/m50-manifest.txt). |
| Unsupported overlay features | **NOT CLAIMED** | No metacopy, index directories, NFS export, user xattrs, persistent upper layers across reboot, mount propagation, `pivot_root`, remount, or full overlayfs compatibility. |
