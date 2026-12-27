# Architecture

The kernel is a freestanding monolithic x86-64 kernel loaded by Limine under
BIOS and UEFI64. It owns its physical allocator, page tables, heap, scheduler,
VFS, drivers, networking stack, loadable modules, and isolation policy. The
current tree exposes a custom 85-call syscall ABI and 403 in-kernel self-tests.

This section is the design reference. For build commands and verification
procedures, use the [testing section](../testing/README.md); for current
delivery state and limitations, use the [status section](../status/README.md).

## How the kernel is organized

| Area | Design summary | Detailed page |
| --- | --- | --- |
| Boot and memory | Limine requests, PIE/KASLR relocation, physical frame allocator, 4-level page tables, VMAs, page cache, reclaim, swap | [Boot path and memory management](boot-and-memory.md) |
| Storage, devices, networking | VFS, tmpfs/initramfs/KFS, overlays, PCI and drivers, IOMMU, virtio, display, loopback TCP/UDP stack | [Storage, devices, and networking](storage-and-devices.md) |
| Modules and isolation | Loadable modules, keyring and revocation, namespaces, SysV IPC, virtualization, live patching, lockdown, hardening | [Modules, isolation, and hardening](modules-and-isolation.md) |
| Core subsystems | Logging, CPU state, exceptions, interrupts, timers, SMP, scheduler, tracing, containers, ELF/syscalls/init, panic, console | [Core subsystems](subsystems.md) |
| Build and ownership | Compilation model, source map, coverage/fuzz/CI ownership, milestone ownership boundaries | [Build and ownership](build-and-ownership.md) |
| Evolution | Milestone-by-milestone architectural growth from M0 through M54 | [Architecture evolution](evolution.md) |

## Cross-cutting design rules

- **Kernel owns memory:** the kernel snapshots Limine data and reclaims
  bootloader memory before tests run. Per-process user page tables are paired
  with a full kernel PML4, W^X/NX is enforced, and user copies use checked
  SMAP-aware helpers.
- **Ring 3 is explicit:** user programs are separate ELFs, never linked into
  the kernel. The kernel loads them into user VMAs, validates `ET_EXEC` images,
  and mediates execution through the syscall table and signals.
- **Privilege and measurement are observable:** audit records, lockdown levels,
  Secure Boot discovery, TPM measurement, keyring state, module signatures, and
  speculation controls are reported and tested rather than assumed.
- **Test-only facilities stay bounded:** self-test boot tokens, panic/canary
  variants, coverage/fuzz builds, and initramfs-only probe helpers are isolated
  from release builds or kept outside the stable ABI.

## Where to look next

- For the boot path and page-table layout, start with
  [Boot path and memory management](boot-and-memory.md).
- For the scheduler and syscall/process model, see [Core subsystems](subsystems.md).
- For filesystems, devices, and networking, see
  [Storage, devices, and networking](storage-and-devices.md).
- For hardening, modules, and isolation, see
  [Modules, isolation, and hardening](modules-and-isolation.md).
- For file-level build ownership and milestone boundaries, see
  [Build and ownership](build-and-ownership.md).
