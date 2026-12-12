## What M51 does not do

M51 adds deterministic affinity and per-bridge `_PRT` parsing, not an IRQ
manager. It does not implement automatic balancing, IRQ isolation or nohz,
GSI sharing/refcounting, per-bridge hotplug `_PRT` reparse, per-vector
independent MSI-X affinity beyond the device-level update, or IOMMU
interrupt-remapping changes. The lowest selected CPU is a fixed policy, not a
general affinity scheduler, and a mask containing any offline CPU is rejected
rather than narrowed. The live q35 cells exercise root `_PRT` only; the
bridge-table path is fixture evidence. The route dump is bounded to 256
entries, and the tests do not claim shared-GSI ownership or exclusive
allocation.
