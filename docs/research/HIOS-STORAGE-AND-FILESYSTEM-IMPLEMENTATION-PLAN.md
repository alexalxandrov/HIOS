# HIOS storage and filesystem implementation-readiness plan

**Status:** PROPOSED engineering plan — ready for owner review, not a frozen ABI or implementation authorization.  
**Date:** 2026-12-24  
**Target:** HIOS Target 001, HP EliteBook x360 1030 G4, x86_64, UEFI.  
**Related ADRs:** 0002, 0003, 0004, 0006, 0007, proposed 0008.

## 1. Executive outcome

HIOS has no block-device, NVMe, partition, VFS or filesystem implementation on `main` as of commit `7d6edf11b903fc5a682065bba693afb9c9e9397c`. The existing roadmap correctly lists block-device IPC/NVMe ownership and a first read-only filesystem as future work.

This package establishes an implementation path without pretending the underlying security gates are already solved:

- **Long-term recommendation:** HIOS-native filesystem with APFS-inspired semantics (copy-on-write metadata, snapshots, file/directory cloning, shared-volume space accounting, optional encryption, and atomic safe-save); use Btrfs as a public open-source comparison/reference, not as an unreviewed drop-in.
- **Do not clone APFS format or Apple implementation code.** APFS is proprietary; no compatibility claim is intended.
- **Do not start writable HIOSFS until block/VFS contracts, crash-consistency, recovery, encryption/key handling, and fuzzing gates are designed.

- Define block I/O independently of filesystems and VFS.
- Use a deterministic host-side block provider and disk-image fixtures before touching hardware.
- Start with read-only GPT parsing and FatFs R0.16 configured for FAT32 read-only as the selected first ready-made filesystem integration; the permanent HIOS filesystem remains undecided.
- Put parsers in isolated user-level services, not in the kernel or Bootstrap.
- Use explicit capabilities / per-session rights for storage devices, partitions, directories, files and buffers.
- Keep the Target 001 NVMe controller blocked from untrusted driver assignment until DMA and interrupt isolation are demonstrated under the pinned seL4 configuration.
- Defer writable filesystems, journal replay, formatting, package installation and physical NVMe writes to separate gates.
- Keep ADR-0002/0003/0004/0008 PROPOSED until the owner reviews and accepts the required decisions.

No source code is imported in this plan.


### Owner-selected initial direction (2026-12-24)

**This owner decision supersedes the provisional APFS-inspired HIOSFS recommendation, ext2-first proposal and mixed-era macOS references elsewhere in this plan.** Historical comparison notes remain only where explicitly marked.

- First ready-made filesystem integration: **ChaN FatFs R0.16, FAT32 read-only**. Use host images and a separate bounded GPT parser; FAT32 is not thereby selected as the permanent writable HIOS root format.
- Optional additional filesystem work: ext2 remains a possible read-only parser/comparison target, not the selected first integration.
- Sole desktop visual reference: **macOS Tahoe 26 Liquid Glass**. HIOS is **dark-only**: no light theme, no automatic appearance switching and no light-mode switch.
- ext4 remains a future writable-volume candidate; exFAT may be considered for removable/interchange storage. Neither is selected for implementation yet.
- HIOS must independently implement the UX and create original brand/assets. This design reference is not a macOS compatibility claim or authorization to copy Apple proprietary source/artwork.
- ADR-0008 remains PROPOSED. No physical disk operation, donor code import, writable FS, firmware or partition change is authorized by this decision.

## 2. Current repository and target baseline

### Repository baseline

Exact inspected default-branch head: `7d6edf11b903fc5a682065bba693afb9c9e9397c`.

- Recursive Git tree contained 148 entries; no paths matched filesystem, VFS, storage, block or NVMe implementation names.
- The root-task and existing Supervisor experiments do not provide a storage manager or filesystem API.
- ADR-0002 is PROPOSED; its candidate interfaces include block/storage operations and VFS/file handles, but no final ABI or wire format is selected.
- ADR-0003 is PROPOSED; no native driver contract has been accepted.
- ADR-0004 is PROPOSED; HIOS has no qualified Target 001 DMA/interrupt-isolation implementation.
- ADR-0006 is PROPOSED; HPM package operations depend on future storage/VFS interfaces and must not define them prematurely.
- The roadmap contains two explicit tasks: define block-device IPC/NVMe service/storage ownership; build VFS and first read-only filesystem.

### Target 001 storage inventory

The sanitized platform profile reports:

| Item | Observed Linux inventory |
|---|---|
| Controller | SK hynix BC511 NVMe |
| Model | HFM512GDJTNI-82A0A |
| PCI address / ID | 6f:00.0 / 1c5c:1339 |
| Capacity | 476.9 GB |
| Current use | Owner's active Kali system disk: EFI + ext4 + LVM |

These are Linux-collected facts, not HIOS qualification. The drive is not a test device. Do not issue read/write tests against user files, writes, format, sanitize, firmware update, namespace changes, partition changes or filesystem repair. The first hardware path must use a separately approved read-only plan and only the metadata needed to establish a controller/namespace identity. Any future write test requires a disposable disk or image and a demonstrated recovery path.

### Critical platform security gate

The pinned seL4 17.0.0 baseline has material x86 storage-driver constraints:

- x86 VT-d/IOMMU translation is outside the verified X64 configuration.
- The release does not implement VT-d interrupt remapping for MSI/MSI-X.
- The release notes list Intel Q35 Express and Intel 5500 as tested VT-d chipsets; Target 001's Cannon Point-LP platform is not in that short list.
- Linux's report of DMAR, translated DMA and interrupt remapping on the current Kali boot is not evidence that HIOS/seL4 can configure, own or preserve those protections.

Therefore **no untrusted NVMe driver may receive bus-mastering or DMA authority yet**. The driver can be developed against mocks/images and tested in disposable QEMU, but real target assignment remains blocked until ADR-0004's requirements and interrupt-remapping gap have a documented, independently reviewed answer. A device placed inside the trusted computing base would require a separate owner-approved exception and explicit residual-risk statement.

## 3. Component graph and trust boundaries

Proposed graph:

`Application / package manager`
`  -> VFS namespace and object-handle service`
`  -> filesystem server (one mounted volume per trust domain)`
`  -> partition service (validated, read-only partition objects initially)`
`  -> block service (namespace/session policy, bounded I/O)`
`  -> NVMe driver domain (controller mechanics only)`
`  -> PCI/device manager and capability-controlled platform resources`

This is an interface graph, not a prescribed process count or accepted ABI.

### Responsibilities

| Component | Owns | Must not own |
|---|---|---|
| PCI/device manager | discovery, assignment policy, resource handles, device group policy | filesystem path or file permission semantics |
| NVMe driver | one controller's queue/register/DMA/interrupt lifecycle after qualification | global storage namespace or arbitrary application file access |
| Block service | logical block-device sessions, range/rights policy, request limits and completion tracking | filesystem parsing or raw PCI authority for clients |
| Partition service/parser | bounded partition-table parsing and partition object metadata | controller BARs, DMA, or partition-table writes during initial work |
| Filesystem server | one filesystem implementation and its on-disk metadata | controller resources, other volumes' memory, global VFS namespace policy |
| VFS namespace service | mount table, namespace, path lookup, per-client open handles and access policy | raw disk access or on-disk parser internals |
| Quarantine/content service | immutable object identity/provenance, parser staging and verdict records | implicit execution permission |
| Application/HPM | explicitly granted file/directory/session capabilities | root CNode, Untyped, PCI, IRQ, DMA, format or mount authority by default |

A compromised filesystem server should not be able to program a controller, grant itself DMA, enumerate unrelated volumes, or change the global mount table. A compromised block client should not be able to read another namespace or write through a read-only session. A pathname must never be accepted as a capability.

## 4. Prototype interfaces — conceptual only

The following are fields and invariants to validate in an internal prototype. They do **not** define stable wire structs, syscall numbers or public API signatures.

### 4.1 Block device session

A session is created only after a capability policy check. It binds:

- device/namespace identity and generation;
- rights: `READ`, `WRITE`, `FLUSH` (and later, separately granted administrative operations);
- logical block size and total block count;
- maximum request blocks/bytes;
- in-flight request and queue limits;
- per-session buffer-capability policy;
- owner/service identity and cancellation state.

A request needs conceptually:

- request ID and session/device generation;
- operation (initially READ only; WRITE/FLUSH are later gates);
- starting LBA and block count;
- a capability-backed buffer window with offset and length;
- completion state/status, transferred blocks and error details.

Required validation before submission:

1. Reject unknown operation/flags and invalid session generations.
2. Require the caller to hold the correct session capability and operation right.
3. Validate nonzero request length and maximum transfer bound.
4. Validate `LBA < capacity`, then prove `block_count <= capacity - LBA` without overflowing.
5. Validate `block_count * logical_block_size` with checked arithmetic.
6. Validate buffer capability, rights, length, alignment and lifetime; do not accept caller physical addresses or raw pointers.
7. Reserve bounded queue/accounting resources before side effects; release them only on a defined completion/cancellation/recovery path.
8. Return a typed error without modifying unrelated state on failure.

Timeout is not cancellation. A cancel API must distinguish queued, submitted, completed, failed and device-reset states, and must report whether the device can still DMA to the buffer. Completion must be bound to the exact request ID and generation; stale completions after reset/restart are rejected. A successful write is not durable until the block-device flush contract (and underlying controller/cache semantics) is satisfied.

### 4.2 Partition layer

First target: read-only GPT parser.

- Validate protective MBR bounds and signature.
- Validate GPT header size, revision support, reserved fields, header CRC and partition-entry-array CRC.
- Validate entry size/count, arithmetic, capacity and array bounds before allocating or iterating.
- Reject or explicitly quarantine overlapping partitions, invalid ranges, duplicate identifiers, misaligned or out-of-capacity entries, unsupported hybrid layouts and inconsistent primary/backup metadata.
- Preserve GUIDs and attributes as metadata, not authority.
- Do not repair, rewrite or select a "best" table by mutating disk state.
- Define a policy for primary/backup disagreement: initial implementation should expose a read-only diagnostic state and refuse to mount ambiguous partitions rather than guess.

Host tests must include corrupt CRCs, oversized counts, zero/invalid entry sizes, wraparound values, overlapping and out-of-range extents, duplicate GUIDs, truncated arrays and malformed protective MBRs.

### 4.3 Filesystem server

The first server must be read-only and image-backed. It should export a minimal set of operations:

- identify volume and supported feature subset;
- root-directory handle;
- lookup one child by a bounded name component;
- enumerate a bounded page of directory entries;
- open a file read-only;
- read a bounded byte range to a caller-granted buffer;
- close/release handles;
- unmount/stop with generation invalidation.

Mounting must reject unsupported incompat/ro-compat features, corrupted superblocks/boot sectors, invalid allocation chains, bad checksums (when specified by format), impossible object references and metadata loops. Never attempt repair or replay a journal during the initial read-only milestone. Unknown mandatory features fail closed.

### 4.4 VFS / file object model

Separate:
- **namespace path**: mutable lookup string relative to a mount namespace;
- **filesystem object**: format-specific stable object reference while the volume generation is live;
- **file handle**: server-issued opaque capability or session handle with explicit rights and generation;
- **content identity**: hash/version of exact bytes, not a pathname;
- **provenance**: origin, signer/source, ingestion time, transformations and verification evidence;
- **policy state**: quarantined, parsed, inspected, allowed for a specific action, denied or unknown.

A path lookup is not an access grant. An open request must be authorized against caller identity, mount namespace, directory traversal rights and requested mode. Initial permissions should be restrictive; do not emulate POSIX ownership/ACL behavior before deciding which semantics HIOS actually needs.

Path resolution must explicitly define:
- absolute versus relative paths and per-client working directory (if any);
- separator normalization, invalid encodings, NUL handling and component length;
- `.` and `..` handling and mount-root boundaries;
- symlink semantics, traversal limits and cycle detection (or explicitly no symlinks in first prototype);
- case sensitivity/case folding rules;
- mount crossing and whether a handle may escape its namespace;
- rename/unlink semantics only when write support is separately implemented;
- stale handles following unmount, server restart or volume generation changes.

The first prototype can omit symlinks, hard links, ownership and mutation, but omissions must be explicit and fail closed. It must not silently map unsupported semantics to permissive behaviour.

## 5. First filesystem candidate and donor review plan

### Selected first ready-made milestone: FatFs R0.16 / FAT32 read-only

FatFs R0.16 is the selected first ready-made filesystem integration because it is portable, has a distinct disk-I/O interface and supports a read-only configuration. Use host-generated and disposable image fixtures only. Preserve the exact upstream source, license and dependency provenance. This is not a permanent HIOS writable-format decision. The service must expose only a documented FAT32 subset and return UNSUPPORTED for unimplemented features.

Why this is a good first test:
- it validates block/partition/VFS/volume composition with a well-understood format;
- it supports basic directories and files without implementing a journal/replay engine;
- images are easy to generate and mutate for host-side parser testing;
- it can be kept read-only, so no FAT allocation/FSInfo updates or crash-consistency claims are required.

Known constraints to document/test:
- FAT variants must be distinguished by validated geometry, not only a type label or partition GUID;
- validate BPB fields, sector/cluster sizes and counts, reserved sectors, FAT count/size, root cluster, data-region calculations and all cluster-chain references;
- use checked arithmetic for every sector/cluster-to-byte calculation;
- enforce loop detection and a hard cluster-step bound;
- reject cyclic, out-of-range, cross-linked or malformed chains and malformed long-file-name sequences;
- directory entry count and recursion are bounded;
- FAT32 is not a journaled filesystem and has limited native Unix metadata/permission semantics;
- case behavior and Unicode/long-name normalization need a carefully specified subset;
- no writes, repair, FSInfo update, allocation, truncate, rename or journal-like recovery is in scope.

### Comparison track: ext2 read-only

ext2 is a useful second candidate because inode/directory semantics are closer to Unix-like applications and it has no journal replay requirement. It still has a substantial untrusted metadata surface: superblock/group descriptors, inode tables, extents are not ext2, block maps, directory entries, feature flags and allocation bitmaps. Every index and block reference must be validated. Keep it read-only at first.

### Permanent writable filesystem

No permanent filesystem is selected. A separate study must compare at least:
- ext4 (feature flags, extents, journal replay, checksum support and compatibility);
- UFS/FFS (BSD semantics, implementation/license/dependency closure);
- NTFS/exFAT and compatibility/redistribution constraints;
- other candidates such as btrfs/APFS/ReFS only when there is a concrete target requirement;
- a custom HIOS format only if existing formats fail explicit requirements.

Compare crash consistency, journaling, recovery, permissions/ACLs, xattrs, hard links, symlinks, case behavior, Unicode, sparse files, large-file limits, snapshots, checksums, encryption, quotas, boot support, repair tools, donor maturity, license and code size. Do not choose based on feature checklist alone.

### Donor shortlist

Current research leads only:
- FreeBSD NVMe source at immutable commit `94bcf1042404f95d0ac6571e3713f37170cd9724`; representative controller/PCI/qpair/namespace files have BSD-2-Clause notices. It is coupled to FreeBSD bus-DMA, device, interrupt, locking and timing frameworks, so porting requires HIOS adapters and a complete dependency audit.
- L4Re NVMe server package commit `4019a0a9333eb8de397176c3669ebee5468a6f2f`; its inspected package manifest declares MIT and it provides a native server/session design. Its `libblock-device`, `libio-vbus`, `drivers-frst` dependencies, DMA/IRQ path, reset lifecycle and exact license closure remain to be inspected.
- FreeBSD, Linux, NetBSD, OpenBSD and other filesystem implementations can be considered. Donor selection is per exact file/revision, not per OS name. No import is authorized by this plan.

Before importing any code, create `docs/components/<component>.md` with exact upstream revision/files, licenses/notices, dependencies, local patches, HIOS adapter, privileges, threat surface, tests, residual risk and update tracking. HIOS top-level distribution license and firmware redistribution rights also need resolution for each relevant component.

## 6. Security model and mandatory invariants

1. No kernel or Bootstrap filesystem parser. Complex on-disk parsing belongs in a small isolated user-level process.
2. A filesystem server gets only the block session and buffer capabilities it requires. It does not get controller BAR/IRQ/DMA programming privileges.
3. A block server never grants access by a path, PCI ID, LBA or namespace string. It checks the caller capability and session policy.
4. Device-untyped, IRQControl, IOPortControl, PCI-config and root-CNode authority stay out of ordinary filesystem and application CSpaces.
5. DMA-capable NVMe assignment remains blocked pending independently validated mapping, invalidation, interrupt containment, device quiesce/reset and fault recovery.
6. All parser input is bounded before dereference. Unknown mandatory features and inconsistent metadata fail closed.
7. File hashes/provenance are not scan verdicts. Scan verdicts are not execute grants. A failed or timed-out inspection is UNKNOWN, not ALLOW.
8. Mutating a file creates a new content version; policy decisions bind to that exact version and are rechecked after mutation.
9. Untrusted ingestion stages content in quarantine before parser/preview/execution services receive it.
10. A filesystem-server crash invalidates its volume/session generation. Stale file handles cannot be applied to a replacement server or mounted volume.
11. Reads/writes through shared memory use a specific capability and owner/sequence protocol; never trust writable metadata from a less-trusted client after validation without revalidation.
12. Log security-relevant mount/open/write/policy/verification outcomes with stable object IDs while avoiding secrets or unnecessary user data.

## 7. Required test matrix

| Area | Positive coverage | Negative / adversarial coverage |
|---|---|---|
| Block contract | geometry, read, completion ordering, per-session rights | LBA overflow, zero/huge lengths, wrong generation, stale completion, unauthorized write, queue exhaustion |
| Buffer ownership | valid bounded shared buffer, completion release | wrong rights, undersized/unaligned range, use-after-close, stale mapping, client mutation race |
| GPT | valid primary/backup header and partition table | bad CRC, truncated array, invalid count/entry size, overflow, overlap, out-of-range, hybrid ambiguity |
| FAT32 | empty volume, nested dirs, ordinary/long names, multi-cluster files | bad BPB, cluster loops, out-of-range chains, duplicate/cyclic entries, malformed LFN, inconsistent FAT copies, arithmetic overflow |
| ext2 candidate | valid superblock, inode/directory and data block traversal | unsupported feature bits, invalid group/inode/block counts, bad directory records, out-of-range block pointers |
| VFS | namespace lookup, open/read/close, rights denial | traversal, symlink loop (if enabled), mount escape, case collision, stale handle, generation swap |
| Trust/quarantine | object hash, provenance, bounded scan handoff | hash change after verdict, parser timeout/crash, unknown scan state, TOCTOU, attempted execution without explicit grant |
| Lifecycle | mount/unmount, server restart and remount | crash during read, stale request completion, cleanup failure, pinned handle preventing unsafe unmap |
| Resource limits | bounded queue, maximum file/path/component sizes | memory exhaustion, deep directory/chain recursion, oversized sparse metadata, request flood |
| Recovery | read-only fail-closed mount, deterministic replay of test fixture | inconsistent metadata, partial writes in future write mode, power-cut/torn-write simulation |

For each negative test, verify both the returned status and that no unexpected state/authority/memory mutation occurred. A log line alone is not a passing test.

## 8. Implementation sequence and acceptance gates

### Gate 0 — design and test substrate (current package)

- Review/accept ADR-0008 only after owner review.
- Keep ADR-0002/0003/0004 as explicit dependencies; do not freeze public ABI.
- Implement a deterministic host-only block backend with generated disk images.
- Define an internal prototype request/session model with limits and negative tests.
- Add no donor code yet.

Exit: host tests cover arithmetic, bounds, ownership, generation, and malformed block requests.

### Gate 1 — read-only GPT parser

- Parser is a host-testable pure module with no device access.
- Validate MBR/GPT, header/array CRCs, extents, overlaps and primary/backup consistency.
- Fuzz parser and run ASan/UBSan; preserve minimized regression corpora.
- No table repair/write path.

Exit: test matrix passes and an independent source review finds no unresolved high-severity issue in the parser.

### Gate 2 — read-only filesystem prototype

- Port FatFs R0.16 as the first read-only FAT32 volume service behind the internal block-session interface; retain ext2 only as an optional additional parser/comparison.
- Support only documented features; reject unknown/unsupported metadata.
- Add generated valid/corrupt fixtures and directory/file read tests.
- Add a minimal VFS façade for mount, root lookup, enumerate, open, read and close.

Exit: parser and VFS tests/fuzzing pass; corrupt metadata and resource exhaustion fail closed; no disk writes occur.

### Gate 3 — isolated user-level service integration

- Build filesystem server as a separate protection domain using the current capability/VSpace construction path only after its rollback and memory-isolation limitations are reviewed.
- Provide only a read-only block session and bounded buffer capabilities.
- Exercise client identity, per-session rights, queue limits, service generation, crash and restart.
- Keep the driver as an image-backed provider; still no physical NVMe.

Exit: QEMU tests verify CSpace/VSpace boundaries, no accidental write/admin rights, bounded IPC and stale-handle rejection. Existing VSpace rollback issues are closed for this path.

### Gate 4 — device and physical storage qualification

Prerequisites:
- exact Target 001 ACPI DMAR and PCI topology captured read-only;
- seL4 IOMMU/interrupt-remapping gap resolved or explicit owner-approved trusted-driver exception;
- default-deny DMA, invalidation completion and buffer-reuse ordering demonstrated;
- interrupt source containment / no MSI/MSI-X spoofing or unsafe route;
- controller reset/quiesce and outstanding-request cancellation/recovery implemented;
- a proven recovery path and a separately approved physical test plan.

First experiment only:
- identify controller/namespace metadata read-only;
- no filesystem mount of the owner's existing root/home volumes;
- no user-data reads;
- no write, format, sanitize, firmware or namespace commands.

Exit: independent review and explicit owner authorization for exact target operation.

### Gate 5 — writable storage

Only after read-only service/driver gates:
- select writable filesystem and journal/recovery semantics;
- specify cache, flush, ordering, atomic rename and crash-consistency contract;
- test power-loss/torn-write images and recovery before physical writes;
- test on disposable block image/device only;
- implement format/repair as separate high-authority capabilities, not ordinary write access.

Exit: verified recovery invariants, rollback, corruption containment and documented residual risk.

## 9. Explicit non-goals for this tranche

- No NVMe driver code import.
- No raw NVMe commands or physical namespace access.
- No mounting or inspecting the owner's existing Kali partitions.
- No partition creation/deletion/resizing or repair.
- No filesystem writes, formatting, TRIM/discard, sanitize or firmware update.
- No UEFI/EFI/NVRAM, firmware, Secure Boot or boot-order changes.
- No stable HIOS public filesystem, block IPC or syscall ABI.
- No HPM package-manager implementation.
- No claim of filesystem security before parser audit, fuzzing and fault containment.

## 10. Decisions still required from the owner

- Accept or revise ADR-0008 proposed layering.
- Implement and validate the already selected FatFs R0.16 / FAT32 read-only proof target; evaluate ext2 only as a separate optional implementation.
- Later, decide permanent writable root filesystem only after feature, recovery, security and licensing comparison.
- Accept the scope and trust boundary for block-service and VFS internal protocols only after ADR-0002/0003/0004 work is complete.

No decision above is silently treated as accepted.
