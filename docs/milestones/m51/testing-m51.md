## M51 test cases

M51 adds tests 378–383. Tests 1–377 and their assertions are unchanged at the
behavior level, with retained live-ABI bound checks updated to the 85-call
table; the M50/M49 bounds remain 85, M48 82, M47 77, M45/M46 76, M44 75,
M42/M43 73, and M24–M41 71. The six M51 tests run in all four ordinary cells
and the Secure Boot self-test cell. M51 keeps the ABI at 85 and adds no
syscall, no Limine module (16), no module path, and no kernel-linked user
bytes. The new interfaces are kernel-side: `irq_set_affinity()` /
`irq_get_affinity()` for routed legacy GSIs, `irq_set_msi_affinity()` /
`irq_get_msi_affinity()` for bound MSI/MSI-X vectors, and the test-only
`acpi_pci_load_test_aml()` / `acpi_pci_restore_live()` fixture hooks.

| # | Test | Coverage |
| --- | --- | --- |
| 378 | `irq.affinity_set` | Finds the live e1000 route (GSI 21, vector 83, root pin B), routes it with `{CPU0,CPU1}`, and verifies that the mask and CPU0's APIC ID are recorded and programmed. Moves the route to CPU1 and checks the I/O APIC destination, then rejects an empty mask, `0xFFFFFFFF`, an offline CPU, and a mask containing CPU1 plus the offline CPU. Each rejection leaves the CPU1 mask and destination unchanged. Restores `{CPU0,CPU1}`, prints the route report, unroutes, and confirms get/set fail afterward. |
| 379 | `irq.affinity_delivery` | Enables the e1000 interrupt, generates a real interrupt on CPU0, and moves GSI 21 to CPU1. A second interrupt must increment CPU1's per-vector delivery counter while CPU0's delta stays at most one for the documented in-flight tolerance; total GSI deliveries must also advance. Observed old-CPU delta is zero in every cell. |
| 380 | `irq.msi_affinity` | Enables e1000e MSI at vector 83 on the current CPU, moves it to CPU1, and checks the recorded mask, destination APIC ID, and either the MSI address destination or the IOMMU IRTE. Real e1000e traffic must advance CPU1's counter with an old-CPU delta of at most one. Then binds the five-entry MSI-X table at vector 83, moves it to CPU2 through the device-level update, verifies every entry's destination or the IRTE, and confirms the vector is unbound on disable. |
| 381 | `acpi.bridge_prt` | Dumps the live route table (128 root entries, zero bridge entries on q35), then loads a test-only AML fixture with bridge `PBRG` (`_BBN=1`) and link `LNK1` (`_CRS` GSI 33, level, active-low). Resolves `01:01.0` pin A through the bridge table, requires `source=bridge`, `gsi=33`, `link=LNK1`, and `bridge=PBRG`, and confirms `pci_legacy_route_info()` agrees. Restores live routing and rechecks the entry count. |
| 382 | `acpi.prt_fallback` | Loads a root-only fixture and resolves the e1000's swizzled bridge pin through the root table to GSI 21, `source=root`, link `LNK2`; then loads a fixture with no matching route and requires the standard swizzle to select GSI 10 from the device's `irq_line=0x0a` with `source=swizzle`. Restores live routing and confirms GSI 21 is selected again. |
| 383 | `syscall.m51_table` | Pins `UAPI_SYSCALL_MAX == UAPI_SYSCALL_M51_MAX == 85`, the M50/M49/M48/M47/M46/M45/M44/M41/M24 bounds, `mount == 27`, `umount == 28`, and `set_tid_address == 85`, then checks the live call count, validity of 85 and invalidity of 86, the handler address, and the `set_tid_address` name. M51 adds no syscall. The harness separately enforces 16 Limine module paths. |

The M51 section prints:

```text
[INFO] acpi: PCI routing entries=128 bridge=0 root=128
[INFO] m51: live prt entries=128 bridge=0 root=128 device=01:01.0 pin=A
[INFO] m51: bridge prt device=01:01.0 pin=A gsi=33 link=LNK1 bridge=PBRG source=bridge
[INFO] m51: prt fallback root device=01:01.0 pin=A bridge_pin=B gsi=21 source=root
[INFO] m51: prt fallback swizzle device=01:01.0 pin=A gsi=10 irq_line=0xa source=swizzle
[INFO] m51: live fallback restored entries=128 bridge=0 source=2 gsi=21
[INFO] m51: affinity set gsi=21 vector=83 source=2 mask=0x3 cpu=0 apic=0
[INFO] m51: affinity delivery gsi=21 vector=83 old_cpu=0 old_delta=0 new_cpu=1 new_delta=1..2 count=...
[INFO] m51: msi affinity vector=83 cpu_old=0 old_delta=0 cpu_new=1 new_delta=1 irte=3 iommu_ir=1 count=...
[INFO] m51: msix affinity vector=83 cpu=2 apic=2 entries=5 irte=3
[INFO] m51: syscall table count=85 abi=85 affinity_no_syscall=1
[INFO] irq: route source=root gsi=21 vector=83 cpu=... apic=... pin=B bus=0 slot=4 deliveries=...
[INFO] irq: msi source=msi vector=83 cpu=... apic=... deliveries=...
```

The live q35 firmware exposes only root `_PRT` entries, so the bridge source
is proven by the AML fixture rather than by the emulated firmware. Every cell
restores the live 128-entry table after the fixture tests. The affinity tests
reuse the real e1000 INTx route and the real e1000e MSI/MSI-X device; they do
not synthesize delivery counters.

### Running the M51 matrix

The four ordinary cells and the test-anchor Secure Boot cell share one frozen
self-test build:

```bash
make -j8 BUILD_DIR=build/m51-final-selftest SELFTEST=1 all iso secureboot-iso
BUILD_DIR=build/m51-final-selftest TIMEOUT=300 \
    tools/test-qemu.sh bios tcg normal
BUILD_DIR=build/m51-final-selftest TIMEOUT=300 \
    tools/test-qemu.sh bios kvm normal
BUILD_DIR=build/m51-final-selftest TIMEOUT=300 \
    tools/test-qemu.sh uefi tcg normal
BUILD_DIR=build/m51-final-selftest TIMEOUT=300 \
    tools/test-qemu.sh uefi kvm normal
BUILD_DIR=build/m51-final-selftest TIMEOUT=900 \
    ISO=build/m51-final-selftest/kernel-secureboot.iso \
    tools/test-qemu.sh uefi kvm secureboot
```

Every 383-test cell must report `[TEST] summary: 383 passed, 0 failed`,
`[TEST] exit: PASS`, all six M51 PASS lines, the live `acpi: PCI routing`
count, the bridge/root/swizzle fixture lines, and no FAIL. The release tree is
separate:

```bash
make -j8 BUILD_DIR=build/m51-final-release SELFTEST=0 all iso
BUILD_DIR=build/m51-final-release TIMEOUT=360 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m51-final-release TIMEOUT=240 \
    tools/test-qemu.sh uefi kvm release
```

The release cells must reach the M51 banner with `ABI=1..85 count=85` and the
interrupt-affinity/per-bridge sentence near the start of the 1,023-byte log
message, with no `[TEST]` marker. The banner is intentionally longer than the
log record; the sentence is placed before the truncation point.

| Gate item | Result | Evidence |
| --- | --- | --- |
| Legacy-GSI affinity and validation | **PASS** | `irq.affinity_set`; `{CPU0,CPU1}` records both CPUs and programs CPU0, CPU1 moves the destination, and empty/all-ones/offline/selected-offline masks leave the route unchanged. |
| Real legacy delivery follows the mask | **PASS** | `irq.affinity_delivery`; the e1000 interrupt increments CPU1's per-vector counter and total GSI deliveries after the move, with an old-CPU delta at most one (observed zero). |
| MSI and MSI-X destination update | **PASS** | `irq.msi_affinity`; e1000e MSI moves to CPU1 and delivers there, IRTE 3 is updated with remapping enabled, and the five-entry MSI-X table is moved to CPU2 through the device-level update. |
| Per-bridge `_PRT` resolution | **PASS** | `acpi.bridge_prt`; the `PBRG` fixture resolves `01:01.0` pin A through `LNK1` to GSI 33 with `source=bridge`, and live routing is restored. |
| Root and swizzle fallback | **PASS** | `acpi.prt_fallback`; the root fixture selects GSI 21 through the swizzled bridge pin, the unmatched fixture selects GSI 10 from `irq_line=0xa` with `source=swizzle`, and live routing is restored. |
| ABI and configuration | **PASS** | `syscall.m51_table`; 85 calls, frozen M24–M50 bounds, no new syscall, 16 Limine modules, `cmdline: m4`, `kaslr: yes`, and `measured_boot: yes`. |
| Full matrix | **PASS** | 383/383 in four ordinary cells and the Secure Boot cell; two release cells idle at the M51 banner with ABI 85; artifacts and hashes in [`evidence/stage1/m51-manifest.txt`](evidence/stage1/m51-manifest.txt). |
| Unsupported IRQ features | **NOT CLAIMED** | No automatic balancing, IRQ isolation/nohz, GSI sharing, hotplug `_PRT` reparse, per-vector independent MSI-X affinity, or IOMMU interrupt-remapping changes. |
