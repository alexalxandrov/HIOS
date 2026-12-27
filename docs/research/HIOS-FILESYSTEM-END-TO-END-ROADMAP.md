# HIOS filesystem — end-to-end development roadmap

- **Status:** implementation roadmap; not an architecture acceptance or a claim of completion.
- **Prepared:** 2026-12-27.
- **Repository baseline inspected:** `main` at `25dea2c9ae8b75365f239b14b3a5e258eda41456`.
- **Primary status source:** [`docs/STATUS.md`](../STATUS.md), which is a dated handoff snapshot and must be refreshed against the live repository before every implementation task.
- **Architecture records:** [ADR-0008](../adr/0008-storage-and-filesystem.md), [ADR-0009](../adr/0009-isolated-vfs-service-v1.md).
- **Related existing plans:** [isolated VFS service v1](HIOS-ISOLATED-VFS-SERVICE-IMPLEMENTATION-PLAN.md) and [storage/filesystem implementation readiness](HIOS-STORAGE-AND-FILESYSTEM-IMPLEMENTATION-PLAN.md).

## Implementation checkpoint — 2026-12-27

- **FS-00 — COMPLETE:** baseline audit, regression lock and Storage Host Core workflow.
- **FS-01 — IMPLEMENTATION COMPLETE:** dedicated VFS service TCB; separate CSpace/VSpace; receive-only endpoint; two independent client TCBs with distinct badges/pages; READY/ACTIVE rendezvous; cross-client denial; replay rejection; revocation/unmount; Supervisor timeout/rollback and restart.
- Evidence: Storage Host Core [#52128776680](https://github.com/alexalxandrov/HIOS/actions/runs/52128776680), QEMU [#52128776705](https://github.com/alexalxandrov/HIOS/actions/runs/52128776705), and UEFI/OVMF [#52127467633](https://github.com/alexalxandrov/HIOS/actions/runs/52127467633). QEMU passed 10/10 cold boots and Supervisor fault injection; OVMF passed 10/10 cold boots with GOP banner readback. An exact-head OVMF run is pending on the current documentation checkpoint.
- **Next: FS-02 — internal VFS contract.** Specify canonical paths, mount identity/lifecycle, file/directory object and handle semantics, per-session rights, metadata and error mapping before adding persistent writes.
- No physical storage, DMA/IRQ/MMIO/PCI/NVMe authority, disk writes, Docker or owner-environment changes were used. The permanent writable filesystem format remains undecided.

## FS-02 implementation checkpoint — 2026-12-27

**Progress: approximately 95%; final exact-head gates pending.** The internal contract is recorded in [HIOS-VFS-INTERNAL-CONTRACT-20261227.md](HIOS-VFS-INTERNAL-CONTRACT-20261227.md).

- Canonical paths, mount boundaries/generations, fixed-pool exhaustion/rollback, read-only rights, owner-bound handles, replay/revocation, ext2 byte/case behavior and FatFs CP866/8.3 behavior are covered.
- Low-level VFS, namespace and RPC enforce buffer disjointness. Namespace stat stages metadata and preserves caller output on failure.
- Generic metadata v1 is explicitly limited to type, size and opaque backend flags. Stable IDs, portable timestamps, permissions and ACLs are deferred pending filesystem-format decisions.
- ext2 corruption/I/O and FatFs not-found/unmounted status mappings are covered by host tests.
- Storage Host Core [#52135001202](https://github.com/alexalxandrov/HIOS/actions/runs/52135001202): **PASS**, 242 VFS assertions, 145 RPC assertions/0 failures, ASan/UBSan and CMake/CTest 6/6.
- QEMU [#52135204892](https://github.com/alexalxandrov/HIOS/actions/runs/52135204892): **PASS**, 10/10 cold boots, two-client VFS integration and all Supervisor fault-injection scenarios.
- UEFI/OVMF [#52135204890](https://github.com/alexalxandrov/HIOS/actions/runs/52135204890): **PASS**, 10/10 cold boots, GOP banner readback and keyboard/mouse event path.
- FS-02 remains open until the exact-head host/QEMU/OVMF rerun after final header/comment alignment passes.

## 1. Goal and definition of done

The goal is a complete, native HIOS filesystem stack that can safely mount a volume, navigate directories, create and modify files, preserve data across reboot, recover from interrupted operations, enforce per-client authority, and serve the desktop and system applications through one stable internal interface.

“Filesystem complete” for the first usable release means all of the following are true:

1. VFS request handling runs in its own seL4 protection domain and is not hosted by the privileged Bootstrap root task.
2. Filesystem metadata parsing and block I/O are outside the kernel and outside Bootstrap, with explicit and reviewable capability boundaries.
3. HIOS can mount a selected volume, enumerate directories, inspect metadata, open/read/write/close files, create/remove/rename files and directories, truncate files, and perform an explicit durable sync operation.
4. The selected writable filesystem has a versioned on-disk format, bounded parsers, explicit allocation and metadata rules, and a documented recovery procedure.
5. A process receives only the file, directory, mount and volume rights granted to its session. Names and paths never grant authority by themselves.
6. An interrupted write or metadata update cannot silently turn a partially updated volume into a falsely successful one. Recovery either restores a consistent prior/committed state or fails closed and reports corruption.
7. The implementation passes strict host tests, sanitizers, parser fuzzing, corruption tests, fault-injected transaction/recovery tests, and repeated disposable QEMU/OVMF image boots on the exact source revision.
8. The file manager and system applications use VFS APIs; they do not access block devices or filesystem backends directly.
9. Documentation records exact source revisions, licenses, test evidence, unsupported features and residual risks.

This definition covers a software-complete image-backed filesystem stack. **Physical Target 001 NVMe qualification is a separate hardware gate**, not something to infer from QEMU or host tests.

## 2. Current baseline — already present

The following components exist in `main`; do not recreate them without first proving a defect or a missing requirement.

| Component | Current implementation | Important boundary |
|---|---|---|
| Block read contract | Bounded callback-based reads and geometry validation | No physical device driver and no write/flush contract |
| GPT | Primary/backup headers, CRCs, bounds, partition overlap and selection checks | Host fixtures only |
| ext2 | Optional read-only parser and path/read prototype | Not the selected first ready-made integration; no writes |
| FatFs R0.16 | FAT32 read-only backend; pinned source snapshot and retained notices | Short 8.3 names, single serialized volume, no writes |
| VFS namespace | Fixed-capacity mount routing, stat/read, generation-tagged file handles | Serialized host-testable core; no write API |
| Directory iteration | ext2/FatFs directory backend callbacks and generation-tagged handles | Already includes OPENDIR/READDIR/CLOSEDIR policy |
| VFS RPC | Badge-bound STAT/OPEN/READ/CLOSE and directory RPC; replay and session checks | Endpoint receive/dispatch/reply still runs in Bootstrap |
| Resource accounting | Independent VFS ledger identity | Does not yet create or account a dedicated VFS service TCB |

Existing tests cover synthetic images and host-side logic. They do **not** demonstrate physical storage support, a production filesystem service, a writable volume, or crash consistency.

## 3. Hard constraints for all phases

- No Docker. Use a native, reproducible toolchain and disposable QEMU/OVMF only as development/test environments.
- Do not install packages or modify the owner's Kali environment. Provide any required host commands for the owner to run.
- Do not touch, mount, write, repartition, repair, format, sanitize or benchmark the active internal Kali NVMe.
- No writes to external media, EFI variables, boot order, Secure Boot keys or firmware without explicit approval for that exact operation.
- No physical NVMe driver assignment to an untrusted service until the DMA/IOMMU and interrupt-remapping design is accepted and qualified for the pinned seL4 configuration and target platform.
- No driver, filesystem parser or VFS service receives root CNode, Untyped, unrelated device, PCI, IRQ, MMIO, DMA or IOMMU authority.
- No imported source is accepted without exact-revision, file-level license/provenance, dependency, security and component-record review.
- Do not freeze a public ABI merely because an internal prototype works. ADR-0002 remains PROPOSED.
- Do not describe tests as a completed security audit or as formal verification of the complete HIOS system.

## 4. Target architecture

The target data path is:

```
Applications / desktop file manager / package manager
                    |
             VFS service TCB
       paths, mounts, sessions, handles,
          rights checks and RPC
                    |
        filesystem service TCB(s)
     per-volume parser, metadata, allocation,
       directory/file operations, recovery
                    |
             block service TCB
       bounded block requests, volume grants,
        ordering, flush and device sessions
                    |
       driver/device-manager boundary
       controller-specific I/O and hardware
```

Bootstrap remains the trusted object creator, capability-policy owner, resource accountant, lifecycle supervisor and recovery executor. It must not become the normal file-data path.

The initial stages may use one isolated VFS service containing the existing read-only fixture backends, as expressly scoped by ADR-0009. Before enabling writable or hostile on-disk parsing, separate filesystem parser/state into a dedicated filesystem service domain (or another explicitly reviewed isolation arrangement). The filesystem service must not gain direct device authority. The block service must not interpret file paths or filesystem metadata.

Keep the first service model serialized and bounded. Add concurrency only after a separate design and backend re-entrancy audit.

## 5. Ordered implementation phases

### Phase FS-00 — baseline, inventory and regression lock

**Purpose:** establish a trustworthy starting point before changing storage code.

Tasks:
- Refresh the live main SHA, branch tree and recent history; read `AGENTS.md`, `docs/STATUS.md`, ADR-0008/0009 and the relevant component records.
- Run the existing storage-host workflow and record the exact commit and all job outcomes.
- Reproduce the CMake/CTest storage suite locally only where the existing native toolchain is already available; do not install tools on the owner's machine.
- Map every storage/VFS source file to its current tests and document uncovered public entry points.
- Review FatFs R0.16 provenance, patch notes, compile-time configuration and write-disable enforcement.
- Create a baseline corpus of valid and malformed GPT, FAT32 and supported ext2 images. Keep it synthetic and deterministic.
- Record current memory bounds, fixed capacities, maximum path/name/read sizes, state ownership and all borrowed-buffer lifetimes.

**Exit gate:** baseline is reproducible, all existing tests have known results, and every source component has a clear test/ownership map. Existing failures are triaged rather than hidden. **COMPLETE:** Storage Host Core push run [#52109452756](https://github.com/alexalxandrov/HIOS/actions/runs/52109452756) and PR run [#52109500775](https://github.com/alexalxandrov/HIOS/actions/runs/52109500775) both passed all block/GPT, ext2, VFS, RPC, FatFs, sanitizer and CMake/CTest steps. See [FS-00 baseline audit](../HIOS-STORAGE-VFS-BASELINE-AUDIT-20261227.md).

### Phase FS-01 — isolate VFS in its dedicated service TCB

**Purpose:** complete the already owner-approved ADR-0009 prototype.

Tasks:
- Add a dedicated VFS child/service role; do not reuse the unrelated generic ping server TCB.
- Allocate and account its TCB, CSpace, VSpace, code/data/stack frames, endpoint and bounded client shared pages in the existing resource ledger.
- Give VFS a distinct CSpace/VSpace and only the service memory and endpoint capabilities it needs. No root CNode, Untyped, IRQ, I/O-port, PCI, MMIO, DMA or IOMMU authority.
- Mint the receive-only server endpoint and separately badged client Call/Reply endpoint capabilities.
- Give each client its own 4 KiB shared page mapped only into that client and VFS. Bootstrap must not inspect request pages during normal dispatch.
- Move namespace/RPC receive-dispatch-reply out of Bootstrap. For the first isolation proof use the deterministic in-memory read-only fixture.
- Add READY, fail-stop, supervisor deadline, quiescence, endpoint revocation, shared-page cleanup and generation-incremented restart behavior.
- Ensure timeout is treated as a supervisor deadline, not as proof that synchronous IPC was cancelled.
- Test two clients with distinct badges/pages, cross-client isolation, replay rejection, session revocation, startup failure, service fault and restart with stale-token rejection.

**Exit gate — COMPLETE (2026-12-27):** normal VFS receive/dispatch/reply runs in the dedicated VFS TCB; CSpace/VSpace and capability inventories pass; two-client distinct-badge/page isolation, peer-session denial, replay rejection, session revocation/unmount, Supervisor timeout/rollback and restart pass. Storage Host Core, sanitizers and CMake/CTest passed on the same executable source tree. Exact-source QEMU [#52129346319](https://github.com/alexalxandrov/HIOS/actions/runs/52129346319) passed 10/10 cold boots and all six Supervisor/Display fault-injection scenarios. Exact-source UEFI/GRUB2/OVMF [#52129346429](https://github.com/alexalxandrov/HIOS/actions/runs/52129346429) passed the removable GPT/FAT32 image provenance checks, GOP framebuffer readback, PS/2 keyboard/mouse event path and 10/10 cold boots. The final documentation close-out does not change executable sources; exact-head QEMU/OVMF reruns are triggered for the resulting documentation commit.

### Phase FS-02 — finish the internal VFS contract

**Status: IN PROGRESS (2026-12-27).** Initial contract draft: [HIOS internal VFS contract v1](HIOS-VFS-INTERNAL-CONTRACT-20261227.md).

**Purpose:** make VFS a coherent object and namespace service before adding persistent writes.

Tasks:
- Consolidate the current path, mount, file-handle, directory-handle and RPC semantics into one internal contract document.
- Define canonical path rules, separator handling, dot/dot-dot behavior, root confinement, maximum path depth/length, UTF-8 validation policy and case-sensitivity policy.
- Define mount identity, mount lifecycle, mount permissions, read-only state, busy-unmount behavior and generation rollover.
- Define file/directory object identity, ownership, rights, close semantics, stale-handle behavior, EOF and error mapping.
- Define per-session rights separately for stat, enumerate, open-read, open-write, create, remove, rename, mount and administrative operations. Grant rights through trusted session setup, never from a path string or client packet.
- Preserve the current per-session file and directory token ownership and revocation cleanup.
- Add explicit metadata fields required by the selected filesystem (type, size, stable ID, timestamps if supported, flags and permission representation).
- Keep the RPC packet bounded, versioned and validated. Treat the current fixed-width protocol as internal until ADR-0002 is accepted.

**Progress: approximately 55%.** The working contract is written. Low-level VFS and namespace/RPC share one canonical path validator; NUL, backslash, colon, C0/DEL, repeated separators, dot segments and trailing slash are rejected. ext2 directory enumeration resolves child metadata by inode so `.`/`..` entries remain enumerable without path traversal. The namespace directory-generation overflow bug is fixed: 31-bit directory tokens retire at the encoded generation limit. Tests cover mount/file/directory and RPC session/file/directory generation exhaustion; namespace mount/file/directory capacity; RPC client and RPC handle-table capacity with rollback; and the complete v1 read-only rights gate (STAT-only denied all other six operations).

Host evidence: Storage Host Core [#52133068485](https://github.com/alexalxandrov/HIOS/actions/runs/52133068485) passed with VFS 222 assertions, RPC 140 assertions/0 failures, ASan/UBSan and CMake/CTest 6/6. The byte-oriented path/case regression is covered by [#52132969397](https://github.com/alexalxandrov/HIOS/actions/runs/52132969397). QEMU [#52132359125](https://github.com/alexalxandrov/HIOS/actions/runs/52132359125) passed on the same executable source tree. Remaining FS-02 work: direct FatFs code-page/case tests, metadata/stable-ID/error mapping, output preservation and aliasing guarantees, final contract reconciliation.

**Exit gate:** VFS semantics are specified; all existing read-only operations retain compatibility tests; negative tests cover path escape, invalid encoding, stale generations, rights mismatch, replay, capacity exhaustion and session revocation.

### Phase FS-03 — define the storage/block service contract

**Purpose:** separate block I/O from both VFS and filesystem parsers.

Tasks:
- Specify a bounded block-device/session interface with explicit device/volume identity and geometry.
- Define READ, WRITE, FLUSH (and only if required, discard/trim) semantics, including sector alignment, maximum transfer size, overflow checks, request ordering, completion/error reporting and durability guarantees.
- Define the behavior of short I/O, device disappearance, reset, timeout, retry and failed flush. Never report a write as durable before the required flush/barrier succeeds.
- Keep the first provider as a deterministic memory/file-backed image fixture. It must support controlled write faults, torn writes and power-loss simulation without touching host disks.
- Add volume/partition handles and per-client rights. A raw LBA or device name is not authority.
- Keep GPT validation separate and preserve its current fail-closed behavior.
- Introduce a serialized block service boundary with its own bounded request memory and capability inventory; do not pass raw device access to VFS or the filesystem parser.

**Exit gate:** host image provider supports deterministic reads/writes/flush and injected failures; bounds and authorization tests pass; QEMU integration uses only disposable image-backed devices. No physical controller is enabled.

### Phase FS-04 — filesystem format and semantics decision

**Purpose:** select the permanent writable HIOS filesystem without silently turning a research note into an accepted architecture.

Evaluate at minimum:
1. **HIOS-native format:** design ownership and long-term integration are strongest, but HIOS assumes responsibility for format design, crash consistency, tooling, fuzzing and maintenance.
2. **ext4 integration:** mature existing format and tooling, but requires a reviewed parser/writer port, a well-defined feature subset and careful journal/recovery behavior.
3. **Btrfs-derived or other donor implementation:** potentially rich transactional features, but substantial code/dependency/porting and license/security review; no direct import without file-level review.

Use the existing owner direction as context: FatFs R0.16/FAT32 read-only is the first ready-made integration; ext2 is optional read-only; ext4 is a future candidate; the permanent writable root format remains undecided. The earlier APFS-inspired native concept is a research direction only, not an accepted format and not permission to clone APFS code or disk structures.

Compare:
- crash-consistency and recovery model;
- metadata integrity/checksums and corruption containment;
- implementation size, parser attack surface and memory requirements;
- allocation, fragmentation and free-space accounting;
- snapshots/clones and future package transactions;
- encryption/key management only if it can be designed properly;
- portability, existing validation tools, source-build/install requirements and licensing;
- migration, versioning and repair-tool strategy.

Prepare a complete **PROPOSED** ADR with options, evidence, recommendation, security/licensing consequences and reversal plan. Do not mark it ACCEPTED: only the project owner can accept the permanent format decision.

**Exit gate:** documented comparison and proposed ADR are ready. Implementation of the writable on-disk format does not cross this gate without owner acceptance.

### Phase FS-05 — implement the selected read/write filesystem backend

**Purpose:** add the actual writable volume implementation only after FS-04 is accepted.

If HIOS-native is selected, first specify the on-disk format in a versioned design document before writing code. At minimum define:
- redundant superblocks/checkpoints and volume identity;
- block size, feature flags and forward/backward compatibility rules;
- metadata object identity and generation;
- directory/name indexing and collision rules;
- file metadata and extent/data mapping;
- free-space allocation and reservation;
- checksums and validation order;
- transaction commit point and write ordering;
- mount validation, clean/dirty state and recovery;
- formatter, offline checker and recovery-tool interfaces.

A CoW design may use immutable metadata updates and an atomic root/checkpoint switch; a journal design must instead specify journal records, commit markers, replay ordering and idempotence. Do not combine vague parts of both approaches. The selected design must explain exactly which writes must reach stable storage and when.

Implementation sequence:
1. mount and validate an empty formatted image;
2. allocate/free metadata and data blocks with checked arithmetic;
3. lookup and iterate directories;
4. create directories and regular files;
5. write/extend/truncate files;
6. rename and remove entries with correct link/reference accounting;
7. sync/flush and clean unmount;
8. crash recovery and offline consistency checking.

Keep each operation bounded by quotas and explicit workspace sizes. Unsupported features must be rejected, not partially interpreted.

If an existing donor filesystem is selected instead, follow its exact accepted feature subset and component-record obligations; do not pretend that linking a library supplies HIOS capability policy, isolation or recovery guarantees.

**Exit gate:** the chosen backend can format, mount, inspect, mutate, sync, unmount and remount a disposable image. All operations have success and failure tests, and interrupted operations recover according to the accepted transaction model.

### Phase FS-06 — capability-safe writable VFS and session integration

**Purpose:** expose the selected backend through HIOS without leaking backend internals.

Tasks:
- Add create, mkdir, write, truncate, rename, unlink/rmdir and durable sync operations to VFS and its internal RPC protocol.
- Add explicit open modes and rights; read-only clients must be unable to escalate to write.
- Enforce directory traversal and mount confinement, including rename across mount boundaries and attempts to replace protected system paths.
- Preserve generation-bound handles and ownership. Session revocation must close all file/directory handles and invalidate outstanding tokens.
- Define atomic replace/save behavior for applications. A failed operation must return an error that matches the on-disk state.
- Ensure the VFS TCB only routes and enforces namespace/session policy; filesystem-specific parsing stays in the isolated filesystem service.
- Add quotas for open objects, sessions, path sizes, request bytes, cache memory and per-volume consumption.

**Exit gate:** end-to-end RPC tests exercise concurrent attempts, denied rights, stale tokens, replay, session teardown, file creation/write/readback, rename, delete and sync. No client can access another client's handles or shared memory.

### Phase FS-07 — durability, recovery and consistency tooling

**Purpose:** prove behavior across failures, not just successful API calls.

Tasks:
- Add deterministic fault injection at every write/flush/commit boundary.
- Simulate power loss after each transaction step and reboot the image from that exact state.
- Verify invariants: no block is simultaneously allocated to incompatible objects; directory references and link/reference counts are consistent; metadata checksums and generations validate; committed data is visible; uncommitted updates are either discarded or safely recovered.
- Add an offline checker that can validate an image without mounting it writable.
- Add a recovery path that never silently repairs ambiguous/corrupt metadata. Preserve evidence and offer read-only inspection where safe.
- Fuzz GPT, FAT32, ext2 and the selected writable parser with malformed lengths, offsets, pointers, cycles, duplicate IDs, invalid checksums, truncation and resource-exhaustion cases.
- Maintain a reproducible regression corpus for every found bug.
- Test malformed and adversarial images under ASan/UBSan and the strongest practical host-side memory/undefined-behavior instrumentation.
- Audit buffer aliasing, TOCTOU, shared-page ownership, integer overflow, stale capabilities, quota bypass, mount traversal and parser recursion/work bounds.

**Exit gate:** transaction fault matrix and recovery corpus pass on exact source; fuzz findings are fixed or explicitly dispositioned; offline checker agrees with mounted metadata on valid fixtures. Passing tests are not described as a completed formal proof or whole-system security audit.

### Phase FS-08 — cache, performance and controlled concurrency

**Purpose:** optimize only after correctness and durability are established.

Tasks:
- Measure baseline throughput, latency, metadata lookup cost and memory use on deterministic images.
- Add a bounded block/metadata cache with explicit ownership, eviction, invalidation and dirty-data rules.
- Define cache coherence across sessions, mount/unmount and service restart.
- Keep one active backend operation at a time initially. Any move to parallel I/O requires a separate concurrency design, locking proof-by-review, race tests and backend re-entrancy audit.
- Add read-ahead or write coalescing only when correctness and flush ordering remain testable.
- Define service quotas and backpressure under slow or failing storage.
- Record performance measurements as measurements, not estimates.

**Exit gate:** performance improvements have before/after evidence and all FS-07 durability and fault tests remain green.

### Phase FS-09 — desktop, system services and installer integration

**Purpose:** make the filesystem usable by HIOS itself.

Tasks:
- Connect the file manager to VFS only. Implement navigation, metadata display, file open/read, create/save, rename, delete and error reporting using granted capabilities.
- Define the system mount layout (boot volume, system volume, writable state/user-data volume, removable volumes) in a proposed system-layout document.
- Define mount policy and ownership/rights for system services, ordinary applications and recovery tools.
- Connect package-manager transaction requirements to VFS atomic replace/durable sync semantics; do not build package installation on top of non-atomic file updates.
- Ensure the installer creates the selected layout, formats only explicitly selected target volumes, installs authenticated source/build outputs and verifies the resulting image.
- Preserve the project requirement that every system component is built from pinned/authenticated source during installation with the maximum practical debugging profile by default.
- Build a complete disposable GPT image, boot it in QEMU/OVMF, mount the root and data volumes, and exercise desktop/application file operations.

**Exit gate:** a fresh disposable image can be prepared by the HIOS install/build workflow, booted, mounted and used by the desktop through VFS without direct storage-backend calls.

### Phase FS-10 — release audit and qualification

**Purpose:** establish exactly what is complete and what remains platform-dependent.

Tasks:
- Review every changed source line and every imported component; update the audit coverage ledger with exact files/lines, findings, fixes and residual risks.
- Re-run strict compiler diagnostics, unit/integration tests, ASan/UBSan, parser fuzz regression corpus, fault-injection/recovery matrix, Python tests, QEMU and UEFI/OVMF on the exact final commit.
- Run repeated cold boots and verify mount/recovery invariants every time.
- Produce a reproducible image manifest: source SHA, build inputs, toolchain identifiers, image SHA-256, filesystem format version and feature set.
- Update component records, ADRs, `docs/STATUS.md`, `docs/ROADMAP.md` and user-facing limitations.
- Keep physical Target 001 qualification separate. It requires an independently approved disposable device, a read-only inventory, a written test plan and explicit approval before any media write. The active Kali NVMe is excluded.
- Resolve the DMA/IOMMU and interrupt-remapping gate before considering assignment of a physical NVMe controller to an untrusted driver domain.

**Release gate:** every acceptance criterion in section 1 is evidenced on the exact commit and image. Any unmet item is explicitly listed; no production, physical-hardware or formal-verification claim is inferred.

## 6. Features deliberately outside first-release scope

Do not delay the first reliable writable filesystem for features that require their own designs and acceptance criteria:
- snapshots, clones and deduplication;
- transparent compression;
- encryption at rest and key management;
- online defragmentation;
- distributed/network filesystems;
- advanced ACL inheritance and cross-domain sharing;
- compatibility with every ext/FAT variant;
- parallel filesystem workers and lock-free metadata paths.

These may be future releases. Encryption must not be added as a superficial flag; it needs key lifecycle, recovery, zeroization, backup and threat-model decisions.

## 7. Autonomy protocol for implementation sessions

For each implementation increment, the coding agent must:

1. Refresh the branch head and read the relevant current status, ADR and component records.
2. Select the earliest unfinished task whose dependencies and owner-approval gates are satisfied.
3. Create a small, reviewable branch/PR. Avoid unrelated graphics, input, kernel or desktop refactors.
4. Inspect the exact diff and threat impact before testing.
5. Run focused tests first, then the shared Python suite and applicable sanitizers/build/QEMU/OVMF gates.
6. Inspect live GitHub Actions results; do not infer a pass from a workflow file or an earlier commit.
7. Update component records, execution ledger, status and roadmap with exact evidence.
8. Continue to the next independent task when a prior stage is complete.

**Stop and request owner action only when one of these is genuinely required:**
- acceptance of the permanent writable filesystem format or a public/stable ABI;
- explicit authorization for a destructive or physical-device operation;
- fresh owner-supplied hardware inventory or a physical test that the agent cannot perform;
- an unavoidable ambiguity in product behavior that changes the on-disk format or security boundary.

At such a gate, prepare the evidence, alternatives, proposed decision and exact next action. Do not silently guess, weaken the security boundary, or claim a phase is finished. The agent cannot run work in the background after the session ends; this roadmap is the persistent handoff for the next active implementation session.

## 8. First execution queue

The next tasks, in order, are:

1. **FS-00:** refresh storage-host CI and source/test inventory against current `main`.
2. **FS-01:** implement the dedicated isolated VFS service TCB according to ADR-0009.
3. **FS-02:** consolidate and test the internal VFS contract while preserving the current read-only behavior.
4. **FS-03:** design and implement an image-backed block service with explicit write/flush/fault semantics.
5. **FS-04:** prepare the filesystem-format comparison and proposed ADR; stop short of accepting the permanent format.
6. Continue FS-05 through FS-10 in dependency order after the required decision gate.

**Immediate next engineering task:** FS-01 — dedicated VFS service TCB. FS-00 is complete. Do not begin writable on-disk format code before the format/durability ADR is accepted.
