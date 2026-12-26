## What M54 does not do

M54 adds bounded performance probes, recorded budgets, and a CI contract, not a
universal performance guarantee, hardware certification, or a proof that no
regression exists outside the measured probes. A budget is a regression alarm
for the recorded tree and host cell, and TCG and KVM baselines are kept
separate because their timing characteristics differ. The probes are bounded
to a small fixed sample count and measure the recorded boot, VFS, loopback,
futex, and virtio-blk paths; they do not claim scheduler fairness, network
throughput, filesystem throughput, or multi-host benchmarking.

Hosted CI runners may not expose `/dev/kvm`, so the workflow records that
limitation and skips KVM cells there. KVM, the full fuzz campaign, and the
performance budget gate run on a self-hosted or nightly runner only when KVM is
available; a skipped hosted KVM cell is not evidence of KVM coverage. The
hosted fuzz smoke campaign runs from its own nightly cron workflow rather than
push/PR CI, so a push run does not claim fuzz coverage. The synthetic
over-budget failure demonstrates the budget tool's failure path, not a real
regression in the kernel. CI logs and uploaded artifacts are evidence only for
the recorded run, commit, runner, and configuration.

M54 keeps the ABI at 85 and adds no syscall, Limine module, module path, or
kernel-linked user bytes. `/bin/perfprobe` is an initramfs-only helper, and
`/perfprobe.out` is a transient probe file removed during the test. The CI
workflow, local parity script, and performance budget tool are host-side
automation; they do not change the kernel's runtime security or isolation
boundary.
