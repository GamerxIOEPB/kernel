## What M50 does not do

M50 implements reference binds and a bounded overlay, not full overlayfs. It
does not implement metacopy, index directories, NFS export, user xattrs,
persistent overlay upper layers across reboot, mount propagation, or
`pivot_root`; the upper layer is an ordinary tmpfs/KFS directory and its
whiteout convention is the documented `.wh.` subset. Nested bind views are
resolved through the shared source tree rather than replicated mount records,
and read-only enforcement is at the VFS operation boundary, not a general
immutable-file guarantee. The mount table remains 32 entries and the overlay
pool four mounts; there is no dynamic remount, no mount-option
reconfiguration, and no test claims complete container-root isolation or
Linux overlayfs compatibility.
