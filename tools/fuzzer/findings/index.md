# Fuzz findings

## panic-3e62bd7e7f3d

- kind: kernel-panic
- detail: detail: ring-3 init process did not exit
- status: fixed in kernel/sched.c: a new thread now completes the on_cpu handoff with interrupts disabled before enabling them; verified 12/12 runs of this window and a clean 80000-op campaign
- window: seed=0x000000005eed2026 start=40000 count=2000
- log: `/home/abhinav/Projects/kernel/tools/fuzzer/findings/panic-3e62bd7e7f3d/log.txt`

