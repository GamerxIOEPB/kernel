## What M51 actually does

- Parses per-bridge ACPI `_PRT` packages and keys routes by bus, slot,
  function, and pin. A bridge package is associated with its bus through
  `_BBN`, the root PCI HID (`PNP0A03`/`PNP0A08`), or bus 0; link names resolve
  through the link device's `_CRS` interrupt descriptor or `_UID`. Route
  resolution walks the parent bridges, tries the bridge table first, then the
  root `_PRT`, then the standard swizzle, and records `bridge`, `root`, or
  `swizzle` as the source. Every route is dumped with bus, slot, function,
  pin, GSI, link, and bridge.
- Adds bounded affinity for routed legacy GSIs and bound MSI/MSI-X vectors.
  A mask must be nonempty, contain only online CPUs, and fit
  `KERNEL_MAX_CPUS`; the full selected set is recorded and the lowest selected
  CPU's APIC ID is programmed into the I/O APIC entry. MSI updates the message
  destination, MSI-X updates every table entry (or the IOMMU IRTE), and
  disabling the vector unbinds it. There is no automatic balancing.
- Uses the existing q35 e1000 behind `pci-bridge` for real INTx delivery and
  the `00:08.0` e1000e for MSI/MSI-X. The live firmware exposes 128 root
  `_PRT` entries and no bridge table, so the per-bridge path is proved by an
  AML fixture with `PBRG` (`_BBN=1`) and `LNK1`/GSI 33; fallback cells prove
  root GSI 21 and swizzle GSI 10 before restoring live routing.
