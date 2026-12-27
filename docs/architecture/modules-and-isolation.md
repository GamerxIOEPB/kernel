# Modules, isolation, and hardening

Covers loadable kernel modules and signatures, namespaces and IPC, virtualization, live patching, audit, lockdown, and hardening. See the [architecture overview](README.md) for the document map.

## Loadable kernel modules

M12 adds a separate loadable-module path alongside the ELF64 user-process
loader. The two are deliberately unrelated: `kernel/elf.c` validates
`ET_EXEC` user images, while `kernel/module_loader.c` accepts `ET_REL` kernel
objects and never maps them into a user address space. No module object is
linked into `kernel.elf`; each module is its own Limine module and its bytes
are copied into the static boot arena before reclamation.

### ABI and metadata

`uapi/kmod.h` is the only header shared by the kernel and module builds. An
allocated `.kmod_info` section must contain exactly one packed 124-byte
`struct kmod_info`:

```text
offset  size  field
0x00     4    magic = 0x444f4d4b ("KMOD" little-endian)
0x04     2    abi_version = 1
0x06     2    export_version = 1
0x08     4    flags = 0
0x0c    32    name[32]
0x2c    16    version[16]
0x3c    64    description[64]
```

The loader rejects any other magic, ABI version, export version, nonzero flag,
unterminated string, or name containing characters outside its safe set
(letters, digits, `_`, `-`, and `.`; no spaces or `/`). Module names must be
unique among loaded modules. The ABI is intentionally not a Linux module ABI.

The kernel export table is a fixed array of versioned entries. Nine exports
are unconditional; `__sanitizer_cov_trace_pc` is compiled in only when
`CONFIG_COVERAGE` is enabled, giving ten entries in coverage builds. Each entry
uses export version `1`:

```text
kmod_print                  void kmod_print(const char *message)
kmod_alloc                  void *kmod_alloc(uint64_t size)
kmod_free                   void kmod_free(void *pointer)
kmod_ticks                  uint64_t kmod_ticks(void)
kmod_syscalls               uint64_t kmod_syscalls(void)
__stack_chk_guard           uintptr_t __stack_chk_guard
__stack_chk_fail            void __stack_chk_fail(void)
__cyg_profile_func_enter    void __cyg_profile_func_enter(void *, void *)
__cyg_profile_func_exit     void __cyg_profile_func_exit(void *, void *)
__sanitizer_cov_trace_pc    void __sanitizer_cov_trace_pc(void)  [coverage]
```

An undefined module symbol is resolved only against this table. A name that is
absent returns `-ENOENT`; an entry whose version does not match returns
`-EINVAL`. Modules cannot extend the table, import each other, or ask the
loader to load a dependency.

### ELF validation and image layout

The parser accepts only little-endian ELF64, version 1, `ET_REL`, `EM_X86_64`,
with a 64-byte ELF header, 64-byte section headers, at most 64 sections, at
most 512 symbols, and at most 16,384 relocations. It requires a section-name
string table, one symbol table with a valid linked string table, and exactly
one `.kmod_info` `SHT_PROGBITS` section of the expected size. Every table,
string, and file range is checked against the image before use. `SHT_REL` is
rejected because the loader implements `RELA` only; common symbols are
rejected; and allocated sections must be `SHT_PROGBITS` or `SHT_NOBITS` with
page-aligned-or-smaller power-of-two alignment and no W+X flags. Allocated
`SHT_NOTE` sections and relocations against non-allocated debug/notes are
ignored rather than mapped.

Allocated sections are laid out in section-header order. Each section starts
at the next page boundary (or its own larger alignment, though alignment above
4 KiB is rejected), `SHT_PROGBITS` bytes are copied from the file, and
`SHT_NOBITS` bytes are left zero. The resulting span is rounded to a page and
must fit in 1,022 pages. Symbol values are section-relative; a defined symbol
resolves to `section_address + st_value`, `SHN_ABS` uses `st_value` directly,
and `SHN_UNDEF` goes through the kernel export table. `kmod_init` must be a
global/weak function (or notype) in an executable allocated section; an
optional `kmod_exit` has the same requirement; other function symbols become
module exports, up to 16.

### Relocations

The loader walks every `SHT_RELA` section whose target is allocated and applies
the following x86-64 types at `section_address + r_offset`:

| Type | Width | Value written |
| --- | ---: | --- |
| `R_X86_64_64` | 8 | `S + A` |
| `R_X86_64_PC64` | 8 | `S + A - P` |
| `R_X86_64_PC32` / `PLT32` | 4 | `S + A - P`, signed 32-bit |
| `R_X86_64_32` | 4 | `S + A`, unsigned 32-bit |
| `R_X86_64_32S` | 4 | `S + A`, signed 32-bit |
| `R_X86_64_16` | 2 | `S + A`, unsigned 16-bit |
| `R_X86_64_PC16` | 2 | `S + A - P`, signed 16-bit |
| `R_X86_64_8` | 1 | `S + A`, unsigned 8-bit |
| `R_X86_64_PC8` | 1 | `S + A - P`, signed 8-bit |

`R_X86_64_NONE` is skipped. Every other type, a relocation outside its target
section, or a value that does not fit the destination width fails the load
with `-EINVAL`. Relocation counts and resolved module export counts are added
to the loader statistics only after a successful load.

### Module region, W^X, and guard pages

The module region is a boot-time computed anchor, not a fixed address.
`kmod_loader_init()` takes the relocated `boot_kernel_virtual_base()` and adds
512 MiB. If that addition overflows unsigned 64-bit or adding the 32 MiB region
would overflow, it subtracts 512 MiB from the kernel image instead. The
resulting anchor keeps every PC-relative module relocation against a kernel
export within signed 32-bit reach. The loader reports the anchor as
`region=0x...`. Each of the eight slots is 4 MiB:

```text
region base + slot*0x400000 + 0x000000   unmapped guard page
region base + slot*0x400000 + 0x001000   first mapped module page
...                                      up to 1,022 mapped pages
region base + slot*0x400000 + 0x400000   next slot
```

The `kaslr.module_region` test checks that the loaded module base is exactly
one page above the computed region, that the region is plus or minus 512 MiB
from the runtime image, that the distance is below 2 GiB, and that the arena
does not overlap the image.

`kmod_map_image()` allocates one physical frame per page, maps it initially
RW/NX, zeroes it, copies the `SHT_PROGBITS` sections, and applies relocations.
`kmod_protect_image()` then maps each page according to the sections that
occupy it: executable sections become RX (`PAGE_NX` clear, write clear),
writable sections become RW/NX, and read-only sections become R/NX. Because
x86-64 page tables have no per-section permissions, sections sharing a page
receive one strictest mapping. `.kmod_info` is always in a read-only/NX page
for the sample layout. The guard page at the slot base is never mapped, and
the page immediately after the module span is likewise left unmapped because
the loader maps exactly `page_count` pages.

On load failure or unload, `kmod_unmap_slot()` walks only the mapped pages,
frees their frames, and returns the slot to the pool. There is no separate
module heap: the data sections and `.bss` live in the slot pages, while
`kmod_alloc()` uses the kernel heap.

### Lifecycle, references, and exports

`kmod_load()` serializes on an IRQ-safe loader lock. It validates and lays out
the image, checks for a duplicate name and a free slot, maps and relocates,
resolves `kmod_init`, records exports, applies permissions, and calls
`kmod_init` through the guarded frame. A parse, map, relocation, symbol, or
export-resolution failure increments `failures` and leaves no slot allocated.
A non-faulting negative `kmod_init` return increments `init_failures` and also
leaves no module. Only a successful init increments `loads` and publishes the
module name/version.

`kmod_get_ref()` and `kmod_put_ref()` adjust a module refcount;
`kmod_unload()` refuses a nonzero refcount with `-EBUSY`, otherwise calls
`kmod_exit` if present, unmaps every page, clears the slot, and increments
`unloads`. `kmod_call(name, symbol, arg0, arg1, argc, result)` accepts at most
two arguments, finds only the module's exported function symbols, and invokes
them through the same guard. `kmod_get_info(index)` exposes the name, version,
base, page count, text/data ranges, metadata address, refcount, and fault
count; `kmod_loader_report()` prints the loader counters and one line per
loaded module. The release path uses these reports for the sample module.

### Guarded fault recovery

`include/kernel/module_loader.h` defines `struct kmod_recovery`. Its first
eight words are consumed by `kernel/arch/x86_64/kmod.asm` and must not be
reordered:

```text
rsp, rbp, rbx, r12, r13, r14, r15, rflags
active, faulted, reserved, cpu_index
fault_rip, fault_cr2, fault_vector, fault_error
```

`kmod_guard_invoke()` resets the fault fields, records the current CPU, sets
`active`, and calls `kmod_recovery_enter()`. The assembly stub saves the
caller's stack pointer, callee-saved registers, and RFLAGS. It saves the
return address in a separate static slot because the module call made after
the stub returns reuses the stack slot that originally held it. When
`kmod_recovery_enter()` returns 0, the C code calls the module function and
clears `active`; when it returns 1, the call faulted.

The exception dispatch path calls `kmod_recovery_handle()` before its probe
and panic paths. The handler accepts a fault only when the recovery frame is
active on the current CPU, the vector is a non-fatal CPU exception (below 32,
excluding NMI, double fault, and machine check), and a guarded call is in
progress. It records the fault RIP, CR2, vector, and error code, then rewrites
the exception frame to resume at `kmod_recovery_resume` with the saved
callee-saved registers and RFLAGS. The resume stub switches back to the saved
stack, re-pushes the original return address, and returns 1 from
`kmod_recovery_enter()`. The loader then records the fault, increments the
global and per-module fault counters, and force-unloads the module. External
interrupts and fatal exceptions are never converted into module failures.

This is recovery, not isolation. A module executes in ring 0 with full kernel
privileges; it can write kernel memory, disable interrupts, corrupt the loader
lock, or hang the CPU. The guard only converts a synchronous fault during a
loader-issued init/exit/call into an error path.

### Mandatory signatures

M25 appends a 320-byte `struct kmod_signature_trailer` to every module after
the final `ld -r` link. The trailer is outside the signed payload by
construction: `signed_size` names the payload length, and verification requires
the payload plus trailer to exactly fill the file. The layout is:

```text
offset  size  field
0x000      8  magic "KMODSIG1"
0x008      4  version 1
0x00c      4  algorithm 1 (RSA-2048 PKCS#1 v1.5 + SHA-256)
0x010      4  key_id (1 for the boot anchor; 2 for the M31 fixture)
0x014      4  reserved 0
0x018      8  signed_size
0x020     32  SHA-256(payload)
0x040    256  RSA signature over the PKCS#1 v1.5 DigestInfo
0x140          end
```

`include/kernel/module_signature_key.h` holds the id-1 boot-anchor modulus and
fingerprint plus the id-2 fixture modulus and fingerprint, and the test
certificates hold the matching private exponents for reproducible fixtures.
M31 resolves the trailer's key id through the in-kernel keyring instead of
assuming key 1.
`kmod_signature_present()` checks the magic at the end
of the file, and `kmod_signature_verify()` validates the header, payload
length, digest, PKCS#1 v1.5 padding, DigestInfo prefix, and RSA public
operation. A bad magic or missing trailer returns `module is not signed`; a
bad version, algorithm, unknown key id, reserved field, or size returns `module
signature header is invalid`; a revoked key returns `module signing key is
revoked`; a digest mismatch returns `module signature
digest mismatch`; and a bad RSA signature or padding returns `module signature
verification failed`.

`kmod_load_internal()` runs the signature check when `enforce_signature` is
true, which both `kmod_load()` and `kmod_load_boot()` now pass. The order is
lockdown, signature, ELF parse/metadata, mapping/relocation, then init, so an
untrusted image is rejected before any of its bytes are interpreted as an ELF
or mapped executable. Success increments `signatures_verified`; failure
increments `failures` and `signature_failures`, emits audit type 32 with the
negative status, image size, and key id, and returns the specific diagnostic.
The loader startup line reports
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`, and
`module-key: keyring` lines report the keyring state before and after boot
module loading.

Release builds have no way to disable enforcement. Self-test builds add three
entries: `kmod_load_selftest_verified()` and `kmod_load_boot_selftest()` skip
the M19 lockdown but still enforce signatures, and
`kmod_load_selftest_unchecked()` bypasses both and is used only by the M12
mutation tests and the M24/M31 module-canary probes after the keyring suite
revokes every key. `CONFIG_SELFTEST` compiles all three; release builds compile
none. Lockdown remains an earlier, independent gate, so a lockdown denial is
reported before signature verification.

`tools/sign-module.py` implements deterministic `sign`, `verify`, and `strip`
operations. The Makefile invokes `sign` immediately after `ld -r`, and
`tools/make-signature-gate.sh` builds unsigned or tampered release-like ISOs by
replacing only `/boot/m12sample.elf`. The five payload hashes are unchanged
from M24 and each signed file is exactly 320 bytes larger, so the copied-module
arena grows from 444,464 to 446,064 bytes with no change in module count.

## Namespaces and SysV IPC

M13 adds a namespace layer that is shared by the VFS, network stack, process
code, and syscall table. The model is deliberately smaller than Linux's but
keeps the same composition idea: a process owns one `nsproxy`, and `unshare`
creates a new proxy with selected members replaced.

### Namespace registry and proxies

`include/kernel/ns.h` defines `struct ns_common` at the head of every namespace:

```text
u32 type; u32 id; u32 refcount; bool used;
struct ns_common *parent;
struct ns_common *owner;      /* user namespace */
```

`kernel/ns.c` owns a 64-entry registry, 16 `nsproxy` objects, and 12
non-initial objects per type. `ns_init()` creates the permanent initial user,
UTS, PID, mount, network, and IPC namespaces in that order (IDs 1–6). They have
no parent, are never freed, and their IDs are reported by `nsgetid`. Each
namespace also records an owning user namespace: a child created by `unshare`
is owned by the new user namespace when `CLONE_NEWUSER` is present, otherwise
by the caller's current one.

`struct nsproxy` holds one reference to each of the six namespace types. A
process starts with `nsproxy_initial()` and receives a cloned proxy on
`unshare`. `nsproxy_clone()` takes references to all six members, then
`nsproxy_replace()` swaps only the requested entries. The old proxy is released
after the new one is published, so a failed allocation leaves the process on
its previous view. Namespace objects are released through `ns_put()`; the
registry entry is marked free when the refcount reaches zero, except for the
permanent initial objects.

`ns_unshare(flags)` validates that `flags` is nonzero and contains only
`UAPI_CLONE_NEWALL`. It rejects a missing current process with `-EPERM` and
returns `-ENOMEM` when a creation fails, rolling back every object created by
that call. The flags use the kernel's own values (`1 << 0` through `1 << 5`);
they are not the Linux clone values. There is no `setns` path and no namespace
file descriptor, so a process can only create or inherit namespaces.

### User and UTS namespaces

The initial user namespace contains a zero offset and a "count" that means
"identity-map everything." `user_ns_map_uid()` and `user_ns_map_gid()` map an
inside ID to the parent through a single offset when the namespace has a
non-initial mapping; `user_ns_to_initial_uid()`/`_gid()` walk the parent chain
to the initial namespace. A child namespace created by `unshare` maps inside 0
to the caller's current uid/gid and sets both counts to one. Nested namespaces
compose because each step applies its own offset and bound.

`setuid`/`setgid` first translate the requested ID through the current user
namespace and reject an unmapped ID with `-EINVAL`. `getuid`/`getgid` return
the process's current namespace-local IDs. Administrative checks require
uid 0 and gid 0 in the current namespace. UTS changes additionally call
`ns_owner_is_current_user()` so a process cannot rename a UTS namespace owned
by a different user namespace.

A UTS namespace stores 65-byte hostname and domain buffers copied from its
parent. `uts_ns_set_hostname()` and `uts_ns_set_domainname()` reject an empty
name, `/`, an embedded NUL, and a length at or above the buffer size, then copy
the bytes. The initial values are `kernel` and `localdomain`. The syscalls
`sethostname`, `gethostname`, `setdomainname`, and `getdomainname` operate on
the caller's current UTS namespace.

### PID namespaces

Each PID namespace has its own `next_pid` counter starting at 1. A new
namespace may be created only while the parent chain is shorter than
`NS_MAX_PID_DEPTH` (four including the initial namespace); a fifth level is
rejected. `pid_ns_alloc()` allocates monotonically from the namespace counter
and returns 0 for a NULL namespace.

`unshare(CLONE_NEWPID)` does not move the caller. It takes a reference to the
new namespace and stores it in `process->pending_pid_ns`; the caller keeps its
current PID identity and proxy. When the process forks, the child's `nsproxy`
replaces the PID member with the pending namespace, the child allocates PID 1
there, and its PPID in that namespace is 0. The pending slot is cleared on the
parent. A process keeps a global `pid` used for scheduler/process-table
identity and a `pid_map[]` recording the active namespace PID plus the global
PID visible in each ancestor namespace. `getpid`, `getppid`, and `waitpid`
resolve through the caller's namespace; `nsgetid` returns the active namespace
ID regardless of type.

The implementation does not maintain a per-namespace process list, does not
signal or reparent members when a namespace loses its last process, and does
not create a namespace-specific init/reaper beyond PID 1.

### Mount namespaces

The VFS mount table is keyed by `struct mnt_namespace`. `vfs_mount_ns_clone()`
copies each parent mount record into the child namespace and increments the
superblock's mount reference; the superblock itself is shared. Path resolution,
`stat`, `read`, `write`, and the mount/umount helpers take a namespace argument
when the caller is namespace-aware. A mount record created in a non-initial
namespace is not present in the initial namespace, and a namespace-local
unmount removes only that record. If another namespace still mounts the
superblock, the superblock and its file data survive; the final reference
destroys it. Releasing a mount namespace drops all of its records and
superblock references.

This is a mount-table view, not a full propagation model: there are no
shared/slave/private peer groups and no mount events. A container's newly
composed mount namespace receives its own tmpfs root; other namespaces have no
separate VFS root. M17 adds a per-process anchor on top of this view: each
process may root its own path resolution at a directory, but the mount
namespace itself is unchanged and other processes in the same namespace are
unaffected. The mount pool remains a global 32-record pool across
namespaces.

### Network namespaces

`struct net_namespace` is a tag on the existing global device, route, packet,
and socket pools. `net_ns_create()` creates one private loopback device for
each non-initial namespace, assigns `127.0.0.1/8` and `::1/128`, marks it up,
and makes it the namespace default. `net_device_count_in_ns()`,
`net_find_device_in_ns()`, `net_default_device_in_ns()`, and
`net_route_lookup4_in_ns()` filter by the owning namespace, and socket creation
records the caller's namespace. Physical devices (virtio-net and e1000) remain
in the initial namespace.

The stack is not duplicated per namespace: packet buffers, DMA state, sockets,
routes, and global counters are shared objects with namespace filters. DHCP and
DNS client pending state, the peer-test topology, and address assignment beyond
the per-namespace loopback are also global or initial-namespace-only.

### IPC namespaces and message queues

`kernel/ipc.c` implements a namespace-scoped SysV-style message-queue subset.
A queue record holds its IPC namespace, key, qid, mode, message count, byte
count, and last sender/receiver PIDs. The global table has 16 queues; each queue
holds 8 messages of up to 256 bytes (`UAPI_MSGMAX`), with a 1,024-byte queue
limit (`UAPI_MSGMNB`). Message headers are an 8-byte positive type followed by
the text bytes.

`msgget(key, flags)` handles `IPC_PRIVATE`, `IPC_CREAT`, and `IPC_EXCL`;
lookup requires both the key and the caller's IPC namespace, so a qid from
another namespace is rejected with `-EINVAL`. `msgsnd` validates a positive
type, the size, and `IPC_NOWAIT`, appends a message, and returns `-EAGAIN` when
the queue is full (there is no blocking wait). `msgrcv` selects type 0 (first),
a positive exact type, or a negative type (lowest type at or below the absolute
value), supports `IPC_NOWAIT` and `MSG_NOERROR`, and returns `-ENOMSG` for an
empty non-waiting queue or `-E2BIG` when the destination is too small without
`MSG_NOERROR`. `msgctl` implements `IPC_STAT` and `IPC_RMID`; other commands
return `-EINVAL`. Destroying an IPC namespace removes its queues and increments
`ipc_stats.namespace_removes`.

The ABI is SysV-shaped, not Linux-compatible: the descriptor is 24 bytes, the
message is an 8-byte type plus 256 text bytes, and there is no `msqid64_ds`,
`IPC_SET`, `MSG_COPY`, semaphore set, or shared-memory segment.

### Syscall and process integration

M13 extends the table to 52 entries. The new calls are:

```text
38 unshare       39 sethostname   40 gethostname   41 setdomainname
42 getdomainname 43 getuid        44 getgid        45 setuid
46 setgid        47 getppid       48 nsgetid       49 msgget
50 msgsnd        51 msgrcv        52 msgctl
```

M14 extends it to 54 entries:

```text
53 schedset      54 schedget
```

M15 extends it to 56 entries:

```text
55 tracectl      56 traceread
```

M16 extends it to 63 entries:

```text
57 container_create 58 container_enter 59 container_info 60 container_limits
61 container_destroy 62 seccomp       63 capget
```

M17 extends it to 65 entries:

```text
64 chroot          65 container_rootfs
```

M20 extends it to 69 entries:

```text
66 audit_info      67 audit_read    68 lockdown_get   69 lockdown_set
```

M21 extends it to 70 entries:

```text
70 audit_sync
```

M22 extends it to 71 entries:

```text
71 audit_stream
```

M25 through M41 add no syscall, so the table remains 71 entries through M41.
M42 extends it to 73 entries:

```text
72 spec_info      73 spec_control
```

M43 adds no syscall. M44 extends the table to 75 entries:

```text
74 attest_quote   75 attest_log
```

M45 extends the table to 76 entries:

```text
76 revocation_apply
```

M46 adds no syscall. M47 extends the table to 77 entries:

```text
77 execve
```

M48 extends the table to 82 entries:

```text
78 sigaction
79 sigprocmask
80 sigpending
81 kill
82 sigreturn
```

M49 extends the table to 85 entries:

```text
83 clone
84 futex
85 set_tid_address
```

`syscall_count()` returns `UAPI_SYSCALL_MAX` (85), and
`UAPI_SYSCALL_M49_MAX` equals it. `UAPI_SYSCALL_M48_MAX` stays pinned at 82,
`UAPI_SYSCALL_M47_MAX` at 77,
`UAPI_SYSCALL_M45_MAX` and `UAPI_SYSCALL_M46_MAX` at 76,
`UAPI_SYSCALL_M44_MAX` at 75, and
`UAPI_SYSCALL_M42_MAX`/`UAPI_SYSCALL_M43_MAX` at 73. Every number 1..85 is
valid. M50 keeps the table and every bound unchanged; it adds no syscall and
defines only the `MS_RDONLY`, `MS_BIND`, and `MS_REC` mount-flag semantics
used by calls 27 and 28. M51 also keeps the table at 85 and adds no syscall;
its new affinity and `_PRT` APIs are kernel-internal and the test-only report
hook is not user-visible. The
M24–M41
historical maximums stay pinned to `UAPI_SYSCALL_M22_MAX` (71) so the retained
prefix tests keep checking the frozen contract, and the M13, M14, M15, M16,
M17, M20, and M21 maximums remain frozen at `msgctl` (52), `schedget` (54),
`traceread` (56), `capget` (63), `container_rootfs` (65), `lockdown_set`
(69), and `audit_sync` (70) for the older table tests. The
syscall layer stores the current process's namespace
proxy with the process, resolves credentials through the user namespace, and
counts each new operation in `struct ns_stats` and `struct ipc_stats`.
`ns_init()` runs before VFS and network initialization, and `ipc_report()`
prints the queue counters in the boot report. The release banner includes
`user/mount/PID/network/UTS/IPC namespaces active`.

`schedset(nice, slice_ns)` is self-only. It validates nice −20..19 and slice
1–100 ms, calls `sched_set_thread_parameters()` on the caller's scheduler
thread, and returns 0. `schedget(struct uapi_sched_info *)` copies the caller's
thread ID, pid, nice, weight, CPU, state, queued/running flags, slice fields,
virtual runtime, deadline, ticks, and switches through the checked user-copy
path; a null or unmapped pointer returns `-EFAULT`. Both calls increment
`schedset`/`schedget` counters in the syscall statistics. The `uapi_sched_info`
record is 80 bytes and `UAPI_SCHED_SLICE_MIN_NS`/`MAX_NS` publish the 1–100 ms
range.

`tracectl(command, argument)` (55) implements `ENABLE`, `DISABLE`, `CLEAR`, and
`STATS`. `STATS` copies a `struct uapi_trace_stats` through the checked
user-copy path; a null or unmapped pointer returns `-EFAULT`, and an unknown
command returns `-EINVAL`. `traceread(records, capacity)` (56) copies the
oldest-first retained per-CPU rings into a user array, capped at 256 records;
capacity 0 returns 0 and a null or unmapped buffer returns `-EFAULT`. Every
call increments the `tracectls`/`tracereads` counters in the syscall
statistics. The tracing ABI lives in `uapi/trace.h`.

The ring-3 `m13test.elf` program is installed as the eleventh Limine module,
`m14test.elf` as the twelfth, `m15test.elf` as the thirteenth, `m16test.elf`
as the fourteenth, and `m17test.elf` as the fifteenth. `m13test` checks the
initial IDs, does a
private-queue round trip, rejects invalid unshare flags, unshares each type in
turn, maps uid/gid, sets a private UTS name, proves cross-IPC-namespace queue
rejection, unshares the PID namespace, forks a child that observes PID 1 and
PPID 0, waits for status 7, and exits 0. `m14test` checks `schedset`/`schedget`
round trips, invalid nice/slice values, null and unmapped pointers, tick
monotonicity, fork inheritance, and the initial nice/slice, then exits 0.
`m15test` checks its retained USER_START record, controls, invalid
commands/pointers, bounded reads, overwrite during 100 `getpid` calls, clears
mid-run, re-enables, forks a child that exits 7, reaps it, verifies the
post-clear USER/SYSCALL counters and a retained syscall record, and exits 0.
`m16test` creates containers, enters one, checks the private root and `..`
clamp, rejects an invalid capability request, installs a narrowing seccomp
mask, verifies memory/I/O/PID limits through forked children, destroys every
container it created, and ends by exceeding its CPU quota (status 137).
`m17test` creates a container, seeds its private rootfs from a newc image, reads
a file through the private tree, chroots into directories (including a
subdirectory), verifies that a forked child inherits the same anchor, checks
denial paths, and exits 0.

## Virtualization

`kernel/arch/x86_64/vmx.c` implements the M18 Intel VT-x backend and
`include/kernel/vmx.h` publishes the capability, statistics, guest-kind, and
exit-reason API. Detection reads CPUID leaf 1 ECX bit 5, the locked and
VMXON-outside-SMX bits of `IA32_FEATURE_CONTROL`, the VMCS revision in the low
31 bits of `IA32_VMX_BASIC`, the CR0/CR4 fixed masks, the primary and secondary
capability MSRs, the EPT capability MSR, and the entry/exit capability MSRs.
The supported predicate requires locked VMXON outside SMX, 4-level EPT with
write-back memory, unrestricted guest, HLT exiting, and EFER load on entry and
exit. The published `struct vmx_capabilities` records the revision, the
capability bits used by the tests, and the raw EPT capability value; the fixed
masks are cached in the backend. Unsupported hardware leaves a clean zeroed
capability set and `vmx_available()` false.

`vmx_enable()` saves the caller's CR0 and CR4, applies the fixed-bit masks,
sets CR4.VMXE, allocates and zeroes one 4 KiB frame, writes the VMCS revision at
offset 0, and executes VMXON with the frame's physical address. It is
idempotent while enabled. `vmx_disable()` executes VMXOFF, frees the frame,
clears the execution state, and restores the saved CR0/CR4; it is idempotent
while disabled. Unsupported hardware leaves both control registers untouched.
`vmx_enabled()` reports the cached state, and the statistics block counts
VMXON/VMXOFF, launches, exits, HLT exits, EPT violations, VMCALL exits, and
instruction failures.

Each `vmx_run_guest()` is a self-contained ownership transaction. A 16-entry
tracker allocates 13 zeroed 4 KiB frames: the VMCS, four EPT tables, four guest
page tables, guest code, guest stack, and two spare pages. The VMCS is loaded
with VMclear/VMptrld, the CPU's revision, and the required controls: HLT exiting
and activate-secondary for primary, EPT and unrestricted guest for secondary,
64-bit host address space and load-EFER for exit, and IA-32e guest and
load-EFER for entry. The exception bitmap, MSR load/store lists, and I/O
bitmap are zero. Guest state uses flat identity selectors, a busy 64-bit TSS
descriptor for TR, CR0/CR4 adjusted through the fixed masks, CR3 pointing at
the guest PML4, EFER `LME|LMA`, RIP 0, RSP `0x1FF0`, and RFLAGS 2. Host state
captures the current CR0/CR3/CR4, GDTR/IDTR, TR, syscall MSRs, FS/GS bases, and
EFER; ES/DS are forced to the kernel data selector and FS/GS selectors to 0 so
a syscall entry's ring-3 selectors cannot fail VM entry. The trampoline writes
host RSP and the after-launch RIP, clears CF, executes VMLAUNCH, and records the
exit reason, qualification, guest physical address, instruction error, and
post-launch RFLAGS. C distinguishes VMfailValid, VMfailInvalid, and a real
exit, and interrupts remain disabled across the traversal until the caller's
original state is restored.

Guest paging identity-maps linear `0x0000`, `0x1000`, and `0x100000` through
the guest page tables at guest physical `0x2000`–`0x5000`. The EPT is a
four-level write-back hierarchy with EPTP flags `0x1e` and eight identity 4 KiB
leaves with read/write/execute permissions over guest physical
`0x0000`–`0x7fff`; guest physical `0x100000` is deliberately absent. The three
guests live in `kernel/arch/x86_64/vmx_guest.asm` as position-independent
copies installed at guest physical page 0. They write marker `0x4d31384d` and a
version at `0x110`/`0x114`, then execute HLT (exit 12), read linear `0x100000`
(EPT violation, exit 48, qualification bit 0 set, bit 2 clear), or VMCALL
(exit 18). Unknown guest kinds and NULL results return `-EINVAL`; unsupported
hardware returns `-ENODEV`; re-entry while a run is active returns `-EBUSY`;
VM-instruction failure returns `-EIO`; and frame exhaustion returns `-ENOMEM`.

Every run releases every tracked frame on success and failure and disables VMX
unless the caller had already enabled it, restoring the saved CR0/CR4. The
`vmx.guest_reclaim` test proves that the PMM free and allocated frame counts
are unchanged across a run. The backend is single-vCPU, single-VMCS, and
single-guest: there is no vCPU scheduling or migration, nested VMX, VMCS
shadowing, posted interrupts, APIC virtualization, VMX-preemption timer, MSR or
I/O bitmap, EPT accessed/dirty tracking, EPT large page, device model, guest
firmware/OS boot, or passthrough. VMX execution is claimed only under QEMU KVM
with `-cpu host`; QEMU TCG does not expose VMX, so the TCG matrix exercises the
detection and `-ENODEV` paths rather than guest entry.

## Live patching, audit, lockdown, and hardening

`kernel/livepatch.c` and `include/kernel/livepatch.h` implement the M19 live
patch registry. `LIVEPATCH_MAX_SITES` is 4, names are capped at 31 characters,
and a patch site must be a kernel text function entry whose first
`LIVEPATCH_PATCH_SIZE` bytes are the architectural five-byte NOP
`0f 1f 44 00 00`. `livepatch_register()` rejects NULL or empty names, a target
or replacement outside `[__text_start, __text_end)`, a target that straddles a
page, a replacement too far for a signed 32-bit relative displacement, and a
duplicate target; it captures the original sled and emits
`AUDIT_TYPE_LIVEPATCH_REGISTER`. Registration and the two transitions share one
IRQ-safe spinlock.

`livepatch_apply()` re-reads the original bytes, computes the `E9 <rel32>`
encoding, quiesces every online peer through `smp_call_async()` +
`smp_call_wait()`, writes through the HHDM alias of the target's physical page,
executes `cpuid` to serialize instruction fetch, re-reads the text mapping, and
restores the sled if verification fails. `livepatch_rollback()` verifies the
installed JMP before restoring the sled. Text mappings stay RX because the write
uses the separate physical alias, not the executable mapping. Statistics count
registrations, applies, rollbacks, failures, denials, quiesce calls, quiesced
CPUs, registered sites, and applied sites. The implementation patches only
online CPUs, has no patch module, no general instruction relocation, no
per-task/thread consistency protocol, no `stop_machine` semantics, and no
unwinder/ORC metadata update.

`kernel/audit.c` and `include/kernel/audit.h` keep a fixed
`AUDIT_RING_CAPACITY = 32` overwrite ring. Each record carries a monotonically
assigned 64-bit sequence, a timer-tick timestamp, a type, a status, a subject,
and a detail value. `audit_init()` clears the ring, records the capacity, and
emits a boot record. `audit_emit()` is IRQ-safe and never allocates or fails;
the oldest record is overwritten when the ring is full. `audit_read()` rejects
sequence 0, future sequences, sequences already overwritten, slot mismatches,
and NULL output, and `audit_report()` prints capacity, the latest sequence, and
the overwrite count. Event types cover boot, live-patch register/apply/rollback/
denial, lockdown set/denial/privilege, module load/denial, and self-test. M20
adds the `audit_info`/`audit_read` syscalls, which require the initial user
namespace plus `CAP_SYS_ADMIN` and copy through the checked user path. A reader
that falls behind by 32 records observes gaps as 0 results. M21 adds a persistent
log at `/mnt/audit.log`: a 40-byte little-endian header
(`KAUDIT10` magic, version 1, entry size 48, per-boot id, record count,
reserved) followed by 48-byte entries (boot id, sequence, timestamp, type,
status, subject, detail). `audit_persist_sync()` validates or initializes the
header, appends only records
newer than the last successful sync, rewrites the header, and calls
`vfs_fsync`. The sync is idempotent; overwritten ring records advance
`dropped`; a failed append or final header write advances `errors` and leaves
`last_sequence` unchanged so a later sync retries. The format bound is 65,536
records, but the effective per-file capacity is the 524,288-byte VFS limit
(about 10,921 entries); a full file returns `-EIO`.

M22 bounds and streams that log. Before an append that would push the active
file past `AUDIT_LOG_ROTATE_BYTES` (16,384), `audit_rotate()` retires
generation `.3` (its header record count is added to `retired`), renames
`.2`→`.3`, `.1`→`.2`, and the active file→`.1`, and the sync recreates the
active file with the same boot id and `records=0`. `AUDIT_LOG_GENERATIONS` is
3, so the chain is at most four files and a 32-entry ring window (1,536 bytes)
fits in one generation. `audit_next_boot_id()` scans the active file and all
generations on the first sync of an epoch, takes the maximum valid header boot
id, and returns that plus one (or 1 when none is valid); the id is cached until
`audit_persist_reset()`, and every appended entry records the producing boot.
`audit_persist_set_path()` requires `strlen(path) + 3 <=
AUDIT_PERSIST_PATH_MAX` (128) so the highest suffix fits and otherwise returns
`-ENAMETOOLONG`. `audit_persist_stream(index, entry)` walks the retained chain
oldest-first (`.3`, `.2`, `.1`, active), skipping missing files, and returns 1
with the entry, 0 past the retained end, `-EINVAL` for NULL internal pointers,
`-ENODEV` without VFS, `-EBUSY` when sync or another stream holds the shared
guard, and `-EIO` for a short/invalid header or malformed entry. Sync and
stream therefore never share a half-written header. A rotation or append
failure is counted in `errors` and retried from the unchanged
`last_sequence`, but the chain is not rolled back or repaired, so a failure in
the middle of the rename sequence can leave a partially rotated set. There is
no time-based or configurable rotation, compression, archival sink, external
shipping, integrity chaining/signatures, secure deletion, repair pass,
filtering, rate limiting, subscription, per-container view, or syscall-wide
auditing. `UAPI_SYS_AUDIT_SYNC` (70) exposes the flush and
`UAPI_SYS_AUDIT_STREAM` (71) exposes one indexed entry including its boot id,
both under the initial user namespace plus `CAP_SYS_ADMIN`. The stream denial
advances the audit-denial counter, a bad output pointer returns `-EFAULT`, and
every call advances the stream counter.

`kernel/lockdown.c` and `include/kernel/lockdown.h` implement a monotonic
policy: `LOCKDOWN_NONE` < `LOCKDOWN_INTEGRITY` < `LOCKDOWN_CONFIDENTIALITY`.
`lockdown_set()` accepts a higher level, treats a same-level set as a silent
no-op, rejects a downgrade with `-EPERM` plus an audit denial, and rejects values
above CONFIDENTIALITY with `-EINVAL`. The level is stored with release/acquire
atomics and never decreases. Module loading is denied at INTEGRITY, so
`kmod_load()` and `kmod_load_boot()` return `-EPERM` and emit `MODULE_DENIED`;
live-patch apply is denied at CONFIDENTIALITY and emits `LIVEPATCH_DENIED`.
Successful module loads and patch transitions are also audited. M20 adds the
public `lockdown_get` syscall and the initial-namespace/`CAP_SYS_ADMIN`
`lockdown_set` syscall; rejected privileged writes emit
`AUDIT_TYPE_LOCKDOWN_PRIVILEGE`. M21 adds `lockdown_parse_boot()` and
`lockdown_apply_boot()`: the command line is scanned for
whitespace-separated `lockdown=none|integrity|confidentiality` (or `0|1|2`)
tokens, the maximum valid request wins, invalid values return `-EINVAL`
without touching policy, and the single application happens after
`lockdown_init()` and before `kmod_load_boot()`. A successful application
emits `AUDIT_TYPE_LOCKDOWN_BOOT` (23); a downgrade is rejected with `-EPERM`.
The policy still has no sysctl or file interface, no runtime re-parse, no
signed policy, and no enforcement points beyond module load and patch apply.
`container_syscall_allowed()` now treats syscall numbers at or
above 64 as denied when a seccomp filter is active, so the M20–M32 ABI
additions cannot bypass the two-word mask; an unfiltered process still reaches
every call, and the install interface is unchanged.

Hardening in M19 is a self-test over mechanisms that predate it. The
`hardening.image_policy` test sweeps every 4 KiB image page and requires text to
be present/supervisor/RX, rodata to be present/supervisor/R/NX, and data/bss to
be present/supervisor/RW/NX. It checks the 38 known guard pages (the 64 KiB
main stack, five stacks for each of eight CPUs, and 32 scheduler thread stacks)
are unmapped, verifies CR0.WP and NX/SMEP/SMAP, and uses the exception-probe
machinery to prove that a text write faults with present/write/supervisor and a
rodata execute faults with present/instruction. M23 adds a global compiler
stack guard, M24 extends it to TLS `%fs:0x28` per-CPU/per-task guards,
userland instrumentation, and an exercised module canary, M25 adds
mandatory RSA-2048/SHA-256 module signatures with pre-parse loader enforcement,
M26 adds kernel-image KASLR through Limine relocation of the PIE image,
M27 adds KPTI, M28 adds dual-feature-gated PCID tagging, M29 adds
supervisor CET-IBT and per-process user CET shadow stacks, M30 adds
ring-3 TLS guard rotation with thread seed/retire, M31 adds the volatile
module-signing keyring with provisioning, rotation, and permanent per-boot
revocation, and M32 adds retpoline plus the CPUID/MSR-gated speculation
controls; this M19
self-test
still does not cover CFI beyond ENDBR,
per-thread userland canaries or a user TLS ABI, stack-clash protection,
secure/measured boot, persistent module keys or
certificate chains, KASLR entropy or physical/userland
randomization, microcode loading,
AMD-specific alternatives, per-thread STIBP, heterogeneous per-CPU
speculation detection, or an attack-resistance proof. RSB filling and BHI
policy arrive in M40, M41 adds the bounded userspace Spectre-v1/v2 regression
harness, and M42 adds the status/control ABI with per-process SSBD policy and
scheduler apply/restore; M33–M38 add typed CFI, Secure Boot, measured boot,
certificate chains and the persistent key store, instrumentation coverage, and
the side-channel suite, M43 adds the TPM-sealed key store, and M44 adds
nonce-bound TPM quotes with event-log retrieval. Hardware-verified
CET execution is also absent on the recording host.
