# FS-09 — application-facing VFS RPC client checkpoint

- **Status:** PARTIAL IMPLEMENTATION — not phase completion.
- **Date:** 2026-12-30.
- **Implementation branch:** `feature/fs09-vfs-client-rebased-20261230` (PR [#125](https://github.com/alexalxandrov/HIOS/pull/125), merged).
- **Validated functional commit:** `115215635fa77717a0430d123d447337b4ddc72c`.
- **Integrated main commit:** `a6e79478188f77082dfc7ba34dd7c7af9399b315`.
- **Related architecture:** [isolated VFS RPC contract](../components/hios-vfs-rpc.md), [system mount layout](HIOS-SYSTEM-MOUNT-LAYOUT-FS-09-20261230.md), [ADR-0006](../adr/0006-application-runtime-and-packages.md).

## 1. Delivered client layer

Added `hios_vfs_rpc_client.h/.c`, a transport-independent, fixed-memory C client API for application code. It exposes:

- STAT, OPEN, READ, CLOSE;
- OPENDIR, READDIR, CLOSEDIR;
- CREATE, WRITE, APPEND, TRUNCATE, RENAME, UNLINK, SYNC.

The client holds only a borrowed exchange callback/context, a VFS-granted session token, and a monotonically increasing request sequence. It allocates no heap memory and does not expose ext4, JBD2, raw block I/O or device authority to its caller.

The exchange callback is the trusted transport boundary. A future seL4 implementation must bind the client to a uniquely badged Call/Reply endpoint capability and derive identity from kernel IPC metadata; it must never accept a caller badge from the request packet. The callback's host test adapter invokes the existing badge-bound `hios_vfs_rpc_dispatch()` directly.

## 2. Protocol safeguards

- Client sequences are strictly increasing and are never reused.
- A lost reply is ambiguous: the server may already have consumed the request. Therefore a transport error poisons the local client; it must obtain a new VFS session instead of retrying an uncertain sequence.
- A malformed response (wrong magic/version/sequence, invalid status, oversized data, malformed directory entry) also poisons the client.
- Session tokens and file/directory handles remain server-validated and badge-bound; possessing a token alone does not confer authority.
- READ is bounded by the existing 256-byte RPC limit; WRITE/APPEND/CREATE are bounded by the existing write packet size.
- Directory entries are validated and copied into a caller-owned `hios_vfs_dirent_t`; names containing NUL or slash are rejected.
- The client distinguishes transport/RPC failure from the ordinary filesystem result in `operation_status_out`. It does not translate an ordinary `NOT_FOUND` or `PERMISSION_DENIED` into a transport failure.

The API assumes synchronous, externally serialized exchanges. No concurrent-call safety, asynchronous request queue or automatic retry is claimed. Local retirement does not revoke the server-side session; the supervisor remains responsible for revoke/quiesce and handle cleanup.

## 3. Validation

Storage Host Core run [#52780585200](https://github.com/alexalxandrov/HIOS/actions/runs/52780585200) on exact source SHA `e5f131eb125aba7c5ea0687df28c76073f5fc6c1`: **PASS**.

- `HIOS_VFS_RPC_CLIENT_TEST_PASS checks=64` covers STAT/OPEN/READ/EOF/CLOSE, directory traversal, CREATE/WRITE/APPEND/TRUNCATE/RENAME/UNLINK/SYNC, lost reply, malformed reply and sequence exhaustion.
- Strict `-Wall -Wextra -Werror -Wpedantic` build passed.
- ASan/UBSan client test passed.
- CMake/CTest passed `24/24` targets.

These tests use a deterministic host fixture and the existing policy dispatcher. They do not prove the seL4 endpoint transport, a GUI application, persistent app service lifetime, or the real ext4 runtime path.

### seL4 Call/Reply transport adapter

The client library now has a concrete seL4 transport adapter in `hios_vfs_rpc_sel4_transport.h/.c`. It binds only to an endpoint capability already minted by a trusted supervisor and a private shared page. The request goes through `seL4_CallWithMRs`; the VFS service derives caller identity from the received endpoint badge. No packet-supplied badge exists. Before and after IPC the adapter checks the service ACTIVE marker, session token and per-page cookie, and it requires the expected zero-extra-cap reply.

Host evidence on exact commit `22e18e4fa2e9a1bcd69f80cddb658897ef1e250c`:
- run [#52785413220](https://github.com/alexalxandrov/HIOS/actions/runs/52785413220): **PASS**;
- client checks: 64; seL4 transport shim checks: 29;
- strict `-Wall -Wextra -Werror -Wpedantic` compilation: PASS;
- ASan/UBSan: PASS;
- CMake/CTest: **25/25 PASS**.

The transport test substitutes a small host-only seL4 ABI shim; it tests request/reply framing and calls the real badge-bound VFS dispatch function, but it is not an executed seL4 kernel IPC test. The current VFS child still requires two preconfigured client-ready signals and runs a finite request budget, so the adapter cannot yet be consumed by a newly launched persistent desktop application.

## 4. Remaining FS-09 blockers

The VFS client is a library contract and a reusable host-tested building block, not a complete desktop file manager. The following work is still required:

1. Integrate the host-tested seL4 adapter into a live per-app endpoint/shared-page grant path, add a client-ready/join policy for dynamically launched apps, and replace the finite VFS request harness with a persistent supervised service. The current adapter requires SERVER_ACTIVE and does not create or receive capabilities itself.
2. Finalize native process creation/lifecycle, app identity, capability distribution, and executable ABI before any application is launched. The desktop shell currently only emits `APP_LAUNCH_REQUESTED`; it does not create processes.
3. Build the file-manager application UI and bind its navigation, metadata, file reads, saves, directory operations, and error states to this client.
4. Extend the bounded ext4 profile and tests for the namespace/metadata semantics required by the app; current support is not general nested-directory ext4.
5. The bounded same-inode save path is now concrete: VFS WRITE routes to `hios_ext4_overwrite_file()` (copy-on-write ordered data plus one JBD2 metadata transaction); TRUNCATE uses the same COW path for shrink/empty; the file-manager model follows with SYNC. Main currently tests a pre-commit cut (old bytes survive) and a committed-transaction recovery cut (new bytes survive). `test_cow_overwrite_power_loss_at_every_write_and_flush()` measures the actual write/FLUSH count then tests every boundary through power-loss recovery and old-or-new payload/extent verification. Exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271) passed: 15 write cuts yielded 9 old/6 new states; 7 FLUSH cuts yielded 4 old/3 new states; ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke passed. The remaining gap is multi-file package staging/atomic install transactions and explicit UX for ambiguous/lost responses—not the absence of any single-file COW primitive.
6. Translate the owner-accepted ADR-0006 direction into reviewed package/install and source-build-sandbox specifications, implement those mechanisms, then build a disposable full-system image with one ext4 root plus FAT32 ESP.

FS-09 remains **NOT COMPLETE** until the application-facing seL4 service, file manager, accepted install workflow and exact-source end-to-end QEMU/OVMF acceptance all exist.


## Rebased host integration checkpoint — 2026-12-30

The app-facing RPC client, Call/Reply transport adapter, and UI-independent fixed-memory file-manager model are now prepared for integration on the FS-08-complete mainline. Code review identified aliasing hazards in the file-manager state and seL4 transport setup: overlapping caller-owned state, shared-page, request, response, or output ranges are now rejected before any destructive initialization or output write. Regression tests cover manager/client overlap, read destination/output overlap, and transport/shared-page overlap.

The host build runs the RPC client, seL4 transport shim, and file-manager model tests with strict warnings and ASan/UBSan. The bounded same-inode COW save path and its full write/FLUSH boundary matrix are accepted for the limited regular-file contract. This remains a library/model milestone only. The transport test uses a host ABI shim; it does not prove live kernel IPC, application capability distribution, timeouts/cancellation, or process lifecycle. There is still no native graphical File Manager, application launcher, installer, complete installed ext4 system image, or multi-file atomic package transaction. FS-09 remains PARTIAL until the full system-level acceptance gate is satisfied.


## 5. Rebased integration and latest validation — 2026-12-30

PR [#125](https://github.com/alexalxandrov/HIOS/pull/125) is merged to `main` as `a6e79478188f77082dfc7ba34dd7c7af9399b315`. It rebased the client, adapter and model onto the FS-08-complete mainline and added defensive overlap rejection before destructive operations:
- file-manager init rejects overlapping manager/client state before reading client activity or writing either object;
- file-manager READ rejects overlap between its state, destination buffer and byte-count output before zeroing or copying caller memory;
- seL4 transport init/exchange rejects overlap among client, transport, private shared page, request and response ranges.

The additional regression cases cover both active and inactive overlapping client state, read destination/state and output aliases, and transport/shared-page overlap.

### Exact post-rebase host evidence

On functional commit `115215635fa77717a0430d123d447337b4ddc72c`:
- Storage Host Core [#52799125995](https://github.com/alexalxandrov/HIOS/actions/runs/52799125995): **PASS**; RPC client 64 checks, transport shim 34 checks, file-manager model 138 checks; strict warnings; ASan/UBSan; parser fuzz smoke; CMake/CTest **29/29**.
- Python tests [#52799126010](https://github.com/alexalxandrov/HIOS/actions/runs/52799126010): **PASS**.
- Disposable QEMU [#52799117909](https://github.com/alexalxandrov/HIOS/actions/runs/52799117909): **PASS**; 10/10 independent cold boots and bounded Supervisor timeout/rollback fault injection.

The final documentation-only/workflow-comment commit is `c748877df8617574b3ab7fc8eff8975195333d11`; no executable source or test changed after the validated functional commit.

This merge closes an FS-09 **library/model integration checkpoint only**. It does not close FS-09. The host transport shim is not live kernel IPC; there is still no per-application capability/session lifecycle, persistent VFS service, native File Manager GUI, process launcher, accepted package/install architecture or full installed ext4 image. Same-inode COW replacement is available in the bounded backend; multi-file package atomicity and full app-level end-to-end qualification remain open. FS-09 remains **PARTIAL / NOT COMPLETE**.


## 6. COW overwrite recovery test — accepted for bounded single-file scope

The current bounded ext4 overwrite implementation is a same-inode copy-on-write JBD2 transaction, not an in-place overwrite. New blocks are allocated while the old extent remains allocated; ordered data is flushed before the metadata transaction publishes the new inode extent and frees the old blocks. The file-manager model routes existing-file replacement through VFS WRITE (or TRUNCATE for an empty file) and follows it with SYNC.

Main already contains two targeted recovery checks in `test_copy_on_write_recovery_boundaries()` (a pre-commit cut must preserve old bytes; a committed transaction must replay to new bytes). `test_cow_overwrite_power_loss_at_every_write_and_flush()` covers every write and FLUSH callback boundary of the COW overwrite operation. It verifies recovered payload bytes and physical extent selection. Exact Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387) passed: 15 write cuts and 7 FLUSH cuts, with complete old-or-new recovery. This is accepted for the bounded same-inode regular-file path. This is limited to one existing file/inode in the bounded profile, not an atomic multi-file package transaction.


## 7. COW overwrite fault matrix — exact-source PASS — 2026-12-30

Exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271) passed: `HIOS_EXT4_COW_OVERWRITE_FAULT_MATRIX_PASS writes=15 old=9 new=6 flushes=7 old=4 new=3`; the full ext4 writer reported 896 checks, CTest 29/29 passed, and ASan/UBSan plus parser-fuzz smoke passed. The final code/test blob was `6c165159f06075087a2703fe23e2f5e62f051f0b`.

The recovery test uses a disposable memory-backed image and verifies full payload bytes plus the old/new extent identity. This is a same-inode regular-file replacement guarantee in the bounded ext4 profile. It is not a multi-file package transaction, a whole-system update switch, a general POSIX rename-over-target guarantee, or proof of live application IPC. FS-09 remains PARTIAL / NOT COMPLETE.


## 8. PR #127 exact-source validation — 2026-12-30

Exact PR-head `0ad2e6022123b8a12837c28f4ce564ca7fb2117d` validation:
- Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387): PASS; COW matrix `writes=15 old=9 new=6 flushes=7 old=4 new=3`, ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke.
- Graphics Host Core [#52807935373](https://github.com/alexalxandrov/HIOS/actions/runs/52807935373): PASS.
- Input Host Core [#52807935553](https://github.com/alexalxandrov/HIOS/actions/runs/52807935553): PASS.
- Resource Accounting [#52807935493](https://github.com/alexalxandrov/HIOS/actions/runs/52807935493): PASS.
- Python [#52807935367](https://github.com/alexalxandrov/HIOS/actions/runs/52807935367): PASS (29/29).
- seL4 X64 hosted refinement [#52807935292](https://github.com/alexalxandrov/HIOS/actions/runs/52807935292): hosted checks PASS; the separate proof job was SKIPPED by its explicit runner policy.
- Native bootstrap/QEMU [#52807935393](https://github.com/alexalxandrov/HIOS/actions/runs/52807935393): PASS, including boot marker and bounded Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52807935775](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775): PASS, 10/10 independent cold boots; 588 GOP banner pixels read back per run; PS/2 keyboard/mouse event path and Files preview checked. Evidence artifact [#18265486720](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775/artifacts/18265486720).

The full same-inode COW recovery matrix is accepted for the bounded regular-file profile. PR #129 has merged bounded nested-directory create/remove support, and PR #130 proposes bounded nested-file CRUD but was still a draft at this checkpoint. FS-09 remains PARTIAL because live per-app IPC, persistent dynamic VFS service/client grant lifecycle, native process launch, graphical File Manager, broader nested-directory/metadata semantics, multi-file package transaction, installer and installed ext4 system image remain unimplemented or unqualified.


## 9. PR #128 manifest hardening — 2026-12-30

PR [#128](https://github.com/alexalxandrov/HIOS/pull/128) merged as `c7b2a8e017188b5aed3e86e32954755ac067712b`. It hardens the removable-image provenance writer by opening input evidence with `O_NOFOLLOW|O_NONBLOCK`, validating the resulting descriptor using `fstat`, pinning output operations to a directory descriptor, and rejecting FIFO/non-regular/symlink-swapped inputs. Exact-head Python 29/29, QEMU 17/17 and OVMF 10/10 passed. This improves build provenance handling but does not implement the system installer or an ext4-root image.


## 10. Owner-approved Native Process Manager direction — 2026-12-30

The project owner approved the staged native application-launch direction documented in [HIOS-NATIVE-PROCESS-MANAGER-FS-09-PLAN-20261230.md](HIOS-NATIVE-PROCESS-MANAGER-FS-09-PLAN-20261230.md).

The first prototype uses Bootstrap/root task as trusted Process Manager; a static trusted application registry; one TCB, CSpace and VSpace per launched app; and one private IPC page plus unique badge-bound VFS endpoint/session per app. Process Manager resolves only registered verified ELF images, performs resource accounting, supervises READY/stop/quiescence, revokes VFS sessions/endpoint descendants, invalidates generations and only then reclaims resources.

This owner decision is an implementation direction for FS-09, not evidence of implementation. It does not freeze the public Native ABI, IPC wire format, executable ABI, process/thread API, scheduler, timeout/cancellation contract, timer/IRQ ownership or final Process Manager topology. The current finite two-client VFS service harness still needs to become a bounded persistent service with a trusted join/grant/revoke path. The graphical File Manager must be launched as a real isolated app and use its own live VFS session; the current UI-independent 32-entry model and static boot preview do not satisfy this gate.

Implementation must proceed through the PM-0..PM-5 stages and acceptance conditions in the linked plan. No Docker, physical storage, external-media, EFI or firmware operations are authorized by this decision.

## 2026-12-31 — owner-approved asynchronous VFS transport prototype

**Status: implementation in progress; FS-09 remains PARTIAL.** The owner approved replacing blocking VFS Call/Reply with a bounded asynchronous shared-page/Notification protocol. The implementation is on branch `feature/fs09-async-rpc-contract-20261231`, based on frozen main baseline `39baddd5285347d0528154bbf57c82c2f459ec24`.

The prototype now has:
- one shared request Notification, with kernel badge bits 1 and 2 for the two fixed test clients;
- a separate reply Notification object per client, so one client's Poll cannot consume the other client's reply;
- per-page service generation, transport request sequence, request deadline, response sequence/generation/timestamp, request state and quarantine metadata;
- non-blocking client publication via `seL4_Signal`, bounded reply polling via `seL4_Poll`, `seL4_Yield` and invariant-TSC deadline checks;
- explicit per-service TLS initialization via `seL4_TCB_SetTLSBase` before Resume; the child RW/NX PT_LOAD page is page-rounded to cover the local-exec seL4 IPC-buffer pointer at `FS_BASE-8`;
- server-side generation/monotonic sequence/deadline validation and response publication before signaling the matching reply Notification;
- fail-closed client/page quarantine on timeout, stale badge, stale generation/sequence or late response. A page is not re-bound after timeout; the owning TCB, endpoint descendants and service generation must be retired before a fresh page is granted;
- Supervisor FAULTED transition and controlled fail-closed cleanup when the VFS client reports an invalid/timeout response.

Timeout values are expressed in invariant-TSC ticks, not wall-clock milliseconds. The host adapter tests inject a missing reply and a wrong reply badge, and verify that the page remains quarantined and cannot be rebound.

**Exact evidence at this checkpoint:** Storage Host Core run [#52935843657](https://github.com/alexalxandrov/HIOS/actions/runs/52935843657) on source head `06c8bbb1ff29e1b2b82623ee1a97b6a00d5c1a1e` completed **PASS**. This includes the new seL4 transport host shim test, existing VFS RPC/client/file-manager tests, ASan/UBSan, CMake/CTest and parser fuzz smoke. The subsequent branch head `2612eebbbc02ec2c47066ccdb2e1ba5612a5a1e0` additionally consolidates TSC helpers and tightens the service request-state check; its exact-head QEMU and OVMF runs are pending. QEMU/OVMF remain emulator evidence only.

The server is still a fixed two-client finite integration harness, not the persistent dynamically joinable service required by PM-3. Process Manager registry/real app launch, dynamic badge-bound page grants, graphical File Manager, HPM/package transactions and full installed image remain outstanding. This transport prototype therefore does not close FS-09 and does not freeze a public ABI.
