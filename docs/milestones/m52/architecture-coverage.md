## Coverage instrumentation ownership

`kernel/coverage.c` owns the runtime collector and `include/kernel/coverage.h`
is its contract. The collector is deliberately outside the M37 function-entry
instrumentation and trace-pc instrumentation: its entry points carry
`no_instrument_function` and `no_sanitize_coverage`, and the callback uses no
stack canary so it can run before the bootstrap `%fs` guard exists. The host
audit lists the callback as a documented canary exception.

Coverage keys are `(range_id << 56) | (offset + 1)`. Range 0 is the kernel
image and its offset is measured from `__kernel_start`; module ranges are
registered by `module_loader.c` with the loaded text start and end and removed
on unload. A dump is only a transport format: it records the runtime base and
the range table so the host tool can rebase kernel and module PCs without
assuming a KASLR slide.

The collector is lossy by construction. Each CPU owns bounded four-way tables;
a full set evicts one way in round-robin order and increments `lost_pcs` or
`lost_edges`. The global unique-edge bitmap is hashed and therefore is a
unique-bit estimate, not a collision-free set. The dump records both loss
counters and the checksum protects the serialized records from truncation.
