## What M50 actually does

- Extends the VFS mount record with a kind, a read-only view, and a serial, and
  adds `MS_BIND`, `MS_REC`, and `MS_RDONLY` to `mount`. A bind resolves its
  source through the caller's mount namespace and root, references the source
  superblock and dentry tree without copying data, supports directory and file
  targets, and unmounts only the bind. A recursive bind exposes the source
  subtree, including nested source mounts, through one shared-tree view; cycles
  and unbounded recursion are rejected with `-EINVAL`. A read-only bind
  rejects writes, truncate, chmod, create, mkdir, unlink, rmdir, and rename
  with `-EROFS` without changing the source mount.
- Adds an `overlay` filesystem type with one to four `lowerdir` entries, one
  `upperdir`, and one `workdir`, all on tmpfs or KFS. Lookups read the upper
  layer first and then the lowers in configured order; directory reads merge
  layers deterministically. A writable open or truncate copies the file and
  missing parent directories into the upper layer before the operation, and
  the lower layer stays unchanged. Unlink and rmdir create `.wh.` whiteouts;
  `.wh..wh..opq` marks an opaque directory that hides all lower entries.
  Mount validation rejects more than four lowers, a lower that is itself an
  overlay superblock, an upper/work pair that is the same directory or lives on
  different superblocks, and a bind cycle. Overlay mounts use a synthetic
  superblock and consume the existing 32-mount pool; the ABI remains 85 and
  `mount`/`umount` keep numbers 27 and 28.
- Runs seven M50 tests through the initramfs-only `/bin/mounttest`: directory,
  file, and cross-namespace binds; overlay read, copy-up, and whiteout; and
  the ABI/leak check. The directory test also covers read-only bind enforcement,
  recursive bind visibility, bind-only unmount with an open file, and mount
  table exhaustion; the overlay read test covers the layer limit, split
  superblock, self-layer, and bind-cycle rejections.
