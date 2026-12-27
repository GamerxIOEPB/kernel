# Panic and failure-path verification

Failure-path, panic, canary, and module-canary procedures retained from the recorded milestones. Current panic and canary commands are in [build and run](build-and-run.md).

## Failure-path verification

### M0 injection logs

The two M0 failure-injection logs are retained unchanged and are **not**
regressions in the final tree. They came from temporary injection builds:

- [`failure-ktest.log`](../evidence/stage1/failure-ktest.log): a temporary
  `KTEST_ASSERT(0)` in `m0_test_printf`, producing
  `[TEST] lib.printf ... FAIL`, summary `12 passed, 1 failed`, exit `FAIL`,
  QEMU status 35, and harness exit 1.
- [`failure-panic.log`](../evidence/stage1/failure-panic.log): a temporary
  `kpanic("intentional M0 failure-path verification")` after `boot_report()`,
  producing the panic banner, QEMU status 35, and harness exit 1.

Both injections were removed before the final M0 build. Confirm there is no
M0-style injection in the current source tree:

```bash
grep -R "TEMPORARY FAULT INJECTION\|KTEST_ASSERT(0)" kernel || true
```

The current tree contains the intentional `m1_panic_injection()` path, but it is
compiled only under `CONFIG_PANIC_TEST` and is reached only after all 217 tests
pass. It is the panic-mode test, not a hidden self-test failure.

### M1 panic mode

The M1 panic evidence remains in
[`m1-panic-bios-tcg.log`](../evidence/stage1/m1-panic-bios-tcg.log). That run was
captured from the M1 build and is not replaced by the M8 panic log.

## M7 panic procedure (retained)

The panic build runs all 96 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make PANIC_TEST=1 -j"$(nproc)" iso
BUILD_DIR=build/panic-test ISO=build/panic-test/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m7-dev (2026-10-28T12:21:19Z)`. The harness accepts
it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m7_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m7-dev (2026-10-28T12:21:19Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80024c10
state: cs=0x8 rflags=0x10046 rsp=0xffffffff8092cf90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff80024c10 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff800268ae m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8003733a kernel_selftests_run+0x7ca
[TRACE] #3 0xffffffff80012a1e kmain+0x2be
[TRACE] #4 0xffffffff800373e3 _start.hang+0x0
*** SYSTEM HALTED ***
```

CR3 is the kernel PML4 physical address (`0x7f000` in this run), not a
Limine-owned table. The panic occurs with all four CPUs online, the scheduler
started by the M4 tests, and the M7 VFS/KFS layers exercised; the stack is the
main kernel stack, which is what the frame-pointer unwinder supports. IST-stack
tracing is not implemented. Evidence:
[`m7-panic-bios-tcg.log`](../evidence/stage1/m7-panic-bios-tcg.log), SHA-256
`8ed0edd00be5658637dc880d4867c0ab6757725009be40dce1a5d6c8516a45d4`.

The earlier M6 panic run (`m6-panic-bios-tcg.log`, build `10:44:11Z`, 82
tests) remains byte-for-byte unchanged as historical evidence.

## M8 panic procedure (retained)

The panic build runs all 108 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m8-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m8-panic TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m8-dev (2026-10-29T06:27:00Z)`. The harness accepts
it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] virtio.net ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m8-dev (2026-10-29T06:27:00Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80029d90
state: cs=0x8 rflags=0x10046 rsp=0xffffffff8093bf90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff80029d90 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8002ba2e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8003e761 kernel_selftests_run+0x8c1
[TRACE] #3 0xffffffff80015c5e kmain+0x2be
[TRACE] #4 0xffffffff8003e803 _start.hang+0x0
*** SYSTEM HALTED ***
```

CR3 is the kernel PML4 physical address (`0x7f000` in this run), not a
Limine-owned table. The panic occurs with all four CPUs online, the scheduler
started, the VFS/KFS layers exercised, and the PCI/driver/virtio tests complete.
The stack is the main kernel stack, which the frame-pointer unwinder supports.
IST-stack tracing is not implemented. Evidence:
[`m8-panic-bios-tcg.log`](../evidence/stage1/m8-panic-bios-tcg.log), SHA-256
`f2710f783b70cba433852a2823724cdbc7814b9338521ca612b65668fda38528`.

The earlier M7 panic run (`m7-panic-bios-tcg.log`, build `12:21:19Z`, 96
tests) remains byte-for-byte unchanged as historical evidence.

## M9 panic procedure

The panic build runs all 114 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m9-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m9-panic TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m9-dev (2026-10-30T09:46:43Z)`. The harness accepts
it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] dma.stress ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m9-dev (2026-10-30T09:46:43Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff8002ccd0
state: cs=0x8 rflags=0x10046 rsp=0xffffffff80944f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff8002ccd0 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8002e96e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80044076 kernel_selftests_run+0x946
[TRACE] #3 0xffffffff80016fde kmain+0x2be
[TRACE] #4 0xffffffff80044113 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, and the PCI/bridge/resource/INTx tests complete. Evidence:
[`m9-panic-bios-tcg.log`](../evidence/stage1/m9-panic-bios-tcg.log), SHA-256
`09a63c69a9ef5b077d311d893ead026b521aaf98c0150f6acfd8b37c389a1188`.

The earlier M8 panic run (`m8-panic-bios-tcg.log`, build `06:27:00Z`, 108
tests) remains byte-for-byte unchanged as historical evidence.

## M10 panic procedure

The panic build runs all 122 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m10-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m10-panic TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m10-dev (2026-10-31T16:46:22Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] pci.aer_recover ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m10-dev (2026-10-31T16:46:22Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80031f70
state: cs=0x8 rflags=0x10046 rsp=0xffffffff8094cf90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff80031f70 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff80033c0e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80049481 kernel_selftests_run+0x9f1
[TRACE] #3 0xffffffff8001842c kmain+0x2cc
[TRACE] #4 0xffffffff80049523 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, and the IOMMU/hotplug/AER tests complete. Evidence:
[`m10-panic-bios-tcg.log`](../evidence/stage1/m10-panic-bios-tcg.log), SHA-256
`05eab82ac9b60b79817e0336f75f68ed6084da4a108ac6516b92ca48e9780bcc`.

The earlier M9 panic run (`m9-panic-bios-tcg.log`, build `09:46:43Z`, 114
tests) remains byte-for-byte unchanged as historical evidence.

## M11 panic procedure

The panic build runs all 136 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m11-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m11-panic TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m11-dev (2026-11-01T09:54:31Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m11_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m11-dev (2026-11-01T09:54:31Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff8003ec20
state: cs=0x8 rflags=0x10046 rsp=0xffffffff809dbf90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff8003ec20 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff800408be m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8005621e kernel_selftests_run+0xb0e
[TRACE] #3 0xffffffff80018dac kmain+0x2cc
[TRACE] #4 0xffffffff800562c3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, and the M11 network
stack and ring-3 socket program exercised. Evidence:
[`m11-panic-bios-tcg.log`](../evidence/stage1/m11-panic-bios-tcg.log), SHA-256
`a1d855b6928efb8c2198cc489e5730f32593e407ba94c96bc708ba79da1e0562`.

The earlier M10 panic run (`m10-panic-bios-tcg.log`, build `16:46:22Z`, 122
tests) remains byte-for-byte unchanged as historical evidence.

## M12 panic procedure

The panic build runs all 145 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m12-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m12-panic TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m12-dev (2026-11-01T16:46:41Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] module.init_fail ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m12-dev (2026-11-01T16:46:41Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80043a30
state: cs=0x8 rflags=0x10046 rsp=0xffffffff809e4f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff80043a30 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff800456ce m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8005b11c kernel_selftests_run+0xbcc
[TRACE] #3 0xffffffff80018db1 kmain+0x2d1
[TRACE] #4 0xffffffff8005b1c3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, and all nine M12 module tests passed. The
log contains 145 `PASS` lines and no `FAIL` line; the panic is injected before
the summary line, so the evidence is the PASS count plus the panic report.
Evidence:
[`m12-panic-bios-tcg.log`](../evidence/stage1/m12-panic-bios-tcg.log), SHA-256
`d32d5e6571d295cabd0f35a8b27c2f1c69efa25c0d2abbc38b17007147f1288f`.

The earlier M11 panic run (`m11-panic-bios-tcg.log`, build `09:54:31Z`, 136
tests) remains byte-for-byte unchanged as historical evidence.

## M13 panic procedure (retained)

The panic build runs all 154 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/panic-test TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m13-dev (2026-11-03T10:21:59Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m13_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m13-dev (2026-11-03T10:21:59Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff8004b4b0
state: cs=0x8 rflags=0x10046 rsp=0xffffffff80a18f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff8004b4b0 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8004d14e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80062c3a kernel_selftests_run+0xc8a
[TRACE] #3 0xffffffff8001998c kmain+0x2ec
[TRACE] #4 0xffffffff80062ce3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the nine M12 module tests complete, and the
nine M13 namespace/IPC tests complete. The log contains 154 `PASS` lines and no
`FAIL` line; the panic is injected before the summary line, so the evidence is
the PASS count plus the panic report. Evidence:
[`m13-panic-bios-tcg.log`](../evidence/stage1/m13-panic-bios-tcg.log), SHA-256
`9686d6dbb913b78087314257597760adfda9270b6157308acf0ac7441725c896`.

The earlier M12 panic run (`m12-panic-bios-tcg.log`, build `16:46:41Z`, 145
tests) remains byte-for-byte unchanged as historical evidence.

## M14 panic procedure (retained)

The panic build runs all 162 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/panic-test TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m14-dev (2026-11-04T09:02:01Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m14_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m14-dev (2026-11-04T09:02:01Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff8004fe60
state: cs=0x8 rflags=0x10046 rsp=0xffffffff80a20f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff8004fe60 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff80051afe m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80067675 kernel_selftests_run+0xd35
[TRACE] #3 0xffffffff80019f8c kmain+0x2ec
[TRACE] #4 0xffffffff80067713 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the nine M12 module tests complete, the
nine M13 namespace/IPC tests complete, and the eight M14 EEVDF tests complete.
The log contains 162 `PASS` lines and no `FAIL` line; the panic is injected
before the summary line, so the evidence is the PASS count plus the panic
report. Evidence:
[`m14-panic-bios-tcg.log`](../evidence/stage1/m14-panic-bios-tcg.log), SHA-256
`957defd5b079d3ef9aed88208cbfab2cb1d5f3514431b52ab91d165cb64f8a1a`.

The M13 panic run (`m13-panic-bios-tcg.log`, build `10:21:59Z`, 154 tests)
remains byte-for-byte unchanged as historical evidence.

## M15 panic procedure (retained)

The panic build runs all 172 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/panic-test TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m15-dev (2026-11-04T17:00:58Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m15_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m15-dev (2026-11-04T17:00:58Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80053e50
state: cs=0x8 rflags=0x10046 rsp=0xffffffff80a47f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff80053e50 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff80055aee m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8006b74b kernel_selftests_run+0xe0b
[TRACE] #3 0xffffffff80019fa5 kmain+0x305
[TRACE] #4 0xffffffff8006b7f3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the nine M12 module tests complete, the
nine M13 namespace/IPC tests complete, the eight M14 EEVDF tests complete, and
the ten M15 tracing tests complete.
The log contains 172 `PASS` lines and no `FAIL` line; the panic is injected
before the summary line, so the evidence is the PASS count plus the panic
report. Evidence:
[`m15-panic-bios-tcg.log`](../evidence/stage1/m15-panic-bios-tcg.log), SHA-256
`890bd85fe6b410358a6ee632886273e7e9940525d8ae866e091b33bfdfa0526b`.

The M14 panic run (`m14-panic-bios-tcg.log`, build `09:02:01Z`, 162 tests)
remains byte-for-byte unchanged as historical evidence.

## M16 panic procedure

The panic build runs all 180 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m16-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m16-panic TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m16-dev (2026-11-05T10:11:27Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m16_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m16-dev (2026-11-05T10:11:27Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80058aa0
state: cs=0x8 rflags=0x10046 rsp=0xffffffff80a64f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
registers: rax=0x39 rbx=0x0 rcx=0x500 rdx=0x4
registers: rsi=0x13fc rdi=0xffffffff80088220 rbp=0xffffffff80a64fb0
registers: r8=0x0 r9=0x320 r10=0x320 r11=0x0
registers: r12=0x0 r13=0x0 r14=0x0 r15=0x0
[TRACE] exception stack
[TRACE] #0 0xffffffff80058aa0 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8005a73e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80070436 kernel_selftests_run+0xeb6
[TRACE] #3 0xffffffff8001b87f kmain+0x31f
[TRACE] #4 0xffffffff800704d3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the nine M12 module tests complete, the
nine M13 namespace/IPC tests complete, the eight M14 EEVDF tests complete, the
ten M15 tracing tests complete, and the eight M16 container tests complete.
The log contains 180 `PASS` lines and no `FAIL` line; the panic is injected
before the summary line, so the evidence is the PASS count plus the panic
report. Evidence:
[`m16-panic-bios-tcg.log`](../evidence/stage1/m16-panic-bios-tcg.log), SHA-256
`c903fc2bb2df8407c51298bf5a96c868a20a7db8fdc379b942ac662b251fd4c7`.

The M15 panic run (`m15-panic-bios-tcg.log`, build `17:00:58Z`, 172 tests)
remains byte-for-byte unchanged as historical evidence.

## M17 panic procedure

The panic build runs all 186 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m17-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m17-panic TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m17-dev (2026-11-06T06:52:36Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m17_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m17-dev (2026-11-06T06:52:36Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff8005bf60
state: cs=0x8 rflags=0x10046 rsp=0xffffffff80a69f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
registers: rax=0x39 rbx=0x0 rcx=0x500 rdx=0x4
registers: rsi=0x13fc rdi=0xffffffff8008c600 rbp=0xffffffff80a69fb0
registers: r8=0x0 r9=0x320 r10=0x320 r11=0x0
registers: r12=0x0 r13=0x0 r14=0x0 r15=0x0
[TRACE] exception stack
[TRACE] #0 0xffffffff8005bf60 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8005dbfe m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8007397b kernel_selftests_run+0xf3b
[TRACE] #3 0xffffffff8001bb7f kmain+0x31f
[TRACE] #4 0xffffffff80073a23 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the nine M12 module tests complete, the
nine M13 namespace/IPC tests complete, the eight M14 EEVDF tests complete, the
ten M15 tracing tests complete, the eight M16 container tests complete, and the
six M17 filesystem-view tests complete. The log contains 186 `PASS` lines and
no `FAIL` line; the panic is injected before the summary line, so the evidence
is the PASS count plus the panic report. Evidence:
[`m17-panic-bios-tcg.log`](../evidence/stage1/m17-panic-bios-tcg.log), SHA-256
`90fbca5ebb5549145867fa3099d1ed1fa705c3d89f38f1183de22994ce4d1bcb`.

The M16 panic run (`m16-panic-bios-tcg.log`, build `10:11:27Z`, 180 tests)
remains byte-for-byte unchanged as historical evidence.

## M18 panic procedure

The panic build runs all 193 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m19-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m19-panic TIMEOUT=240 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m18-dev (2026-11-06T16:45:29Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] vmx.guest_reclaim ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m18-dev (2026-11-06T16:45:29Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff8005ea50
state: cs=0x8 rflags=0x10046 rsp=0xffffffff80a6df90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
registers: rax=0x39 rbx=0x0 rcx=0x500 rdx=0x4
registers: rsi=0x13fc rdi=0xffffffff8008ff68 rbp=0xffffffff80a6dfb0
registers: r8=0x0 r9=0x320 r10=0x320 r11=0x0
registers: r12=0x0 r13=0x0 r14=0x0 r15=0x0
[TRACE] exception stack
[TRACE] #0 0xffffffff8005ea50 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff800606ee m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80076513 kernel_selftests_run+0xfd3
[TRACE] #3 0xffffffff8001d96c kmain+0x34c
[TRACE] #4 0xffffffff800765b3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the M12 module tests complete, the M13
namespace/IPC tests complete, the M14 EEVDF tests complete, the M15 tracing
tests complete, the M16 container tests complete, the M17 filesystem-view tests
complete, and the seven M18 virtualization tests complete. This is a BIOS/TCG
run, so the M18 tests exercised the unsupported VMX path before the panic. The
log contains 193 `PASS` lines and no `FAIL` line; the panic is injected before
the summary line, so the evidence is the PASS count plus the panic report.
Evidence:
[`m18-panic-bios-tcg.log`](../evidence/stage1/m18-panic-bios-tcg.log), SHA-256
`9661350bbaca06f34b90672e176fc0a65b4164b09ec273d777b5ee50b2cd542e`.

The M17 panic run (`m17-panic-bios-tcg.log`, build `06:52:36Z`, 186 tests)
remains byte-for-byte unchanged as historical evidence.

## M19 panic procedure

The panic build runs all 202 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m19-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m19-panic TIMEOUT=600 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m19-dev (2026-11-07T06:23:26Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] hardening.image_policy ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m19-dev (2026-11-07T06:23:26Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80062610
[TRACE] #0 0xffffffff80062610 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff800642ae m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8007a191 kernel_selftests_run+0x1091
[TRACE] #3 0xffffffff8001eb5a kmain+0x36a
[TRACE] #4 0xffffffff8007a233 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the M12–M18 tests complete, and the nine
M19 live-patch/audit/lockdown/hardening tests complete. The lockdown policy is
at CONFIDENTIALITY when the fault is injected, but the injection is outside the
test list and is unaffected. The log contains 202 `PASS` lines and no `FAIL`
line; the panic is injected before the summary line, so the evidence is the
PASS count plus the panic report. Evidence:
[`m19-panic-bios-tcg.log`](../evidence/stage1/m19-panic-bios-tcg.log), 41,947
bytes, SHA-256
`c17fe2a58cf7519dbedfe9074546f1d1410a805e9826dafeef00e4d8dd05228c`.

The M18 panic run (`m18-panic-bios-tcg.log`, build `16:45:29Z`, 193 tests)
remains byte-for-byte unchanged as historical evidence.

## M20 panic procedure

The panic build runs all 207 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m20-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m20-panic TIMEOUT=300 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m20-dev (2026-11-07T08:24:06Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m20_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m20-dev (2026-11-07T08:24:06Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80062910
[TRACE] #0 0xffffffff80062910 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff800645ae m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8007bac3 kernel_selftests_run+0x1103
[TRACE] #3 0xffffffff8001ebda kmain+0x36a
[TRACE] #4 0xffffffff8007bb63 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the M12–M19 tests complete, and the five
M20 user-visible audit/lockdown tests complete. The lockdown policy is at
CONFIDENTIALITY when the fault is injected, but the injection is outside the
test list and is unaffected. The log contains 207 `PASS` lines and no `FAIL`
line; the panic is injected before the summary line, so the evidence is the
PASS count plus the panic report. Evidence:
[`m20-panic-bios-tcg.log`](../evidence/stage1/m20-panic-bios-tcg.log), 42,890
bytes, SHA-256
`406eb573c003c2c362e700b5ad45ab186a6fa5232ecd6e56364c3d5d3161cbd8`.

The M19 panic run (`m19-panic-bios-tcg.log`, build `06:23:26Z`, 202 tests)
remains byte-for-byte unchanged as historical evidence.

## M21 panic procedure

The panic build runs all 211 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m21-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m21-panic TIMEOUT=300 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m21-dev (2026-11-07T17:24:38Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m21_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m21-dev (2026-11-07T17:24:38Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff800633d0
[TRACE] #0 0xffffffff800633d0 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8006506e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8007e862 kernel_selftests_run+0x1162
[TRACE] #3 0xffffffff8001f657 kmain+0x377
[TRACE] #4 0xffffffff8007e903 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the M12–M20 tests complete, and the four
M21 boot-lockdown/audit-persistence tests complete. The lockdown policy is at
CONFIDENTIALITY when the fault is injected, but the injection is outside the
test list and is unaffected. The log contains 211 `PASS` lines and no `FAIL`
line; the panic is injected before the summary line, so the evidence is the
PASS count plus the panic report. Evidence:
[`m21-panic-bios-tcg.log`](../evidence/stage1/m21-panic-bios-tcg.log), 43,943
bytes, SHA-256
`91390d491f2bc8aca80185f47aeaa8db139ef4b7e06fa826b026052da2d9eed1`.

The M20 panic run (`m20-panic-bios-tcg.log`, build `08:24:06Z`, 207 tests)
remains byte-for-byte unchanged as historical evidence.

## M22 panic procedure

The panic build runs all 215 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m22-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m22-panic TIMEOUT=300 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m22-dev (2026-11-08T08:50:17Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] user.m22_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m22-dev (2026-11-08T08:50:17Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80063b90
[TRACE] #0 0xffffffff80063b90 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8006582e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80081e01 kernel_selftests_run+0x11c1
[TRACE] #3 0xffffffff8001fd17 kmain+0x377
[TRACE] #4 0xffffffff80081ea3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic occurs with all four CPUs online, the scheduler started, the VFS/KFS
layers exercised, the IOMMU/hotplug/AER tests complete, the M11 network stack
and ring-3 socket program exercised, the M12–M21 tests complete, and the four
M22 rotation/streaming tests complete. The log contains 215 `PASS` lines and no
`FAIL` line; the panic is injected before the summary line, so the evidence is
the PASS count plus the panic report. Evidence:
[`m22-panic-bios-tcg.log`](../evidence/stage1/m22-panic-bios-tcg.log), 44,839
bytes, SHA-256
`946d92a683cbc0415bdc4569b01a7b9f11c9b55a47a6a3957a8b77b291109028`.

The M21 panic run (`m21-panic-bios-tcg.log`, build `17:24:38Z`, 211 tests)
remains byte-for-byte unchanged as historical evidence.

## M23 panic and canary procedure

The panic build runs all 217 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m23-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m23-panic TIMEOUT=900 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m23-dev (2026-11-08T09:50:23Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] stack.instrumentation ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m23-dev (2026-11-08T09:50:23Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80066f70
[TRACE] #0 0xffffffff80066f70 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff80068dfe m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8008676a kernel_selftests_run+0x11fa
[TRACE] #3 0xffffffff800209c1 kmain+0x381
[TRACE] #4 0xffffffff80086813 _start.hang+0x0
*** SYSTEM HALTED ***
```

The log contains 217 `PASS` lines and no `FAIL` line; the panic is injected
before the summary line, so the evidence is the PASS count plus the panic
report. Evidence:
[`m23-panic-bios-tcg.log`](../evidence/stage1/m23-panic-bios-tcg.log), 45,214
bytes, SHA-256
`6a9f258f6170600b1db5a0c5675b6cefeb5712910dd687ac5b3eb2581b966f8c`.

The canary build runs the same 217 tests and then deliberately overwrites the
8-byte compiler canary slot after a 32-byte probe array:

```bash
make -j4 BUILD_DIR=build/m23-canary PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m23-canary TIMEOUT=900 tools/test-qemu.sh bios tcg canary
```

The recorded canary build is `m23-dev (2026-11-08T09:52:39Z)`. Selected
output:

```text
[TEST] stack.instrumentation ... PASS
[INFO] [TEST] panic.canary ... ARMED

*** KERNEL PANIC ***
build: m23-dev (2026-11-08T09:52:39Z)
reason: stack canary corrupted
detail: stack canary corrupted (return=0xffffffff8003d8d9 failures=1)
[TRACE] current stack
[TRACE] #0 0xffffffff8003d8c8 stack_protector_fail+0x28
[TRACE] #1 0xffffffff8003d8d9 __stack_chk_fail+0x9
[TRACE] #2 0xffffffff8006f6c2 m23_canary_overflow_probe.constprop.0+0x42
[TRACE] #3 0xffffffff8006facc m23_canary_panic_probe+0x1c
[TRACE] #4 0xffffffff8008676a kernel_selftests_run+0x11fa
[TRACE] #5 0xffffffff800209c1 kmain+0x381
[TRACE] #6 0xffffffff80086813 _start.hang+0x0
*** SYSTEM HALTED ***
```

The failure count is exactly one, `__stack_chk_fail` appears in the trace, and
the overflow helper is named. Evidence:
[`m23-canary-bios-tcg.log`](../evidence/stage1/m23-canary-bios-tcg.log), 44,876
bytes, SHA-256
`a92f8661e5e2afcf0c8f465e6263c05fee77d26bffebe71266ebb50ba15fa270`.

The M22 panic run (`m22-panic-bios-tcg.log`, build `08:50:17Z`, 215 tests)
remains byte-for-byte unchanged as historical evidence.

## M24 panic and canary procedure

The M24 panic build runs all 222 tests and, only if they pass, arms the
deliberate unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/panic-test TIMEOUT=900 tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m24-dev (2026-11-09T07:53:21Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m24-dev (2026-11-09T07:53:21Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80067aa0
[TRACE] exception stack
[TRACE] #0 0xffffffff80067aa0 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8006998e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8008895c kernel_selftests_run+0x126c
[TRACE] #3 0xffffffff80020b6b kmain+0x38b
[TRACE] #4 0xffffffff80088a13 _start.hang+0x0
*** SYSTEM HALTED ***
```

The log contains 222 `PASS` lines and no `FAIL` line; the panic is injected
before the summary line, so the evidence is the PASS count plus the panic
report. Evidence:
[`m24-panic-bios-tcg.log`](../evidence/stage1/m24-panic-bios-tcg.log), 47,298
bytes, SHA-256
`ed9fff2007b4b773f413c5d58682533bc91286d7d77d03535fe2fc74b1aa4049`.

The kernel canary build runs the same 222 tests and then deliberately
overwrites the 8-byte compiler canary slot after a 32-byte probe array:

```bash
make -j4 BUILD_DIR=build/canary-test PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/canary-test TIMEOUT=900 tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m24-dev (2026-11-09T07:54:56Z)`. Selected
output:

```text
[INFO] [TEST] panic.canary ... ARMED

*** KERNEL PANIC ***
build: m24-dev (2026-11-09T07:54:56Z)
reason: kernel panic
detail: stack canary corrupted (return=0xffffffff80070284 failures=1)
[TRACE] current stack
[TRACE] #0 0xffffffff8003e055 stack_protector_fail+0x55
[TRACE] #1 0xffffffff80070284 m23_canary_overflow_probe.constprop.0+0x44
[TRACE] #2 0xffffffff800706bc m23_canary_panic_probe+0x1c
[TRACE] #3 0xffffffff8008895c kernel_selftests_run+0x126c
[TRACE] #4 0xffffffff80020b6b kmain+0x38b
[TRACE] #5 0xffffffff80088a13 _start.hang+0x0
*** SYSTEM HALTED ***
```

The failure count is exactly one, and the assembly tail jump removes the
`__stack_chk_fail` frame so frame `#1` is the real instrumented caller.
Evidence:
[`m24-canary-bios-tcg.log`](../evidence/stage1/m24-canary-bios-tcg.log), 46,907
bytes, SHA-256
`e354cd549011db55be3c167a817914b08a98555523e7940e5d1ea28f3fd22098`.

The module canary build runs the same 222 tests, loads `m12sample` through the
selftest-only loader entry, and calls `kmod_canary_overflow()`:

```bash
make -j4 BUILD_DIR=build/canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/canary-module-test TIMEOUT=900 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m24-dev (2026-11-09T07:56:41Z)`. Selected
output:

```text
[INFO] [TEST] panic.canary_module ... ARMED

*** KERNEL PANIC ***
build: m24-dev (2026-11-09T07:56:41Z)
reason: kernel panic
detail: stack canary corrupted (return=0xffffffffa0001252 module=m12sample failures=1)
[TRACE] current stack
[TRACE] #0 0xffffffff8003e041 stack_protector_fail+0x41
[TRACE] #1 0xffffffffa0001252 kmod_recovery_saved_ret+0x1f57b24a
[TRACE] #2 0xffffffff800288da kmod_guard_invoke+0x7a
[TRACE] #3 0xffffffff8002b3ff kmod_call+0x15f
[TRACE] #4 0xffffffff80071aee m24_module_canary_panic_probe+0x9e
[TRACE] #5 0xffffffff8008895c kernel_selftests_run+0x126c
[TRACE] #6 0xffffffff80020b6b kmain+0x38b
[TRACE] #7 0xffffffff80088a13 _start.hang+0x0
*** SYSTEM HALTED ***
```

The return address is exactly `m12sample`'s `text_end`
(`0xffffffffa0001000-0xffffffffa0001252`), which is why ownership includes the
end address. Frame `#1` is not resolved to a module symbol because loadable
module symbols are not installed in the kernel symbol table; the panic detail's
`module=m12sample` is the ownership evidence. Evidence:
[`m24-canary-module-bios-tcg.log`](../evidence/stage1/m24-canary-module-bios-tcg.log),
47,166 bytes, SHA-256
`dac36dc93e78532c383d3bc6d2bacefff883a2d1a22ce34ffdc51a879bad0300`.

The M23 panic, canary, and release runs remain byte-for-byte unchanged as
historical evidence.

## M25 panic and canary procedure

The M25 panic build runs all 227 tests and, only if they pass, arms the
deliberate unmapped read at `0xffffffffc0000000`.

```bash
make -j4 BUILD_DIR=build/m25-panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/m25-panic-test TIMEOUT=900 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m25-dev (2026-11-09T17:23:12Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m25-dev (2026-11-09T17:23:12Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80068ba0
[TRACE] exception stack
[TRACE] #0 0xffffffff80068ba0 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8006aa8e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8008b90e kernel_selftests_run+0x12de
[TRACE] #3 0xffffffff8002176b kmain+0x38b
[TRACE] #4 0xffffffff8008b9c3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The log contains 227 `PASS` lines and no `FAIL` line; the panic is injected
before the summary line. Evidence:
[`m25-panic-bios-tcg.log`](../evidence/stage1/m25-panic-bios-tcg.log), 48,333
bytes, SHA-256
`afc0ef9533455926a2739aa1267a48b1054fe4fb2463627224219492a06bec3a`.

The kernel canary build runs the same 227 tests and then deliberately
overwrites the 8-byte compiler canary slot after a 32-byte probe array:

```bash
make -j4 BUILD_DIR=build/m25-canary-test \
    PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m25-canary-test TIMEOUT=900 \
    tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m25-dev (2026-11-09T17:23:25Z)`. Selected
output:

```text
[INFO] [TEST] panic.canary ... ARMED

*** KERNEL PANIC ***
build: m25-dev (2026-11-09T17:23:25Z)
reason: kernel panic
detail: stack canary corrupted (return=0xffffffff80071384 failures=1)
[TRACE] current stack
[TRACE] #0 0xffffffff8003f155 stack_protector_fail+0x55
[TRACE] #1 0xffffffff80071384 m23_canary_overflow_probe.constprop.0+0x44
[TRACE] #2 0xffffffff800717bc m23_canary_panic_probe+0x1c
[TRACE] #3 0xffffffff8008b90e kernel_selftests_run+0x12de
[TRACE] #4 0xffffffff8002176b kmain+0x38b
[TRACE] #5 0xffffffff8008b9c3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The failure count is exactly one, and the assembly tail jump removes the
`__stack_chk_fail` frame so frame `#1` is the real instrumented caller.
Evidence: [`m25-canary-bios-tcg.log`](../evidence/stage1/m25-canary-bios-tcg.log),
47,940 bytes, SHA-256
`2a9efc0b81bf84a2bc5d541a36a3a91d4fe29eac58fd07d6176fb66a7e53e62d`.

The module canary build runs the same 227 tests, loads `m12sample` through the
selftest-only loader entry (which still enforces the M25 signature), and calls
`kmod_canary_overflow()`:

```bash
make -j4 BUILD_DIR=build/m25-canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m25-canary-module-test TIMEOUT=900 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m25-dev (2026-11-09T17:23:40Z)`. Selected
output:

```text
[INFO] [TEST] panic.canary_module ... ARMED

*** KERNEL PANIC ***
build: m25-dev (2026-11-09T17:23:40Z)
reason: kernel panic
detail: stack canary corrupted (return=0xffffffffa0001252 module=m12sample failures=1)
[TRACE] current stack
[TRACE] #0 0xffffffff8003f141 stack_protector_fail+0x41
[TRACE] #1 0xffffffffa0001252 kmod_recovery_saved_ret+0x1f57724a
[TRACE] #2 0xffffffff800294da kmod_guard_invoke+0x7a
[TRACE] #3 0xffffffff8002c1bf kmod_call+0x15f
[TRACE] #4 0xffffffff80072bee m24_module_canary_panic_probe+0x9e
[TRACE] #5 0xffffffff8008b90e kernel_selftests_run+0x12de
[TRACE] #6 0xffffffff8002176b kmain+0x38b
[TRACE] #7 0xffffffff8008b9c3 _start.hang+0x0
*** SYSTEM HALTED ***
```

The return address is exactly `m12sample`'s `text_end`
(`0xffffffffa0001000-0xffffffffa0001252`); frame `#1` is not resolved to a
module symbol because module symbols are not in the kernel symbol table, so
the panic detail's `module=m12sample` is the ownership evidence. Evidence:
[`m25-canary-module-bios-tcg.log`](../evidence/stage1/m25-canary-module-bios-tcg.log),
48,203 bytes, SHA-256
`8d773abd6b3d21b48bb49b31d962a630e6c91b490d8aeebcf6a02820d77f6720`.

The M24 panic, canary, and release runs remain byte-for-byte unchanged as
historical evidence.

## M26 panic and canary procedure

The M26 panic build runs all 233 tests and, only if they pass, arms the
deliberate unmapped read at `0xffffffff7ffff000`. That address is below
`0xffffffff80000000`, so a randomized kernel image can never map it.

```bash
make -j4 BUILD_DIR=build/m26-panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/m26-panic-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m26-dev (2026-11-10T15:14:15Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[INFO] kernel: M26 build m26-dev (2026-11-10T15:14:15Z)
[INFO] m26: kernel ASLR base verified virtual=0xfffffffff517f000 physical=0x1e6f7000 size=11386896 entry_off=0x8dc90
[TEST] syscall.m26_table ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)
*** KERNEL PANIC ***
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xfffffffff51e8aa0
fault: cr2=0xffffffff7ffff000 cr3=0x7f000 ...
[TRACE] #0 0xfffffffff51e8aa0 panic_fault_leaf+0x0
[TRACE] #1 0xfffffffff51eaa1e m1_panic_injection+0x1e
```

The log contains 233 `PASS` lines and no `FAIL` line; the panic is injected
only after the last M26 test passes. Evidence:
[`m26-panic-bios-tcg.log`](../evidence/stage1/m26-panic-bios-tcg.log), 49,293
bytes, SHA-256
`8771dc4487a4de1c3affbaa9fabe2f307ece754a727eed20c242e5c9c294b0be`.

The kernel canary build runs the same 233 tests and then deliberately
corrupts the compiler canary in `m23_canary_overflow_probe`:

```bash
make -j4 BUILD_DIR=build/m26-canary-test \
    PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m26-canary-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m26-dev (2026-11-10T15:16:35Z)`. Selected
output:

```text
[INFO] kernel: M26 build m26-dev (2026-11-10T15:16:35Z)
[INFO] [TEST] panic.canary ... ARMED
*** KERNEL PANIC ***
detail: stack canary corrupted (return=0xffffffffef619314 failures=1)
[TRACE] #0 0xffffffffef5e6e15 stack_protector_fail+0x55
[TRACE] #1 0xffffffffef619314 m23_canary_overflow_probe.constprop.0+0x44
[TRACE] #2 0xffffffffef61974c m23_canary_panic_probe+0x1c
```

Evidence: [`m26-canary-bios-tcg.log`](../evidence/stage1/m26-canary-bios-tcg.log),
48,914 bytes, SHA-256
`75f4c4ab953df3f39ad0dc2a66a974476f8378e078d1d83cbdccfa250af06390`.

The module canary build runs the same 233 tests, loads `m12sample` through the
signature-enforcing self-test boot entry, and calls its overflow probe:

```bash
make -j4 BUILD_DIR=build/m26-canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m26-canary-module-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m26-dev (2026-11-10T15:19:27Z)`. Selected
output:

```text
[INFO] kernel: M26 build m26-dev (2026-11-10T15:19:27Z)
[INFO] [TEST] panic.canary_module ... ARMED
*** KERNEL PANIC ***
detail: stack canary corrupted (return=0xffffffffdb9d4252 module=m12sample failures=1)
[TRACE] #0 0xffffffffbba12e01 stack_protector_fail+0x41
[TRACE] #2 0xffffffffbb9fcc5a kmod_guard_invoke+0x7a
[TRACE] #3 0xffffffffbb9ffb1b kmod_call+0x19b
[TRACE] #4 0xffffffffbba46bae m24_module_canary_panic_probe+0x9e
```

Evidence:
[`m26-canary-module-bios-tcg.log`](../evidence/stage1/m26-canary-module-bios-tcg.log),
49,172 bytes, SHA-256
`835278216dff04b72e66e4f7c8780add467d7e9346097dd70b7a96475ca8ef6f`.

The module frame is still not resolved to a module symbol because module
symbols are not installed in the kernel symbol table; `module=m12sample` in
the panic detail is the ownership evidence. All three builds were linked from
the final M26 source, and each log has exactly 233 test PASS lines with no
FAIL before its expected panic.

## M27 panic and canary procedure

The M27 panic build runs all 239 tests, including the six KPTI tests and the
final `kpti:` transition report, and only then arms the deliberate unmapped
read at `0xffffffff7ffff000`. That address is below `0xffffffff80000000`, so a
randomized kernel image can never map it.

```bash
make -j4 BUILD_DIR=build/m27-panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/m27-panic-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m27-dev (2026-11-11T11:34:25Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](build-and-run.md#result-contract). Selected output:

```text
[INFO] kernel: M27 build m27-dev (2026-11-11T11:34:25Z)
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xffffffffd5a20000,0xffffffffd5a21000) idt=0xffffffffd5aef000
[TEST] syscall.m27_table ... PASS
[INFO] kpti: roots created=52 destroyed=52 supervisor_pages=12168 user_pages=130 user_entries=3174 user_returns=3174
[TEST] panic.injection ... ARMED (deliberate page fault)
*** KERNEL PANIC ***
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffffd5a89f20
fault: cr2=0xffffffff7ffff000 cr3=0x7f000 ...
[TRACE] #0 0xffffffffd5a89f20 panic_fault_leaf+0x0
[TRACE] #1 0xffffffffd5a8be9e m1_panic_injection+0x1e
```

The log contains 239 `PASS` lines and no `FAIL` line; the panic is injected
only after the last M27 test passes. Evidence:
[`m27-panic-bios-tcg.log`](../evidence/stage1/m27-panic-bios-tcg.log), 51,044
bytes, SHA-256
`2b75b15a42601689ffc173b3e3971d749d1aaeb516f678bd4c3b047424465045`.

The kernel canary build runs the same 239 tests and then deliberately
corrupts the compiler canary in `m23_canary_overflow_probe`:

```bash
make -j4 BUILD_DIR=build/m27-canary-test \
    PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m27-canary-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m27-dev (2026-11-11T11:34:39Z)`. Selected
output:

```text
[INFO] kernel: M27 build m27-dev (2026-11-11T11:34:39Z)
[INFO] [TEST] panic.canary ... ARMED
*** KERNEL PANIC ***
detail: stack canary corrupted (return=0xffffffffe96df794 failures=1)
[TRACE] #0 0xffffffffe96ad295 stack_protector_fail+0x55
[TRACE] #1 0xffffffffe96df794 m23_canary_overflow_probe.constprop.0+0x44
[TRACE] #2 0xffffffffe96dfbcc m23_canary_panic_probe+0x1c
```

Evidence: [`m27-canary-bios-tcg.log`](../evidence/stage1/m27-canary-bios-tcg.log),
50,649 bytes, SHA-256
`8d1d9cab820de749bc106f9910e08440dd417d56ee094371aafafc455bdc101a`.

The module canary build runs the same 239 tests, loads `m12sample` through the
signature-enforcing self-test boot entry, and calls its overflow probe:

```bash
make -j4 BUILD_DIR=build/m27-canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m27-canary-module-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m27-dev (2026-11-11T11:34:56Z)`. Selected
output:

```text
[INFO] kernel: M27 build m27-dev (2026-11-11T11:34:56Z)
[INFO] [TEST] panic.canary_module ... ARMED
*** KERNEL PANIC ***
detail: stack canary corrupted (return=0xffffffffea093252 module=m12sample failures=1)
[TRACE] #0 0xffffffffca0d3281 stack_protector_fail+0x41
[TRACE] #2 0xffffffffca0bd05a kmod_guard_invoke+0x7a
[TRACE] #3 0xffffffffca0bff1b kmod_call+0x19b
[TRACE] #4 0xffffffffca10702e m24_module_canary_panic_probe+0x9e
```

Evidence:
[`m27-canary-module-bios-tcg.log`](../evidence/stage1/m27-canary-module-bios-tcg.log),
50,910 bytes, SHA-256
`c310525f6e28953a3373aedc45ef3f70d98bf0c75cadc8b745a8d46a4b97ed0c`.

The module frame is still not resolved to a module symbol because module
symbols are not installed in the kernel symbol table; `module=m12sample` in
the panic detail is the ownership evidence. All three builds were linked from
the final M27 source, and each log has exactly 239 test PASS lines with no
FAIL before its expected panic.

## M28 panic and canary procedure

The M28 panic build runs all 245 tests, including the six PCID tests and the
final KPTI/PCID reports, and then executes the deliberate page fault.

```bash
make -j4 BUILD_DIR=build/m28-panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/m28-panic-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m28-dev (2026-11-11T13:29:21Z)`. The harness
requires QEMU exit 35, the ARMED marker, the `*** KERNEL PANIC ***` banner,
the structured `#PF` report, the page-fault flag decode, a `[TRACE]` block
resolving `panic_fault_leaf`, and no earlier `FAIL`. The log contains 245
`PASS` lines, the final
`pcid: supported=no enabled=no kernel_pcid=0 active=0 allocations=0 releases=0
invalidations=0` line, and no summary line because the panic precedes it.
Evidence: [`m28-panic-bios-tcg.log`](../evidence/stage1/m28-panic-bios-tcg.log),
52,445 bytes.

The kernel-canary build runs the same 245 tests and then deliberately
corrupts the compiler guard:

```bash
make -j4 BUILD_DIR=build/m28-canary-test \
    PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m28-canary-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m28-dev (2026-11-11T13:29:21Z)`. The
harness accepts only exit 35, 245 PASS lines, no FAIL, the ARMED marker,
`detail: stack canary corrupted (return=... failures=1)`, and a trace through
`stack_protector_fail` and `m23_canary_overflow_probe`. Evidence:
[`m28-canary-bios-tcg.log`](../evidence/stage1/m28-canary-bios-tcg.log), 52,053
bytes.

The module-canary build runs the same 245 tests, loads `m12sample` through the
self-test-only loader entry, and calls `kmod_canary_overflow()`:

```bash
make -j4 BUILD_DIR=build/m28-canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m28-canary-module-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m28-dev (2026-11-11T13:29:57Z)`. The
harness accepts only exit 35, 245 PASS lines, no FAIL, the module ARMED marker,
`detail: stack canary corrupted
(return=0xffffffffa8568252 module=m12sample failures=1)`, and a trace through
`stack_protector_fail`, `kmod_guard_invoke`, and `kmod_call`. Evidence:
[`m28-canary-module-bios-tcg.log`](../evidence/stage1/m28-canary-module-bios-tcg.log),
52,313 bytes. Each failure gate was built from the final M28 source, and each
log has exactly 245 test PASS lines with no FAIL.

## M29 panic and canary procedure

The M29 panic build runs all 254 tests, including the nine CET/shadow-stack
tests and the final CET/KPTI/PCID reports, and then executes the deliberate
page fault.

```bash
make -j4 BUILD_DIR=build/m29-panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/m29-panic-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m29-dev (2026-11-11T17:56:22Z)`. The harness
requires QEMU exit 35, the ARMED marker, the `*** KERNEL PANIC ***` banner,
the structured `#PF` report, the page-fault flag decode including the
`shadow_stack=0` field, a `[TRACE]` block resolving `panic_fault_leaf`, and no
earlier `FAIL`. The log contains 254 `PASS` lines, the final `cet:` fallback
and `pcid:` lines, and no summary line because the panic precedes it.
Evidence: [`m29-panic-bios-tcg.log`](../evidence/stage1/m29-panic-bios-tcg.log),
54,427 bytes, SHA-256
`702ef02afbae21226f91c2fa09bce112781ea480a8eec965e2f4d60996571bdd`.

The kernel-canary build runs the same 254 tests and then deliberately
corrupts the compiler guard:

```bash
make -j4 BUILD_DIR=build/m29-canary-test \
    PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m29-canary-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m29-dev (2026-11-11T17:56:26Z)`. The
harness accepts only exit 35, 254 PASS lines, no FAIL, the ARMED marker,
`detail: stack canary corrupted (return=... failures=1)`, and a trace through
`stack_protector_fail` and `m23_canary_overflow_probe`. Evidence:
[`m29-canary-bios-tcg.log`](../evidence/stage1/m29-canary-bios-tcg.log), 54,177
bytes, SHA-256
`9d36297f6760db6fbbcf4bb357fdcf7867d6b14bf126ec2c24c60ff9f3083c37`.

The module-canary build runs the same 254 tests, loads `m12sample` through the
self-test-only loader entry, and calls `kmod_canary_overflow()`:

```bash
make -j4 BUILD_DIR=build/m29-canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m29-canary-module-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m29-dev (2026-11-11T17:56:29Z)`. The
harness accepts only exit 35, 254 PASS lines, no FAIL, the module ARMED marker,
`detail: stack canary corrupted (return=... module=m12sample failures=1)`, and
a trace through `stack_protector_fail`, `kmod_guard_invoke`, and `kmod_call`.
Evidence:
[`m29-canary-module-bios-tcg.log`](../evidence/stage1/m29-canary-module-bios-tcg.log),
54,412 bytes, SHA-256
`dbbeae17ea5bc20bac9d570add5bf19c43bd9e2db13859e7ace486ce0abf62b1`. Each
failure gate was built from the final M29 source, and each log has exactly 254
test PASS lines with no FAIL.

## M30 panic and canary procedure

The M30 panic build runs all 259 tests, including the five rotation tests and
the final rotation report, and then executes the deliberate page fault.

```bash
make -j4 BUILD_DIR=build/m30-panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/m30-panic-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m30-dev (2026-11-12T18:06:07Z)`. The harness
requires QEMU exit 35, the ARMED marker, the `*** KERNEL PANIC ***` banner,
the structured `#PF` report, the page-fault flag decode including the
`shadow_stack=0` field, a `[TRACE]` block resolving `panic_fault_leaf`, and no
earlier `FAIL`. The log contains 259 `PASS` lines, the final rotation and
CET/KPTI/PCID lines, and no summary line because the panic precedes it. The
fatal record is vector 14 with `error=0x0` at relocated RIP
`0xfffffffff80bc210` and runtime base `0xfffffffff804f000`.
Evidence: [`m30-panic-bios-tcg.log`](../evidence/stage1/m30-panic-bios-tcg.log),
55,630 bytes, SHA-256
`1b722ad78111a403c2a41af32b4c9c8484efa493b384016e90311f2883e02318`.

The kernel-canary build runs the same 259 tests and then deliberately
corrupts the compiler guard:

```bash
make -j4 BUILD_DIR=build/m30-canary-test \
    PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m30-canary-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m30-dev (2026-11-12T18:07:56Z)`. The
harness accepts only exit 35, 259 PASS lines, no FAIL, the ARMED marker,
`detail: stack canary corrupted (return=... failures=1)`, and a trace through
`stack_protector_fail` and `m23_canary_overflow_probe`. The recorded detail is
`return=0xffffffff83ad2b34 failures=1` at runtime base `0xffffffff83a5d000`.
Evidence:
[`m30-canary-bios-tcg.log`](../evidence/stage1/m30-canary-bios-tcg.log), 55,239
bytes, SHA-256
`01e15634d78736c3bad1d7ff8c0b791bd363d08d3a74c07bdc4586262383365f`.

The module-canary build runs the same 259 tests, loads `m12sample` through the
self-test-only loader entry, and calls `kmod_canary_overflow()`:

```bash
make -j4 BUILD_DIR=build/m30-canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m30-canary-module-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m30-dev (2026-11-12T18:09:39Z)`. The
harness accepts only exit 35, 259 PASS lines, no FAIL, the module ARMED marker,
`detail: stack canary corrupted (return=... module=m12sample failures=1)`, and
a trace through `stack_protector_fail`, `kmod_guard_invoke`, and `kmod_call`.
The recorded detail is
`return=0xffffffffb7459276 module=m12sample failures=1` at runtime base
`0xffffffff97458000`. Evidence:
[`m30-canary-module-bios-tcg.log`](../evidence/stage1/m30-canary-module-bios-tcg.log),
55,499 bytes, SHA-256
`a5d59b345f326ba0d8ff81d06742f174fb5003522a5664902080a28eeaac9299`. Each
failure gate was built from the final M30 source, and each log has exactly 259
test PASS lines with no FAIL.

## M31 panic and canary procedure

The M31 panic build runs all 265 tests, including the six key-lifecycle tests
and the final keyring/rotation reports, and then executes the deliberate page
fault.

```bash
make -j4 BUILD_DIR=build/m31-panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/m31-panic-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m31-dev (2026-11-13T09:35:05Z)`. The harness
requires QEMU exit 35, the ARMED marker, the `*** KERNEL PANIC ***` banner,
the structured `#PF` report, the page-fault flag decode including the
`shadow_stack=0` field, a `[TRACE]` block resolving `panic_fault_leaf`, and no
earlier `FAIL`. The log contains 265 `PASS` lines, the final keyring and
CET/KPTI/PCID lines, and no summary line because the panic precedes it. The
final keyring report is `capacity=8 trusted=0 revoked=2 provisions=2 rotations=1
revocations=1 verifications=28 failures=10`. The fatal record is vector 14
with `error=0x0` at relocated RIP `0xffffffff8234d010` and runtime base
`0xffffffff822df000`.
Evidence: [`m31-panic-bios-tcg.log`](../evidence/stage1/m31-panic-bios-tcg.log),
57,210 bytes, SHA-256
`9c4f1ab1fede26535256a73b13c62cba51efa4700545fa78f29aab8c67284656`.

The kernel-canary build runs the same 265 tests and then deliberately
corrupts the compiler guard:

```bash
make -j4 BUILD_DIR=build/m31-canary-test \
    PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m31-canary-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m31-dev (2026-11-13T09:35:19Z)`. The
harness accepts only exit 35, 265 PASS lines, no FAIL, the ARMED marker,
`detail: stack canary corrupted (return=... failures=1)`, and a trace through
`stack_protector_fail` and `m23_canary_overflow_probe`. The recorded detail is
`return=0xffffffff85433934 failures=1` at runtime base `0xffffffff853bd000`.
Evidence:
[`m31-canary-bios-tcg.log`](../evidence/stage1/m31-canary-bios-tcg.log), 56,818
bytes, SHA-256
`21cf7f085c19ed9af17ab1d217439313da0d9bc3bffad6319f0beefe8fd0bc4a`.

The module-canary build runs the same 265 tests, loads `m12sample` through the
self-test-only unchecked loader entry because the M31 suite ends with every key
revoked, and calls `kmod_canary_overflow()`:

```bash
make -j4 BUILD_DIR=build/m31-canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m31-canary-module-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m31-dev (2026-11-13T09:35:34Z)`. The
harness accepts only exit 35, 265 PASS lines, no FAIL, the module ARMED marker,
`detail: stack canary corrupted (return=... module=m12sample failures=1)`, and
a trace through `stack_protector_fail`, `kmod_guard_invoke`, and `kmod_call`.
The recorded detail is
`return=0xffffffffc3113276 module=m12sample failures=1` at runtime base
`0xffffffffe3112000`. Evidence:
[`m31-canary-module-bios-tcg.log`](../evidence/stage1/m31-canary-module-bios-tcg.log),
57,052 bytes, SHA-256
`04b31235083def66e278b18b461ca7a4023454d1e2832fbaae969ac8eb1de6c4`. Each
failure gate was built from the final M31 source, and each log has exactly 265
test PASS lines with no FAIL.

## M32 panic and canary procedure

The M32 panic build runs all 271 tests, including the six speculation tests
and the five `spec:` reports, and then executes the deliberate page fault.

```bash
make -j4 BUILD_DIR=build/m32-panic-test PANIC_TEST=1 all iso
BUILD_DIR=build/m32-panic-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m32-dev (2026-11-13T15:45:18Z)`. The harness
requires QEMU exit 35, the ARMED marker, the `*** KERNEL PANIC ***` banner,
the structured `#PF` report, the page-fault flag decode including the
`shadow_stack=0` field, a `[TRACE]` block resolving `panic_fault_leaf`, and no
earlier `FAIL`. The log contains 271 `PASS` lines, the M32 speculation and
retained CET/KPTI/PCID/keyring lines, and no summary line because the panic
precedes it. The fatal record is vector 14 with `error=0x0` at relocated RIP
`0xffffffffe4e5bcd0` and runtime base `0xffffffffe4ded000`.
Evidence: [`m32-panic-bios-tcg.log`](../evidence/stage1/m32-panic-bios-tcg.log),
58,879 bytes, SHA-256
`a739bca7ed96f019f68234d9bafe67f165a815fb665ae7f40cc05fc8848f94aa`.

The kernel-canary build runs the same 271 tests and then deliberately
corrupts the compiler guard:

```bash
make -j4 BUILD_DIR=build/m32-canary-test \
    PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m32-canary-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary
```

The recorded kernel-canary build is `m32-dev (2026-11-13T15:45:32Z)`. The
harness accepts only exit 35, 271 PASS lines, no FAIL, the ARMED marker,
`detail: stack canary corrupted (return=... failures=1)`, and a trace through
`stack_protector_fail` and `m23_canary_overflow_probe`. The recorded detail is
`return=0xffffffffe414b5f4 failures=1` at runtime base `0xffffffffe40d4000`.
Evidence:
[`m32-canary-bios-tcg.log`](../evidence/stage1/m32-canary-bios-tcg.log), 58,487
bytes, SHA-256
`1453b2bca783cece2e6bd2563014ff4c9e268169f230ea16592275ececb3ff40`.

The module-canary build runs the same 271 tests, loads `m12sample` through the
self-test-only unchecked loader entry because the M31 suite ends with every key
revoked, and calls `kmod_canary_overflow()`:

```bash
make -j4 BUILD_DIR=build/m32-canary-module-test \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m32-canary-module-test TIMEOUT=300 \
    tools/test-qemu.sh bios tcg canary-module
```

The recorded module-canary build is `m32-dev (2026-11-13T15:45:48Z)`. The
harness accepts only exit 35, 271 PASS lines, no FAIL, the module ARMED marker,
`detail: stack canary corrupted (return=... module=m12sample failures=1)`, and
a trace through `stack_protector_fail`, `kmod_guard_invoke`, and `kmod_call`.
The recorded detail is
`return=0xffffffffe899a276 module=m12sample failures=1` at runtime base
`0xffffffffc8999000`. Evidence:
[`m32-canary-module-bios-tcg.log`](../evidence/stage1/m32-canary-module-bios-tcg.log),
58,747 bytes, SHA-256
`63d2346f4e1941a55842617ce45c7c6d069efb03f94e6c8018149691b4844b06`. Each
failure gate was built from the final M32 source, and each log has exactly 271
test PASS lines with no FAIL.
