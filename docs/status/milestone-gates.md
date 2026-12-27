# Milestone gates

Scope, checks, and evidence gates for the retained M1–M47 milestones except
M33, whose gate is in [gate verification](../testing/gate-verification.md). For
the current status, start at the [status overview](README.md). M48–M54 test
counts, matrices, and evidence are recorded in the
[verification matrix](verification-matrix.md) and the
[Stage 13 plan](../plans/stage13.md); the detailed M1–M38 gate procedures are
also retained in [gate verification](../testing/gate-verification.md).

## Milestone gates

Each subsection records the acceptance gate and the frozen evidence for a
delivered milestone. The gates below cover M1–M47, with the Stage 13
milestones M43–M47 first and the earlier milestones after them. For M48–M54,
use the [verification matrix](verification-matrix.md) and the
[plans index](../plans/README.md).

### M45: signed revocation distribution

M45 adds file-based revocation distribution over the M36 keyring. It is not an
online service and does not recover a compromised revocation key.

- **Bundle:** `include/kernel/revocation.h` and `uapi/revocation.h` define an
  80-byte header (`KREVB001`, version 1, header size 80, signature algorithm 1,
  entry count 0–32, monotonic serial, `issued_at`, issuer id, flags, and a
  32-byte issuer fingerprint), 40-byte entries (`key_id`, zero flags, 32-byte
  key fingerprint), and a 256-byte RSA-2048 PKCS#1 v1.5 SHA-256 signature over
  the header and entries. The exact size must be header + entries + signature;
  the UAPI cap is 2,048 bytes.
- **Validation:** the kernel rejects an unknown magic/version, nonzero
  header/entry flags, an entry count over 32, truncation or oversize, a bad
  signature, an issuer fingerprint mismatch, duplicate or conflicting entries,
  an unknown key id, a fingerprint mismatch, a bundle naming the current
  revocation key, and an equal/lower serial. Every denial leaves the keyring
  and stored serial unchanged and emits audit type 53.
- **Boot:** `revocation_boot()` runs before module loading. A missing
  `/mnt/revocations.bundle` is not an error. The `revocation=seed` variant ISO
  copies `/etc/revocations.bundle` only when the destination is absent, so a
  two-boot cell can use one measured ISO. A stale or malformed boot bundle is
  logged and does not stop the boot; the persisted serial and tombstones still
  govern verification.
- **Persistence:** the M36 store keeps its 56-byte header, 352-byte records,
  version 1, and zero reserved field when no bundle has been applied. After an
  apply, export appends a 56-byte `MKREV001` trailer with version 1, reserved
  zero, the serial, revoked ids/fingerprints, and a SHA-256 checksum over the
  header, records, and trailer. Load rejects rollback, a missing trailer when a
  nonzero serial is live, a bad checksum, and malformed tombstones.
  `keyseal_persist_store()` re-seals generation + 1 or writes the plaintext
  store when keyseal is off/unsealed. Apply rolls back the in-memory serial and
  every slot if persistence fails.
- **Syscall:** `UAPI_SYS_REVOCATION_APPLY` is 76. The call takes a user path,
  optional status output pointer and size, and three zero-required slots. Path
  0 queries the 72-byte status without applying. It requires root in the
  initial user namespace even for a query, emits type 53 with `-UAPI_EPERM` on
  denial, and returns `-UAPI_EINVAL` for nonzero flags/reserved values or a
  short status buffer and `-UAPI_EFAULT` for a bad path. Success emits type 52
  and returns serial, applied/denied/entry counters, format version, last
  error, and the revocation public-key fingerprint.
- **Tool and module:** `/bin/revocationctl` parses its single `argv[0]` string
  as `apply <path>` or `status`. `/bin/m45module` is a module signed by M45
  key A and packed into the initramfs for the revoked-module check. The
  revocation key id is 100; module keys are ids 6 and 7, and the alternate
  wrong-key fixture is id 101.
- **Five tests (341–345):** `revocation.import` applies serial 1/2 and checks
  atomic revocation and counters; `revocation.replay` rejects equal/lower
  serials and zero serial with audit checks; `revocation.signature` covers
  wrong key, bad issuer, self-naming, modified signature, truncation, bad
  version/flags, duplicate, conflict, unknown id, and fingerprint mismatch;
  `revocation.persist` mounts KFS, applies through the ring-3 tool, rolls back
  a failed persistence step, reloads after a simulated reboot, rejects
  re-provisioning with `-UAPI_EEXIST`, and advances to serial 2;
  `syscall.m45_table` pins syscall 76, the 76-entry table, all names, frozen
  bounds, audit types 52/53, bundle/status sizes, the status query, error
  paths, the admin-denied audit, and a successful syscall apply.
- **Matrix and limits:** four ordinary cells pass 345/345 and four release
  two-boot cells show serial 1 applied then replayed as stale, with the module
  denied in both boots; a no-bundle cell starts at serial 0 and loads the
  module. The self-test tree audits 145 objects plus 8 module objects, 3,066
  functions, 3,066 ENDBR64, 3,052 canaries, and 14 exceptions; the release tree
  audits 97 objects plus 8 module objects, 2,316 functions, 2,316 ENDBR64,
  2,303 canaries, and 13 exceptions.
- **Artifacts:** M45 adds `include/kernel/revocation.h`,
  `include/kernel/m45_tests.h`, `kernel/revocation.c`,
  `kernel/tests/m45_tests.c`, `uapi/revocation.h`,
  `user/revocationctl.c`, `modules/m45sample.c`, and
  `tools/make-revocation-fixtures.py`; it extends `kernel/module_keyring.c`,
  `include/kernel/module_keyring.h`, `kernel/keyseal.c`,
  `include/kernel/keyseal.h`, `kernel/syscall.c`, `include/kernel/syscall.h`,
  `kernel/main.c`, `include/kernel/audit.h`, `include/kernel/config.h`,
  `uapi/syscall.h`, `user/include/userlib.h`, `user/Makefile`, `Makefile`,
  `tools/test-qemu.sh`, and `tools/check-instrumentation.py`. It adds no
  Limine module and keeps `VFS_MAX_MOUNTS` at 32.

### M45 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Bundle import | **PASS** | `revocation.import`; serial 1 revokes id 6, serial 2 revokes id 7, both are denied, counters report `serial=2 revoked=2 applies=2`, and at least two type-52 records are present |
| Replay and serial monotonicity | **PASS** | `revocation.replay`; equal and lower serials return `-UAPI_EACCES` with the serial unchanged and the unrevoked key still trusted; serial 0 is `-UAPI_EINVAL`; three stale EACCES and one EINVAL denial are audited |
| Signature and malformed bundles | **PASS** | `revocation.signature`; wrong key, bad issuer, self-naming, modified signature, truncation, version 2, nonzero entry flags, duplicate, conflict, unknown id, and fingerprint mismatch are denied; `denials=11 tampered=1 truncated=1`; a valid bundle then advances to serial 1 |
| Atomic apply and persistence | **PASS** | `revocation.persist`; a failed persistence path leaves serial 1 and key B trusted, a reset/reload preserves serial 1 and denies key A, re-provisioning key A under its old or a fresh id returns `-UAPI_EEXIST`, and serial 2 survives a second reset/reload |
| Revoked module | **PASS** | `revocation.persist` and all ordinary cells; `/bin/m45module` load returns `-13` with `module signing key is revoked` after key A is revoked |
| Syscall and privilege gate | **PASS** | `syscall.m45_table`; call 76, 76-entry table, `UAPI_SYSCALL_M45_MAX == 76`, M44 bound at 75, M43/M42 at 73, older at 71, status query, EINVAL/EFAULT, admin-denied EPERM plus audit, and a successful syscall apply |
| Two-boot swtpm persistence | **PASS** | `m45-uefi-{kvm,tcg}-revocation-{seed,unseal}.log`; seed reports serial 1 applied and seals generation 1; reboot unseals generation 2, rejects the same bundle as stale, and still denies the module |
| No-bundle path | **PASS** | `m45-uefi-kvm-revocation-nobundle.log`; `backend=none`, `serial=0`, no denial line, and `kmod: loaded "m12sample"` |
| Bundle and public key | **PASS** | `m45-revocation-bundle.txt`; 376-byte release bundle `a47a2779...b5c`, serial 1, M25 id 1 entry, issuer/public fingerprint `b9765707...f85`; self-test fingerprint `7e649fe8...c35` |
| swtpm command path | **PASS** | `m45-swtpm-commands-{kvm,tcg}.txt`; KVM CreatePrimary 3/Create 2/Load 1/Unseal 1, TCG CreatePrimary 4/Create 2/Load 2/Unseal 2, plus policy/session/flush counts |
| Full matrix | **PASS** | 345/345 in four ordinary cells; four release seed/unseal boots and one no-bundle boot; frozen `build/m45-final-{selftest,release}` trees |
| Host audit | **PASS** | [`m45-instrumentation-audit.txt`](../evidence/stage1/m45-instrumentation-audit.txt); 3,066/3,066 self-test ENDBR64 with 3,052 canaries and 14 exceptions; 2,316/2,316 release ENDBR64 with 2,303 canaries and 13 exceptions |
| Online service / hardware key custody | **NOT CLAIMED** | File-based distribution only; no CRL/OCSP, TLS, transparency log, wall-clock expiry, compromised-revocation-key recovery, UEFI firmware-key revocation, production key ceremony, or physical-TPM evidence |

### M47: atomic ELF64 execve

M47 adds `execve` (77) over regular `ET_EXEC` images. It stages a complete new
address space and commits only after validation, so a failed exec cannot
damage the running image.

- **Atomic replacement:** `kernel/user.c:user_exec_current()` parses and
  validates the image, builds private image pages, VMAs, the user stack and
  vectors, and the shadow-stack state in the live process slot, snapshotting
  the old VM state. Any failure restores the snapshot and leaves the old
  stack, descriptor table, and address space intact. On success the exec path
  publishes the new user thread first, closes `O_CLOEXEC` descriptors, frees
  the old address space, updates per-CPU `user_cr3` and `IA32_PL3_SSP`, and
  rewrites the saved syscall frame.
- **Bounded vectors:** at most 16 argv and 16 env strings, each at most 128
  bytes including the NUL. Over-limit counts or unterminated/oversized
  strings return `-E2BIG`; bad user pointers return `-EFAULT`; `execve(path,
  NULL, NULL)` starts the new image with argc=0. The SysV vectors are built
  on the new stack, and `user/start.c` publishes `char **user_envp` without
  changing every `user_main(argc, argv)` signature.
- **Descriptors and identity:** the pid, uid/gid and namespace proxies, root,
  and audit identity survive exec. Descriptors without `O_CLOEXEC` survive;
  descriptors with `UAPI_O_CLOEXEC` close only at commit, so a failed exec
  retains them. The file is read into a heap buffer and copied into private
  pages, so truncating or rewriting the backing file after exec does not
  change the running image.
- **Image and permission rules:** only regular files are accepted; directories
  and special files return `-EACCES`. A mode with no execute bit is denied
  even for uid 0. Malformed ELF, W^X `PT_LOAD`, `PT_INTERP`, and non-`ET_EXEC`
  images return `-ENOEXEC`; missing files return `-ENOENT`; oversized images
  return `-E2BIG`. Path resolution uses the caller's chroot/namespace root.
- **Six tests (351–356):** `exec.basic` checks pid-preserving replacement and
  one success count; `exec.argv_env` covers 16/16 maximum vectors, empty
  strings, spaces, `a=b=c`, 127-byte strings, over-limit `E2BIG`, and argc=0;
  `exec.fd_cloexec` checks keep/close and failed-exec retention;
  `exec.failure_atomic` covers `ENOENT`, `ENOEXEC`, W^X, and `EFAULT` while the
  old image continues; `exec.permissions` covers zero execute bits, a
  directory, chroot resolution, and immutable-image truncation;
  `syscall.m47_table` pins the ABI and requires balanced mapped/unmapped,
  allocation/free, and open/close deltas over the whole section.
- **Matrix and limits:** four ordinary cells and the test-anchor Secure Boot
  cell pass 356/356; two release cells idle at the M47 banner with ABI 77.
  The ISO keeps 16 Limine modules and `cmdline: m4`, `kaslr: yes`,
  `measured_boot: yes`, and `VFS_MAX_MOUNTS` stays 32. M47 adds no Limine
  module and no kernel-linked user bytes; the seven exec fixtures live only in
  the initramfs.
- **Artifacts:** M47 adds `kernel/tests/m47_tests.c`,
  `include/kernel/m47_tests.h`, `user/exectest.c`, and
  `tools/make-exec-fixtures.py`; it extends `kernel/user.c`, `kernel/elf.c`,
  `kernel/sched.c`, `kernel/syscall.c`, `kernel/vfs.c`, the corresponding
  headers, `user/start.c`, `user/include/userlib.h`, `uapi/syscall.h`,
  `Makefile`, and `tools/test-qemu.sh`. It does not change the module count or
  the plain command line.

### M47 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Atomic replacement | **PASS** | `exec.basic` and `exec.failure_atomic`; one pid-preserving success, exact error returns for missing/malformed/W^X/bad-pointer inputs, and the old image continues after each failure |
| Bounded argv/env | **PASS** | `exec.argv_env`; 16/16 vectors, empty strings, spaces, `a=b=c`, 127-byte strings, `E2BIG` for over-limit counts and 128-byte strings, and argc=0 |
| Close-on-exec | **PASS** | `exec.fd_cloexec`; plain descriptors survive, `O_CLOEXEC` closes only on success, and a failed exec retains it |
| Permissions and immutable image | **PASS** | `exec.permissions`; zero execute bits denied even to uid 0, directory denied, chroot-relative target loads, and truncating `/bin/execmutable` after exec does not affect the running image |
| Leak accounting | **PASS** | `syscall.m47_table`; mapped/unmapped, page-allocation/free, and VFS open/close deltas balance across tests 351–356; values in `m47-manifest.txt` |
| ABI and configuration | **PASS** | `syscall.m47_table`; 77 calls, M45/M46 bounds stay 76, 16 Limine modules, 32 mounts, `cmdline: m4`, `kaslr: yes`, `measured_boot: yes` |
| Full matrix | **PASS** | 356/356 in four ordinary cells and the Secure Boot cell; two release cells reach the M47 banner with ABI 77; artifacts and hashes in `m47-manifest.txt` |
| Host audit | **PASS** | [`m47-instrumentation-audit.txt`](../evidence/stage1/m47-instrumentation-audit.txt); ENDBR64 and stack-canary counts for both frozen trees |
| Tracked-file audit | **PASS** | [`m47-tracked-file-audit.txt`](../evidence/stage1/m47-tracked-file-audit.txt); no private key, `efi.img`, `secqemu.log`, `vars-sec.fd`, `xorriso.log`, `tools/__pycache__/`, or `tmp/` tracked |
| Shebang / interpreter / `execveat` / setuid / MT exec | **NOT CLAIMED** | Regular `ET_EXEC` only; no shebang, dynamic linking or `PT_INTERP`, `execveat`, `fexecve`, setuid transition, POSIX `ARG_MAX`, or exec from a multi-threaded process |

### M46: production Secure Boot key handling

M46 adds an external production Secure Boot hierarchy and a compiled anchor
check. It is not an automated operator ceremony, an HSM integration, or a
firmware key-management interface.

- **Build gate:** `PROD_SB=1` requires `SECUREBOOT_KEY_DIR` to contain
  `root.crt/key`, `intermediate.crt/key`, and `release.crt/key`; verifies the
  release certificate chains to the offline root through the intermediate;
  rejects test-labelled production subjects; and compiles only the public
  SHA-256 fingerprint and subject into
  `build/<tree>/generated/secureboot_anchor.h`. Missing material fails before
  an image is emitted, and a test certificate cannot be compiled as the
  production anchor. Test builds compile a per-build test anchor.
- **Anchor probe:** `kernel/secureboot.c` reads the UEFI `db` variable under
  the image security database GUID, walks `EFI_SIGNATURE_LIST` values, skips
  the 16-byte `EFI_SIGNATURE_DATA` owner, and compares each X.509 entry's DER
  SHA-256 with the compiled fingerprint. The report prints
  `anchor=production|test|unknown`, the compiled `kind`, and `db=1 entries=N`.
  A missing, malformed, truncated, or over-32-KiB variable is not trusted.
- **Policy:** `secureboot=production` requires active Secure Boot, a
  production build, and the compiled production certificate in `db`. `off`,
  `detect`, and `require` retain their M34 behavior; `require` still accepts a
  test anchor. Module signatures remain mandatory through the independent
  KMODSIG1 keyring and are not replaced by the UEFI anchor.
- **Hierarchy and rotation:** `tools/make-prod-key-hierarchy.sh` generates a
  throwaway offline root, intermediate, release signer, and old release signer
  under an ignored directory. `tools/sign-boot-chain.sh` verifies the chain,
  PE-signs Limine and the enrollment bootstrap with the release key, signs the
  independent module copies, emits a signed chain manifest, and writes PK/KEK/
  db `.auth` payloads. The rotation image trusts both the old and new release
  certificates while signing with the new key; the old-key image is rejected
  once `db` contains only the new certificate.
- **Five tests (346–350):** `secureboot.prod_anchor` checks the compiled kind,
  fingerprint, classification, and active `db` observation;
  `secureboot.test_reject` covers the production policy matrix and denies a
  test anchor; `secureboot.rotation` checks anchor classification, policy, and
  fingerprint stability; `secureboot.key_policy` pins the compiled production
  flag, 64-hex fingerprint, public subject, and absence of a private-key path;
  `syscall.m46_table` pins the ABI at 76, the 76-entry table, the revocation
  call, and unchanged module/revocation counts.
- **Matrix and limits:** four ordinary cells pass 350/350; the test-anchor
  Secure Boot cell passes 350/350; the production-anchor boot and rotation
  cells pass 350/350; the production release cell reaches the M46 banner under
  `secureboot=production`; the test-chain cell panics with exit 35 before
  self-tests; and the old-key cell is rejected by firmware after the old `db`
  entry is removed. The self-test and release trees keep 16 Limine modules,
  `VFS_MAX_MOUNTS` at 32, and `cmdline: m4`.
- **Artifacts:** M46 adds `include/kernel/m46_tests.h`,
  `kernel/tests/m46_tests.c`, `tools/make-prod-key-hierarchy.sh`,
  `tools/make-secureboot-anchor.py`, and `tools/sign-boot-chain.sh`; it
  extends `include/kernel/secureboot.h`, `kernel/secureboot.c`,
  `kernel/main.c`, `include/kernel/config.h`, `uapi/syscall.h`, `Makefile`,
  `tools/make-secureboot-image.sh`, `tools/sign-pe.py`, and
  `tools/test-qemu.sh`. It adds no syscall, no Limine module, and no initramfs
  entry.

### M46 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Production build gate | **PASS** | `PROD_SB=1` with `build/m46-prod-keys` builds the production anchor; missing material exits 2 before an image; a test certificate is refused as the production anchor |
| Anchor observation | **PASS** | `secureboot.prod_anchor`; production boot reports `anchor=production kind=production db=1 entries=1`, rotation reports `entries=2`, test build reports `anchor=test kind=test` |
| Test-chain rejection | **PASS** | `secureboot.test_reject` and `m46-uefi-kvm-secureboot-prod-reject.log`; production policy denies the test anchor, panic exit 35, exact reason, no test PASS marker |
| Rotation | **PASS** | `secureboot.rotation` and `m46-uefi-kvm-secureboot-rotation.log`; new-key image boots with old+new `db`, 350/350, then the old-key image is rejected by firmware with `Access Denied` |
| Public key policy | **PASS** | `secureboot.key_policy`; compiled production flag, 64-hex fingerprint, public subject, no private path; release fingerprint `C3186EF2...F0CC`, old `F55F5473...CD28` |
| ABI and module independence | **PASS** | `syscall.m46_table`; 76 calls, frozen bounds, revocation query unchanged, module count unchanged; KMODSIG1 signatures remain mandatory |
| Full matrix | **PASS** | 350/350 in four ordinary cells, the test-anchor Secure Boot cell, the production-anchor boot cell, and the rotation cell; release production-policy boot; build gates and chain manifests under `build/m46-final-*` |
| Host audit | **PASS** | [`m46-instrumentation-audit.txt`](../evidence/stage1/m46-instrumentation-audit.txt); 3,086/3,086 self-test ENDBR64 with 3,072 canaries and 14 exceptions in both self-test trees; 2,328/2,328 release ENDBR64 with 2,315 canaries and 13 exceptions |
| Tracked-file audit | **PASS** | [`m46-tracked-file-audit.txt`](../evidence/stage1/m46-tracked-file-audit.txt); no M46 private key, `.auth`, `.esl`, `efi.img`, `vars-sec.fd`, `sec-qemu.log`, or `xorriso.log` tracked; pre-existing M25/M31 test-only JSON keys are unchanged |
| Operator ceremony / HSM / firmware key management | **NOT CLAIMED** | Throwaway hierarchy and scripted enrollment only; no HSM, automated ceremony, kernel firmware-key update, UEFI revocation, or compromised-build-host protection |

### M44: remote attestation

M44 adds nonce-bound TPM 2.0 quotes and event-log retrieval to the M35 TPM
driver and the M43 hardening line. It is not a remote attestation service and
does not prove that the running kernel is free of compromise.

- **Attestation key:** `kernel/tpm.c` creates a restricted ECDSA P-256/SHA-256
  signing key under the endorsement hierarchy with TPM2_CreatePrimary, using a
  fixed template so the public area is deterministic for a given TPM seed. The
  AK public area and fingerprint are cached for the boot and returned in every
  quote. The AK is not a module-signing key.
- **Quote:** `kernel/attest.c` serializes quote generation with a spinlock and
  returns the 176-byte versioned `uapi_attest_quote_header`, the AK public area,
  the selected PCR values in ascending index order, the raw `TPMS_ATTEST`, and
  the raw `TPMT_SIGNATURE`. The header pins magic `ATTQ`, version 1, TPM/test
  flags, total size, nonce size, PCR count, component sizes, the AK
  fingerprint, the nonce, the 3-byte PCR selection bitmap, the SHA-256 digest
  of the quoted PCR values, and reserved bytes. Header plus payload must consume
  exactly the returned size.
- **Syscalls:** `UAPI_SYS_ATTEST_QUOTE = 74` copies a 1–64-byte nonce from
  user space, selects the TPM backend, and copies the record out only after
  capacity validation. `UAPI_SYS_ATTEST_LOG = 75` pages the TCG2 or kernel
  measurement log in at most 4,096-byte chunks after a 40-byte
  `uapi_attest_log_chunk` header; a zero output pointer with zero capacity
  returns the total size. Bad pointers, flags, kinds, offsets, zero/oversized
  nonces, and oversized PCR masks fail with `-UAPI_E*`. The synthetic test
  backend is compiled only under `CONFIG_SELFTEST` and is not reachable through
  syscall 74.
- **Logs:** the TCG2 branch returns the captured firmware event log and its
  present/parsed flags; the kernel branch serializes the M35 measurement log as
  a 96-byte `uapi_attest_meas_header` plus 248-byte entries carrying the label,
  digest, data, and resulting PCR 10 chain value. Audit types 50/51 record
  quotes and denials.
- **Ring-3 probe and verifier:** `/bin/attestprobe` requests a 32-byte nonce
  quote over PCR 8/9/10, pages both logs, and writes `/m44/attest.bundle`,
  `/m44/quote.bin`, and `/m44/attest-report.txt` to KFS. `tools/verify-quote.py`
  version 1.0 is dependency-free Python; it verifies the ECDSA P-256/SHA-256
  signature against the returned AK public area, the nonce, the PCR digest,
  the TCG2 replay into PCR 8/9, and the kernel measurement replay into PCR 10.
- **Six tests (335–340):** `attest.quote_shape` validates the header, sizes,
  nonce echo, selection bitmap, payload layout, AK/attestation/signature shape,
  untouched trailing bytes, and the ring-3 probe; `attest.pcr_binding` injects
  PCR changes and checks the quoted PCR and digest follow, replay stability,
  and a direct TPM read; `attest.nonce` sweeps 1–64-byte nonces, checks echo and
  replay rejection, and pins the argument errors; `attest.log_replay` pages
  both logs, replays PCR 8/9/10, and checks chunk headers and bounds;
  `attest.denial` covers no-TPM, stopped-TPM, AK-failure, bad-pointer,
  malformed-argument, and audit paths; `syscall.m44_table` pins ABI 74/75, the
  75-entry table, names and handlers, the frozen bounds at 71 and 73, audit
  types 50/51, and the header/log constants.
- **Matrix and limits:** six self-test cells pass 340/340 (four ordinary plus
  two swtpm) and two release cells idle at the M44 banner with ABI 75. Both
  swtpm cells produce a verifier PASS, explicit replayed-nonce and altered-PCR
  rejection, three TPM2_CreatePrimary and three TPM2_Quote commands, matching
  quoted PCR 8/9/10 values, and AK/quote hashes recorded in the manifest. The
  ordinary cells are the explicit unsupported/no-TPM cells: the syscall path
  returns `-UAPI_ENODEV` while the in-kernel tests use the non-ABI test backend.
  The self-test tree audits 142 objects plus 7 module objects, 3,020 functions,
  3,020 ENDBR64, 3,006 canaries, and 14 documented exceptions; the release tree
  audits 95 objects plus 7 module objects, 2,290 functions, 2,290 ENDBR64,
  2,277 canaries, 13 exceptions, and one expected unused-exception warning.
- **Artifacts:** M44 adds `include/kernel/attest.h`,
  `include/kernel/m44_tests.h`, `kernel/attest.c`, `kernel/tests/m44_tests.c`,
  `uapi/attest.h`, `user/attestprobe.c`, `user/include/attest_probe.h`, and
  `tools/verify-quote.py`; it extends `kernel/tpm.c`, `include/kernel/tpm.h`,
  `include/kernel/audit.h`, `include/kernel/config.h`, `include/kernel/instrumentation.h`,
  `kernel/syscall.c`, `kernel/main.c`, `kernel/fs/kfs.c`, `kernel/linker.lds`,
  `user/include/userlib.h`, `user/Makefile`, `uapi/syscall.h`, `Makefile`, and
  `tools/test-qemu.sh`. It adds no Limine module and raises
  `KFS_MAX_MOUNTS` from 2 to 4 for the evidence store.

### M44 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Quote shape and signature | **PASS** | `attest.quote_shape`; versioned header, AK/PCR/attestation/signature lengths, ECDSA P-256 shape, nonce echo, selection bitmap, PCR digest, untouched trailing bytes; verifier reports `signature=ecdsa-p256-sha256-ok` |
| PCR binding | **PASS** | `attest.pcr_binding`; injected PCR changes flow into the quoted value and digest, unchanged input is byte-identical, real TPM PCR 7 matches a direct read |
| Nonce freshness | **PASS** | `attest.nonce`; 1–64-byte sweep, echo in header and TPMS_ATTEST, distinct quotes for distinct nonces; verifier rejects the replayed nonce for both accelerators |
| Log replay | **PASS** | `attest.log_replay`; chunk paging and bounds, TCG2 replay into PCR 8/9, kernel `SHA256(chain || digest)` replay into PCR 10, all matching the quote; verifier reports identical PCRs and replay hashes |
| Denial and audit | **PASS** | `attest.denial`; no-TPM `-UAPI_ENODEV`, injected stopped TPM and AK failure, bad pointers, malformed kinds/flags/offsets, at least six type-51 records; the test backend stays out of the syscall ABI |
| ABI and modules | **PASS** | `syscall.m44_table`; syscalls 74/75, 75-entry table with non-empty names, `UAPI_SYSCALL_M44_MAX == 75`, M42/M43 bounds at 73, older bounds at 71, audit types 50/51, 16 modules |
| swtpm TPM command path | **PASS** | `m44-swtpm-commands-{kvm,tcg}.txt`; three TPM2_CreatePrimary and three TPM2_Quote commands per boot, AK public area, probe quote over PCR 8/9/10 |
| Host verifier | **PASS** | `m44-uefi-{kvm,tcg}-verify-success.txt`; `verify-quote 1.0: PASS`, ECDSA P-256/SHA-256 OK, AK fingerprint/public hash, quote hash, PCR values, TCG2/kernel replay hashes |
| Negative verification | **PASS** | `m44-uefi-{kvm,tcg}-verify-{nonce,pcr}.txt`; replayed nonce and altered PCR are rejected with explicit nonce and digest errors |
| Unsupported/no-TPM | **PASS** | `m44-attest-unsupported.txt`; TPM `state=unsupported`, quote `backend=test flags=0x2`, `tpm=0`, `no_tpm=1`; syscall path still selects TPM and returns `-UAPI_ENODEV` |
| Full matrix | **PASS** | 340/340 in four ordinary self-test cells and two swtpm self-test cells, plus two release cells at the M44 banner and ABI 75; frozen `build/m44-final-{selftest,release}` trees |
| Host audit | **PASS** | [`m44-instrumentation-audit.txt`](../evidence/stage1/m44-instrumentation-audit.txt); 3,020/3,020 self-test ENDBR64 with 3,006 canaries and 14 exceptions; 2,290/2,290 release ENDBR64 with 2,277 canaries and 13 exceptions |
| Remote service / hardware TPM | **NOT CLAIMED** | swtpm only; no attestation service, AK certificate chain to a vendor, TPM ownership/provisioning, NV storage, DAA/ECDAA, privacy-preserving quoting, freshness beyond the caller nonce, userspace attestation, or resistance to a compromised kernel |

### M43: TPM-sealed key store

M43 opens Stage 13 with an at-rest protection layer over the M36 key-store
format. It is not hardware key custody, runtime memory sealing, or an
anti-rollback mechanism.

- **AES-256-GCM:** `kernel/aes_gcm.c` is a freestanding implementation with a
  12-byte nonce, 16-byte tag, AAD, GHASH, and constant-time
  `aes256_tag_equal()`. Two NIST vectors run in `keyseal.roundtrip`; modified
  ciphertext or tag fails without returning plaintext.
- **TPM sealing:** `kernel/tpm.c` drives TPM2_CreatePrimary for a restricted
  ECC P-256 storage key, TPM2_Create for a sealed 32-byte data-key object,
  TPM2_StartAuthSession with an explicit authHash, TPM2_PolicyPCR,
  TPM2_Unseal, and chunked TPM2_GetRandom. The policy digest is
  `SHA256(oldPolicy[32] || TPM_CC_PolicyPCR_be32 ||
  TPML_PCR_SELECTION_wire || SHA256(concat(selected PCR values)))`. The default
  policy is PCR 7 and PCR 10; `pcr7` is the narrower recovery policy. A policy
  digest mismatch is rejected before Unseal.
- **Envelope:** the 80-byte header carries `KSEAL001`, version 1, flags (TPM
  and sealed), generation, policy, sealed-blob size, ciphertext size, a
  12-byte TPM nonce, the SHA-256 policy digest, and reserved bytes. The header
  is GCM AAD. The write path is temp-file, fsync, rename, then removal of the
  plaintext store; the M36 header/record validation still runs after
  decryption.
- **Key-store API:** `module_keyring_store_export()` and
  `module_keyring_store_import()` expose the same 56-byte header, 352-byte
  records, and tombstones in memory. `store_save`/`store_load` are refactored
  over them while preserving the M36 error strings. Import validates the
  header, checksum, record layout, capacity, and conflicts before changing the
  live keyring.
- **Boot policy:** `keyseal=off|auto|require` defaults to `auto`;
  `keyseal-pcr=pcr7|pcr7_10` defaults to `pcr7_10`. Repeated mode tokens pick
  the strictest mode; conflicting PCR policies and malformed or prefix-only
  tokens are rejected. `off` reports `disabled`; `auto` reports `sealed` only
  after an authenticated unseal and otherwise `unsealed`; `require` returns
  `-UAPI_EPERM` and panics on a missing TPM, policy mismatch, authentication
  failure, or unavailable persistent storage. Audit types 48/49 record state
  and denial events, and the report adds the envelope SHA-256 and counters.
- **Six tests (329–334):** `keyseal.roundtrip` checks two NIST AES-GCM vectors,
  constant-time tag equality, a four-record store seal/open/reimport across a
  simulated reboot, header fields, and error paths; `keyseal.policy` checks
  defaults, all modes, strictest-wins, conflict/malformed rejection, and the
  applied state; `keyseal.tamper` mutates header, sealed blob, ciphertext, tag,
  nonce, and generation and requires rejection without touching the live
  keyring; `keyseal.pcr_mismatch` checks the auto fallback, require denial,
  audit event, unchanged keyring, and recovery; `keyseal.require` runs the
  no-TPM and ready-TPM branches and checks the exact state, counters, and
  denial events; `syscall.m43_table` pins ABI 73, every name 1..73, the frozen
  historical bounds at 71, 16 modules, audit types 48/49, the envelope
  constants, and the two policy values.
- **Matrix and limits:** six self-test cells pass 334/334 (four ordinary plus
  two swtpm). Two-boot KVM/TCG seal/unseal cells use persistent media and
  swtpm state: the 752-byte envelope is written once, read on the second boot,
  and the keyring and KFS counters advance. The policy digest is identical
  across accelerators; the nonce and envelope hash differ. No-TPM `auto`
  reports `unsealed`; no-TPM `require` panics with `tpm=unavailable`;
  PCR-mismatch `require` panics with `tpm=rejected`; a flipped tag byte is
  rejected as an authentication failure. The self-test tree audits 140
  objects plus 7 module objects, 2,962 functions, 2,962 ENDBR64, 2,948
  canaries, and 14 documented exceptions; the release tree audits 94 objects
  plus 7 module objects, 2,265 functions, 2,265 ENDBR64, 2,252 canaries, 13
  exceptions, and one expected unused-exception warning.
- **Artifacts:** M43 adds `include/kernel/aes_gcm.h`,
  `include/kernel/keyseal.h`, `include/kernel/m43_tests.h`,
  `kernel/aes_gcm.c`, `kernel/keyseal.c`, and `kernel/tests/m43_tests.c`; it
  extends `kernel/tpm.c`, `include/kernel/tpm.h`,
  `include/kernel/module_keyring.h`, `kernel/module_keyring.c`,
  `include/kernel/audit.h`, `include/kernel/config.h`, `kernel/main.c`,
  `kernel/tests/selftests.c`, `tools/test-qemu.sh`, and `Makefile`. It adds no
  syscall, no Limine module, and no initramfs file.

### M43 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| AES-256-GCM | **PASS** | `keyseal.roundtrip`; two NIST vectors, exact ciphertext/tag, AAD vector, modified tag/ciphertext rejection, and constant-time tag equality |
| Sealed roundtrip | **PASS** | `keyseal.roundtrip`; four-record store sealed at generation 7, header fields, open, byte-for-byte recovery, reimport after keyring reset, trusted/revoked/expired counts, and `store_loads` |
| Boot policy | **PASS** | `keyseal.policy`; `off`/`auto`/`require`, `pcr7`/`pcr7_10` defaults, strictest-wins, conflict and malformed rejection, and the applied state |
| Tamper rejection | **PASS** | `keyseal.tamper`; header, sealed blob, ciphertext, tag, nonce, and generation mutations denied with the live keyring unchanged; all four self-test cells report the marker |
| PCR mismatch | **PASS** | `keyseal.pcr_mismatch`; auto reports `unsealed`, require returns `-UAPI_EPERM` with a denial event, keyring unchanged, recovery succeeds; KVM/TCG release cells show `policy digest mismatch` and `auto` fallback, and the require variants panic with `tpm=rejected` |
| Require fail-closed | **PASS** | `keyseal.require`; no-TPM `auto=unsealed`, `off=disabled`, two denial events; ready-TPM `auto=sealed` and denial after a policy change. Release no-TPM KVM/TCG cells panic with `tpm=unavailable` and the exact reason |
| Two-boot TPM persistence | **PASS** | KVM/TCG seal and unseal cells: 752-byte envelope, 408-byte store, same envelope hash across boots, KFS counter 1→2, keyring verification 0→1, policy digest identical across accelerators |
| No-TPM fallback | **PASS** | `m43-keyseal-fallback-{kvm,tcg}.log`; `mode=auto state=unsealed backend=none tpm=none`, no envelope read/write, `fallbacks=1`, no sealed claim |
| Tag tamper release cell | **PASS** | `m43-keyseal-tamper-{kvm,tcg}.log`; `envelope authentication failed`, `auto` falls back, `denials=0`; restoring the byte reproduces the sealed hash |
| ABI and modules | **PASS** | `syscall.m43_table`; ABI 73, 73-entry table, names 1..73, historical M24/M40/M41 bounds at 71, 16 modules, audit types 48/49, constants; ABI unchanged from M42 |
| Full matrix | **PASS** | 334/334 in four ordinary self-test cells and two swtpm self-test cells; 10 release behavior cells plus the 4-boot seal/unseal pairs; frozen `build/m43-final-{selftest,release}` trees |
| Host audit | **PASS** | [`m43-instrumentation-audit.txt`](../evidence/stage1/m43-instrumentation-audit.txt); 2,962/2,962 self-test ENDBR64 with 2,948 canaries and 14 exceptions; 2,265/2,265 release ENDBR64 with 2,252 canaries and 13 exceptions |
| Hardware custody / anti-rollback | **NOT CLAIMED** | swtpm only, no ownership/provisioning/NV counter; the generation is authenticated but not monotonic against an older valid envelope; no runtime-memory sealing; M43 itself adds no remote attestation |

### M42: speculation status and control ABI

M42 completes Stage 12 with the only syscall-ABI change in the stage. It adds
a status/control surface and a narrow per-process policy; it is not a general
mitigation switch or an attack-resistance proof.

- **ABI transition:** `UAPI_SYS_SPEC_INFO = 72` and
  `UAPI_SYS_SPEC_CONTROL = 73`; `UAPI_SYSCALL_MAX` and
  `UAPI_SYSCALL_M42_MAX` are 73. `UAPI_SYSCALL_M24_MAX` through
  `UAPI_SYSCALL_M41_MAX` stay pinned to `UAPI_SYSCALL_M22_MAX` (71), so the
  retained prefix tests keep checking the old frozen bounds. M42 adds no
  Limine module and keeps `VFS_MAX_MOUNTS` at 32.
- **Status snapshot:** `uapi/spec.h` defines the packed 192-byte
  `struct uapi_spec_info` (magic `0x53504543`, version 1) with `abi_max`, the
  caller's SSBD policy, feature/vulnerability/control bitmaps, RSB/BHI/v2
  state, raw `IA32_ARCH_CAPABILITIES` and `IA32_SPEC_CTRL`, the speculation
  counters, and the configured CPU count. `spec_info` copies the snapshot to a
  checked user pointer and returns `UAPI_EFAULT` for a NULL kernel-side
  destination.
- **Control policy:** `spec_control` stores only the caller's `ssbd_policy`.
  AUTO and ON are available to any process; OFF requires uid 0 and is denied
  with `UAPI_EPERM` under `LOCKDOWN_CONFIDENTIALITY`. Invalid policies return
  `UAPI_EINVAL` before narrowing. A denial leaves the prior policy intact and
  emits `AUDIT_TYPE_SPEC_DENIED` (47); an accepted change emits
  `AUDIT_TYPE_SPEC_POLICY` (46). Returns are the stored policy value or a
  negative `UAPI_E*`.
- **Scheduler integration:** the process field is reset to AUTO at teardown
  and inherited across fork. The context-switch hook applies the incoming
  policy before the IBPB decision and restores the kernel default when leaving
  a process. It writes `IA32_SPEC_CTRL.SSBD` only when the CPU enumerates SSBD
  and reports an SSB vulnerability; otherwise it counts a skip. New counters
  cover switches, writes, applies, releases, restores, no-ops, skips, sets, and
  denials, and the report gains a `spec: ssbd` line.
- **Ring-3 probe:** `/bin/specprobe` mode 5 (`specprobe:spec`) runs ring-3
  `spec_info`, root `spec_control` ON/OFF, fork inheritance, invalid wide
  policy rejection, and a non-root child that must be denied OFF but allowed
  ON/AUTO. The parent stays root to write `/specprobe-spec`. Because M21 raised
  lockdown to confidentiality earlier in the boot, the root OFF request is
  denied in every recorded cell; the record sets
  `UAPI_SPECPROBE_SPEC_FLAG_OFF_DENIED` and the test requires the stored ON
  policy and the flag to match the live level.
- **Five tests (324-328):** `spec.info` validates the struct/version/ABI,
  feature/vulnerability/control mapping, BHI/RSB/v2 state, NULL rejection, and
  the mode-5 record/PID/10 checks; `spec.control` covers root ON, both live
  lockdown OFF branches, non-root denial, invalid policies, the pure
  uid/policy/lockdown matrix, audit records, and exact counters; `spec.switch`
  reads `IA32_SPEC_CTRL` back across ON/OFF/AUTO/leave transitions on SSBD
  hosts and checks the exact skip count elsewhere; `spec.report` requires no audit or
  counter change across two reports and clamps an invalid policy to AUTO;
  `syscall.m42_table` pins calls 72/73, names, the 73-entry table, historical
  bounds at 71, and factory stats.
- **Matrix and limits:** all eight self-test boots pass 328/328 (six positive
  cells plus both TPM cells); `tpm=require` fails closed, and both release
  cells idle at the M42 banner. KVM features `0x23f`, vulnerabilities `0x1d`,
  controls `0x2ef`, and two SSBD writes; AMD-family TCG is `0x200`/`0xd`/
  `0x280` with four skips; Skylake TCG is `0x200`/`0x1d`. The frozen self-test
  tree audits 137 objects plus 7 module objects, 2,871 functions, 2,871
  ENDBR64 with zero exceptions, 2,857 canaries, and 14 documented exceptions;
  the release tree audits 92 objects plus 7 module objects, 2,193 functions,
  2,193 ENDBR64, 2,180 canaries, and 13 exceptions.
- **Artifacts:** M42 adds `uapi/spec.h`, `kernel/tests/m42_tests.c`, and
  `include/kernel/m42_tests.h`; it extends `uapi/syscall.h`,
  `include/kernel/audit.h`, `include/kernel/speculation.h`,
  `kernel/speculation.c`, `include/kernel/user.h`, `kernel/user.c`,
  `kernel/syscall.c`, `uapi/specprobe.h`, `user/include/userlib.h`, and
  `user/specprobe.c`. It adds no Limine module and no initramfs file.

### M42 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| ABI transition | **PASS** | `syscall.m42_table`; calls 72/73, 73-entry table, names, every number 1..73 valid, historical `M24`/`M40`/`M41` bounds at 71, and `UAPI_SYSCALL_M42_MAX == UAPI_SYSCALL_MAX` |
| Status snapshot | **PASS** | `spec.info`; 192-byte versioned struct, feature/vulnerability/control mapping, raw capability/MSR fields, BHI/RSB/v2 state, NULL `UAPI_EFAULT`, and monotonic counters |
| Control policy | **PASS** | `spec.control`; root ON, live lockdown OFF denial, non-root OFF denial, ON/AUTO allowed, invalid policy rejection, stored-policy preservation, and audit types 46/47 |
| Scheduler apply/restore | **PASS (KVM)** | `spec.switch` reads `IA32_SPEC_CTRL` back across ON, OFF, AUTO, and leave-process transitions with exactly two writes; the initial ON is a no-op because the boot default already leaves SSBD set, and TCG records four skips because it does not model SSBD |
| Ring-3 probe | **PASS** | `/bin/specprobe` mode 5 in every self-test cell: `status=0 checks=10 verdict=4 reason=0`, fork inheritance, invalid wide policy, and non-root OFF denial; root OFF denial matches the live lockdown and retains ON |
| Report stability | **PASS** | `spec.report`; two reports emit no audit record, leave counters unchanged, and clamp an invalid policy to AUTO; the `spec: ssbd` line is present in self-test and release logs |
| Full matrix | **PASS** | 328/328 in the six positive cells and both TPM cells; `tpm=require` panic exit 35 with no tests; both release cells idle at the M42 banner with timeout 124, from frozen `m42-final-*` builds |
| Host audit | **PASS** | [`m42-instrumentation-audit.txt`](../evidence/stage1/m42-instrumentation-audit.txt); 2,871/2,871 self-test ENDBR64 with 2,857 canaries and 14 exceptions; 2,193/2,193 release ENDBR64 with 2,180 canaries and 13 exceptions |
| Attack resistance | **NOT CLAIMED** | `spec_info` is conservative kernel state, not an attestation; `spec_control` cannot weaken another process or kernel execution; OFF is root-only and lockdown-gated; TCG skips SSBD and KVM confirms the MSR path without measuring an attack |

### M41: exploit-regression probes

M41 adds a reproducible userspace speculation harness. It is a regression and
measurement tool, not an attack-resistance proof.

- **Probe and packaging:** `user/specprobe.c` is built as an ordinary
  freestanding ring-3 `ET_EXEC` and packed into the initramfs as
  `/bin/specprobe` only. It is not a Limine module, adds no syscall, and keeps
  the ABI at 71 calls and `VFS_MAX_MOUNTS` at 32. The kernel invokes it with
  the mode in `argv[0]`: `specprobe:control`, `specprobe:v1`,
  `specprobe:v2`, and `specprobe:contract[:<requested-trials>]`. Invalid
  modes exit 64 and write no record; contract trials clamp to 1..4096.
- **Harness and record:** `kernel/tests/m41_tests.c` loads the probe through
  the VFS, starts it, waits with a bounded timeout, reads the fixed result
  file, rejects short or trailing data, validates magic/version/mode/checksum,
  and requires the recorded PID to match the process the harness started. The
  packed 128-byte `struct uapi_specprobe_result` uses magic `0x53455031`,
  version 1, an FNV-1a checksum at offset 120, and explicit timing/vendor/
  verdict/reason fields. The probe's secret, victim window, and 1 MiB
  side-channel array are all in its own address space.
- **Control and v1:** the control flushes a known side-channel line, touches it
  architecturally, and times a direct read; it proves only that the timing
  harness can see a cached userspace line on that cell. v1 trains a
  conditional-bounds gadget with 128 randomized in-bounds calls, flushes a
  volatile bounds word, paves the secret line, and requests an out-of-bounds
  index. The unmasked and branchless `cmova`-masked models differ, and the v1
  gadget is examined at eight page-aligned copies because the misprediction is
  address-dependent on the recording microarchitecture.
- **v2 and contract:** v2 trains an indirect call through a volatile function
  pointer, switches to a safe target, and looks for a BTB-driven signal. It is
  best-effort: KVM records `inconclusive/no-signal` when no signal is seen.
  Contract mode runs the bounded architectural positive-control loop and
  pins the default, over-limit, zero, non-decimal, and unknown-mode behavior.
- **TCG contract:** QEMU TCG has a timing split but no speculation model, so
  v1 and v2 return `verdict=inconclusive`, `reason=no-speculation` (`7u`),
  zero completed trials, and zero leak/masked hits. The kernel test requires
  that exact shape, so an emulator timing artifact cannot pass the exploit
  gate or be described as a mitigation. Control and contract still exercise
  the timing harness on TCG.
- **Four tests (320-323):** `exploit.harness` validates the control record,
  exact length, checksum, PID, target bounds, and calibration; v1 requires
  256/256 unmasked leaks and 0/256 masked leaks on a distinguishable cell and
  the exact `no-speculation` record on TCG; v2 validates the target, trial
  counts, no fault, and matching ring-3-exit/RSB accounting, accepting
  `no-signal` on KVM and requiring `no-speculation` on TCG; contract pins the
  trial clamp, usage exits, 128-byte size, checksum offset 120, all record
  rejection paths, and `UAPI_SYSCALL_M41_MAX == 71u`.
- **Matrix and limits:** all five self-test cells pass 323/323. KVM v1 leaks
  256/256 and masked 0/256; TCG and `Skylake-Client` report
  `no-speculation`; v2 records no BTB signal on this host. The frozen
  self-test tree audits 136 C objects plus 7 module objects, 2,847 functions,
  2,847 ENDBR64 with zero exceptions, 2,833 canaries, and 14 documented
  exceptions; the release tree audits 92 objects plus 7 module objects, 2,183
  functions, 2,183 ENDBR64, 2,170 canaries, and 13 exceptions.
- **Artifacts:** M41 adds `uapi/specprobe.h`, `user/specprobe.c`,
  `kernel/tests/m41_tests.c`, and `include/kernel/m41_tests.h`. It adds no
  syscall, no Limine module, and no change to `VFS_MAX_MOUNTS`; the probe is
  initramfs-only and not part of the kernel C-function audit.

### M41 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Harness contract | **PASS** | `exploit.harness`; bounded load/wait, VFS read, exact 128-byte record, magic/version/mode/checksum, PID freshness, and userspace target bound |
| Positive control | **PASS** | All five self-test cells report a distinguishable cached line; `exploit.harness` requires leak, timing source, and at least half of the 32 direct reads |
| Spectre-v1 model | **PASS (KVM)** | KVM cells: unmasked 256/256 leaks, branchless masked 0/256; `exploit.spectre_v1` requires no user fault and the target to be page-aligned, 1 MiB, above `USER_IMAGE_BASE`, and below the user limit and kernel base |
| TCG no-speculation | **PASS** | TCG and `Skylake-Client`: v1/v2 report `inconclusive/no-speculation`, zero completed trials, zero hits, and no model run; `exploit.spectre_v1`/`exploit.spectre_v2` require that exact record |
| Spectre-v2 best effort | **PASS (contract)** | KVM records `inconclusive/no-signal`; the test validates the record, trial bounds, no fault, and matching ring-3-exit/RSB counters. No signal is not claimed as mitigation |
| Contract and ABI | **PASS** | `exploit.contract`; clamp `0 -> 1`, `999999 -> 4096`, usage exit 64 without a record, record size/checksum offset, rejection of bad magic/version/mode/checksum/short/long/NULL, and `UAPI_SYSCALL_M41_MAX == 71u` |
| Full matrix | **PASS** | 323/323 in all five self-test cells; both release cells idle at the M41 banner with timeout 124, from frozen `m41-final-*` builds |
| Host audit | **PASS** | [`m41-instrumentation-audit.txt`](../evidence/stage1/m41-instrumentation-audit.txt); 2,847/2,847 self-test ENDBR64 with 2,833 canaries and 14 exceptions; 2,183/2,183 release ENDBR64 with 2,170 canaries and 13 exceptions |
| Attack resistance | **NOT CLAIMED** | The control proves only that the timing harness works on that cell; the KVM leak proves this userspace gadget and training pattern produce a side effect, not that kernel data is reachable; masked zero is not proof that no Spectre-v1 shape exists; v2 `no-signal` is not a mitigation claim |

### M40: RSB filling and BHI policy

M40 adds return-stack-buffer filling on the three transitions this kernel
controls, and a conservative branch-history-injection policy. It is structural
and accounting evidence, not a proof that a transient-execution attack is
blocked.

- **RSB sequence:** `kernel/arch/x86_64/rsb.asm` defines `__rsb_fill`: a
  32-iteration `call` loop with `pause`/`lfence`, a `add rsp, 256` discard, and
  a single `ret`, 27 bytes in the linked image. It clobbers only RCX and flags
  and is a direct-call target, so supervisor CET-IBT needs no ENDBR prologue.
- **Fill sites and accounting:** `speculation_fill_rsb(reason)` is called from
  `speculation_context_switch()`, `speculation_user_exit()` (all four ring-3
  exit stubs call the wrapper), and `speculation_l1tf_vm_entry()`. Fills and
  skips are counted per reason. The fill is skipped only when enhanced IBRS is
  active and `ARCH_CAP_RSBA` is clear; the pure helper is tested for all four
  input combinations.
- **BHI decode and control:** `ARCH_CAP_BHI_NO` is bit 20 of
  `IA32_ARCH_CAPABILITIES`; `BHI_CTRL` is CPUID.7.2:EDX bit 4, read only for
  `GenuineIntel` with subleaf 2. `SPEC_CTRL.BHI_DIS_S` (bit 10) is attempted
  only when the control is enumerated, the CPU is BHI-vulnerable, and
  IBRS/IBPB exists. The code requires a successful readback and restores the
  previous `IA32_SPEC_CTRL` value on failure. State is reported as
  `not-affected`, `disabled`, `unsupported`, or `failed`; no unsupported host
  is claimed as mitigated.
- **Five tests (315-319):** `spec.rsb_shape` pins the linked byte sequence,
  length, `call`/`pause`/`lfence`/adjust/`ret` order, and single return;
  `spec.rsb_accounting` checks every reason and the fill/skip delta contract;
  `spec.bhi_decode` checks both bit decoders and the vendor rule against a
  fresh CPUID read; `spec.bhi_controls` checks the complete gating matrix,
  live write/skip accounting, and state names; `syscall.m40_table` pins the
  unchanged 71-call ABI.
- **Matrix and limits:** all five self-test cells pass 319/319. Every cell
  reports `rsb policy=fill` with `skips=0` and non-zero VM-entry accounting
  (2 on TCG, 7 on KVM). BHI is `not-affected` on the AMD-family TCG model and
  `unsupported` on KVM and `Skylake-Client`; the host exposes neither
  `BHI_NO` nor `BHI_CTRL`. One BIOS/TCG attempt hit a framebuffer/AP-logging
  race and another timed out in the M16 user-program cell; both passed on the
  next boot of the same frozen ISO and are recorded as flakes, not M40
  regressions.
- **Artifacts:** M40 adds no syscall, Limine module, initramfs file, or user
  program, keeps `VFS_MAX_MOUNTS` at 32 and the ABI at 71 calls, and adds
  `kernel/arch/x86_64/rsb.asm`, `kernel/tests/m40_tests.c`, and
  `include/kernel/m40_tests.h`.

### M40 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| RSB sequence shape | **PASS** | `spec.rsb_shape` checks the 27-byte linked sequence, `mov ecx,32`, one `call`, `pause` before `lfence`, the `add rsp,0x100`, a single trailing `ret`, and no second return |
| Fill call sites | **PASS** | `speculation_context_switch`, `speculation_user_exit` (called from all four ring-3 exit stubs), and `speculation_l1tf_vm_entry` each increment the matching per-reason counter in `spec.rsb_accounting` |
| Fill/skip policy | **PASS (unit)** | `speculation_rsb_fill_required(ibrs_all, rsba)` returns false only for `(true,false)` and true for the other three combinations; the live enhanced-IBRS/no-RSBA skip path is not reachable on the recording host or TCG |
| BHI decode | **PASS** | `spec.bhi_decode` checks `ARCH_CAP_BHI_NO` bit 20 and CPUID.7.2:EDX bit 4 with zero and single-bit inputs, compares against a fresh CPUID read, and enforces the Intel-only vulnerability rule |
| BHI control gating | **PASS** | `spec.bhi_controls` checks all four gating combinations, requires writes/skips to match the live capability set, and matches the state string to the recorded outcome |
| Live `BHI_DIS_S` write/readback | **NOT CLAIMED** | The i5-7200U host and both TCG models expose no `BHI_CTRL`, so every live cell records `unsupported` with `writes=0`; readback and failure-restore logic are exercised by the gating/accounting tests, not by hardware |
| RSB skip live path | **NOT CLAIMED** | The enhanced-IBRS/no-RSBA condition is not available on the recording host or QEMU TCG; all live cells take the fill branch |
| Unchanged ABI and modules | **PASS** | `syscall.m40_table`; `UAPI_SYSCALL_MAX` and `UAPI_SYSCALL_M40_MAX` are 71, all 71 names exist, 72 is invalid, and M40 adds no Limine module or user program |
| Full matrix | **PASS** | 319/319 in the five self-test cells and M40 banner/marker idle in both release cells, from frozen `m40-final-*` builds |
| Host audit | **PASS** | [`m40-instrumentation-audit.txt`](../evidence/stage1/m40-instrumentation-audit.txt); 2,829/2,829 self-test ENDBR64 with 2,815 canaries and 14 exceptions; 2,183/2,183 release ENDBR64 with 2,170 canaries and 13 exceptions |
| Attack resistance | **NOT CLAIMED** | RSB filling and BHI policy are structural and accounted; no live hardware path proves a specific Spectre-BHB or RSB-overflow attack is blocked |

### M39: microcode revision policy

M39 opens Stage 12. It verifies the microcode revision the platform reports,
compares it with a small recorded Intel model-floor table, and enforces a
fail-closed boot policy. It does not load microcode, verify a microcode blob,
or claim that a revision fixes a specific vulnerability.

- **Discovery:** `microcode_read_revision()` zeroes `IA32_BIOS_SIGN_ID`
  (MSR `0x8b`), executes `CPUID.1`, then reads the MSR and uses bits 63:32.
  The BSP and every AP record vendor, family, model, stepping, revision, and
  agreement. Discovery is gated on `GenuineIntel`; the AMD-family QEMU TCG
  model reports `unsupported` instead of being compared with the Intel table.
- **Floors and policy:** the table covers 0x4E/0x5E fallback `0xf0`, 0x8E
  stepping 9-11 `0xf6` and 12 `0x100`, 0x9E stepping 9 `0xf8`, 10 `0xfa`,
  11 `0xf6`, 12 `0xf8`, 13 `0x104`, and 0xA6 stepping 0 `0x102`, 1 `0x100`.
  Unlisted steppings use a conservative per-model fallback; unknown models are
  `unknown`, never `patched`. `microcode=off|warn|require` defaults to `warn`.
  `require` panics on an unreadable signature, an unknown model, a missing or
  disagreeing AP, or any CPU below the floor. `off` still records and audits
  state but does not gate boot, and invalid tokens fail boot.
- **Audit and override:** `AUDIT_TYPE_MICROCODE_STATE=44` and
  `AUDIT_TYPE_MICROCODE_DENIED=45`; the state detail packs policy, status,
  below/unknown/mismatch counts, and a non-ok AP observation uses the CPU index
  as its subject. The `microcode_test_revision=<hex>` boot token is parsed
  only by self-test builds and exists only to execute the fail-closed path
  under QEMU; release builds never accept it.
- **Five tests (310-314):** `microcode.discovery` checks the recorded
  identity and four-CPU agreement; `microcode.policy` checks defaults, last
  token wins, invalid tokens, and names; `microcode.minimum` checks at/above/
  below floors, unknown steppings and models, then drives the override to
  `below-minimum` and `ok` and restores the real revision; `microcode.report`
  proves the report path is read-only; `syscall.m39_table` pins the unchanged
  71-call ABI.
- **Matrix and limits:** all four ordinary cells pass 314/314. KVM reads the
  host revision `0xf6`; TCG records `unsupported` and continues under `warn`.
  The unsupported denial exits 35 with `status=unsupported`; the Intel
  0x5E override denial exits 35 with `status=below-minimum`; a release
  `require` boot on the real host reaches the M39 banner. This is revision
  policy evidence, not a patch guarantee.
- **Artifacts:** M39 adds no syscall, Limine module, initramfs file, or user
  program, keeps `VFS_MAX_MOUNTS` at 32 and the ABI at 71 calls, and adds
  `kernel/microcode.c`, `include/kernel/microcode.h`,
  `kernel/tests/m39_tests.c`, and `include/kernel/m39_tests.h`.

### M39 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Intel signature sequence | **PASS** | KVM reports `revision=0xf6`, matching `/proc/cpuinfo`; the read zeroes the MSR, executes CPUID.1, and takes bits 63:32, not the raw MSR |
| Vendor gating | **PASS** | TCG reports `AuthenticAMD family=6 model=6 stepping=3 status=unsupported`; no Intel floor is applied and `warn` continues |
| Per-CPU agreement | **PASS** | All four ordinary cells report `cpus=4 below=0 unknown=0 mismatches=0`; `microcode.discovery` requires every online CPU to have reported |
| Model-floor evaluation | **PASS** | `microcode.minimum` checks 0x8E stepping 9 at/below/above `0xf6`, 0x8E stepping 12 `0x100`, the unknown-stepping fallback, 0x9E stepping 13 `0x104`, and an unknown model |
| Fail-closed `require` | **PASS** | [`m39-require-unsupported.log`](../evidence/stage1/m39-require-unsupported.log) and [`m39-require-below-minimum.log`](../evidence/stage1/m39-require-below-minimum.log); both exit 35 with the exact denial and panic detail and no self-test PASS |
| Satisfied `require` | **PASS** | [`m39-release-require.log`](../evidence/stage1/m39-release-require.log); the real host revision `0xf6` meets the floor, `policy=require status=ok`, and the release image idles at the M39 banner |
| Token parsing | **PASS** | `microcode.policy`; empty default `warn`, `off`/`warn`/`require`, last-token-wins, empty/uppercase/suffixed/unknown rejection, NULL rejection |
| Read-only report and audit | **PASS** | `microcode.report`; audit sequence and snapshot fields are unchanged by two report calls; state/denial records use types 44/45 and non-ok APs are audited with the CPU index |
| Unchanged ABI and modules | **PASS** | `syscall.m39_table`; `UAPI_SYSCALL_MAX` and `UAPI_SYSCALL_M39_MAX` are 71, all 71 names exist, 72 is invalid, and M39 adds no Limine module or user program |
| Full matrix | **PASS** | 314/314 in the four ordinary cells and the release/denial cells above, from frozen `m39-final-*` builds |
| Host audit | **PASS** | [`m39-instrumentation-audit.txt`](../evidence/stage1/m39-instrumentation-audit.txt); 2,814/2,814 self-test ENDBR64 with 2,800 canaries and 14 exceptions; 2,177/2,177 release ENDBR64 with 2,164 canaries and 13 exceptions |
| Patch guarantee and microcode loading | **NOT CLAIMED** | The table is a small recorded project floor; an at-or-above result does not prove any vulnerability is fixed, and no microcode blob is loaded, verified, or signed |

### M38: side-channel regression suite

M38 is the twentieth and final Stage 11 portion. It consolidates the retained
M27–M32 transition/isolation checks, adds branchless speculative-index masking
at syscall dispatch and module-export lookup, exercises a ring-3 kernel-read
denial, and records cache-timing calibration on BIOS/UEFI and TCG/KVM. It is a
regression harness, not proof of attack resistance.

- **Speculative-index masking:** `include/kernel/nospec.h` implements the x86
  `array_index_mask_nospec` idiom as an always-inline `cmpq`/`sbbq` pair.
  `nospec_mask(index, limit)` returns all ones only when `index < limit`;
  `nospec_index()` ANDs the index with the mask, so an invalid index becomes
  0. `syscall_handler()` masks the table index before the lookup; an invalid
  number still yields NULL and `-ENOSYS`. `kmod_call()` masks the export index
  before `strcmp`. `syscall_report()` appends `nospec_masks=<n>`, and
  `syscall_nospec_masks()` / `kmod_nospec_masks()` expose the counters.
- **Seven tests (303–309):** `sidechannel.map_isolation` creates a user root
  and proves ordinary kernel text/rodata/data/BSS and HHDM are absent while
  the page-aligned `.entry.text` page is supervisor/executable; it also pins
  the KASLR base. `sidechannel.transitions` reruns `/bin/m30test` and checks
  KPTI entries/returns, rotation reasons, IBPB, VERW, L1D request/skip gating,
  canary failures, and CR3/PCID state. `sidechannel.retpoline` validates all
  fifteen thunk shapes and counts 44 kernel call sites. `nospec.mask` checks
  8,943 exhaustive and edge-case masks; `nospec.dispatch` checks eight invalid
  syscall numbers and a missing module export with exact accounting.
  `sidechannel.user_probe` loads `/bin/m38test`, whose CPL3 read of
  `0xffffffff80000000` must fault with vector 14 and exit status 142.
  `sidechannel.cache_timing` flushes a strided kernel buffer and reports 64
  cold/warm TSC medians as calibration; it does not require the platform to
  distinguish them.
- **Matrix and limits:** all six positive cells pass 309/309. TCG reports
  `pcid=fallback ibpb=0 verw=0 l1d=skip`; KVM reports `pcid=on ibpb=1 verw=9
  l1d=flush`. TCG cache medians are indistinguishable (638/638, 641/640,
  662/662); KVM medians are distinguishable (329/162, 364/196, 391/224), but
  this is calibration only. No transient-execution exploit is run, hardware
  CET execution is unavailable on QEMU TCG and the i5-7200U host, and the
  masks are array-bounds masks rather than general speculation barriers.
- **Harness and artifacts:** the self-test build retains all seven module
  objects for the host audit; `/bin/m38test` is initramfs-only. M38 adds no
  syscall or Limine module and keeps `VFS_MAX_MOUNTS` at 32 and the ABI at 71
  calls. The release image initializes 2,467 functions and prints the M38
  banner.

### M38 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| User-root isolation | **PASS** | `sidechannel.map_isolation`; ordinary kernel text past the entry page, rodata, data, BSS, and two HHDM addresses are absent from a fresh user root; the `.entry.text` page is present, supervisor-only, and executable; the KASLR base is page-aligned in the top 2 GiB and equals `__kernel_start` |
| KPTI/PCID transitions | **PASS** | `sidechannel.transitions`; entries/returns grow, syscall and initial rotation reasons advance, canary failures stay zero, CR3 root is the kernel PML4, PCID 0 is the kernel identifier, and PCID enablement matches `has_pcid && has_invpcid` |
| Speculation controls | **PASS** | `sidechannel.transitions` and `sidechannel.retpoline`; KVM reports IBPB growth and one VERW flush per user exit, TCG reports skip accounting; the L1D request/skip delta follows the vulnerability/feature gate; all fifteen thunks and 44 call sites are present |
| Speculative-index masking | **PASS** | `nospec.mask` and `nospec.dispatch`; 8,943 mask cases, eight invalid syscall masks, ten module-export masks, exact accounting, and stable `-ENOSYS`/`-ENOENT` behavior |
| Privileged read denied | **PASS** | `sidechannel.user_probe`; `/bin/m38test` faults with vector 14 and exit status 142, one new user fault, and no observed kernel value |
| Cache-timing calibration | **PASS** | `sidechannel.cache_timing`; 64 cold and 64 warm samples with nonzero medians in every cell. TCG is indistinguishable (638/638, 641/640, 662/662); KVM is distinguishable (329/162, 364/196, 391/224). This is calibration, not an attack-resistance proof |
| Host audit | **PASS** | [`m38-instrumentation-audit.txt`](../evidence/stage1/m38-instrumentation-audit.txt); 2,783/2,783 self-test ENDBR64 with 2,769 canaries and 14 documented exceptions; 2,154/2,154 release ENDBR64 with 2,141 canaries and 13 exceptions |
| Full matrix | **PASS** | 309/309 in all six positive cells: BIOS/UEFI64, TCG/KVM, with and without swtpm |
| Fail-closed TPM policy retained | **PASS** | [`m38-tpm-require.log`](../evidence/stage1/m38-tpm-require.log); `tpm=require` without swtpm exits 35 with the denial and panic detail and no self-test PASS |
| TPM/key preservation | **PASS** | Both TPM cells retain `tpm: state=ready`, 23,975-byte event log, 89 records, PCR 8/9 replay, eight measurements, `pcr10_match=1 final=dd590d20`, and the M36 keyring; no new private key is committed |
| Release idle | **PASS** | [`m38-release.log`](../evidence/stage1/m38-release.log); SELFTEST=0 prints 2,467 functions and the M38 banner, then times out at 124 as expected |
| Attack-resistance proof, hardware CET, exploit regression | **NOT CLAIMED** | Cache timing is calibration only; no transient-execution exploit is run; QEMU TCG and the i5-7200U host do not execute hardware CET; the masks protect array bounds, not every speculation path |

### M37: exhaustive instrumentation

M37 is the nineteenth Stage 11 portion for the recorded instrumentation scope.
It proves function-entry reachability and prologue shape across kernel and
module C code; it does not claim branch or line coverage.

- **Build policy:** every kernel and module C translation unit builds with
  `-fstack-protector-all`, `-finstrument-functions`, and
  `-fno-partial-inlining`, in addition to `-fcf-protection=branch` and the
  retpoline policy.
- **Generated table:** the first link reserves a fixed 0x12000-byte `.kfncov`
  section; `tools/gen-functions.py` fills it during the second link with a
  sorted array of function addresses under magic `0x4D3337464E435631`, at
  most 8192 entries. The self-test image records 3070 functions and the
  release image 2461.
- **Runtime engine:** `instrumentation_init()` translates link-time addresses
  with the runtime PIE bias and builds an exact open-addressed 16384-slot
  hash plus a 64-entry direct-mapped cache. Each CPU owns an 8192-bit bitmap,
  entry/exit/new-function/suppressed counters, and an in-callback recursion
  flag; a global bitmap tracks unique coverage. Sixteen module slots each hold
  a 2048-bit hashed bitmap and the registered executable text range.
- **Recursion safety:** the compiler hooks are assembly ENDBR64 stubs to
  non-instrumented C bodies that run before the bootstrap TLS guard exists.
  A nested entry increments the per-CPU suppressed counter instead of
  recursing, and the callback's only callee is proven non-instrumented.
- **Host audit:** `tools/check-instrumentation.py` walks the C objects
  recorded by dependency files, excludes userland, and requires ENDBR64 plus a
  `%fs:0x28` reference in every function. Fourteen canary exceptions are
  documented in `tools/instrumentation-exceptions.txt`; there are zero ENDBR
  exceptions. The self-test tree audits 2750 functions across 131 objects
  (2736 canaries); the release tree audits 2148 functions (2135 canaries).
- **Gates and limits:** seven tests (296–302) cover real leaf/`strlen`
  prologues, coverage growth and uniqueness, key-subsystem coverage, recursion
  suppression, per-CPU accounting, module range/coverage register/unregister,
  and the unchanged 71-call ABI. All six positive cells pass 302/302 at
  78.8–79.9% end-of-suite function coverage.
- **Harness update:** every positive expectation now requires the eight M37
  markers in addition to the retained M35/M36 markers; release requires the
  M37 banner.

### M37 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Exhaustive build flags and prologues | **PASS** | Host audit: 2750/2750 self-test functions carry ENDBR64 and 2736 carry a TLS canary, with 14 documented exceptions and 0 ENDBR exceptions |
| Leaf canaries | **PASS** | `coverage.leaf_canaries`; the source leaf and `strlen` carry both forms, while `kmain` and the callback stub carry ENDBR64 only |
| Coverage growth and uniqueness | **PASS** | `coverage.growth`; the target goes from absent to covered and the repeat call does not double-count |
| Key-subsystem coverage | **PASS** | `coverage.key_subsystem`; `covered=4/4` and the suite covers at least half of all functions |
| Recursion safety | **PASS** | `coverage.recursion`; `nested-delta=1` twice with the per-CPU suppressed counter restored |
| Per-CPU accounting | **PASS** | `coverage.per_cpu`; four CPUs with nonzero entries/exits and bounded coverage |
| Module coverage | **PASS** | `coverage.module`; text-range match, entries before/after `kmod_add`, nonzero bitmap, and registry removal on unload |
| Unchanged syscall ABI | **PASS** | `syscall.m37_table`; `UAPI_SYSCALL_MAX` and `syscall_count()` remain 71 |
| Full matrix | **PASS** | 302/302 in all six positive cells: BIOS/UEFI, TCG/KVM, with and without swtpm; release idles at the M37 banner after 2461-function initialization |
| Evidence preservation | **PASS** | M0–M36 evidence and `m32-final-*` artifacts are untouched; M37 adds only `m37-*` files and fresh `build/m37-final-*` directories |
| Branch/line coverage, performance, hardware CET | **NOT CLAIMED** | Coverage is function-entry only; module coverage is a hashed bitmap; no overhead budget is measured; QEMU TCG and the i5-7200U host do not execute hardware CET |

### M36: key persistence, expiry, certificate chains

M36 is the eighteenth Stage 11 portion for the recorded key-management scope.
It extends the M31 keyring from provisioned raw keys into a rooted certificate
chain with validity windows and durable tombstones. It does not claim a
hardware-backed trust root, revocation distribution, remote attestation, or
production key custody.

- **Certificate format:** `struct module_key_certificate` is a fixed 608-byte
  packed record: a 352-byte body (magic `0x4D333643`, version 1, body size,
  subject id, chain depth, reserved fields, validity window, subject modulus,
  issuer and subject fingerprints) plus a 256-byte RSA-2048 PKCS#1 v1.5
  SHA-256 signature. Import rejects any size, magic, version, body-size,
  subject-id, depth, modulus, fingerprint, window, cycle, issuer, or signature
  violation with a distinct error and audit record.
- **Chain rules:** the committed M25 test anchor is the trust root at depth 0;
  the committed M31 test key imports as intermediate id 2 at depth 1; the
  per-build leaf id 3 and short-window id 4 import at depth 2; the per-build
  grandchild id 5 at depth 3 is rejected with
  `module certificate chain depth limit reached`. An issuer must already be
  provisioned, trusted, linked by fingerprint, and within its own window.
  Cycles are rejected by comparing the subject and issuer fingerprints.
- **Validity windows:** windows use monotonic boot seconds and are half-open,
  `not_before <= now < not_after`. A key before its window is not yet valid;
  a key at or after `not_after` becomes terminal `EXPIRED` exactly once. The
  expired key cannot be acquired, rotated from or to, revoked, or imported
  again, and expiry produces `AUDIT_TYPE_MODULE_KEY_EXPIRED` (42).
- **Persistent store:** the KFS image is a 56-byte header (magic `0x4D4B5354
  4F524531` = "MKSTORE1", version, record size 352, record count) followed by
  352-byte records. A SHA-256 checksum covers the header with the checksum
  field zeroed plus every record. Save writes a temporary file, fsyncs it,
  and renames it over the destination; because the VFS rename primitive
  refuses to replace an existing entry, the keyring unlinks the old
  destination and retries. Load validates exact size, checksum, every record,
  duplicate ids, issuer/depth linkage, windows, and conflicts with the live
  keyring before applying anything atomically. Revoked and expired entries
  remain tombstones and cannot be resurrected. Store operations are audited as
  `AUDIT_TYPE_MODULE_KEY_STORE` (43).
- **Fixtures:** the intermediate certificate is signed by the committed M25
  key; the leaf, short-window, and grandchild keys are generated per build
  under `$(BUILD_DIR)/generated` and never committed. The leaf signs
  `modules/m36sample.c`, packed into the initramfs as `/bin/m36module`, so the
  chain test loads a genuinely leaf-signed module and unloads it. The final
  build fingerprints are recorded in `m36-manifest.txt`.
- **Gates and limits:** six tests (290–295) cover certificate import success
  and fourteen denials, chain depth and signed module loading, the expiry
  boundary and terminal state, save/load persistence across reset, seven
  corrupt-store denials plus tombstone survival, and the unchanged ABI. The
  final keyring reports `trusted=2 revoked=1 expired=1 certificates=3
  chain_depth=2 store_saves=2 store_loads=1 store_errors=7`.
- **Harness update:** every positive expectation now requires the seven M36
  markers in addition to the retained M35 markers. The TPM cells keep the
  PCR 8/9/10 and swtpm checks; release requires the M36 banner.

### M36 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Certificate import and rejection | **PASS** | `keyring.certificate`; the id 2 intermediate imports at depth 1 with `certificates=1`, while fourteen malformed, bad-signature, bad-link, cycle, window, depth, and missing-issuer variants are denied and audited |
| Chain depth and leaf-signed module | **PASS** | `keyring.chain`; id 2→id 3→id 4 chain verifies, the leaf-signed m36sample loads and unloads, and the depth-3 grandchild is rejected |
| Expiry and terminal state | **PASS** | `keyring.expiry`; the `[1000,2000)` key is not yet valid at 999, usable at 1500, expired at 2000, and cannot be acquired, rotated, revoked, or resurrected |
| Persistence and tombstones | **PASS** | `keyring.persist`; a 4-record store saves through fsync/rename, reloads to 2 trusted, 1 revoked, 1 expired with `loads=2`, and a resurrected image remains tombstoned |
| Store validation | **PASS** | `keyring.store`; checksum, size, header, duplicate, linkage, window, and live-conflict cases are rejected (`errors=7`) while the good image loads |
| Unchanged syscall ABI | **PASS** | `syscall.m36_table`; `UAPI_SYSCALL_MAX` and `syscall_count()` remain 71, certificate size 608, store record 352 |
| Full matrix | **PASS** | 295/295 in all six positive cells: BIOS/UEFI, TCG/KVM, with and without swtpm |
| Evidence preservation | **PASS** | M0–M35 evidence and `m32-final-*` artifacts are untouched; M36 adds only `m36-*` files and fresh `build/m36-final-*` directories |
| Production key custody | **NOT CLAIMED** | Per-build leaf/short/grandchild private keys are generated under the build directory and never committed; hardware roots, revocation distribution, and remote attestation remain deferred |

### M35: TPM 2.0 CRB measured boot

M35 is the seventeenth Stage 11 portion for the recorded measured-boot scope.
It does not claim remote attestation, TPM sealing, or NV storage; it proves
that the platform exposes a usable TPM 2.0 CRB, that the kernel can drive it,
and that firmware/bootloader measurements can be replayed and extended.

- **ACPI and CRB:** `tpm_probe()` scans the ACPI tables for `TPM2`, requires
  start method 7 (CRB), validates the reported control address, and derives
  the head page base as `control_address - 0x40`. QEMU/swtpm reports
  `control=0xfed40040`, so the driver uses head `0xfed40000` and tail
  `0xfed40040`. The interface ID, locality state, command-ready, and
  response-size registers are checked before every command.
- **Startup and self-test:** the driver requests locality 0, waits with bounded
  polling, sends `TPM2_Startup(CLEAR)` (accepting `TPM_RC_INITIALIZE` when
  firmware already started the TPM), and then `TPM2_SelfTest(fullTest=1)`.
  Transport errors, unexpected response codes, oversized responses, and
  malformed headers are counted and fail the probe.
- **PCR read and extend:** `tpm_pcr_read()` validates the selection echo and
  extracts the SHA-256 digest. `tpm_pcr_extend()` uses the TPM2 one-auth
  command form with `TPM2_ST_SESSIONS` and an empty `TPM_RS_PW` password
  session; the 65-byte command is `80 02 00 00 00 41 00 00 01 82 ...`.
  A no-session extend is rejected by the TPM with `TPM_RC_AUTH_MISSING`
  (`0x125`), which the tests cover as a negative path in earlier builds.
- **TCG2 event log:** `boot.c` requests Limine's TPM event log and copies the
  raw TCG2 log into a fixed 256 KiB kernel buffer before
  `pmm_reclaim_bootloader()`. `tpm.c` parses the `Spec ID Event03` header,
  learns the digest sizes, walks `TCG_PCR_EVENT2` records, and replays the
  SHA-256 chain for PCR 8 and PCR 9. It then reads both PCRs and requires an
  exact match. The observed swtpm log is 23,975 bytes with 89 records:
  PCR 8 contains the command line, kernel path, and 16 module paths; PCR 9
  contains the Limine config, kernel bytes, and 16 module bytes.
- **Kernel measurement log:** eight entries cover the kernel build ID and
  timestamp, the command line, the Secure Boot state name, and the trailer
  digest of each of the five signed modules. The full software chain is
  computed before any hardware command runs, so a TPM fault cannot leave a
  partial log. The chain is extended into PCR 10 one entry at a time, then
  read back and compared. Without a TPM the same log and chain remain valid
  and are reported as software-only.
- **Extend semantics:** a TPM extend is `SHA-256(old || digest)`, which is
  deterministic but not idempotent: extending the same digest twice produces
  a different PCR value. The `tpm.extend` test proves this both in software
  and on PCR 16 hardware, and requires the extend counter to increase by
  exactly two. The plan's earlier "idempotent extend" label is superseded by
  this accurate deterministic/non-idempotent wording.
- **Policy:** `tpm=off|auto|require`, default `auto`. Malformed tokens panic at
  boot; repeated tokens select the strictest; `off` suppresses probing
  commands and reports `disabled`; `auto` falls back to software measurement
  when no usable TPM exists; `require` panics before self-tests and module
  load with `detail: tpm: require policy but no usable TPM 2.0 CRB was
  found`. Policy evaluations and denials are audited as
  `AUDIT_TYPE_TPM_STATE` (40) and `AUDIT_TYPE_TPM_DENIED` (41).
- **Gates and limits:** seven tests (283–289) cover ACPI/CRB discovery,
  startup/self-test, event-log PCR replay, the measurement log, extend
  semantics, the policy matrix and audit, and the unchanged 71-call ABI.
  swtpm traces prove Startup and password-session extends reached an external
  TPM. Remote attestation, event-log signing, TPM NV/sealing, and physical
  TPM validation are not claimed.
- **Harness update:** the `tpm` expectation starts swtpm, attaches
  `-device tpm-crb`, requires `state=ready`, PCR 8/9/10 matches, all seven
  M35 PASS lines, a swtpm trace containing Startup and a session extend, and
  the persistent `tpm2-00.permall` state file. `tpm-require` requires exit 35,
  the TPM denial line, the exact panic reason, and no self-test PASS marker.

### M35 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| ACPI TPM2/CRB discovery | **PASS** | `tpm.acpi`; both swtpm cells report `acpi=1 crb=1 state=ready control=0xfed40040 method=7`, and the no-TPM cells report `acpi=0 crb=0 state=unsupported` |
| Startup, self-test, PCR read | **PASS** | `tpm.startup`; `state=ready started=1 selftest=1 commands=15 failures=0`, PCR 0 reads successfully, invalid indices/digests return `EINVAL`, and no-TPM calls return `ENODEV` |
| Limine TCG2 event-log replay | **PASS** | `tpm.pcr`; 23,975-byte, 89-record log with 18 PCR 8 events, 18 PCR 9 events, 1 cmdline event, 2 path events, 32 module-path events, and `pcr8_match=1 pcr9_match=1` in both swtpm cells |
| Kernel measurement log and PCR 10 | **PASS** | `tpm.measure`; eight entries, five module measurements, recomputed SHA-256 digests and chain, `tpm=1 pcr10_match=1`; no-TPM cells keep the same eight-entry software chain with `pcr10=software` |
| Extend semantics | **PASS** | `tpm.extend`; software and hardware chains match `SHA-256(old || digest)`, repeated extends change the value, and the counter increases by two |
| Policy and audit | **PASS** | `tpm.policy`; four parse cases plus malformed rejection, nine evaluation combinations with three `require` denials, and the STATE audit record; `tpm-require` panics before self-tests |
| Fallback | **PASS** | All four ordinary BIOS/UEFI TCG/KVM cells run 289/289 with no TPM, send no TPM commands, and retain a complete software measurement chain |
| Unchanged syscall ABI | **PASS** | `syscall.m35_table`; `UAPI_SYSCALL_MAX` and `syscall_count()` remain 71 with no CFI denials |
| Full matrix and release | **PASS** | 289/289 in six positive cells (four no-TPM, two swtpm); fail-closed require exits 35; release idles with the M35 banner and expected timeout 124 |
| Evidence preservation | **PASS** | M0–M34 evidence and `m32-final-*` artifacts are untouched; M35 adds only `m35-*` files and fresh `build/m35-final-*` directories |
| Remote attestation, sealing, hardware TPM | **NOT CLAIMED** | No quote signing, event-log authentication beyond PCR comparison, TPM NV/sealing, or physical TPM validation |



### M34: UEFI Secure Boot detection and fail-closed policy

M34 is the sixteenth Stage 11 portion for the recorded Secure Boot scope. It
does not manage production platform keys or update firmware databases; it
observes the platform, applies policy, and proves a real signed chain.

- **Probe:** `secureboot_probe()` runs after `boot_snapshot()` and before
  `paging_init()` so the UEFI runtime service table is still reachable.
  `GetVariable` reads the global `SecureBoot` and `SetupMode` variables.
  `EFI_NOT_FOUND` means an inactive UEFI platform, a missing system table or
  runtime services means `unsupported`, and any other firmware status is
  `error`.
- **Runtime call safety:** the probe builds a temporary page table that
  identity-maps the low 4 GiB, copies the high-half PML4 entries, switches
  CR3, clears and restores CR4.CET around the firmware call, and restores the
  original CR3. This is confined to the pre-paging window.
- **Classification:** `unsupported` (BIOS), `setup` (`SetupMode=1`),
  `inactive` (`SecureBoot=0`), and `active` (`SecureBoot=1`,
  `SetupMode=0`). The report exposes firmware type, state, active/setup
  bits, audit/deployed mode, variable-access and system-table presence,
  policy, checks, and denials.
- **Policy:** `secureboot=off|detect|require`, default `detect`. `off`
  suppresses enforcement, `detect` records but permits an inactive
  platform, and `require` denies the boot unless the state is `active`.
  Malformed tokens panic at boot; repeated tokens select the strictest.
  A denied `require` boot emits `[ERROR] secureboot: denied ...` and panics
  with `detail: secureboot: require policy but firmware is not in Secure
  Boot user mode` before any self-test or module load.
- **Lockdown:** an active platform raises lockdown to `INTEGRITY`; module
  loading is consequently denied. The self-test suite uses the
  signature-preserving `kmod_load_boot_selftest()` path so loader tests still
  exercise mapping, relocation, and W^X under active Secure Boot, while the
  M19/M20 tests continue to prove the production lockdown denial.
- **Audit:** `AUDIT_TYPE_SECUREBOOT_STATE` (38) records every evaluated boot
  policy with the state flags and selected policy; a denied boot also emits
  `AUDIT_TYPE_SECUREBOOT_DENIED` (39) with `EPERM`.
- **Signed test chain:** `tools/make-secureboot-image.sh` generates a
  per-build RSA-2048 key and self-signed CA certificate, hashes every
  non-EFI `limine.conf` path with BLAKE2b-512, enrolls the config hash in
  Limine, signs Limine and the bootstrap with `tools/sign-pe.py`, creates
  authenticated PK/KEK/db updates with `efitools`, and packs a FAT32 El
  Torito image. `tools/efi-bootstrap.c` enrolls db, then KEK, then PK (the PK
  write flips `SetupMode=0` and `SecureBoot=1`) and chainloads signed
  Limine. The firmware is split `OVMF_CODE.secboot.4m.fd` with a fresh
  `OVMF_VARS.4m.fd` copy, `-M q35,smm=on`, and secure pflash.
- **Gates and limits:** six tests (277–282) cover parsing, the 15-case
  policy matrix, state observation, audit records, the active-Secure-Boot
  lockdown transition, and the unchanged 71-call ABI. The signing key is
  test-only and generated per build. Production key management, firmware
  update, revocation databases, TPM-backed measured boot, and hardware
  attestation are not claimed.
- **Harness update:** `secureboot` requires the bootstrap enrollment lines,
  `state=active active=1 setup=0`, and `lockdown: level=integrity`;
  `secureboot-require` requires exit 35, the inactive-state denial, the
  panic banner, the exact reason, and no `[TEST] exit: PASS`. The release
  and lockdown banners now use the M34 build name.

### M34 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Firmware state discovery | **PASS** | `secureboot.state`; BIOS reports `state=unsupported`, ordinary OVMF reports `state=inactive active=0 setup=0 variable_access=1 system_table=1`, and `secureboot.evaluate` covers the `setup` classification |
| Positive Secure Boot chain | **PASS** | [`m34-secureboot-tcg.log`](../evidence/stage1/m34-secureboot-tcg.log) and [`m34-secureboot-kvm.log`](../evidence/stage1/m34-secureboot-kvm.log); the bootstrap enrolls db/KEK/PK, prints `SetupMode=0x0000000000000000 SecureBoot=0x0000000000000001`, chainloads signed Limine, and the kernel reports `state=active active=1 setup=0 policy=detect`; all 282 tests pass under both TCG and KVM |
| Fail-closed require policy | **PASS** | [`m34-secureboot-require.log`](../evidence/stage1/m34-secureboot-require.log); ordinary OVMF reports `state=inactive`, the kernel logs `[ERROR] secureboot: denied policy=require state=inactive active=0 setup=0 variable_access=1`, panics with the exact reason, exits 35, and never reaches `[TEST] exit: PASS` |
| Policy parsing and matrix | **PASS** | `secureboot.parse` and `secureboot.evaluate`; all three tokens parse case-insensitively, malformed/empty/oversized tokens are rejected, repeated tokens select the strictest, and 15 state/policy combinations produce the expected decision with four required-mode denials |
| Audit and lockdown | **PASS** | `secureboot.audit` and `secureboot.lockdown`; every evaluated boot policy emits a STATE record and a denied boot emits a DENIED record, while active Secure Boot raises lockdown to `integrity` and denies module loading |
| Unchanged syscall ABI | **PASS** | `syscall.m34_table`; `UAPI_SYSCALL_M34_MAX`, `UAPI_SYSCALL_MAX`, and `syscall_count()` remain 71 with no CFI or Secure Boot changes to dispatch |
| Full matrix | **PASS** | 282/282 on BIOS/UEFI64 with TCG/KVM plus 282/282 on the two positive Secure Boot cells from one frozen self-test build |
| Release and evidence preservation | **PASS** | [`m34-release.log`](../evidence/stage1/m34-release.log); release build idles with the M34 banner, and all M0–M33 evidence plus `m32-final-*` artifacts remain byte-for-byte unchanged |
| Production key management and hardware attestation | **NOT CLAIMED** | The test certificate and private key are generated per build and never committed. Firmware key updates, revocation databases, remote attestation, TPM sealing, and physical TPM validation remain deferred beyond M35 |

### M32 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Detection and policy consistency | **PASS** | `spec.detection`; CPUID leaf 7 and IA32_ARCH_CAPABILITIES are re-read and matched against every feature, capability, vulnerability, control, and per-CPU count field; KVM reports `ibrs_ibpb=yes stibp=yes ssbd=yes md_clear=yes l1d_flush=yes arch_caps=yes` with `arch=0x400000000c00004c`, while TCG reports no optional features and `arch_caps=no` |
| Retpoline baseline | **PASS** | `spec.retpoline`; all fifteen thunks have the call/LFENCE/ret shape, an indirect call through a volatile pointer returns 42, and the text scan finds 44 direct call sites to the thunks; observed in all four cells as `thunks=15 call_sites=44 indirect=1`. Modules use inline thunks and do not depend on the export whitelist |
| Control programming | **PASS** | `spec.controls`; KVM reports `ibrs=yes stibp=yes ssbd=yes probes=3 writable=3 hardwired=0 tsx=no` after temporarily clearing and restoring each enabled bit; the boot report shows four `spec_ctrl_writes`, `ibrs_writes`, `stibp_writes`, and `ssbd_writes`, one per online CPU. TCG reports `probes=0` and zero writes |
| IBPB at process boundaries | **PASS** | `spec.ibpb`; two explicit requests plus the process-changing context switches from the ring-3 workload produce `requests=155 context=153` on BIOS/KVM and `requests=192 context=190` on UEFI/KVM; TCG reports `supported=no requests=0 context=0` |
| Buffer clearing before ring 3 | **PASS** | `spec.buffer_clear`; KVM reports `verw=yes user_exits=9 flushed=9 skipped=0` with `l1tf=vulnerable l1d=yes`; TCG reports `verw=no user_exits=9 flushed=0 skipped=9 l1tf=vulnerable l1d=no`; the explicit helper always executes VERW and is counted |
| L1TF VM-entry flush | **PASS** | `spec.buffer_clear` VMX branch; KVM boots the HLT guest and reports `vm-entry l1d_flush=1 expected=1 exit_reason=12`; TCG has no VMX and therefore no VM-entry line |
| Unchanged syscall ABI | **PASS** | `syscall.m32_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M32_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, and the retpoline flag is set; observed `count=71 abi=71 retpoline=1` |
| Full matrix | **PASS** | 271/271 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build; KVM exercises the optional MSR paths and TCG exercises retpoline plus the fallback accounting |
| Deliberate failure gates after all tests | **PASS** | [`m32-panic-bios-tcg.log`](../evidence/stage1/m32-panic-bios-tcg.log), [`m32-canary-bios-tcg.log`](../evidence/stage1/m32-canary-bios-tcg.log), and [`m32-canary-module-bios-tcg.log`](../evidence/stage1/m32-canary-module-bios-tcg.log); each runs all 271 test PASS lines with no FAIL, retains the speculation/keyring/rotation counters, and exits 35 through its expected panic path |
| Release persistence and policy | **PASS** | [`m32-release-boot1.log`](../evidence/stage1/m32-release-boot1.log) and [`m32-release-boot2.log`](../evidence/stage1/m32-release-boot2.log); the same virtio-blk image boots at `0xffffffffe92a0000` and `0xffffffff96d81000`, both boots print the retpoline/fallback policy, one verified module load, a persistent counter and audit boot id advancing 1→2, and canary rotations 2,036→2,038 |
| Lockdown ordering | **PASS** | [`m32-lockdown.log`](../evidence/stage1/m32-lockdown.log); the release ELF boots at `0xffffffffa7dcf000` with `cmdline: m4 lockdown=integrity`, prints the speculation policy, denies module loading before signature verification, and persists five records |
| Signature gates | **PASS** | [`m32-sig-unsigned.log`](../evidence/stage1/m32-sig-unsigned.log) and [`m32-sig-tampered.log`](../evidence/stage1/m32-sig-tampered.log); the unsigned module is denied with `module is not signed` at `0xfffffffff806c000`, and the tampered module is denied with `module signature digest mismatch` at `0xffffffffe04c7000`; neither loads, and both keep the speculation policy lines |
| Framebuffer output | **PASS** | [`m32-framebuffer.png`](../evidence/stage1/m32-framebuffer.png); 1280×800 release capture shows the M32 idle banner with `speculative-execution mitigations active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline indirect branches, MDS/TAA/L1TF policy)` |
| Side-channel proof and optional mitigations | **NOT CLAIMED** | The tests prove architectural detection, control writes, accounting, and hook placement, not that a specific transient-execution attack is blocked. TCG does not execute the optional MSR paths. RSB filling, BHI mitigation, microcode loading, AMD alternatives, per-thread STIBP, heterogeneous per-CPU detection, performance measurement, and a side-channel regression suite were deferred to M38, which now provides a consolidated regression harness with the same non-proof scope |

### M31 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Boot-anchor keyring | **PASS** | `module_key.provision`; initialization leaves capacity 8 with exactly one trusted key, id 1, the boot fingerprint, and a copyable 256-byte modulus; key id 2 is not provisioned; observed `trusted=2 revoked=0 duplicates=2 invalid=3` after the accepted key-2 provisioning in the same test |
| Fingerprint-validated provisioning | **PASS** | `module_key.provision`; key 2 is added with a SHA-256 fingerprint recomputed by the kernel, while duplicate id 1, duplicate key-2 fingerprint under id 3, a corrupted fingerprint, a zero modulus, and id 0 are all rejected with stable error strings; exactly one PROVISION audit and matching DENIED records are required |
| Multi-key verification | **PASS** | `module_key.multi`; the key-2-signed `/bin/m31module` and the key-1-signed `/boot/m12sample.elf` both verify, load, export their markers, and unload under two trusted keys; a trailer rewritten to unknown id 3 fails `EINVAL` with `module signing key is not provisioned`; observed `key1=1 key2=2 unknown=denied verified=27` |
| Tamper denial | **PASS** | `module_key.tamper`; a flipped payload byte fails the digest check and a flipped signature byte fails RSA, both through direct verification and the verified loader, with the loaded count unchanged; observed `payload=1 signature=1` |
| Atomic rotation | **PASS** | `module_key.rotation`; rotating 1 to 2 leaves one trusted key and one revoked key, denies the old key with `EACCES` for both verification and loading, keeps the key-2 module usable, and rejects rotation from a revoked key, to itself, to a revoked key, or to an unknown id; exactly one ROTATE audit with subject 2; observed `current=1 next=2 trusted=1 revoked=1 old=denied` |
| Permanent revocation | **PASS** | `module_key.revoke`; revoking key 2 leaves no trusted keys, a second revoke fails `EACCES` with `module signing key is already revoked`, verification and loading of the key-2 module are denied, and the id and fingerprint cannot be re-provisioned; observed `trusted=0 revoked=2 reuse=denied` |
| Unchanged syscall ABI | **PASS** | `syscall.m31_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M31_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, keyring capacity is 8, modulus size is 256, fingerprint size is 32, and the compiled-in signature key id is 1; observed `count=71 abi=71 keyring=8` |
| Whole-run keyring accounting | **PASS** | final `module-key: keyring` report; identical in all four cells: `capacity=8 trusted=0 revoked=2 provisions=2 rotations=1 revocations=1 verifications=28 failures=10` |
| Full matrix | **PASS** | 265/265 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m31-panic-bios-tcg.log`](../evidence/stage1/m31-panic-bios-tcg.log), [`m31-canary-bios-tcg.log`](../evidence/stage1/m31-canary-bios-tcg.log), and [`m31-canary-module-bios-tcg.log`](../evidence/stage1/m31-canary-module-bios-tcg.log); each runs all 265 test PASS lines with no FAIL, reports the final keyring/rotation counters, and exits 35 through its expected panic path |
| Release key lifecycle and persistence | **PASS** | [`m31-release-boot1.log`](../evidence/stage1/m31-release-boot1.log) and [`m31-release-boot2.log`](../evidence/stage1/m31-release-boot2.log); the same virtio-blk image boots at `0xffffffffe7611000` and `0xffffffffb387e000`, each boot re-provisions only key id 1, reports one verification from the signed `m12sample` load with zero rotations/revocations, and increments the persistent counter and audit boot id from 1 to 2 |
| Lockdown ordering | **PASS** | [`m31-lockdown.log`](../evidence/stage1/m31-lockdown.log); the release ELF boots at `0xffffffffed465000` with `cmdline: m4 lockdown=integrity`, prints the boot-anchor keyring line, denies module loading before signature verification, and persists five records |
| Framebuffer output | **PASS** | [`m31-framebuffer.png`](../evidence/stage1/m31-framebuffer.png); 1280×800 release capture shows the M31 idle banner with `RSA-2048/SHA-256 module signatures and key provisioning/rotation/revocation enforced` and the key-lifecycle report |
| Key persistence, expiry, and certificate chains | **NOT CLAIMED** | The keyring is volatile and rebuilt from the compiled-in anchor on every boot; there is no user-visible provisioning/rotation/revocation syscall, no expiry, key-usage constraints, certificate chain, threshold signature, or hardware trust root, and the committed private keys remain test-only |

### M30 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Safe rotation roundtrip | **PASS** | `canary.rotate`; a no-canary frame rotates the TLS guard, proves the new value is active in `%fs:0x28` and the scheduler slot, calls a canary-instrumented probe that succeeds only with the new value, restores the old value before returning to instrumented code, and advances only the TEST reason counter; observed `changed=1 bound=1 restored=1 low-byte=0` |
| Ring-3 syscall transitions | **PASS** | `canary.user_syscalls`; `/bin/m30test` performs exactly eight `getpid` calls and exits 0; the window counts exactly nine SYSCALL_ENTRY rotations (eight returns plus the non-returning exit), eight SYSCALL_EXIT rotations, and one INITIAL_ENTRY rotation, with no canary failure; observed `entries=9 exits=8 initial=1 status=0` |
| Ring-3 interrupt transitions | **PASS** | `canary.user_irq`; `/bin/m30test-irq` spins in user mode without syscalls and exits 0; the window requires at least two user-origin IRQ entries and exact entry/exit equality; observed 27/27 (BIOS/TCG), 41/41 (UEFI/TCG), and 10/10 in both KVM cells |
| Thread seed/retire/reseed | **PASS** | `canary.thread_lifecycle`; a new worker receives exactly one fresh nonzero low-byte-zero guard, the slot and `%fs:0x28` agree, and the roundtrip passes inside the worker; release requires exactly one retirement and removes the lookup; a second worker receives a distinct guard and a second retirement; observed `seeds=2 retires=2 distinct=1` |
| Unchanged syscall ABI | **PASS** | `syscall.m30_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M30_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, `audit_stream` resolves exactly, and there are seven rotation reasons; observed `count=71 abi=71 rotation_reasons=7` |
| Whole-run rotation accounting | **PASS** | final `stack: canary rotations=` report; 4,789 rotations with `seeds=92 retires=47 initial=43 test=3 failures=0` (BIOS/TCG), 4,819 (UEFI/TCG), 4,741 (BIOS/KVM), and 4,739 (UEFI/KVM); global syscall entry/exit totals differ only by non-returning exits and user exceptions |
| Full matrix | **PASS** | 259/259 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m30-panic-bios-tcg.log`](../evidence/stage1/m30-panic-bios-tcg.log), [`m30-canary-bios-tcg.log`](../evidence/stage1/m30-canary-bios-tcg.log), and [`m30-canary-module-bios-tcg.log`](../evidence/stage1/m30-canary-module-bios-tcg.log); each runs all 259 test PASS lines with no FAIL, reports the final rotation counters, and exits 35 through its expected panic path |
| Release rotation and persistence | **PASS** | [`m30-release-boot1.log`](../evidence/stage1/m30-release-boot1.log) and [`m30-release-boot2.log`](../evidence/stage1/m30-release-boot2.log); the same virtio-blk image boots at `0xffffffff9f2e3000` and `0xffffffff97db5000`, reporting 2,034 and 2,036 rotations respectively with `failures=0`, incrementing the persistent counter to 1 and 2 with audit boot ids 1 and 2, and loading the signed `m12sample` |
| Lockdown ordering | **PASS** | [`m30-lockdown.log`](../evidence/stage1/m30-lockdown.log); the release ELF boots at `0xffffffffcd155000`, `cmdline: m4 lockdown=integrity` is applied, the denial is `lockdown denies module loading` before signature verification, no module loads, and five records persist |
| Framebuffer output | **PASS** | [`m30-framebuffer.png`](../evidence/stage1/m30-framebuffer.png); 1280×800 release capture shows the M30 idle banner with `TLS stack canaries with per-CPU/per-thread guards, per-transition rotation, and userland instrumentation active` |
| Userland canary rotation | **NOT CLAIMED** | The M24 per-process guard at `0x600000` remains non-rotating: fork inherits the parent value, a fresh load is the only reseed point, and there is no user TLS ABI or per-thread user canary |

### M29 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| CET CPUID gating | **PASS** | `cet.cpuid`; support flags match CPUID leaf 7 on the running CPU, and all online per-CPU blocks agree; the recorded host reports `ss=no ibt=no` in both accelerators because QEMU TCG lacks CET and the KVM i5-7200U CPUID lacks it |
| Control and MSR setup | **PASS** | `cet.controls`; CR4.CET and `IA32_S_CET` are programmed only when IBT is present, `IA32_U_CET` is programmed only when SHSTK is present, kernel SHSTK and WRSS remain disabled, and unsupported CPUs retain `cr4=0x3000a0` with no CET bits |
| #CP decode and accounting | **PASS** | `cet.decode`; near-ret, far-iret, ENDBR, RSTORSSP, SETSSBSY, and other causes are classified and increment the matching counters; the report is `m29: #CP decode near-ret/far-iret/endbr/rstorssp/setssbsy accounted` |
| Shadow-stack mapping | **PASS** | `shadow_stack.map`; a synthetic process receives the fixed `0x7000000000` region with `PAGE_USER|PAGE_PRESENT|PAGE_DIRTY|PAGE_NX` and write clear, four pages are accounted in both VM and CET statistics, write/mprotect/unmap attempts are denied, and an existing mapping is not overwritten |
| Fork deep-copy | **PASS** | `shadow_stack.fork_copy`; fork produces distinct pages with equal contents, `parent_cow=0 child_cow=0`, the fork counter advances, and neither side observes the other's later writes |
| Software vector-21 exit path | **PASS** | `cet.user_vector21`; a DPL-3 `int $21` entry runs through the real user-exception termination path and reports `software vector 21 terminated status=149 user_cp_delta=1` without CET hardware |
| Ring-3 shadow-stack workload | **PASS** | `shadow_stack.user`; `/bin/m29test` is loaded through VFS, the parent/child recursion and fork checks pass, and the fallback reports `active=no status=42 fork_ok=yes cp=0`; on CET hardware the same workload would take the #CP path to 149 |
| IBT target behavior | **PASS** | `cet.ibt`; the ENDBR-valid and ENDBR-invalid probe targets execute as designed, and the unsupported path reports `m29: IBT unavailable; indirect target executed unmarked` |
| Unchanged syscall ABI | **PASS** | `syscall.m29_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M29_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, and `shadow_stack_top=0x7000004000` |
| Full matrix | **PASS** | 254/254 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m29-panic-bios-tcg.log`](../evidence/stage1/m29-panic-bios-tcg.log), [`m29-canary-bios-tcg.log`](../evidence/stage1/m29-canary-bios-tcg.log), and [`m29-canary-module-bios-tcg.log`](../evidence/stage1/m29-canary-module-bios-tcg.log); each runs all 254 test PASS lines with no FAIL, reports the final CET counters, and exits 35 through its expected panic path |
| Release verified load with CET reporting | **PASS** | [`m29-release-boot1.log`](../evidence/stage1/m29-release-boot1.log) and [`m29-release-boot2.log`](../evidence/stage1/m29-release-boot2.log); the same virtio-blk image boots at `0xffffffffcf527000` and `0xfffffffff8bc4000`, both report the boot-time CET fallback, increment the persistent counter to 1 and 2 with audit boot ids 1 and 2, and load the signed `m12sample` with `signatures_verified=1 signature_failures=0` |
| Lockdown ordering | **PASS** | [`m29-lockdown.log`](../evidence/stage1/m29-lockdown.log); the release ELF boots at `0xffffffffa75f4000`, `cmdline: m4 lockdown=integrity` is applied, the denial is `lockdown denies module loading` before signature verification, no module loads, and five records persist |
| Framebuffer output | **PASS** | [`m29-framebuffer.png`](../evidence/stage1/m29-framebuffer.png); 1280×800 release capture shows the M29 idle banner with `supervisor CET-IBT and user CET shadow stacks active where supported` |
| Hardware CET execution | **NOT CLAIMED** | QEMU 11.1.3 TCG rejects `cet-ss`/`cet-ibt`, and the KVM host i5-7200U CPUID lacks both bits; the fallback, synthetic mapping/fork/guard tests, and the software vector-21 exit path are the recorded evidence |

### M28 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Feature gating on both CPUID bits | **PASS** | `pcid.feature`; support and enablement are true exactly when CPUID reports both PCID and INVPCID, CR4.PCIDE matches on the running CPU, every online per-CPU block reports the same state, the kernel root remains PCID 0, and ring 0 runs untagged; KVM reports `pcid=yes invpcid=yes supported=yes enabled=yes cr4_pcide=yes`, TCG reports all four as `no` |
| Allocator lifecycle | **PASS** | `pcid.alloc`; the first two allocations are distinct nonzero identifiers below 4096, active and allocation counters advance, release invalidates and decrements active, a repeated release is a no-op, and the lowest freed identifier is reused; the no-PCID fallback returns 0 and moves no counter; KVM `first=1 second=2 realloc=1 allocations=3 releases=3 invalidations=3` |
| Tagged CR3 construction | **PASS** | `pcid.cr3`; `paging_user_cr3(root, pcid)` preserves the full table address in bits 63:12 and places the identifier only in bits 11:0, PCID 0 produces an untagged CR3, and a loaded process stores an untagged `root` while publishing a tagged `user_cr3`; destruction returns the active count to its prior value |
| Real ring-3 transitions with PCID | **PASS** | `pcid.transitions`; the reused `m6test` module runs as ring 3 and exits 0, entries and returns advance and stay equal, KVM executes under `pcid=1 user_cr3=0x...001` with three allocations/releases/invalidations, and TCG executes under `pcid=0` with zero allocator movement |
| INVPCID invalidation and fallback | **PASS** | `pcid.invalidate`; a live supervisor leaf is changed without flushing and the stale translation is observed, `paging_flush_tlb()` discards it, and the second stale translation is discarded by INVPCID type 1 on PCID 0 when active or by the PGE-toggle fallback otherwise; the temporary page-table hierarchy is released and the scratch PML4 slot is absent afterward |
| Unchanged syscall ABI | **PASS** | `syscall.m28_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M28_MAX`, `UAPI_SYSCALL_M27_MAX`, `UAPI_SYSCALL_M26_MAX`, and `UAPI_SYSCALL_M25_MAX` are all 71, `syscall_count()` is 71, every number 1–71 is valid and named, and `audit_stream` resolves exactly; `m28: syscall table unchanged count=71 abi=71 pcid=...` |
| Whole-transition accounting | **PASS** | final `pcid:` report; KVM reports `active=0 allocations=47 releases=47 invalidations=49`, TCG reports all counters zero, the boot-time and final lines agree on feature state, and KPTI roots remain balanced (`57/57` KVM, `56/56` TCG) |
| Full matrix | **PASS** | 245/245 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m28-panic-bios-tcg.log`](../evidence/stage1/m28-panic-bios-tcg.log), [`m28-canary-bios-tcg.log`](../evidence/stage1/m28-canary-bios-tcg.log), and [`m28-canary-module-bios-tcg.log`](../evidence/stage1/m28-canary-module-bios-tcg.log); each runs all 245 test PASS lines with no FAIL, reports the final PCID counters, and exits 35 through its expected panic path |
| Release verified load with PCID reporting | **PASS** | [`m28-release-boot1.log`](../evidence/stage1/m28-release-boot1.log) and [`m28-release-boot2.log`](../evidence/stage1/m28-release-boot2.log); the same virtio-blk image boots at `0xffffffffbc97b000` and `0xffffffff9dd7d000`, both report the boot-time `pcid:` line, increment the persistent counter to 1 and 2 with audit boot ids 1 and 2, and load the signed `m12sample` with `signatures_verified=1 signature_failures=0` |
| Lockdown ordering | **PASS** | [`m28-lockdown.log`](../evidence/stage1/m28-lockdown.log); the release ELF boots at `0xffffffff91ac9000`, `cmdline: m4 lockdown=integrity` is applied, the denial is `lockdown denies module loading` before signature verification, no module loads, and five records persist |
| Framebuffer output | **PASS** | [`m28-framebuffer.png`](../evidence/stage1/m28-framebuffer.png); 1280×800 release capture shows the M28 idle banner with `PCID/INVPCID tagging active where supported` |

### M27 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Page-aligned entry and IDT layout | **PASS** | `kpti.layout`; `.entry.text` starts at `__text_start`, both bounds are 4 KiB-aligned, and every ISR stub, `syscall_entry`, `usermode_enter`, and `usermode_resume` lies in the one-page range; the IDT is 4 KiB-aligned and exactly one page; the running CR3 equals `paging_pml4_physical()` on every online CPU; `m27: KPTI entry layout entry_text=0x... pages=1 idt=0x... handlers=256 kernel_cr3=0x...` |
| Minimal user root | **PASS** | `kpti.user_root`; `paging_create_address_space()` returns a root distinct from the kernel root and increments created/supervisor counters; entry text is supervisor RX, the IDT is supervisor RO/NX, the per-CPU metadata page and IST and scheduler stacks are supervisor RW/NX and map the expected physical pages; the user half accepts a user RW/NX leaf; the root's upper-level kernel table is private to it; destruction decrements the live-root count; `m27: user root=0x... supervisor_pages=234 user_pages=0 private_tables=1` |
| Supervisor isolation | **PASS** | `kpti.isolation`; ordinary kernel text after the entry page, rodata, data, BSS, `kmain`, a live test function, the HHDM base, and HHDM+2 MiB are all absent from a fresh user root; the entry page and IDT are present but have U/S clear at all four levels; the kernel root still maps the entry page and the full 2 MiB HHDM page; `m27: user/kernel isolation kernel_text=absent rodata=absent data=absent hhdm=absent us=supervisor` |
| Real ring-3 transitions | **PASS** | `kpti.transitions`; the reused `m6test` Limine module loads as a new process, runs as ring 3, and exits 0; entry and return counters both advance by at least two and remain equal, while root creation and destruction advance; `m27: user transitions entries=89 returns=89 roots_created=3 roots_destroyed=3` (values vary by boot) |
| Non-global HHDM mappings | **PASS** | `kpti.hhdm`; the direct-map base, base+2 MiB, and the last 2 MiB below 4 GiB are present 2 MiB RW/NX pages with the GLOBAL bit clear in the kernel root and are absent from a fresh user root; `m27: HHDM mappings non-global entries=3 offset=0x... user_root_absent=1` |
| Unchanged syscall ABI | **PASS** | `syscall.m27_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M27_MAX`, `UAPI_SYSCALL_M26_MAX`, and `UAPI_SYSCALL_M25_MAX` are all 71, `syscall_count()` is 71, every number 1–71 is valid and named, and `audit_stream` resolves exactly; `m27: syscall table unchanged count=71 abi=71 kpti=1` |
| Whole-transition accounting | **PASS** | final `kpti:` report; 52 roots were created and destroyed during a normal boot, 12,168 private supervisor entry mappings and 130 user leaves were accounted, and user entries equal user returns in every normal log (2,258 BIOS/TCG, 2,252 BIOS/KVM, 2,260 UEFI/TCG, 2,253 UEFI/KVM) |
| Full matrix | **PASS** | 239/239 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m27-panic-bios-tcg.log`](../evidence/stage1/m27-panic-bios-tcg.log), [`m27-canary-bios-tcg.log`](../evidence/stage1/m27-canary-bios-tcg.log), and [`m27-canary-module-bios-tcg.log`](../evidence/stage1/m27-canary-module-bios-tcg.log); each runs all 239 test PASS lines with no FAIL, reports the final KPTI counters, and exits 35 through its expected panic path |
| Release verified load with KPTI active | **PASS** | [`m27-release-boot1.log`](../evidence/stage1/m27-release-boot1.log) and [`m27-release-boot2.log`](../evidence/stage1/m27-release-boot2.log); the same virtio-blk image boots at `0xfffffffff4550000` and `0xffffffffacdd3000`, both report the `kpti: kernel CR3=...` line and the KPTI idle banner, increment the persistent counter to 1 and 2 with audit boot ids 1 and 2, and load the signed `m12sample` with `signatures_verified=1 signature_failures=0` |
| Lockdown ordering | **PASS** | [`m27-lockdown.log`](../evidence/stage1/m27-lockdown.log); the release ELF boots at `0xffffffffd9fb2000`, `cmdline: m4 lockdown=integrity` is applied, the denial is `lockdown denies module loading` before signature verification, no module loads, and five records persist |
| Framebuffer output | **PASS** | [`m27-framebuffer.png`](../evidence/stage1/m27-framebuffer.png); 1280×800 release capture shows the KPTI boot line, the relocated-PIE boot line, the signature policy, the verified module load, KFS/audit startup, and the idle banner with `kernel page-table isolation active` |

### M26 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Static ET_DYN/PIE relocation contract | **PASS** | `tools/check-kaslr.py` on both recorded ELFs; self-test `kernel.elf` is `ET_DYN` with entry `0x8dc70`, `PT_DYNAMIC`, 2,781 `R_X86_64_RELATIVE` entries, `DF_1_PIE`, and no `PT_INTERP`; release `kernel.elf` is `ET_DYN` with entry `0x4d9c0`, `PT_DYNAMIC`, and 2,398 `R_X86_64_RELATIVE` entries |
| Random runtime base | **PASS** | `kaslr.base`; `__kernel_start` is nonzero, page-aligned, at or above `0xffffffff80000000`, equal to `boot_kernel_virtual_base()`, inside the image with `_start`, and paired with a page-aligned physical base; `m26: kernel ASLR base verified virtual=0x... physical=0x... size=11386896 entry_off=0x8dc70` |
| Relocated ISR table and image pointers | **PASS** | `kaslr.relocation`; the in-image `isr_stub_table` holds runtime addresses for all 256 vectors, each points into `.text` at or above the randomized base, and each equals the handler installed in its IDT entry; `m26: RELATIVE relocations applied entries=256 first=0x... last=0x...` |
| Symbol-table rebasing | **PASS** | `kaslr.symbols`; `symbols_lookup()` resolves the runtime `kmain` and `_start` addresses exactly, `kmain+3` with offset 3, and the runtime `__kernel_start`; the table has at least 1,000 entries; `m26: symbol table rebased symbols=2249 base=0x... kmain=0x...` |
| KASLR-aware module arena | **PASS** | `kaslr.module_region`; the loaded `m12sample` base is page-aligned, six pages, and its region equals kernel plus 512 MiB, or kernel minus 512 MiB when the upper anchor would wrap; the distance is below 2 GiB, it does not overlap the image, text is RX, data is RW/NX, and unload returns the count to zero; `m26: module arena region=0x... base=0x... kernel=0x... delta=0x... pages=6` |
| HHDM and physical mirror | **PASS** | `kaslr.hhdm`; the 2 MiB-aligned direct-map offset is nonzero and below the kernel, the kernel sits at least 4 GiB above it, and when the physical image is below 4 GiB the HHDM mirror is present, writable, NX, supervisor-only, and byte-identical for the first 64 bytes; `m26: HHDM fixed offset=0x... kernel_physical=0x... mirror=1` |
| Unchanged syscall ABI | **PASS** | `syscall.m26_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M26_MAX`, and `UAPI_SYSCALL_M25_MAX` are all 71, `syscall_count()` is 71, every number 1–71 is valid and named, and `audit_stream` resolves exactly; `m26: syscall table unchanged count=71 abi=71 kaslr=1` |
| Distinct randomized bases across boots | **PASS** | `tools/check-kaslr-logs.py` over the four committed normal logs; all four select different bases — `0xffffffffaef82000`, `0xffffffffdf6a5000`, `0xffffffff9f50f000`, and `0xffffffffd3306000` — and each module arena matches the plus-or-minus anchor with unsigned-64 overflow semantics |
| Full matrix | **PASS** | 233/233 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m26-panic-bios-tcg.log`](../evidence/stage1/m26-panic-bios-tcg.log), [`m26-canary-bios-tcg.log`](../evidence/stage1/m26-canary-bios-tcg.log), and [`m26-canary-module-bios-tcg.log`](../evidence/stage1/m26-canary-module-bios-tcg.log); each runs 233 PASS lines with no FAIL and exits 35 through its expected relocated panic path |
| Release verified load with randomization | **PASS** | [`m26-release-boot1.log`](../evidence/stage1/m26-release-boot1.log) and [`m26-release-boot2.log`](../evidence/stage1/m26-release-boot2.log); the same virtio-blk image boots at `0xffffffffb3d86000` and `0xffffffff864d7000`, and both load the signed `m12sample` with `signatures_verified=1 signature_failures=0` |
| Lockdown ordering | **PASS** | [`m26-lockdown.log`](../evidence/stage1/m26-lockdown.log); the relocated release ELF boots at `0xffffffffd3f21000`, `cmdline: m4 lockdown=integrity` is applied, and the denial is `lockdown denies module loading` before signature verification with no module load and five persisted records |
| Framebuffer output | **PASS** | [`m26-framebuffer.png`](../evidence/stage1/m26-framebuffer.png); 1280×800 release capture shows the relocated-PIE boot line, signature policy, verified module load, KFS/audit startup, and `RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling` |

### M25 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| SHA-256 implementation | **PASS** | `crypto.sha256`; empty, `"abc"`, 56-byte NIST long message, one million `a` bytes, and three one-byte streaming updates all match their standard digests; `m25: SHA-256 vectors verified empty=1 abc=1 long=1 million-a=1 streaming=1` |
| RSA-2048 PKCS#1 v1.5 verification | **PASS** | `crypto.rsa`; the embedded 256-byte modulus hashes to `f79e1d4f…aa81f5`, key id 1 is pinned, a fixed known-answer signature verifies, and a mutated digest, mutated signature byte, all-zero signature, and modulus-as-signature are all rejected; `m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified key=1` |
| Trailer format and all boot modules | **PASS** | `module.signature`; the 320-byte trailer is present at the end of `m12sample` and absent when the trailer is removed; all five M12 modules verify with key id 1 and a recomputed payload digest; trailer digest/signature/version/algorithm/key-id/reserved/size/magic mutations and truncation produce the expected denial; `m25: signature trailer verified modules=5 key=1 trailer=320` |
| Mandatory normal-loader enforcement | **PASS** | `module.enforce`; valid images load through the signature-enforcing self-test entries, while unsigned, payload-tampered, malformed-header, and bad-signature images are denied with the exact diagnostics, the loaded count is unchanged, `signatures_verified` rises by 2, `signature_failures` rises by 4, and matching `AUDIT_TYPE_MODULE_SIGNATURE` records exist; `m25: signature enforcement verified unsigned=denied tampered=denied malformed=denied verified=15 rejected=4` |
| Unsigned release gate | **PASS** | [`m25-gate-unsigned.log`](../evidence/stage1/m25-gate-unsigned.log); an otherwise unchanged release ISO with `/boot/m12sample.elf` stripped reports `sample module load failed: module is not signed`, has no `kmod: loaded`, and reaches the normal idle banner |
| Tampered release gate | **PASS** | [`m25-gate-tampered.log`](../evidence/stage1/m25-gate-tampered.log); an otherwise unchanged release ISO with one `.kmod_info` description byte changed reports `sample module load failed: module signature digest mismatch`, has no `kmod: loaded`, and reaches the normal idle banner |
| Release verified load | **PASS** | [`m25-release-boot1.log`](../evidence/stage1/m25-release-boot1.log) and [`m25-release-boot2.log`](../evidence/stage1/m25-release-boot2.log); both boots report `kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1` and `signatures_verified=1 signature_failures=0` while loading `m12sample` from `/boot/m12sample.elf` |
| Lockdown ordering | **PASS** | [`m25-lockdown.log`](../evidence/stage1/m25-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity ... boot=integrity` is applied and the denial is `lockdown denies module loading` before signature verification, with no module load and five persisted records |
| Full matrix | **PASS** | 227/227 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m25-panic-bios-tcg.log`](../evidence/stage1/m25-panic-bios-tcg.log), [`m25-canary-bios-tcg.log`](../evidence/stage1/m25-canary-bios-tcg.log), and [`m25-canary-module-bios-tcg.log`](../evidence/stage1/m25-canary-module-bios-tcg.log); each runs 227 PASS lines with no FAIL and exits 35 through its expected panic path |
| Framebuffer output | **PASS** | [`m25-framebuffer.png`](../evidence/stage1/m25-framebuffer.png); 1280×800 release capture shows the signature policy line, `kmod: loaded "m12sample"`, `signatures_verified=1`, the KFS/audit startup, and `RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling` |

### M24 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| TLS guard compilation and binding | **PASS** | `stack.percpu`; kernel and modules are built with `-mstack-protector-guard=tls -mstack-protector-guard-reg=fs`, the startup line reports `stack: canary armed source=rdrand low-byte=zero failures=0` and `stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and each CPU's `struct percpu` guard is nonzero with a zero low byte |
| Per-CPU guard and FS base | **PASS** | `stack.percpu`; every online CPU has a guard and an FS base equal to `&state->stack_guard - 0x28`; a cross-CPU callback reads `MSR_IA32_FS_BASE` and `%fs:0x28`, requires agreement, and publishes the sample; the BSP guard equals the legacy `__stack_chk_guard` and the current guard equals `sched_current_canary()`; `m24: per-CPU stack guards verified cpus=4 bsp=0 legacy-guard=matches` |
| Per-task distinct canaries and scheduler binding | **PASS** | `stack.task`; two pinned workers each confirm `%fs:0x28`, the scheduler canary, and the FS base agree; the two guards are nonzero, low-byte zero, and distinct; `m24: per-task stack canaries verified distinct=1 bound=1 active=0x51be4ac25f1d3000` |
| Module instrumentation and ownership | **PASS** | `stack.module`; `m12sample` text contains GCC's `%fs:0x28` load and subtract forms, `kmod_stack_probe()` returns the expected two-round value, `kmod_stack_guard()` equals the current guard with a zero low byte, `kmod_name_for_address(text_start)`/`(text_end)` both resolve to `m12sample`, and the next page has no owner; `m24: module stack guard verified module=m12sample match=1 fs-instrumented=1` |
| Module canary corruption path | **PASS** | [`m24-canary-module-bios-tcg.log`](../evidence/stage1/m24-canary-module-bios-tcg.log); the deliberate `kmod_canary_overflow()` trips the module's instrumented epilogue, prints `detail: stack canary corrupted (return=0xffffffffa0001252 module=m12sample failures=1)`, identifies the module by name, and exits 35 after all 222 tests pass |
| Kernel canary corruption path | **PASS** | [`m24-canary-bios-tcg.log`](../evidence/stage1/m24-canary-bios-tcg.log); the deliberate 40-byte overflow into a 32-byte array trips the TLS check, prints `detail: stack canary corrupted (return=0xffffffff80070284 failures=1)`, and the assembly tail jump makes the real instrumented caller the resolved frame; exits 35 after all 222 tests pass |
| ABI and userland canary | **PASS** | `syscall.m24_table` and `user.m24_program`; `UAPI_SYSCALL_MAX == 71` and `syscall_count() == 71`; the user guard VA is `0x600000` and the failure status is `0x5a`; `m20test.elf` runs as pid 30, exits 0, its guard VMA is read-only and contains the process canary, and its deliberate overflow child exits `0x5a` (`forks=2 exits=3`) |
| Full matrix | **PASS** | 222/222 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate page-fault panic after all tests | **PASS** | [`m24-panic-bios-tcg.log`](../evidence/stage1/m24-panic-bios-tcg.log); 222 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m24-release-boot1.log`](../evidence/stage1/m24-release-boot1.log) and [`m24-release-boot2.log`](../evidence/stage1/m24-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded with 25 relocations and ten exports, lockdown `NONE`, zero patch sites, TLS guard lines; [`m24-audit-image.txt`](../evidence/stage1/m24-audit-image.txt) parses the 328-byte log with six entries spanning both boot ids |
| Boot lockdown gate | **PASS** | [`m24-lockdown.log`](../evidence/stage1/m24-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records, TLS guard lines; [`m24-limine-lockdown.conf`](../evidence/stage1/m24-limine-lockdown.conf) records the alternate config and [`m24-audit-image.txt`](../evidence/stage1/m24-audit-image.txt) parses its 280-byte log (types 1/20/20/23/31, denial status −1) |
| Framebuffer output | **PASS** | [`m24-framebuffer.png`](../evidence/stage1/m24-framebuffer.png); 1280×800 release capture shows the TLS guard startup line, the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `TLS stack canaries with per-CPU/per-thread guards and userland instrumentation active; live patching ready; tracing ready, idling` |

### M23 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Global stack-canary installation | **PASS** | `stack.canary`; the guard is ready, nonzero, low-byte zero, and equal to `__stack_chk_guard`; the check accepts the live value and rejects it XOR 1; the source is exactly `rdrand` or `tsc`; a second init is a no-op; the safe 32-byte probe returns the expected value with the guard and failure count unchanged (`source=rdrand probe=ok`) |
| Compiler instrumentation of a canary-protected function | **PASS** | `stack.instrumentation`; the probe and `__stack_chk_fail` addresses are nonzero and distinct, and a direct `call rel32` to `__stack_chk_fail` is found in the probe's machine code; the probe returns the expected value with the guard and failure count unchanged (`probe=0xffffffff8006f620 fail=0xffffffff8003d8d0`) |
| Fail-closed corruption path | **PASS** | [`m23-canary-bios-tcg.log`](../evidence/stage1/m23-canary-bios-tcg.log); the deliberate 40-byte overflow into a 32-byte array trips the compiler check, prints `detail: stack canary corrupted (return=0xffffffff8003d8d9 failures=1)`, resolves the full trace through `__stack_chk_fail`, and exits 35 after all 217 tests pass |
| Module canary symbol resolution | **PASS** | `kmod: loader ABI=1 export_version=1 exports=7 slots=8` in every matrix log and in release/lockdown; `__stack_chk_guard` and `__stack_chk_fail` are exported with version 1; the five sampled module ELFs are unchanged and contain no canary relocation, so this establishes resolvability, not a module overflow |
| Full matrix | **PASS** | 217/217 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate page-fault panic after all tests | **PASS** | [`m23-panic-bios-tcg.log`](../evidence/stage1/m23-panic-bios-tcg.log); 217 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m23-release-boot1.log`](../evidence/stage1/m23-release-boot1.log) and [`m23-release-boot2.log`](../evidence/stage1/m23-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites, `stack: canary armed source=rdrand low-byte=zero failures=0`; [`m23-audit-image.txt`](../evidence/stage1/m23-audit-image.txt) parses the 328-byte log with six entries spanning both boot ids |
| Boot lockdown gate | **PASS** | [`m23-lockdown.log`](../evidence/stage1/m23-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records, stack canary armed; [`m23-limine-lockdown.conf`](../evidence/stage1/m23-limine-lockdown.conf) records the alternate config and [`m23-audit-image.txt`](../evidence/stage1/m23-audit-image.txt) parses its 280-byte log (types 1/20/20/23/31, denial status −1) |
| Framebuffer output | **PASS** | [`m23-framebuffer.png`](../evidence/stage1/m23-framebuffer.png); 1280×800 release capture shows the stack-canary startup line, the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `log rotation and streaming active; compiler stack canaries active; live patching ready; tracing ready, idling` |

### M22 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Audit-log rotation and retention | **PASS** | `audit.rotation`; the 16,384-byte threshold rotates before the append, `.1`–`.3` retain prior files, the active file continues the sequence chain with the same boot id, four rotations retire the captured `.3` records exactly once, no `.4` is created, and `retained + retired == records`; an overlong path returns `-ENAMETOOLONG` |
| Streaming reader over retained files | **PASS** | `audit.stream`; zero-based indices walk `.3`→`.2`→`.1`→active oldest-first, return 1/0 at the retained end, find a record evicted from the 32-entry ring, survive a rotation, return `-EIO` on a truncated generation, and resume after the bad file is removed |
| M22 syscall table, stream copy, and seccomp | **PASS** | `syscall.m22_table`; call 71 and both M22 maxima are pinned to 71, call 72 is invalid/nameless/`-ENOSYS`, `audit_stream` resolves exactly, a NULL output is `-EFAULT` with the counter advanced, the streamed on-disk entry matches its fields, and an all-ones two-word filter denies `AUDIT_STREAM` |
| Ring-3 audit-stream privilege probe | **PASS** | `user.m22_program`; module 15 `/boot/m20test.elf` resolves to `/m22test`, runs as pid 25, exits 0; the new-user-namespace child requires `-EPERM`; audit-stream and denial counters advance (`streams=13 denials=12`) |
| Full matrix | **PASS** | 215/215 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m22-panic-bios-tcg.log`](../evidence/stage1/m22-panic-bios-tcg.log); 215 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m22-release-boot1.log`](../evidence/stage1/m22-release-boot1.log) and [`m22-release-boot2.log`](../evidence/stage1/m22-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero rotations/retired; [`m22-audit-image.txt`](../evidence/stage1/m22-audit-image.txt) parses the 328-byte log with six entries spanning both boot ids |
| Boot lockdown gate | **PASS** | [`m22-lockdown.log`](../evidence/stage1/m22-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records; [`m22-limine-lockdown.conf`](../evidence/stage1/m22-limine-lockdown.conf) records the alternate config and [`m22-audit-image.txt`](../evidence/stage1/m22-audit-image.txt) parses its 280-byte log (types 1/20/20/23/31, denial status −1) |
| Framebuffer output | **PASS** | [`m22-framebuffer.png`](../evidence/stage1/m22-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `boot lockdown parameters and persistent audit log active; log rotation and streaming active; live patching ready; tracing ready, idling` |

### M21 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Boot lockdown parsing and application | **PASS** | `lockdown.boot_policy`; NULL arguments rejected; `m4`, `lockdown=integrity`, `lockdown=confidentiality`, `lockdown=none`, and numeric forms parse; unknown/empty/bare/hostile tokens return `-EINVAL`; multiple tokens take the maximum; parsing has no side effects; application emits `LOCKDOWN_BOOT`, and a downgrade is denied with `LOCKDOWN_DENIED` |
| Persistent audit log | **PASS** | `audit.persist`; sync 1 appends exactly the retained window with exact dropped/sync/boot/error/last counters; header magic/version/entry size/boot id/record count and `40 + records*48` file size are exact; the final on-disk entry equals the newest ring record; a second sync is idempotent; a missing nested path returns `-ENOENT` and advances errors without advancing records; the marker is appended once after path restore; KFS remount re-reads the header and final entry |
| M21 syscall table, sync, and seccomp | **PASS** | `syscall.m21_table`; calls 70 and `UAPI_SYSCALL_M21_MAX`/`UAPI_SYSCALL_MAX` are pinned to 70; the table is contiguous and `audit_sync` resolves exactly; call 71 is invalid/nameless/`-ENOSYS`; kernel-context sync writes the header and record count; an all-ones two-word filter denies `AUDIT_SYNC` |
| Ring-3 audit-sync privilege probe | **PASS** | `user.m21_program`; module 15 `/boot/m20test.elf` resolves to `/m21test`, runs as pid 23, exits 0; the program's new-user-namespace child calls `audit_sync` and requires `-EPERM`; audit sync/denial counters advance (`syncs=3 denials=6`) |
| Full matrix | **PASS** | 211/211 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m21-panic-bios-tcg.log`](../evidence/stage1/m21-panic-bios-tcg.log); 211 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m21-release-boot1.log`](../evidence/stage1/m21-release-boot1.log) and [`m21-release-boot2.log`](../evidence/stage1/m21-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites; [`m21-audit-image.txt`](../evidence/stage1/m21-audit-image.txt) parses the 328-byte log with six entries spanning both boot ids |
| Boot lockdown gate | **PASS** | [`m21-lockdown.log`](../evidence/stage1/m21-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, `lockdown denies module loading`, no `kmod: loaded "m12sample"`, five persisted records; [`m21-limine-lockdown.conf`](../evidence/stage1/m21-limine-lockdown.conf) records the alternate config and [`m21-audit-image.txt`](../evidence/stage1/m21-audit-image.txt) parses its 280-byte log (types 1/20/20/23/31, denial status −1) |
| Framebuffer output | **PASS** | [`m21-framebuffer.png`](../evidence/stage1/m21-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `boot lockdown parameters and persistent audit log active; live patching ready; tracing ready, idling` |

### M20 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Audit snapshot ABI | **PASS** | `audit.snapshot`; capacity is 32 in both the UAPI and kernel constants, the snapshot's capacity/latest/overwrites/oldest agree with the ring, the oldest window is recomputed after emission, and the retained window never exceeds the capacity |
| Audit record reads | **PASS** | `audit.read`; sequence 0, a future sequence, and NULL output are rejected; an emitted marker record returns every field exactly; overwritten sequences are rejected after a wrap; every retained sequence reads back in order with the exact window length |
| Lockdown API, privilege gate, and audit | **PASS** | `lockdown.api`; get matches the kernel level, an equal set succeeds without a transition, a downgrade returns `-EPERM` with a `LOCKDOWN_DENIED` record, invalid levels return `-EINVAL`, kernel-address info/read copies return `-EFAULT`, and the counters move exactly |
| M20 syscall table and seccomp boundary | **PASS** | `syscall.m20_table`; numbers 66–69 and both maxima are pinned, the table has 69 contiguous calls with the exact names, call 70 is invalid and `-ENOSYS`, and an all-ones two-word filter now denies calls 66 and 68 |
| Ring-3 audit/lockdown workload | **PASS** | `user.m20_program`; module 15 `/boot/m20test.elf` runs as pid 21 and exits 0, exercises snapshot/read/get/set/downgrade/invalid-level and a new-user-namespace privilege probe, and advances the audit/lockdown counters (`infos=8 reads=46 denials=1`) |
| Full matrix | **PASS** | 207/207 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m20-panic-bios-tcg.log`](../evidence/stage1/m20-panic-bios-tcg.log); 207 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m20-release-boot1.log`](../evidence/stage1/m20-release-boot1.log) and [`m20-release-boot2.log`](../evidence/stage1/m20-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites |
| Framebuffer output | **PASS** | [`m20-framebuffer.png`](../evidence/stage1/m20-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `user-visible audit/lockdown ABI active; live patching ready; tracing ready, idling` |

### M19 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Live-patch registration and safety validation | **PASS** | `livepatch.register`; NULL/empty names, non-text target/replacement, duplicate target, out-of-range ids, and NULL info are rejected; two sites register with the captured five-byte NOP sled and duplicate registration returns `-EEXIST` |
| Atomic apply, rollback, and instruction redirect | **PASS** | `livepatch.activate`; `target_a(41)` changes 42 → 141 after apply, the replacement counter advances, the installed byte is `E9`, the text mapping stays RX, a second apply is `-EBUSY`, rollback restores the sled and the original result, and both audit records appear |
| AP quiescence across patch writes | **PASS** | `livepatch.quiesce`; one apply plus one rollback produce exactly two quiesce calls and `2*(online-1)` quiesced CPUs on four CPUs, or zero peers when only the BSP is online |
| Patch-site corruption rejection | **PASS** | `livepatch.safety`; a corrupted original sled makes apply return `-EIO` with no site applied, and a corrupted installed JMP makes rollback return `-EIO` while leaving the site applied until the byte is restored |
| Audit ring ordering and overwrite accounting | **PASS** | `audit.ring`; capacity+8 records produce monotonic sequences, exact overwrite counters, rejection of overwritten and future sequences, retention of the newest 32 records, exact marker payloads, and NULL/zero read rejection |
| Monotonic lockdown transitions | **PASS** | `lockdown.transitions`; NONE → INTEGRITY closes the module gate while the patch gate stays open, a same-level set is a silent no-op, downgrade is `-EPERM` with a denial record, and an out-of-range level is `-EINVAL` |
| Module-load denial at INTEGRITY | **PASS** | `lockdown.module_gate`; `kmod_load_boot` and `kmod_load` return `-EPERM` with the exact "lockdown denies module loading" diagnostic, do not change load/active statistics, and emit `MODULE_DENIED` records |
| Live-patch denial at CONFIDENTIALITY | **PASS** | `lockdown.livepatch_gate`; apply returns `-EPERM`, emits one `LIVEPATCH_DENIED` record, leaves the site unapplied, module loading stays denied, and downgrades/out-of-range levels are rejected without changing the level |
| Image W^X/NX, guard pages, and CR0/SMEP/SMAP | **PASS** | `hardening.image_policy`; every image page has the expected permissions, all 38 known guard pages are unmapped, CR0.WP and NX/SMEP/SMAP are enabled, a text write raises a present/write/supervisor page fault, and a rodata execute raises a present/instruction fault |
| Full matrix | **PASS** | 202/202 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m19-panic-bios-tcg.log`](../evidence/stage1/m19-panic-bios-tcg.log); 202 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m19-release-boot1.log`](../evidence/stage1/m19-release-boot1.log) and [`m19-release-boot2.log`](../evidence/stage1/m19-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites |
| Framebuffer output | **PASS** | [`m19-framebuffer.png`](../evidence/stage1/m19-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `audit/lockdown policy active; live patching ready; tracing ready, idling` |

### M18 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| VT-x/EPT detection | **PASS** | `vmx.detect`; CPUID VMX bit, locked FEATURE_CONTROL, VMXON-outside-SMX, nonzero VMCS revision, 4-level EPT and WB capabilities, unrestricted guest, HLT exiting, and `vmx_available()` consistency with the full supported predicate, which includes EPT and EFER load controls; the CR0/CR4 fixed-mask values are reported by `vmx_report()` and applied successfully by enable/guest entry; TCG reports unsupported and leaves VMX disabled |
| VMX enable/disable lifecycle | **PASS** | `vmx.enable`; CR4.VMXE set, VMXON succeeds with a 4 KiB region, idempotent enable, VMXON/VMXOFF counters, VMXOFF release, and CR4 restoration; unsupported hardware returns `-ENODEV` with CR4 unchanged |
| 64-bit HLT guest | **PASS** | `vmx.guest_hlt`; VMLAUNCH enters a long-mode guest, HLT exits with reason 12, no instruction error, marker version 1, and launch/exit/HLT counters advance |
| EPT isolation | **PASS** | `vmx.guest_ept`; the guest reads linear `0x100000`, guest paging translates it to the same GPA, the EPT leaves that GPA unmapped, and the exit reports reason 48, qualification bit 0 set, read-not-write, and GPA `0x100000` with marker version 2 |
| VMCALL guest | **PASS** | `vmx.guest_vmcall`; the guest executes VMCALL, exits with reason 18, no instruction error, marker version 3, and the VMCALL counter advances |
| Error paths | **PASS** | `vmx.guest_errors`; an unknown guest kind and a NULL result return `-EINVAL`, leave `completed` false, and do not leave VMX enabled; unsupported hardware returns `-ENODEV` |
| Host resource reclamation | **PASS** | `vmx.guest_reclaim`; PMM free and allocated frame counts are identical before and after a guest run, the per-run 16-region tracker releases every VMCS/EPT/guest frame, and VMX is disabled afterwards |
| Full matrix | **PASS** | 193/193 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build; the TCG runs exercise the unsupported path and both KVM runs execute all three guests |
| Deliberate panic after all tests | **PASS** | [`m18-panic-bios-tcg.log`](../evidence/stage1/m18-panic-bios-tcg.log); 193 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m18-release-boot1.log`](../evidence/stage1/m18-release-boot1.log) and [`m18-release-boot2.log`](../evidence/stage1/m18-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool |
| Framebuffer output | **PASS** | [`m18-framebuffer.png`](../evidence/stage1/m18-framebuffer.png); 1280×800 release capture shows the module/KFS/scheduler output and `VMX/EPT virtualization initialized; tracing ready, idling` banner |

### M17 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Rooted path resolution | **PASS** | `vfs.chroot`; rooted open/read, `..` clamped at the anchor, `stat("/..")` as a directory, missing host paths invisible through the anchor, `-ENOTDIR` for a file, and `-EINVAL` for a relative path |
| Rooted operations across mounts | **PASS** | `vfs.chroot_ops`; rooted mkdir/create/write/stat/chmod/rename/truncate/unlink/rmdir plus tmpfs mount/write/umount inside the anchor, with `..` clamped at a mounted anchor and the host view restored after release |
| Container rootfs seeding | **PASS** | `container.rootfs`; valid newc image creates nested directories and files, exact payload read, second seed `-EEXIST`, success/denial counters, and clean destroy |
| Rootfs rejection paths | **PASS** | `container.rootfs_reject`; NULL/zero/oversized image, unknown id, missing trailer, bad magic, `..` component, and symlink entry each return the exact error without consuming the one-shot seed |
| Syscall ABI 64–65 | **PASS** | `syscall.m17_table`; frozen M16 maximum `capget`, M17 maximum `container_rootfs` (65), live maximum at least 65 (69 in M20), contiguous table, both names, 64 KiB limit, and the first call above `UAPI_SYSCALL_MAX` invalid, nameless, and `-ENOSYS` with exact counter increments |
| Ring-3 filesystem-view workload | **PASS** | `user.m17_program`; module 14 `/boot/m17test.elf` runs as pid 18 and exits 0, advances chroot/rootfs/container counters, records denials, and leaves no container behind |
| Full matrix | **PASS** | 186/186 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m17-panic-bios-tcg.log`](../evidence/stage1/m17-panic-bios-tcg.log); 186 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m17-release-boot1.log`](../evidence/stage1/m17-release-boot1.log) and [`m17-release-boot2.log`](../evidence/stage1/m17-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool |
| Framebuffer output | **PASS** | [`m17-framebuffer.png`](../evidence/stage1/m17-framebuffer.png); 1280×800 release capture shows the M17 module/KFS/scheduler output and `per-process chroot and container rootfs seeding active; tracing ready, idling` banner |

### M16 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Container core and default capabilities | **PASS** | `container.init`; eight ready objects with zero counters, frozen M13/M14/M15 maxima, live maximum 63, name/namespace/seccomp/state/exit/quota constants, default bitmap composition and exclusions, kernel-context capability checks, NULL getter rejection, and invalid create parameters |
| Lifecycle API | **PASS** | `container.create`; exact name/owner/limits/state, six distinct namespace ids all different from the initial namespaces, proxy identity, `-ESRCH` for missing ids, double-destroy rejection, and slot reuse with zero capabilities and unlimited limits |
| Private filesystem and namespace isolation | **PASS** | `container.isolation`; host paths absent, `/../../` and `/../` traversal clamped at the container root, a private file visible only inside, the host view unchanged, and mount count restored after destroy |
| CPU/memory/I/O/PID limits | **PASS** | `container.limits`; CPU quota boundary and tick rejection, memory quota boundary and page release, I/O quota boundary, PID quota boundary and release, exact used amounts and per-limit hit counters, and zero limits meaning unlimited |
| Capability bitmap | **PASS** | `container.caps`; kernel context holds every capability, `capget` rejects NULL, default/none/all bitmaps round-trip through create/info, and destroy succeeds |
| Monotonic seccomp filtering | **PASS** | `container.seccomp`; `getuid` denial with advancing counters, widening and NULL process rejection, and a second narrowing step that denies `capget` while `getpid` and `seccomp` remain allowed |
| Syscall ABI 57–63 | **PASS** | `syscall.m16_table`; frozen M13/M14/M15 maximums, live maximum 63, contiguous table, all seven names, call 64 invalid and `-ENOSYS`, and exact call/unknown increments |
| Ring-3 container workload | **PASS** | `user.m16_program`; module 13 `/boot/m16test.elf` runs as pid 14 and exits 137 by CPU quota, advances the container/seccomp/capget/per-limit counters, and destroys every container after process teardown |
| Full matrix | **PASS** | 180/180 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m16-panic-bios-tcg.log`](../evidence/stage1/m16-panic-bios-tcg.log); 180 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m16-release-boot1.log`](../evidence/stage1/m16-release-boot1.log) and [`m16-release-boot2.log`](../evidence/stage1/m16-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool |
| Framebuffer output | **PASS** | [`m16-framebuffer.png`](../evidence/stage1/m16-framebuffer.png); 1280×800 release capture shows the module/KFS/scheduler output, trace report, and `container core ready; tracing ready, idling` banner |

### M15 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Trace core, names, and boot marker | **PASS** | `trace.core`; initialized/disabled state, stats getters with NULL rejection, capacity 64, CPU count, TSC frequency, all category/event names, unknown-name handling, NULL snapshot, and a retained BOOT_READY marker |
| Overwrite ring and global sequence | **PASS** | `trace.ring`; 80 injected records retain exactly 64, at least 16 are overwritten, retained `arg0` spans 16–79, sequence numbers increase strictly, and the CPU ring count equals capacity |
| Enable/disable/clear/stats and bounded reads | **PASS** | `trace.control`; disabled recording is a no-op, state and stats agree, clear resets events/overwrites/reads/counters while advancing clears, and snapshots copy only the requested prefix |
| Scheduler tracepoints | **PASS** | `trace.sched`; two nice-0 workers on an AP produce switch, slice, preempt, and yield records |
| IRQ tracepoints | **PASS** | `trace.irq`; vector `0xEF` via self-IPI and sampled LAPIC-timer records both appear |
| Syscall tracepoints | **PASS** | `trace.syscall`; `CALL(3)` and `UNKNOWN(57)` records appear and the global call/unknown counters advance by exactly 2/1 |
| Module tracepoints | **PASS** | `trace.kmod`; loading and unloading `/boot/m12sample.elf` produces KMOD LOAD and UNLOAD records |
| Bounded overhead | **PASS** | `trace.overhead`; 20,000 disabled and 20,000 enabled records retain the expected window and cost well below 100,000 ns/event (317–320 ns TCG, 39–40 ns KVM) |
| Syscall ABI 55–56 | **PASS** | `syscall.m15_table`; frozen M13 max 52, frozen M14 max 54, live max 56, contiguous table, both names, call 57 `-ENOSYS`, and exact trace counter increments |
| Ring-3 tracing program | **PASS** | `user.m15_program`; `m15test.elf` runs as pid 12, exercises stats/enable/disable/clear/read, invalid commands/pointers, overwrite, and fork/exit tracing, exits 0, and advances the tracectl/traceread counters |
| Full matrix | **PASS** | 172/172 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m15-panic-bios-tcg.log`](../evidence/stage1/m15-panic-bios-tcg.log); 172 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m15-release-boot1.log`](../evidence/stage1/m15-release-boot1.log) and [`m15-release-boot2.log`](../evidence/stage1/m15-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, tracing default-off |
| Framebuffer output | **PASS** | [`m15-framebuffer.png`](../evidence/stage1/m15-framebuffer.png); 1280×800 release capture shows the trace report and `tracing ready, idling` banner |

### M14 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| EEVDF policy, weights, and deadlines | **PASS** | `sched.eevdf_policy`; the 40-entry Linux nice table, clamped parameters, weighted virtual-time scaling, slice rearm, and deadline computation are exact |
| Eligibility, wakeup clamp, and preemption | **PASS** | `sched.eevdf_order`; enqueue/dequeue ordering, duplicate rejection, monotonic `min_vruntime`, eligibility, wakeup clamping, weighted deadlines, and deadline-based preemption are verified |
| Scheduler inspection and self-tuning | **PASS** | `sched.eevdf_attrs`; thread-info fields, state names, self-only nice/slice updates, invalid IDs/parameters, `min_vruntime` progress, and global slice-expiration accounting |
| Equal-weight fairness | **PASS** | `sched.eevdf_fair`; two CPU-bound nice-0 workers each make progress with count ratio ≤4 and vruntimes within 200 ms; recorded worst ratio 1.12 |
| Weighted CPU share | **PASS** | `sched.eevdf_weighted`; nice −5 / +5 workers use weights 3121/335, and the high-weight worker receives more than twice the CPU time; recorded minimum ratio 7.96 |
| Slice-length latency | **PASS** | `sched.eevdf_latency`; 10 ms and 50 ms slices keep equal-weight CPU shares comparable while short-slice expirations are more than twice as frequent; recorded 35–36 versus 7 |
| Syscall ABI 53–54 | **PASS** | `syscall.m14_table`; 54 contiguous calls, frozen M13 `msgctl` prefix, all 54–55 boundary behavior, and public slice constants |
| Ring-3 scheduler program | **PASS** | `user.m14_program`; `m14test.elf` runs as pid 10, exercises `schedset`/`schedget`, invalid values/pointers, tick monotonicity, and fork inheritance, exits 0, and advances both counters |
| Full matrix | **PASS** | 162/162 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m14-panic-bios-tcg.log`](../evidence/stage1/m14-panic-bios-tcg.log); 162 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m14-release-boot1.log`](../evidence/stage1/m14-release-boot1.log) and [`m14-release-boot2.log`](../evidence/stage1/m14-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m14-framebuffer.png`](../evidence/stage1/m14-framebuffer.png); 1280×800 release capture shows the EEVDF startup and `EEVDF scheduler active on 4 CPUs` idle banner |

### M13 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Namespace registry and initial namespaces | **PASS** | `ns.init`; six distinct initial namespaces with IDs 1–6, registry lookup, type names, initial hostname/domain, and creation statistics |
| UTS isolation and validation | **PASS** | `ns.uts`; a clone copies the initial name, changes do not leak, `/`, NUL, empty, and overlong names are rejected, and refcount/destroy accounting is exact |
| User namespace mapping and nesting | **PASS** | `ns.user`; the initial namespace identity-maps, a child maps inside 0 to the creator's uid/gid, unmapped IDs fail, and a nested namespace composes through its parent |
| PID namespace allocation and depth | **PASS** | `ns.pid`; per-namespace counters start at 1, a child namespace allocates independently, and a fourth level is rejected at the four-level limit |
| Mount namespace isolation | **PASS** | `ns.mount`; clone shares a refcounted superblock and file contents, a namespace-local unmount affects only the clone, a clone-only mount is invisible initially, and teardown restores the mount count |
| Network namespace isolation | **PASS** | `ns.net`; the new namespace has one private loopback at `127.0.0.1`, its own default device and route, and the initial namespace devices are unchanged |
| IPC namespace and SysV queues | **PASS** | `ipc.queues`; key reuse, `IPC_EXCL`, `IPC_PRIVATE`, `STAT`/`RMID`, invalid id/command errors, and exact create/remove counters |
| Syscall ABI 38–52 | **PASS** | `syscall.m13_table`; 52 contiguous calls, frozen M11/M12 boundaries, all fifteen names, and `-ENOSYS` for call 53 |
| Ring-3 namespace/IPC program | **PASS** | `user.m13_program`; `m13test.elf` runs as pid 8, unshares all six types, maps uid/gid, isolates UTS and IPC, forks a PID-namespace child, exits 0, and advances all fifteen counters |
| Full matrix | **PASS** | 154/154 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m13-panic-bios-tcg.log`](../evidence/stage1/m13-panic-bios-tcg.log); 154 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m13-release-boot1.log`](../evidence/stage1/m13-release-boot1.log) and [`m13-release-boot2.log`](../evidence/stage1/m13-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m13-framebuffer.png`](../evidence/stage1/m13-framebuffer.png); 1280×800 release capture shows the namespace/IPC lines and `user/mount/PID/network/UTS/IPC namespaces active` |

### M12 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| ET_REL parsing, header, metadata, and section validation | **PASS** | `module.parse`; the sample is ELF64 `ET_REL`/`EM_X86_64` with a 0x7c-byte `.kmod_info`; bad magic, truncation, ABI version 2, and export version 2 are rejected with `-EINVAL` and advance the failure counter |
| Load, metadata reporting, exports, and unload | **PASS** | `module.load`; the sample loads with a stable name/version/page count, metadata address, and disjoint text/data ranges; exported calls return their expected values, an unexported symbol returns `-ENOENT`, and unload succeeds |
| x86-64 relocations | **PASS** | `module.reloc`; 64-, 32-, 16-, and 8-bit absolute and PC-relative relocations resolve `kmod_add`, globals, a string pointer, and a heap round-trip; unsupported relocation types are rejected |
| Undefined import, name validation, and duplicate names | **PASS** | `module.symbol`; a missing kernel import yields `-ENOENT`, a name containing a space yields `-EINVAL`, and a duplicate loaded name yields `-EEXIST` while the original remains loaded |
| W^X and guard pages | **PASS** | `module.wx`; text is RX, data is RW/NX, `.kmod_info` is R/NX, and the slot guard page plus the page after the module span are unmapped |
| Refcounted unload and teardown | **PASS** | `module.unload`; a live reference makes unload return `-EBUSY`, `kmod_put_ref` releases it, every module page is unmapped, a second unload returns `-ENOENT`, and a second put returns `-EINVAL` |
| Guarded fault recovery | **PASS** | `module.fault`; the target `0xffffffffdead0000` is unmapped, `m12fault` returns `-EFAULT` with exactly one new fault, `last_fault_cr2` matches, a fault RIP is recorded, and no module remains loaded |
| Slot limit | **PASS** | `module.limit`; eight renamed copies fill every slot, a ninth load returns `-ENOSPC`, all eight unload, and the active count returns to zero |
| Non-faulting init failure | **PASS** | `module.init_fail`; `m12fail` returns `-EINVAL` from `kmod_init`, increments `init_failures` exactly once, and leaves no module loaded |
| Full matrix | **PASS** | 145/145 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m12-panic-bios-tcg.log`](../evidence/stage1/m12-panic-bios-tcg.log); 145 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m12-release-boot1.log`](../evidence/stage1/m12-release-boot1.log) and [`m12-release-boot2.log`](../evidence/stage1/m12-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m12-framebuffer.png`](../evidence/stage1/m12-framebuffer.png); 1280×800 release capture shows the module load/loader report and `loadable modules active` |

### M11 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Packet buffers and checksums | **PASS** | `net.pbuf` and `net.checksum`; the 64-buffer pool allocates to exhaustion and returns to zero, reference counting and push/pull are exercised, and IPv4/pseudo-header checksums validate and detect corruption |
| Ethernet/ARP/IPv4/IPv6/ICMP/UDP/TCP | **PASS** | `net.stack`, `net.loopback`, and `net.ipv6`; four interfaces and two routes register, IPv4 ICMP/UDP/TCP and IPv6 ICMPv6/UDP/TCP loopback round-trips complete |
| Defensive parsing and fuzzing | **PASS** | `net.fuzz`; eight hand-built malformed frames plus 256 deterministic random frames across four EtherTypes are rejected, counters advance, and no packet buffer or socket leaks |
| DHCP client | **PASS** | `net.dhcp`; DISCOVER/OFFER/REQUEST/ACK installs `10.0.2.15/24`, gateway `10.0.2.2`, DNS `10.0.2.3`, at least two transmits/receives, and a successful gateway ping |
| Routing and ARP resolution | **PASS** | `net.routing`; longest-prefix IPv4 lookup selects connected, default, and more-specific routes in turn; IPv6 loopback lookup selects `lo`; the ARP cache populates, flushes, and resolves the gateway to a unicast MAC |
| Live e1000 UDP/TCP | **PASS** | `net.live_sockets`; a UDP datagram and a TCP stream round-trip through the e1000 to host ports 39002/39001 |
| DNS client | **PASS** | `net.dns`; A and AAAA queries to host port 39003 return `192.0.2.45` and `2001:db8::45` with at least two transmits/receives |
| Host-forwarded server paths | **PASS** | `net.hostfwd`; guest TCP listener 39004 and UDP socket 39005 accept host probes, echo, and close |
| Socket stress | **PASS** | `net.stress`; all 24 sockets allocate and exhaust, 32 UDP datagrams round-trip, and a 4 KiB TCP stream plus 2 KiB reply round-trip in order |
| Syscall ABI 29–37 | **PASS** | `syscall.m11_table`; 37 calls, frozen M7 boundary, the nine expected names, and `-ENOSYS` for 38 |
| Ring-3 socket program | **PASS** | `user.m11_program`; `m11test.elf` runs as pid 6, exercises all nine socket calls, exits 0, advances every counter, and leaves no socket |
| Full matrix | **PASS** | 136/136 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m11-panic-bios-tcg.log`](../evidence/stage1/m11-panic-bios-tcg.log); all 136 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m11-release-boot1.log`](../evidence/stage1/m11-release-boot1.log) and [`m11-release-boot2.log`](../evidence/stage1/m11-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m11-framebuffer.png`](../evidence/stage1/m11-framebuffer.png); 1280×800 release capture shows the e1000/net stack and `Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active` |

### M10 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| VT-d DMAR/DRHD discovery | **PASS** | `iommu.dmar`; page-aligned base `0xfed90000`, version `0x10`, one DRHD, QI and IR capability bits, translation and IR enabled, identity domain 1 active |
| DMA remapping | **PASS** | `iommu.dma`; two 4 KiB IOVAs in a restricted domain attached to `e1000e`, descriptor completes, transmit head advances to 1, no fault |
| IOMMU fault reporting | **PASS** | `iommu.fault`; an empty domain and an unmapped `0x30000000` descriptor produce exactly one new fault, which is consumed |
| Interrupt remapping | **PASS** | `iommu.ir`; MSI allocates an IRTE, the MSI address carries `handle << 5`, a real interrupt is delivered, and disable releases the IRTE |
| PCIe native hotplug removal | **PASS** | `pci.hotplug`; the `00:07.0` root port reports power-controller removal, the `02:00.0` child is removed, and the registry shrinks to 15 devices |
| PCIe native hotplug addition | **PASS** | `pci.hotplug_add`; the re-added child is detected, has a valid config-space ID, and receives a nonzero BAR 0 |
| AER status reporting | **PASS** | `pci.aer`; correctable receiver error and uncorrectable unexpected completion set the expected status bits; the correctable status clears |
| AER recovery | **PASS** | `pci.aer_recover`; both status words clear, the secondary bus is reset and rescanned, and the child and its BAR return |
| Full matrix | **PASS** | 122/122 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m10-panic-bios-tcg.log`](../evidence/stage1/m10-panic-bios-tcg.log); all 122 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m10-release-boot1.log`](../evidence/stage1/m10-release-boot1.log) and [`m10-release-boot2.log`](../evidence/stage1/m10-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m10-framebuffer.png`](../evidence/stage1/m10-framebuffer.png); 1280×800 release capture shows the M10 banner and `IOMMU/hotplug/AER active` |

### M9 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Recursive bridge enumeration | **PASS** | `pci.bridge`; bridge `00:04.0`, e1000 `01:01.0`, ivshmem `01:02.0`, `bus_count=2`, `bridge_count=1` in all four logs |
| BAR/resource assignment and relocation | **PASS** | `pci.resources`; cleared child BARs and bridge windows are rebuilt, naturally aligned, non-overlapping, inside their windows, and read back from config space |
| Bridge window programming | **PASS** | `pci.resources`; non-prefetchable `[0xc0000000-0xc00fffff]`, I/O `[0x1000-0x1fff]`, prefetchable `[0xc8000000-0xc80fffff]`; `pci_program_bridge_windows()` tightens windows to descendant BARs |
| 64-bit prefetchable allocation | **PASS** | `pci.resources`; the ivshmem 64-bit BAR is allocated above `0xc8000000`, naturally aligned, read back through both BAR dwords, and kept inside the prefetchable window |
| ACPI `_PRT` parsing | **PASS** | `pci.intx_route`; 128 root `_PRT` entries, bridge slot-4 pin-B lookup, GSIF `_CRS`/`_UID` resolution to GSI 21, level-triggered and active-high |
| Legacy INTx through the I/O APIC | **PASS** | `irq.intx`; vector 83, I/O APIC redirection for GSI 21, two real e1000 interrupts, clean unroute/free |
| IRQ allocator stress | **PASS** | `irq.stress`; four full exhaust/free rounds, baseline preservation, duplicate-registration and double-free rejection |
| DMA allocator stress | **PASS** | `dma.stress`; 24 concurrent regions, exact-size accounting, wrong-size free rejection, 512 KiB allocation, full release |
| Full matrix | **PASS** | 114/114 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m9-panic-bios-tcg.log`](../evidence/stage1/m9-panic-bios-tcg.log); all 114 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m9-release-boot1.log`](../evidence/stage1/m9-release-boot1.log) and [`m9-release-boot2.log`](../evidence/stage1/m9-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m9-framebuffer.png`](../evidence/stage1/m9-framebuffer.png); 1280×800 release capture shows the M9 banner, bridge windows, and prefetchable range |

### M8 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| PCI enumeration | **PASS** | `pci.enum`; nine QEMU devices enumerate, including `1af4:1001` virtio-blk, `1af4:1000` virtio-net, `1af4:1052` virtio-input, and the class-`0x03` display |
| MCFG ECAM | **PASS** | `pci.ecam`; ECAM reads at offsets 0x00/0x08/0x10 equal legacy CF8/CFC reads and the vendor ID is valid |
| BAR discovery and mapping | **PASS** | `pci.bars`; virtio-blk I/O BAR 128 bytes, MMIO BAR 16 KiB, both mapped; a display BAR contains the Limine framebuffer |
| IRQ vector allocation | **PASS** | `irq.vectors`; eight unique vectors from `0x50`–`0xDF`, release, double-free rejection, and vector-0 rejection |
| Coherent DMA | **PASS** | `dma.alloc`; zero-filled page-aligned allocations, physical lookup, eight concurrent regions, complete release |
| Driver core and clean rebind | **PASS** | `driver.core`; four drivers bound, `vda` follows virtio-blk unbind/rebind; `virtio.blk_recover` preserves data across rebind |
| MSI/MSI-X | **PASS** | `pci.msix`; five-entry table mapped, MSI-X enabled, vector 80 programmed, entry unmasked |
| Block I/O | **PASS** | `virtio.blk`; sector read/write round-trip on `vda`, completion interrupt observed, original sector restored |
| Input events | **PASS** | `virtio.input`; QEMU `sendkey a` delivers `EV_KEY`/code 30/value 1 and advances the interrupt count |
| Network I/O | **PASS** | `virtio.net`; ARP request sent, 64-byte ARP reply received and validated, interrupt observed |
| Display driver | **PASS** | `display.vga`; class-`0x03` device bound as `framebuffer`, geometry and address match Limine |
| Full matrix | **PASS** | 108/108 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m8-panic-bios-tcg.log`](../evidence/stage1/m8-panic-bios-tcg.log); all 108 tests pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m8-release-boot1.log`](../evidence/stage1/m8-release-boot1.log) and [`m8-release-boot2.log`](../evidence/stage1/m8-release-boot2.log); the same virtio-blk image reports `storage device=vda` and `persistent counter=1` then `=2`, fsck clean both times, expected timeout 124 |
| Framebuffer output | **PASS** | [`m8-framebuffer.png`](../evidence/stage1/m8-framebuffer.png); 1280×800 release capture shows the PCI/driver report, M8 banner, and `persistent counter=1`; `fb.pixels`/`fb.console`/`display.vga` pass in all four matrix runs |

### M7 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Userland is separate from the kernel | **PASS** | `user/` builds `init.elf`, `m6test.elf`, and `m7test.elf` against `uapi/syscall.h`; `tools/make-initramfs.sh` builds `initramfs.cpio`; no user object or `user_main`/`user_start_c`/`init_data_marker`/`m7test` symbol appears in `kernel.elf`; all four are Limine modules |
| Block-device layer | **PASS** | `block.device`; four devices enumerate, `ram1` is at least 1,024 sectors with 512-byte sectors, sector 7 round-trips through `block_write`/`block_read`, out-of-range I/O is rejected, and `ata1` reads sector 0 |
| VFS root and initramfs | **PASS** | `vfs.root`; `vfs_boot_init()` mounts tmpfs and unpacks the newc archive, `/etc/motd` reads back `M7 initramfs ready\n`, `fstat` reports a regular file, `/etc` is a directory, `/bin/hello` exists, and `/missing` returns `-ENOENT` |
| Path resolution | **PASS** | `vfs.path`; nested directories resolve through `.`, `..`, and repeated `/`, `/etc/motd/child` returns `-ENOTDIR`, a relative path returns `-EINVAL`, and duplicate `mkdir` returns `-EEXIST` |
| File I/O, seek, truncate, and directory iteration | **PASS** | `vfs.file_io`; create/write/read at an offset, `fsync`, size reporting, truncate down and back up with zero fill, `getdents` enumeration, and `stat` agree |
| Rename and unlink | **PASS** | `vfs.rename_unlink`; rename preserves contents and removes the old name, unlink removes the file, `rmdir` refuses a non-empty directory, `unlink` refuses a directory, and removing a missing name returns `-ENOENT` |
| Permissions | **PASS** | `vfs.permissions`; a 0600 root-owned file is unreadable by uid 1000, non-root `chmod` returns `-EPERM`, root `chmod 0644` succeeds, and the user then reads but cannot write |
| Mount and unmount | **PASS** | `vfs.mount`; tmpfs mounts hide the underlying directory, unmount restores it, remounting gives an empty root, a nested mount is independent, and unmounting an absent mount fails |
| Page cache and mmap | **PASS** | `vfs.page_cache`; a regular file's growable cache is reserved, shared-mapped into a process, read back, written through the mapping, unmapped, synced, and the changed bytes are visible through `vfs_read` |
| KFS format and fsck | **PASS** | `kfs.format`; `ram1` formats, the `KFS1M7` magic reads back, the block size is 4 KiB, fsck reports zero errors and positive free blocks/inodes, and the filesystem mounts at `/kfs` |
| Secondary superblock fallback | **PASS** | [`m7-superblock-fallback.log`](../evidence/stage1/m7-superblock-fallback.log); the frozen release build mounts an image whose primary superblock copy was zeroed, reports fsck clean, and advances the persisted counter from 2 to 3 |
| KFS persistence across unmount | **PASS** | `kfs.persistence`; a file written under `/kfs`, unmounted, fsck-clean, remounted, and read back with the same 12 bytes |
| KFS crash recovery | **PASS** | `kfs.recovery`; a crash hook loses home-block writes after commit, unmount is forced, remount replays the journal (the replay counter increases), the committed directory entry exists, and new data survives another unmount/remount |
| KFS fsck corruption repair | **PASS** | `kfs.fsck`; an injected block-bitmap error is detected and repaired, the second fsck is clean, and the earlier file still reads back |
| M7 syscall table | **PASS** | `syscall.m7_table`; `UAPI_SYSCALL_M7_MAX == UAPI_SYS_UMOUNT`, the table now has 37 calls, the frozen M6 prefix is shorter, every open–recv name is valid, all 14 M7 names match, and 0/max+1 return `-ENOSYS` |
| Ring-3 M7 program | **PASS** | `user.m7_program`; the separate `m7test.elf` enters ring 3 as pid 5, exercises open/mkdir/rmdir/unlink/rename/truncate/getdents/stat/fsync/chmod/mount and file-backed `mmap`, exits 0, and advances the user/syscall statistics |
| Full matrix | **PASS** | 96/96 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m7-panic-bios-tcg.log`](../evidence/stage1/m7-panic-bios-tcg.log); all 96 tests pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m7-release-boot1.log`](../evidence/stage1/m7-release-boot1.log) and [`m7-release-boot2.log`](../evidence/stage1/m7-release-boot2.log); the same KFS image reports `persistent counter=1` then `=2`, fsck clean both times, expected timeout 124 |
| Framebuffer output | **PASS** | [`m7-framebuffer.png`](../evidence/stage1/m7-framebuffer.png); 1280×800 release capture shows the M7 banner and `persistent counter=1`; `fb.pixels`/`fb.console` pass in all four matrix runs |

### M6 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Userland is separate from the kernel | **PASS** | `user/` has its own Makefile and produces `init.elf` and `m6test.elf`; no user object or user symbol appears in `kernel.elf`; the kernel only knows the module paths and generic ABI |
| Per-process address spaces and CR3 switching | **PASS** | `vm.address_space`; two processes map the same virtual address to different physical frames, read back their own values, and observe no cross-process mapping; `paging_create_address_space()` shares PML4 entries 256–511 and frees the user hierarchy on teardown |
| VMA lifecycle and permissions | **PASS** | `vm.vma`; `mmap`/`mprotect` split a three-page area into three VMAs with the expected protections, range validation rejects writes to read-only areas, `munmap` removes and merges areas, and automatic placement is page-aligned inside the mmap window |
| Demand paging | **PASS** | `vm.demand`; a fresh anonymous mapping has no present PTE, the first write raises `demand_faults`, installs a present user/writable/NX page, reads back correctly, and `mprotect` toggles write permission |
| File-backed page cache and COW private mappings | **PASS** | `vm.file_mapping`; shared `memfd`-style mapping faults pages in from the cache, writes reach the cache after writeback, a private writable mapping starts read-only/COW, and its write does not modify the file |
| COW `fork` and `waitpid` | **PASS** | `vm.cow_fork`; clone shares physical pages with `PAGE_COW`, both parent and child entries are read-only, a parent write allocates a private frame and raises `cow_faults`, the child keeps the old contents, and a child write remains private |
| Reclaim and swap round-trip | **PASS** | `vm.reclaim_swap`; eight anonymous pages are written, clock reclaim swaps at least one out, the PTE carries `PAGE_SWAP` and a slot, all eight values fault back in unchanged, and `swap_used_slots()` returns to zero |
| Pressure reclaim | **PASS** | `vm.pressure`; forcing the low watermark to `UINT64_MAX` makes the next fault reclaim first, increments `pressure_reclaims` and `reclaims`, and preserves all four page values across reclaim/swap-in |
| ATA swap device | **PASS** | `swap.device`; the QEMU harness attaches a fresh 16 MiB ATA disk, `swap_available()`, `ata_present()`, and `swap_get_stats()->device` are true, the slot count exceeds the 256-page RAM fallback, and `vm_swap_roundtrip_test()` succeeds |
| M6 syscall table | **PASS** | `syscall.m6_table`; 14 valid calls (`write=1` through `close=14`), the frozen M5 prefix is shorter, every name is nonempty and matches, and 0/max+1/UINT64_MAX return `-ENOSYS` |
| Ring-3 M6 program | **PASS** | `user.m6_program`; the separate `m6test.elf` enters ring 3 as pid 2, exercises `mmap`/`mprotect`/`munmap`, demand paging, shared and private `memfd` mappings, two COW forks, and `waitpid`, exits 0, and leaves fork/wait/reap/mmap/munmap/mprotect/memfd/read/lseek/close/write statistics |
| Full matrix | **PASS** | 82/82 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m6-panic-bios-tcg.log`](../evidence/stage1/m6-panic-bios-tcg.log); all 82 tests pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init and reaches M6 idle | **PASS** | [`m6-release-idle.log`](../evidence/stage1/m6-release-idle.log); init exits 0, then `M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler active on 4 CPUs, idling`, expected timeout 124 |

### M5 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Userland is separate from the kernel | **PASS** | `user/` has its own Makefile and ELF; no user object or `user_main`/`user_start_c`/`init_data_marker` symbol appears in `kernel.elf`; the kernel only knows the module path and generic ABI |
| Limine module snapshot before reclamation | **PASS** | `module_init` copied `/boot/init.elf` into a static 2 MiB arena before `pmm_reclaim_bootloader()`; the M5 logs print `module: copied=1 ... size=20008` |
| ELF64 validation and malformed-image rejection | **PASS** | `elf.validate`; real module parses with entry `0x400000`, two PT_LOAD segments, RX/RW flags; bad magic, ET_REL, zero phnum, and W+X are rejected with diagnostics |
| ELF loading, W^X/NX, stack, and teardown | **PASS** | `elf.load`; entry is present, user, executable, non-writable; data is writable/NX; stack is writable/NX; argv is readable; teardown unmaps every tracked page and frees every frame |
| Checked user copies and EFAULT | **PASS** | `syscall.copy`; code bytes round-trip; unmapped, kernel, overflow, and non-writable destinations are rejected; writable stack round-trips |
| Syscall table and error convention | **PASS** | `syscall.table`; the frozen M5 prefix has exactly five valid numbers, names match, 0/max+1/UINT64_MAX return `-ENOSYS`, invalid names are NULL |
| Ring-3 init and syscall stress | **PASS** | `user.init`; prints from CPL3, `getpid()==1`, bad pointer returns `-EFAULT`, 1,000 `getpid` calls, 10 yields, `gettid()>0`, status 0; `faults == 0` |
| Full matrix | **PASS** | 72/72 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m5-panic-bios-tcg.log`](../evidence/stage1/m5-panic-bios-tcg.log); all 72 tests pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init | **PASS** | [`m5-release-idle.log`](../evidence/stage1/m5-release-idle.log); init exits 0, then `M5 boot complete; ring-3 init exited status=0`, expected timeout 124 |
| CPL3 fault terminates only the process | **PASS** | supplementary [`m5-user-fault-sanity.log`](../evidence/stage1/m5-user-fault-sanity.log); intentional user `#PF` at `0xdead00` terminates pid 1, no nested panic, remaining tests run |

### M4 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Limine MP response and all APs online | **PASS** | `smp.online`; 4/4 CPUs online, BSP index 0, MP records detached after startup, x2APIC off |
| Per-CPU state and `%gs` self pointer | **PASS** | `smp.online`; every `percpu` self pointer matches its index, LAPIC IDs agree, per-CPU stacks are installed |
| IPI ping delivery | **PASS** | `smp.ping`; per-target IPI counts and delivered acknowledgements advance by exactly one |
| Synchronous cross-CPU calls | **PASS** | `smp.call`; a call runs on each target with that CPU's `percpu` pointer, invalid CPU indexes fail |
| Asynchronous call plus wait | **PASS** | `smp.call`; `smp_call_async` followed by `smp_call_wait` executes on the target CPU |
| TLB shootdown on remote CPUs | **PASS** | `smp.tlb`; remote reads observe remapped page contents after map/unmap, proving the shootdown completed |
| Per-CPU timer startup | **PASS** | `sched.init`, `sched.ticks`; every CPU reports its timer started and advances both timer and scheduler ticks |
| Scheduler startup on every CPU | **PASS** | `sched.init`; every CPU has an enabled current thread, BSP adopts its boot context, APs park theirs and enter the scheduler |
| Pinned thread execution and completion | **PASS** | `sched.thread`, `sched.cross_cpu`; worker threads run on the requested CPU and their counters reach the expected totals |
| Preemption at IRQ exit | **PASS** | `sched.preempt`; two CPU-bound threads both run and the kernel records additional preemptions/switches while the EEVDF scheduler is active |
| SMP spinlock stress | **PASS** | `sched.spinlock`; four CPUs perform 2,000 locked increments each with no lost updates |
| Release build reaches SMP idle | **PASS** | [`m4-release-idle.log`](../evidence/stage1/m4-release-idle.log); `M4 boot complete; SMP scheduler active on 4 CPUs, idling`, expected timeout 124 |
| Deliberate panic after all tests | **PASS** | [`m4-panic-bios-tcg.log`](../evidence/stage1/m4-panic-bios-tcg.log); all 67 tests pass, real `#PF`, resolved trace, exit 35 |

### M3 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| ACPI discovery and checksum validation | **PASS** | `acpi.rsdp`, `acpi.tables`, `acpi.madt`; validated RSDP, RSDT/XSDT, FADT, MADT, and HPET tables |
| xAPIC setup | **PASS** | `apic.local`; LAPIC ID agrees with CPUID and MMIO readback, SVR is enabled, TPR/ESR are clear, all LVT entries are masked |
| I/O APIC setup and masking | **PASS** | `apic.ioapic`; exactly one controller, ID/version readback, all 24 redirections read back masked |
| HPET initialization | **PASS** | `apic.hpet`; capabilities validated, main counter enabled and observed advancing |
| IRQ registry, dispatch, and EOI | **PASS** | `irq.registry`; invalid/duplicate registration rejected, handler invoked, dispatch/handled/EOI counters advance together |
| Timer calibration | **PASS** | `timer.calibration`; ACPI-PM reference measured, LAPIC frequency derived, period matches 100 Hz, LVT remains masked before start |
| Real timer interrupt delivery | **PASS** | `timer.interrupts`; at least 10 ticks with matching dispatch/EOI counts, elapsed time within 2× of the expected 100 ms, ISR bit clear |
| Monotonic clock | **PASS** | `timer.monotonic`; tick count and `clock_monotonic_ns()` advance together under live timer interrupts |
| Single interrupt source | **PASS** | `arch.pic`, `apic.ioapic`; PIC masks read `0xFFFF`, every I/O APIC redirection is masked, no device IRQ is unmasked |
| Release build reaches idle with timer running | **PASS** | [`m3-release-idle.log`](../evidence/stage1/m3-release-idle.log); `M3 boot complete; APIC timer clock running, idling`, expected timeout 124 |

### M2 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Allocator invariants under stress | **PASS** | `pmm.stats`, `pmm.alloc`, `pmm.contiguous`, `pmm.stress` (256 frames), `pmm.exhaustion`; deltas and statistics restored exactly |
| Heap/slab invariants under stress | **PASS** | `heap.basic`, `heap.aligned`, `heap.stress` (128 blocks), `heap.exhaustion`, `slab.basic`, `slab.grow` (80 objects); validation after each phase |
| Page-table permission tests | **PASS** | `paging.wx` (text RX, rodata R/NX, data/BSS RW/NX, supervisor), `paging.readonly`, `paging.nx`, `paging.map`, `paging.layout` |
| Provable guard-page fault | **PASS** | `paging.guards`; real writes to the unmapped stack guard and heap low/high guards produce not-present `#PF` records |
| Bootloader-memory reclamation without use-after-free | **PASS** | `pmm.reclaim` checks the snapshot copies after reclaim and writes/reads the first reclaimed frame through the HHDM; all 47 M2-era tests ran after reclamation |
| Release build reaches idle | **PASS** | [`m2-release-idle.log`](../evidence/stage1/m2-release-idle.log); `M2 boot complete; no work is queued, idling`, expected timeout 124 |
| Real page-fault evidence | **PASS** | probe records for read-only (`error=0x3`), NX (`error=0x11`), and guard/unmapped (`error=0x2`) faults; no synthetic pass markers |

The reclaim test is deliberate about ordering: `pmm_reclaim_bootloader()` runs
before `kernel_selftests_run()`, so every M2 test executes with the
bootloader ranges already released. M3 inserted ACPI/APIC/MMIO/timer
initialization ahead of reclamation; those paths allocate page-table frames,
so M3's first reclaimed frames were `0x1000` (BIOS) and `0x87000` (UEFI), and
`pmm.reclaim` passed in all four M3 logs. M4 additionally starts every AP from
the Limine MP response before reclamation. Limine's MP trampoline adds
reclaimable low memory under UEFI, so the first reclaimed frame is now
`0x1000` in every M4 configuration. The contract is unchanged and passes:
the first reclaimed frame is free, outside the kernel image, and writable
through the HHDM. The test then reads `boot_memmap()`,
`boot_framebuffer()`, and `boot_cmdline()` again, proving those accessors
resolve to kernel copies rather than reclaimed Limine memory.

### M1 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Real `int3` handler | **PASS** | `exc.breakpoint`; real IDT entry and `int3` instruction |
| Real `#UD` handler | **PASS** | `exc.invalid_opcode`; real `ud2` |
| Real `#GP` handler | **PASS** | `exc.general_protection`; real `mov ds, 0x28` fault, error code `0x28` |
| Real `#PF` handler and decode | **PASS** | `exc.page_fault`, `exc.page_fault_decode`; CR2 `0xffffffffc0000000` |
| Structured diagnostics | **PASS** | `[EXC]` probe reports and fatal panic report |
| Deliberate page-fault panic report | **PASS** | `m1-panic-bios-tcg.log`, QEMU exit 35 |
| Usable panic stack trace | **PASS** | trace resolves `panic_fault_leaf`, `m1_panic_injection`, `kernel_selftests_run`, `kmain`, `_start.hang` |
| Framebuffer output verified | **PASS** | `fb.pixels`, `fb.console`, plus 1280×800 screenshot |

The deliberate fault is a genuine unmapped read at
`0xffffffffc0000000`. The `PANIC_TEST=1` build prints
`[TEST] panic.injection ... ARMED (deliberate page fault)` and then lets the
real handler run. There is no synthetic panic text standing in for a fault.
