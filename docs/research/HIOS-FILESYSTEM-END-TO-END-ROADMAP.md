# HIOS filesystem — end-to-end development roadmap

- **Status:** implementation roadmap; not an architecture acceptance or a claim of completion.
- **Prepared:** 2026-12-27. **Execution checkpoint refreshed:** 2026-12-30.
- **Repository baseline inspected:** `main` at `25dea2c9ae8b75365f239b14b3a5e258eda41456`.
- **Primary status source:** [`docs/STATUS.md`](../STATUS.md), which is a dated handoff snapshot and must be refreshed against the live repository before every implementation task.
- **Architecture records:** [ADR-0008](../adr/0008-storage-and-filesystem.md), [ADR-0009](../adr/0009-isolated-vfs-service-v1.md).
- **Related existing plans:** [isolated VFS service v1](HIOS-ISOLATED-VFS-SERVICE-IMPLEMENTATION-PLAN.md) and [storage/filesystem implementation readiness](HIOS-STORAGE-AND-FILESYSTEM-IMPLEMENTATION-PLAN.md).

## Implementation checkpoint — 2026-12-30

- **FS-00 — COMPLETE:** storage/VFS baseline audit, regression lock and Storage Host Core workflow.
- **FS-01 — COMPLETE:** dedicated VFS service TCB, separate CSpace/VSpace, receive-only endpoint, independently badged clients/private pages, peer-session denial, replay rejection, revocation/unmount and supervised restart.
- **FS-02 — COMPLETE (100%):** canonical byte-path policy, mount/handle generations, rights and ownership, replay/revocation, alias protection, ext2/FatFs behavior, metadata/error mapping and output guarantees.
- **FS-03 — COMPLETE (100% engineering prototype gate):** internal Block Service policy and isolated TCB, volume-scoped INFO/READ/WRITE/FLUSH, host file-backed durability/fault fixture, QEMU and UEFI/OVMF acceptance.
- **FS-04 — COMPLETE (research deliverable and owner decision):** candidate comparison completed; owner accepted ADR-0012, selecting one primary ext4 volume and rejecting littlefs.
- **FS-05 — COMPLETE (2026-12-29) for the declared bounded HIOS ext4/JBD2 profile:** formatter, multi-group allocation, bounded file/directory mutation, durable sync, clean unmount/remount, offline check/recovery and VFS recovery-before-mount integration. See [the exact FS-05 profile and evidence](HIOS-EXT4-WRITABLE-PROFILE-20261228.md), [ADR-0012](../adr/0012-writable-filesystem-format.md), and the [FS-05 close-out](../STATUS.md).
- **FS-06 — COMPLETE (2026-12-30, bounded runtime capability/session gate):** isolated VFS/FS/Block TCB integration, dedicated RW+FLUSH writer session, read-only denial, multi-client/session/replay isolation, file and directory mutations, durable sync/remount/readback, exact-head QEMU/OVMF and host-side validation. See the [FS-06 close-out and evidence](../STATUS.md). **FS-07 — COMPLETE (2026-12-30, bounded HIOS ext4/JBD2 profile):** deterministic fault matrices revalidated; offline namespace/block ownership checks; read-only parser fuzzing with 5,000 ASan/UBSan mutations; exact-head Storage Host Core PASS. See [FS-07 close-out](HIOS-FS-07-CONSISTENCY-AUDIT-20261230.md).

### FS-08–FS-10 execution checkpoint — 2026-12-30

- **FS-08 — COMPLETE for the bounded HIOS ext4/JBD2 profile:** fixed-capacity host read-through cache plus a one-line inline cache in the isolated FS TCB; writes/FLUSH and ambiguous failures invalidate/fail closed; cache re-probed after initial mount and clean remount. Exact runtime SHA `addbcfd7dd840c91fcce02e59e833fc1df2318f9`: QEMU [#52790170597](https://github.com/alexalxandrov/HIOS/actions/runs/52790170597) **PASS** (10/10 independent cold boots, cache-hit/byte-identity smoke markers, FS-06 mutation matrix and Supervisor fault-injection); UEFI/GRUB2/OVMF [#52790170487](https://github.com/alexalxandrov/HIOS/actions/runs/52790170487) **PASS** (10/10 OVMF cold boots, source-bound GPT/FAT32 image manifest). Host cache library/storage tests [#52788356242](https://github.com/alexalxandrov/HIOS/actions/runs/52788356242) **PASS**: 47 LRU checks, 27 compact checks, sanitizers, CTest 26/26. The cache smoke test reads LBA 2 twice via the actual authorized FS block callback and verifies byte-identical output on the hit path. Scope is serialized, one-line runtime only; no concurrency/read-ahead or physical-drive/Secure Boot claim. See [FS-08 design and final evidence](HIOS-FS-08-CACHE-DESIGN-20261230.md).
- **FS-09 — PARTIAL IMPLEMENTATION / NOT COMPLETE:** one ext4 primary volume plus FAT32 ESP is owner-approved; the mount/authority contract is recorded in [the FS-09 mount-layout document](HIOS-SYSTEM-MOUNT-LAYOUT-FS-09-20261230.md). PR [#125](https://github.com/alexalxandrov/HIOS/pull/125) is merged to `main` as `a6e79478188f77082dfc7ba34dd7c7af9399b315`: fixed-memory VFS RPC client, seL4 Call/Reply adapter and a 32-entry UI-independent file-manager model. On functional source commit `115215635fa77717a0430d123d447337b4ddc72c`, Storage Host Core [#52799125995](https://github.com/alexalxandrov/HIOS/actions/runs/52799125995) passed 64 RPC-client checks, 34 transport-shim checks, 138 file-manager checks, strict warnings, ASan/UBSan, parser fuzz smoke and CTest 29/29; Python [#52799126010](https://github.com/alexalxandrov/HIOS/actions/runs/52799126010) passed; QEMU [#52799117909](https://github.com/alexalxandrov/HIOS/actions/runs/52799117909) passed 10/10 cold boots and bounded rollback fault injection. The adapter is host-shim tested, not kernel IPC qualified. Dynamic per-app capability grants, a persistent/joinable VFS service, process lifecycle, File Manager GUI, accepted package/install direction, complete installed ext4 image and multi-file package staging/atomic install semantics are still missing. PR #129 merged bounded nested-directory create/remove support. PR [#130](https://github.com/alexalxandrov/HIOS/pull/130) merged to main as `39baddd5285347d0528154bbf57c82c2f459ec24`; its exact head passed Storage Host Core [#52830873264](https://github.com/alexalxandrov/HIOS/actions/runs/52830873264), Python [#52830873399](https://github.com/alexalxandrov/HIOS/actions/runs/52830873399), QEMU [#52830873442](https://github.com/alexalxandrov/HIOS/actions/runs/52830873442) and OVMF [#52830873266](https://github.com/alexalxandrov/HIOS/actions/runs/52830873266). The bounded same-inode COW overwrite path is present; its exhaustive exact-source write/FLUSH fault sweep passed Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387) (15 writes, 7 FLUSH cuts; old-or-new recovery, ASan/UBSan, CTest 29/29). Multi-file package transactions remain missing. ADR-0006 is ACCEPTED at the direction level; the detailed HPM/package/install mechanisms remain to be specified and implemented. See [FS-09 client checkpoint](HIOS-FS-09-VFS-CLIENT-20261230.md).
- **FS-10 — NOT COMPLETE:** the repository-wide security audit remains OPEN. The changed FS-08/FS-09 code, tests and workflows are inventoried in [AUDIT-COVERAGE.md](../security/AUDIT-COVERAGE.md), but those inventories are not independent line-by-line review or final sign-off. No complete installed ext4 system image, source-build package installer, signed update path, Secure Boot, physical Target 001, DMA/IOMMU or interrupt-remapping qualification is claimed. See [FS-10 release checkpoint](HIOS-FS-10-RELEASE-QUALIFICATION-20261230.md).

### FS-05 read-only runtime integration checkpoint — 2026-12-28 (not phase completion)

Validated branch checkpoint: `9c7b0d22c06292e0a3f511ca35708b147e71b89e` (PR #120, still Draft).

- Storage Host Core [#52341627262](https://github.com/alexalxandrov/HIOS/actions/runs/52341627262): **PASS**. ASan/UBSan and all 14 CMake/CTest targets passed. Explicit results: `HIOS_EXT4_READONLY_TEST_PASS checks=1257`, `HIOS_VFS_RECOVERY_STORE_TEST_PASS checks=4000 bytes=3960 capacity=192`.
- QEMU [#52341627342](https://github.com/alexalxandrov/HIOS/actions/runs/52341627342): **PASS**. Ten independent cold boots, child ELF checks, runtime INFO+READ marker (`READ_INFO` with no WRITE/FLUSH), ext4 mount/read and Supervisor timeout/rollback fault-injection passed. Evidence artifact [hios-bootstrap-qemu-evidence](https://github.com/alexalxandrov/HIOS/actions/runs/52341627342/artifacts/18068413446).
- UEFI/GRUB2/OVMF [#52341627505](https://github.com/alexalxandrov/HIOS/actions/runs/52341627505): **PASS**. Exact-source removable GPT/FAT32 image and provenance passed; 10/10 OVMF cold boots passed GOP banner write/readback (588 pixels). Evidence artifact [hios-grub-uefi-ovmf-evidence](https://github.com/alexalxandrov/HIOS/actions/runs/52341627505/artifacts/18068823465).
- Python [#52341627288](https://github.com/alexalxandrov/HIOS/actions/runs/52341627288), Resource Accounting [#52341627257](https://github.com/alexalxandrov/HIOS/actions/runs/52341627257), and hosted refinement workflow/lint [#52341627299](https://github.com/alexalxandrov/HIOS/actions/runs/52341627299): **PASS**. X64 proof checkpoint was skipped; no formal-proof claim is made.

Store schema v4 is 3960 bytes (192 entries) and binds the sealed payload to volume ID/generation, partition start/count and VFS mount/service generation. The live INFO handshake obtains identity fields from Block Service before READ. The runtime VFS performs only a private-store lifecycle smoke test; it reuses the same `0x611000` frame as ext4 mount workspace and does not retain a sealed JBD2 snapshot there. **Live VFS snapshot build/commit remains unwired.** This checkpoint documents read-only runtime integration only; later host-side writer tests do not change the overall FS-05 status. FS-05 remains IN PROGRESS.


FS-03 exact-source evidence (dd1d81a72d63f295eca6fcafe8b59f57c10a374c):
- Storage Host Core [#52155907693](https://github.com/alexalxandrov/HIOS/actions/runs/52155907693): **PASS** — block/GPT, host policy, disposable file-backed image, ext2, FatFs, VFS/RPC, ASan/UBSan and CMake/CTest 8/8.
- Resource Accounting [#52155907701](https://github.com/alexalxandrov/HIOS/actions/runs/52155907701) and Python [#52155907750](https://github.com/alexalxandrov/HIOS/actions/runs/52155907750): **PASS**.
- QEMU [#52155907702](https://github.com/alexalxandrov/HIOS/actions/runs/52155907702): **PASS** — 10/10 cold boots, INFO plus six further RPC requests, six timeout/rollback fault-injection scenarios and resource cleanup.
- UEFI/GRUB2/OVMF [#52155907802](https://github.com/alexalxandrov/HIOS/actions/runs/52155907802): **PASS** — exact-source removable GPT/FAT32 image and provenance, 10/10 UEFI cold boots and GOP write/readback of 588 pixels.
- seL4 hosted refinement [#52155907734](https://github.com/alexalxandrov/HIOS/actions/runs/52155907734) validated workflow/lint. Its X64 proof checkpoint was skipped; this is not formal-proof evidence.

The QEMU Block Service provider is RAM-only and contains a one-block disposable image. The POSIX file-backed provider is a separate host test fixture using a temporary file and fdatasync/reopen. Simulated power loss is a controlled volatile-state reset/reopen test. No physical NVMe, DMA, IRQ, MMIO, PCI or owner disk is accessed. The internal Block Service contract remains a draft rather than a frozen public ABI; FS-03 completion means the current engineering prototype gates pass, not production or physical-device qualification.

FS-04 deliverables and owner decision:
- [HIOS writable filesystem format comparison](HIOS-WRITABLE-FILESYSTEM-FORMAT-COMPARISON-20261227.md): candidate assessment; its earlier role-separated recommendation is superseded by the owner decision.
- [ADR-0012](../adr/0012-writable-filesystem-format.md): **ACCEPTED — OWNER DECISION (2026-12-27)**. One primary ext4 volume for HIOS root/system/state/apps/user data; separate FAT32 EFI boot partition retained read-only by HIOS; littlefs rejected; GPL-2.0/donor code reviewed case by case.

FS-05 ext4/JBD2 read-only milestone (validated source checkpoint `60eb5830d24e2dea5cd1c062345371c0d077ab85`):
- HIOS-owned ext4 superblock/profile probe, bounded group descriptors/inode lookup, inline/external extent-tree traversal, sparse-aware regular-file reads, classic linear directory operations, multi-group bitmap/free-count audit, 4096-group hard limit and common read-only VFS adapter.
- J0 validates the internal journal inode allocation/type/link count/size/i_blocks and walks its complete logical extent map up to `HIOS_EXT4_MAX_JOURNAL_BLOCKS` (32,768 blocks). It rejects holes, extents past EOF, unallocated data/index blocks and aliases to primary/backup superblocks, GDT, bitmaps and inode tables.
- JBD2 v2 superblock parser validates structure, UUID and CRC32C for checksum-v2/v3. J2 scanner accepts only REVOKE + checksum-v2 or checksum-v3; checksum-v1, JBD2 64-bit tags, async commit and fast commit are rejected. It validates descriptor/data/revoke/commit records, UUID/SAME_UUID binding, supported CRC32C, sequence progression and ring wrap.
- `hios_ext4_journal_reader_open` returns a caller-owned validated read-only view of the internal journal inode; `hios_ext4_journal_reader_read_block` supplies logical journal blocks to J2. End-to-end synthetic coverage traverses ext4 superblock → journal inode → extent map → JBD2 superblock → descriptor/data/commit → scanner result. The image must remain immutable while the borrowed reader is in use.
- J3 optionally emits DATA/REVOKE entries into a caller-owned bounded array: sequence, target block, journal block, tag flags and kind. Only entries from a valid committed prefix are retained. An incomplete tail is scrubbed; capacity failure or parser/I/O errors clear the complete manifest output. `plan_complete` distinguishes a complete scan from an incomplete or capped scan.
- The manifest remains a **candidate record list, not a recovery authorization**. Still required: validate every target against the selected ext4 destination/metadata policy, reconcile revoke ordering across transactions and derive a fully checked immutable recovery plan. No replay or writes.
- Exact-head Storage Host Core push [#52175491255](https://github.com/alexalxandrov/HIOS/actions/runs/52175150917) and PR [#52175498020](https://github.com/alexalxandrov/HIOS/actions/runs/52175157130): **PASS**. ASan/UBSan **PASS**; CMake/CTest **12/12 PASS**. Evidence: JBD2 `checks=129`; ext4 profile `checks=38`; ext4/journal read-only integration `checks=1176`; VFS backend `checks=25`.
- Python host tests [#52175498028](https://github.com/alexalxandrov/HIOS/actions/runs/52175157121), Resource Accounting [#52175498142](https://github.com/alexalxandrov/HIOS/actions/runs/52175157064) and hosted-refinement workflow/lint [#52175498048](https://github.com/alexalxandrov/HIOS/actions/runs/52175157117): **PASS**. X64 proof checkpoint skipped. QEMU [#52175498087](https://github.com/alexalxandrov/HIOS/actions/runs/52175157119): bootstrap marker passed but Supervisor timeout/rollback fault injection still running. UEFI/OVMF [#52175498066](https://github.com/alexalxandrov/HIOS/actions/runs/52175157095): waiting for exact QEMU artifacts.

**Historical progress snapshot (2026-12-27; superseded):** At that date FS-00 through FS-04 were complete and FS-05 was in progress. This is not the current status. The current 2026-12-30 phase status is recorded in the FS-08–FS-10 checkpoint near the top of this document and in the latest addenda below.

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

## 2. Current implementation inventory — active FS branch

The following inventory reflects the active filesystem implementation branch, not the older historical main-branch snapshot.

| Component | Current implementation | Important boundary |
|---|---|---|
| Block primitives | Bounded callback-based block reads, geometry validation and read-only GPT validation | No qualified physical controller or driver |
| Block Service policy | Volume-scoped INFO/READ/WRITE/FLUSH, badge/generation sessions, range checks, replay rejection, partial completion and durability epochs | Internal prototype; not a frozen ABI |
| Block Service TCB | Dedicated CSpace/VSpace, receive-only endpoint, Supervisor/resource-ledger integration | QEMU provider is a one-block RAM image; no physical device authority |
| Host image provider | Temporary file-backed test fixture with explicit flush/reopen and fault injection | Host test only; simulated power loss is not physical power interruption |
| FatFs R0.16 | FAT32 read-only backend, pinned source and retained notices | 8.3 names; no writes, exFAT or physical storage |
| ext2 | Optional read-only parser and VFS backend | Comparison/test backend, not selected writable root |
| VFS namespace/RPC | Dedicated VFS service TCB, separate CSpace/VSpace, private client pages, badge-bound sessions, handles, path contract and revocation | First service scope is read-only fixture/backend behavior |
| Filesystem-format decision | FS-04 comparison and ADR-0012 role-separated proposal | PROPOSED only; primary writable root format remains undecided |

These components do not yet constitute a complete writable filesystem. No filesystem-level transaction/recovery engine, persistent writable volume, physical NVMe driver or Target 001 storage qualification is claimed.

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

**Status: COMPLETE (100%) — 2026-12-27.** The internal contract is documented in [HIOS internal VFS contract v1](HIOS-VFS-INTERNAL-CONTRACT-20261227.md) and reconciled with the low-level VFS, namespace, ext2/FatFs adapters, RPC policy and public-internal API comments.

**Purpose:** make VFS a coherent object and namespace service before adding persistent writes.

Completed scope:
- Canonical byte-path rules are shared by low-level VFS, namespace and RPC: absolute paths only; bounded length/depth; reject repeated/trailing separators, dot segments, NUL, backslash, colon, C0 and DEL. UTF-8 conversion and Unicode normalization are explicitly not promised in v1.
- Mount identity/lifecycle, longest-prefix mount routing, component-boundary matching, read-only state, busy-unmount behavior and generation retirement are specified and tested.
- File/directory handle identity, ownership, rights, close/stale semantics, EOF and revocation cleanup are specified. Fixed table capacities and rollback on exhaustion are tested.
- Per-session rights are granted only by trusted setup. Badge/session matching, replay semantics, owner-bound handles and generation exhaustion are covered by negative tests.
- Metadata v1 is deliberately bounded to type, size and opaque backend flags. Portable stable IDs, timestamps, POSIX permissions, ACLs and write operations are deferred rather than inferred.
- Backend error mapping and output guarantees are documented. Buffer overlap is rejected at low-level VFS, namespace and RPC boundaries; namespace stat preserves caller output on failure.
- ext2 tests cover byte/case-sensitive names, non-UTF-8 high-byte names, corrupt metadata and block-I/O mapping. FatFs tests cover CP866 short names, LFN-disabled 8.3 behavior, case semantics, not-found and unmounted-volume mapping.

Validation evidence:
- Storage Host Core [#52136396877](https://github.com/alexalxandrov/HIOS/actions/runs/52136396877): **PASS** — 242 VFS assertions, 145 RPC assertions/0 failures, ASan/UBSan, CMake/CTest 6/6.
- QEMU [#52141813827](https://github.com/alexalxandrov/HIOS/actions/runs/52141813827): **PASS** — 10/10 cold boots, two-client VFS integration and Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52141813915](https://github.com/alexalxandrov/HIOS/actions/runs/52141813915): **PASS** — 10/10 cold boots, 588-pixel GOP banner readback, full-color desktop and keyboard/mouse event path.

**Exit gate: COMPLETE.** No physical storage, block writes, DMA/IRQ/MMIO/PCI/NVMe authority or Docker were used.

### Phase FS-03 — define the storage/block service contract

**Status: COMPLETE (100% engineering prototype gate) — 2026-12-27.** See [HIOS isolated block-service contract draft v1](HIOS-BLOCK-SERVICE-CONTRACT-20261227.md) and [Block Service component record](../components/hios-block-service.md).

**Purpose:** separate block I/O from both VFS and filesystem parsers, with explicit completion, authorization and durability semantics.

Implemented scope:
- Versioned internal READ, WRITE, FLUSH and INFO operations. INFO has a distinct capability right and returns only the granted volume ID, block count, volume generation, block size, transfer ceiling and session rights. It does not disclose parent-device LBAs or provider internals.
- Badge- and generation-bound sessions; volume-relative range validation; transfer ceilings; checked byte arithmetic; request sequencing/replay rejection; typed provider errors.
- WRITE completion is distinct from durability. Only a successful FLUSH advances the durable epoch. Partial/torn writes report the exact completed-byte prefix and never claim durability.
- Device-gone is terminal; timeout/reset quarantines the service. An uncertain write is not automatically retried.
- Dedicated Block Service TCB with separate CSpace/VSpace, receive-only server endpoint, separately badged Call/Reply client cap, shared bounded request page, private staging, Supervisor lifecycle and independent resource-ledger owner.
- Host tests use a disposable temporary file-backed image (`mkstemp`, `pwrite`, `fdatasync`, close/reopen), while the QEMU TCB uses a one-block RAM-only disposable image fixture. The fixtures validate different layers and must not be conflated.

Validation:
- Storage Host Core [#52155907693](https://github.com/alexalxandrov/HIOS/actions/runs/52155907693): **PASS** — policy, file-backed durability and injected failures, ext2/FatFs/VFS regressions, ASan/UBSan and CTest 8/8.
- Resource Accounting [#52155907701](https://github.com/alexalxandrov/HIOS/actions/runs/52155907701) and Python [#52155907750](https://github.com/alexalxandrov/HIOS/actions/runs/52155907750): **PASS**.
- QEMU [#52155907702](https://github.com/alexalxandrov/HIOS/actions/runs/52155907702): **PASS** — 10/10 cold boots, seven Block Service RPCs (INFO, two READ, WRITE, FLUSH, boundary rejection and post-FLUSH READ), all six bounded Supervisor/Display fault-injection scenarios and resource cleanup.
- UEFI/GRUB2/OVMF [#52155907802](https://github.com/alexalxandrov/HIOS/actions/runs/52155907802): **PASS** — 10/10 cold boots from exact-source removable GPT/FAT32 media, provenance verification and 588-pixel GOP readback.

**Exit gate: COMPLETE for the internal engineering prototype.** This does not freeze a public ABI or qualify a physical block driver. QEMU uses a RAM-only image provider; the POSIX file-backed adapter is a host test fixture. Power-loss behavior is simulated by reopening the temporary file and discarding volatile state. No physical controller, owner disk, PCI, MMIO, IRQ, DMA or IOMMU authority is enabled.

### Phase FS-04 — filesystem format and semantics decision

**Status: COMPLETE — research and owner architecture decision accepted (2026-12-27).**

Deliverables:
- [HIOS writable filesystem format comparison](HIOS-WRITABLE-FILESYSTEM-FORMAT-COMPARISON-20261227.md) compares FAT32/FatFs, littlefs, ext4, Btrfs and a HIOS-native CoW design, including feature scope, crash model, tooling, implementation burden and licensing.
- [ADR-0012](../adr/0012-writable-filesystem-format.md) records the owner decision: one primary ext4 volume for HIOS root/system/state/apps/user data; a separate FAT32 EFI boot partition retained read-only by HIOS; littlefs rejected; GPL-2.0/donor components evaluated case by case. The earlier role-separated proposal is superseded.
- The comparison explicitly avoids selecting one permanent root format before equivalent disposable-image tests and project-owner review.

**Exit gate: COMPLETE.** The project owner explicitly accepted ADR-0012 on 2026-12-27, selecting a single primary ext4 volume and rejecting littlefs. FS-05 proceeds under that decision. This acceptance does not authorize a physical-storage driver, EFI/firmware changes or writable mount.

### Phase FS-05 — implement the selected ext4 read/write filesystem backend

**Status: COMPLETE (2026-12-29) — bounded HIOS ext4/JBD2 backend and runtime recovery gate passed.** The phase delivers the selected ext4 write-backend profile, multi-group allocation, bounded file/directory mutation, offline checking/recovery, and VFS recovery-before-mount integration. The exact supported on-disk and mutation contract is recorded in [HIOS bounded writable ext4 profile](HIOS-EXT4-WRITABLE-PROFILE-20261228.md).

**Implemented profile:**
- 1KiB ext4 blocks, internal 1,024-block (1MiB) JBD2 v2 journal, sparse-super backup superblocks/GDT, and a bounded feature mask. Unsupported ext4 feature bits and unsupported object shapes fail closed.
- Formatter source ceiling: 4,096 block groups × 8,192 1KiB blocks per group (approximately 32GiB, 32-bit block addressing). Host CI exercises the formatter's 65-group geometry path (545,260,544 bytes) with sparse/counting I/O callbacks. This confirms acceptance above the former 512MiB profile, but does not materialize or e2fsck a full 545MiB image; the 4,096-group upper boundary remains a code-level limit, not a full 32GiB stress-test claim.
- Multi-group allocation is implemented. A deterministic two-group fixture fills group zero and forces allocation into group one; create, multi-block COW replacement, append, truncate, remount/readback and unlink are exercised.
- The bounded mutation API supports root-level regular-file create, copy-on-write overwrite, append, shrink/zero truncate, unlink, create/remove of an empty root child directory, and root-level file rename. Each regular file is limited to one contiguous initialized extent of at most four 1KiB blocks (4KiB). Nested directory trees, multiple extents, links, ownership/permission changes and concurrent writers are outside this profile and remain explicitly unsupported.
- JBD2 commit order is durable and fail-closed: set RECOVER + FLUSH; write ordered data + FLUSH; commit descriptor/data/commit record + FLUSH; publish the log head + FLUSH; independently rescan/verify; checkpoint home metadata + FLUSH; empty the journal + FLUSH; clear RECOVER + FLUSH. A failed operation after durable RECOVER cannot continue using the stale in-memory mount.
- Runtime VFS startup performs recovery before mounting: the isolated VFS TCB reads through its Block Service recovery capability, captures a bounded manifest into its private recovery store, replays committed journal data through the dedicated write/FLUSH path, seals/revokes the recovery capability, and only then mounts the clean ext4 volume. The 4KiB private recovery page holds 3,960 bytes and up to 192 entries; clients do not receive its capability or mapping. The live QEMU fixture verifies the actual HIOS VFS/Block TCB, recovery and ext4 mount/read path.
- The offline utility exposes `hios-ext4-offline check IMAGE` and `hios-ext4-offline recover IMAGE`. Check is non-mutating; recover replays a recovery-required regular-file image and then runs the clean-image check. It does not open physical block devices.
- Public VFS RPC remains read-only in this phase. Client-visible writable RPC, per-handle rights, namespace/session confinement and quotas are FS-06; their absence does not prevent acceptance of the isolated backend and recovery foundation.

**Exact-head validation (source SHA: `28907250f7a664459b1bc9dbfc9f0b43773ba8d6`):**
- Storage Host Core run [#52497440138](https://github.com/alexalxandrov/HIOS/actions/runs/52497440138): ASan/UBSan passed; CMake/CTest **19/19** passed. The ext4 writer reported **678 checks**, including multi-group allocation, COW overwrite, append/truncate, directory create/remove/rename, 7 durable FLUSH boundaries and 19 write boundaries. The recovery-store test passed **4,000 checks**, 3,960 bytes and 192-entry capacity.
- The 7-boundary FLUSH matrix passed 4 pre-commit rollback and 3 committed-recovery cases. The 19-write matrix passed 11 pre-commit rollback and 8 committed-recovery cases. Durable-image simulation restores the last successfully flushed image after each injected failure.
- Independent e2fsprogs `e2fsck -fn` 1.47.2 passed the exported one-group, create/unlink, multi-group read-only and directory create/remove/rename images without repair.
- Resource Accounting run [#52497440083](https://github.com/alexalxandrov/HIOS/actions/runs/52497440083), host Python run [#52497440076](https://github.com/alexalxandrov/HIOS/actions/runs/52497440076), and hosted refinement run [#52497440067](https://github.com/alexalxandrov/HIOS/actions/runs/52497440067) passed.
- QEMU bootstrap run [#52497440107](https://github.com/alexalxandrov/HIOS/actions/runs/52497440107) passed **10/10** independent cold boots, runtime VFS recovery/mount/read, Block TCB cleanup, Supervisor timeout/rollback and Display rollback/ready-timeout injection.
- UEFI/GRUB2/OVMF run [#52497440130](https://github.com/alexalxandrov/HIOS/actions/runs/52497440130) passed **10/10** cold boots with exact-source removable GPT/FAT32 provenance, negotiated GOP mode, UC/NX device mapping audit and framebuffer pixel readback.
- All of the above runs used the same exact source SHA. This is hosted/emulated engineering evidence; it is not a physical-disk, power-cut, production, formal-verification or whole-system security qualification.

**Exit gate: COMPLETE for the declared bounded HIOS ext4 profile.** The selected backend, multi-group write path, bounded mutation contract, offline tools, runtime recovery-before-mount and exact-head host/QEMU/OVMF evidence are implemented and tested. The stated 4KiB single-extent file limit, root-only namespace, unsupported ext4 features, read-only public VFS RPC and absence of physical storage qualification remain deliberate limits, not hidden completed features. They are tracked by FS-06/FS-07 and later storage qualification work. No physical-storage driver, firmware update, EFI partition change, DMA/IRQ/MMIO/PCI/NVMe access or owner-machine disk operation is claimed.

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

**Exit gate: COMPLETE (2026-12-30; executable source SHA `2989fe90dba6cd7b18aa1433a580e854b33a6a56`).** End-to-end runtime RPC and the bounded mutation matrix pass, including read-only denial, peer-session isolation, replay rejection, revocation/unmount, create/write/append/truncate/rename/unlink/mkdir/rmdir, durable sync, clean remount and readback. Ten independent QEMU cold boots and ten independent UEFI/OVMF cold boots each contain the FS-06 runtime mutation-matrix PASS marker. Exact-head evidence: QEMU [#52743924381](https://github.com/alexalxandrov/HIOS/actions/runs/52743924381), UEFI/OVMF [#52743924285](https://github.com/alexalxandrov/HIOS/actions/runs/52743924285), Storage Host Core [#52743924328](https://github.com/alexalxandrov/HIOS/actions/runs/52743924328), Python [#52743924361](https://github.com/alexalxandrov/HIOS/actions/runs/52743924361), Resource Accounting [#52743924332](https://github.com/alexalxandrov/HIOS/actions/runs/52743924332), and seL4 hosted refinement [#52743924269](https://github.com/alexalxandrov/HIOS/actions/runs/52743924269) all PASS. The X64 proof checkpoint was skipped; no formal-proof claim is made. No client can access another client's handles or shared memory. The volume remains a bounded disposable RAM image; this is not physical-storage qualification.

### Phase FS-07 — durability, recovery and consistency tooling (COMPLETE for bounded HIOS profile, 2026-12-30)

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

**Exit gate — PASSED on exact source SHA `b7c65ee1d166e6cc7299e331f861a34d1214f194`:** transaction fault matrix and recovery tests; offline checker on valid writer fixtures; 5,000 libFuzzer mutations under ASan/UBSan. No crash/finding surfaced in the smoke budget. The [FS-07 close-out record](HIOS-FS-07-CONSISTENCY-AUDIT-20261230.md) records the bounded scope and remaining dispositions. Passing tests are not described as a completed formal proof or whole-system security audit.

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

## 8. Current execution checkpoint — 2026-12-29

Completed phase gates:
1. **FS-00 — COMPLETE:** storage/VFS baseline, source/test inventory and regression CI.
2. **FS-01 — COMPLETE:** dedicated isolated VFS service TCB, separate CSpace/VSpace, client badges/pages, supervised lifecycle and revocation/restart checks.
3. **FS-02 — COMPLETE:** internal VFS path, mount, object-handle, rights, replay and revocation contract.
4. **FS-03 — COMPLETE:** isolated image-backed Block Service with bounded INFO/READ/WRITE/FLUSH, durability semantics and injected-fault tests.
5. **FS-04 — COMPLETE:** filesystem comparison and owner-accepted ADR-0012 selecting one primary ext4 volume; littlefs rejected.
6. **FS-05 — COMPLETE (2026-12-29) for the bounded HIOS ext4/JBD2 profile:** formatter, multi-group allocation, bounded file/directory mutation, durable sync, clean unmount/remount, offline check/recovery and VFS recovery-before-mount integration. See [the exact FS-05 profile and evidence](HIOS-EXT4-WRITABLE-PROFILE-20261228.md), [ADR-0012](../adr/0012-writable-filesystem-format.md), and [the 2026-12-29 status record](../STATUS.md).

**Current phase: FS-08 — cache, performance and controlled concurrency (NOT STARTED).** FS-06 and FS-07 are closed for their declared bounded profiles. FS-06's isolated VFS/FS/Block runtime and exact-head QEMU/OVMF evidence are recorded above and in `docs/STATUS.md`; FS-07's fault matrix, offline audit and parser fuzz evidence are recorded in the [FS-07 close-out](HIOS-FS-07-CONSISTENCY-AUDIT-20261230.md). Neither phase qualifies physical storage or establishes general-purpose ext4 support.

FS-07 implementation is integrated through PR [#121](https://github.com/alexalxandrov/HIOS/pull/121), validated at exact source SHA `b7c65ee1d166e6cc7299e331f861a34d1214f194`. The FS-06 implementation was merged through PR [#120](https://github.com/alexalxandrov/HIOS/pull/120). The hosted X64 proof checkpoint remains skipped; this is not formal-verification evidence.

**Progress: 9 of 11 phases closed (81.82% by equal phase weighting).** FS-00 through FS-08 are complete within their explicitly bounded scopes; FS-09 remains partial and FS-10 remains open. This measures phase gates only, not source completeness, production readiness, physical qualification or formal verification. This measures phase deliverables only; it is not source-code completeness, production readiness, physical hardware qualification or formal verification.

All existing hard constraints remain in force: no Docker, no access or writes to the owner's active Kali NVMe, no physical storage/DMA/IRQ/MMIO/PCI assignment, and no EFI/firmware changes without explicit approval. Continue with FS-08 only; do not silently expand the bounded FS-05 format contract.

## 2026-12-30 — FS-08 execution checkpoint

FS-07 is closed on `main` at `ecbe71b1441a2dbf910c4bfdcbf3236f9c547278`. FS-08 has started on `feature/fs08-cache-performance-20261230`; its first committed deliverable is the bounded cache design and acceptance contract in [HIOS-FS-08-CACHE-DESIGN-20261230.md](HIOS-FS-08-CACHE-DESIGN-20261230.md).

The live implementation inspection confirms that storage providers are synchronous and serialized and that the ext4 VFS adapter borrows a shared workspace under caller serialization. The initial FS-08 design therefore keeps one active backend operation at a time and proposes a fixed-capacity, caller-owned, read-through cache with explicit device-generation binding, invalidation, fail-closed error handling, deterministic tests and reproducible before/after benchmarks. It does not introduce concurrent writers, background writeback or physical-device access.

**Historical FS-08 start snapshot (2026-12-30, superseded):** FS-08 was then beginning with design committed and implementation still open. Its later bounded implementation and acceptance are recorded in the current FS-08–FS-10 checkpoint near the top of this document.


### PR #127 acceptance addendum — 2026-12-30

Exact PR-head `0ad2e6022123b8a12837c28f4ce564ca7fb2117d` validation:
- Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387): PASS; COW matrix `writes=15 old=9 new=6 flushes=7 old=4 new=3`, ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke.
- Graphics Host Core [#52807935373](https://github.com/alexalxandrov/HIOS/actions/runs/52807935373): PASS.
- Input Host Core [#52807935553](https://github.com/alexalxandrov/HIOS/actions/runs/52807935553): PASS.
- Resource Accounting [#52807935493](https://github.com/alexalxandrov/HIOS/actions/runs/52807935493): PASS.
- Python [#52807935367](https://github.com/alexalxandrov/HIOS/actions/runs/52807935367): PASS (29/29).
- seL4 X64 hosted refinement [#52807935292](https://github.com/alexalxandrov/HIOS/actions/runs/52807935292): hosted checks PASS; the separate proof job was SKIPPED by its explicit runner policy.
- Native bootstrap/QEMU [#52807935393](https://github.com/alexalxandrov/HIOS/actions/runs/52807935393): PASS, including boot marker and bounded Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52807935775](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775): PASS, 10/10 independent cold boots; 588 GOP banner pixels read back per run; PS/2 keyboard/mouse event path and Files preview checked. Evidence artifact [#18265486720](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775/artifacts/18265486720).

The exact emulator/host gates are closed for this checkpoint. FS-09 remains partial at the system/application boundary; FS-10 remains open for independent security audit, release qualification and installed-system image. ADR-0002/ADR-0006 direction is owner-accepted; detailed interface and installer specifications remain open.


### PR #128 security follow-up — 2026-12-30

PR #128 (`c7b2a8e`) closes the remaining build-manifest symlink TOCTOU/FIFO input-handling implementation gap. Exact Python 29/29, QEMU 17/17 and OVMF 10/10 cold boots passed. This is an FS-10 remediation milestone; repository-wide independent line-level security review remains open. Current main inventory refreshed to 266 source/build/test/CI candidates (3,700,520 bytes), all still NOT REVIEWED.

## 2026-12-31 — owner-approved asynchronous RPC checkpoint (FS-09 remains PARTIAL)

The owner approved an asynchronous request/reply lifecycle for VFS/FS/Block. A prototype branch now publishes requests through a badge-bound request Notification, uses a distinct reply Notification per client, and validates per-request generation, sequence and TSC deadline. Timeout or stale/late response quarantines the page and is not treated as proof of cancellation; Supervisor fault transition, capability/session retirement and teardown are required before resource reuse.

The Storage Host Core exact-head run [#52935843657](https://github.com/alexalxandrov/HIOS/actions/runs/52935843657) passed on `06c8bbb1ff29e1b2b82623ee1a97b6a00d5c1a1e`, including asynchronous adapter shim tests, ASan/UBSan, CMake/CTest and parser fuzz smoke. The subsequent service TSC consolidation at `2612eebbbc02ec2c47066ccdb2e1ba5612a5a1e0` is awaiting exact-head QEMU/OVMF.

This is still a bounded two-client finite integration harness. Dynamic Process Manager grants, persistent VFS join, real isolated app launch, GUI File Manager, multi-file HPM transaction and full installed system image remain unimplemented. FS-09 is therefore not complete. FS-10 remains not complete pending independent audit, findings disposition, signed update/security gates and Target 001 qualification.
