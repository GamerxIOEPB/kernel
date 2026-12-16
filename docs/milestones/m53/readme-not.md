## What M53 does not do

M53 adds a deterministic, coverage-guided campaign and a host watchdog, not a
proof of security. It does not claim exhaustive or minimal input coverage,
optimal mutation scheduling, hardware or firmware fuzzing, signed-module
mutation, remote network service fuzzing, filesystem journal replay, or that a
clean campaign proves the absence of bugs. The corpus and mutation count are
bounded, the coverage edge bitmap is a hashed estimate from M52, and serial
`KEEP` records are the only corpus transport. The in-kernel watchdog is a
deadline checked between inputs, while a driver that stops responding is
bounded by the host runner's wall-clock timeout and a fresh boot. Triage
minimization is demonstrated on a recorded synthetic `CRSH` input, not on
every possible fault. The recorded dedicated fuzz cell is BIOS/KVM; no
BIOS/TCG or UEFI fuzz cell is claimed. The 4 KiB view is read-only
instrumentation and is not part of the stable ABI; no syscall, Limine module,
persistent guest corpus, or network fuzzing service is added.
