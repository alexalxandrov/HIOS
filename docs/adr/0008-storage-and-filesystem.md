# ADR-0008: Storage, block-device, VFS and filesystem architecture

- Status: **PROPOSED**
- Date: 2026-12-24
- Decision owner: HIOS project owner
- Related: ADR-0002 (native ABI and IPC), ADR-0003 (driver model), ADR-0004 (DMA/IOMMU), ADR-0007 (VSpace/ASID isolation), ADR-0006 (application/runtime and packages), ADR-0012 (ACCEPTED owner decision; ext4 primary volume)


## Owner direction recorded 2026-12-24 — initial filesystem and desktop reference

This owner-directed selection supersedes provisional APFS-inspired/HIOFS format proposals, the earlier ext2-first proposal, and mixed-era desktop-reference statements elsewhere in this draft. Historical passages below are retained for traceability and must not be interpreted as current selections.

- **First ready-made filesystem integration: ChaN FatFs R0.16 configured for FAT32, read-only.** This is the first image-backed filesystem integration and VFS mount experiment, not a commitment to FAT32 as the permanent writable root format. The permanent filesystem decision remains open; ext2 may be retained as an additional read-only prototype/comparison.
- **Sole desktop visual reference: macOS Tahoe 26 with Liquid Glass.** HIOS uses original implementation, assets and identity. **Appearance is dark-only**: no light theme, automatic light/dark switching or appearance toggle.
- ext4 remains a later evaluation candidate for writable volumes after block/VFS contracts, DMA/IRQ isolation, crash consistency, recovery and donor licensing are qualified. exFAT is a possible future interchange filesystem, not root.
- This selection fixes the initial direction only. ADR-0008 remains PROPOSED; no donor import, physical NVMe operation, writable mount, firmware or partition operation is authorized.

## FS-04/FS-05 follow-on — owner decision and ext4 implementation

The FS-04 comparison is recorded in [the candidate matrix](../research/HIOS-WRITABLE-FILESYSTEM-FORMAT-COMPARISON-20261227.md). On 2026-12-27 the project owner accepted [ADR-0012](0012-writable-filesystem-format.md): one primary HIOS ext4 volume for system/state/apps/user data, a separate FAT32 EFI boot partition retained read-only by HIOS, no littlefs pilot, and case-by-case donor licensing. Ext4 is the only selected writable format for the first release. Its feature profile, journal/recovery semantics, formatter, checker and writable mount are still unimplemented and must pass FS-05/FS-07 gates. ADR-0008 itself remains PROPOSED; acceptance of ADR-0012 does not approve a physical NVMe driver or freeze the public storage ABI.

## Context

HIOS needs persistent storage for system state, applications, user data, package transactions, audit records and quarantined input. The target platform (HP EliteBook x360 1030 G4) reports a SK hynix BC511 NVMe controller at PCI 6f:00.0 (1c5c:1339), with a 476.9 GB device currently used by the owner's Kali installation. This is Linux-observed inventory, not HIOS driver support or permission to access the owner's data.

The repository currently has no block-device, NVMe, partition, VFS or filesystem implementation. The roadmap lists block-device IPC/NVMe ownership and a first read-only filesystem as future Phase 3 work. ADR-0002, ADR-0003 and ADR-0004 remain PROPOSED; therefore no public file ABI, driver ABI, DMA policy implementation or storage ownership contract is yet frozen.

The selected seL4 17.0.0 baseline does not provide a qualified Target 001 VT-d path: x86 IOMMU translation is outside the verified X64 configuration, the release does not implement VT-d interrupt remapping for MSI/MSI-X, and its release caveats list only Intel Q35 Express and Intel 5500 as tested VT-d chipsets. Target 001's Linux IOMMU observations do not qualify the same hardware under HIOS/seL4. This is a hard gate for assigning the NVMe controller to an untrusted driver.

## Requirements

1. Keep storage controllers, block protocol, partition parsing, filesystem parsing, VFS namespace policy and content inspection as separate components with explicit interfaces.
2. Run the NVMe controller driver and filesystem implementations outside the kernel, in separate protection domains where practical.
3. Make device, namespace, partition, directory, file and buffer authority explicit. A path, filename, PCI address, LBA, CSpace slot number or service name is not authority.
4. Enforce least privilege and per-session rights (read, write, enumerate, mount, format, discard, administrative control); default to read-only for first bring-up.
5. Validate every length, count, offset, LBA, sector size, multiplication, alignment, generation and state transition before side effects.
6. Bound queues, request sizes, shared-memory windows, concurrent requests, cache memory, parser memory, recursion and CPU work.
7. Treat disk metadata and file contents as hostile. Partition, filesystem, archive and document parsers must be isolated and fuzzed.
8. Separate object identity/provenance from names and locations. A content hash or signature is not an execution grant.
9. Define flush, completion, cancellation, timeout, reset, crash and recovery semantics. A timeout is not cancellation; a completed write is not necessarily durable until the defined flush contract succeeds.
10. Preserve donor provenance and exact license obligations for every copied or adapted driver/filesystem component.
11. Keep the implementation testable against deterministic host-side block images before any physical storage access.
12. Do not change the owner's NVMe contents, partition table, EFI system partition, boot entries or firmware as part of this proposal.

## Proposed component boundaries

The following is a candidate decomposition, not an accepted public ABI:

- **PCI/device manager:** discovers devices and owns assignment policy. It retains broad PCI/device authority; ordinary filesystems and applications do not receive PCI or device capabilities.
- **NVMe driver domain:** controls one explicitly assigned controller. It receives only the exact BAR, interrupt and DMA resources needed after the platform's DMA and interrupt-isolation gate is passed. It does not own filesystem policy or expose arbitrary controller registers to clients.
- **Block service / namespace broker:** exports bounded logical block devices or NVMe namespaces through HIOS-native sessions. It maps a caller's session rights to bounded read/write/flush operations and tracks outstanding requests, request generations and buffer capabilities.
- **Partition service/parser:** parses a byte- or sector-addressed block device read-only at first. It exposes bounded partition objects only after validating the complete partition map. It cannot write partition tables during initial bring-up.
- **Filesystem server:** owns one mounted filesystem instance and parses on-disk metadata. It does not receive NVMe BAR, PCI config, bus-master, IRQControl or IOMMU programming authority.
- **VFS / namespace service:** resolves mount points, path components, per-session namespaces and file/directory handles. It mediates access; it does not parse filesystem-specific on-disk structures.
- **File trust/quarantine service:** gives untrusted objects stable identities and provenance records, controls parser handoff and keeps scan verdicts separate from execute permission.
- **Applications and package manager:** receive file/directory capabilities or narrowly scoped handles. They do not receive the root CNode, Untyped, raw controller access or filesystem-server administration by default.

A data path should be conceptually:

`Application -> VFS session -> filesystem server -> block session -> NVMe driver -> controller`

The reverse path returns bounded data or completion status. Discovery (names/paths) remains separate from authority (capabilities/session grants).

## Proposed storage model

- A physical controller, namespace, partition, filesystem volume, directory, file and open handle are distinct objects with distinct lifetimes.
- A storage capability/session identifies the object and rights, is bound to an owner and generation, and becomes invalid when the service or object generation changes.
- Filesystem paths are namespace-relative lookup strings. Successful lookup does not automatically grant broad rights; opening a path creates or returns a policy-authorized handle.
- File handles must be unforgeable capabilities or opaque session-scoped identifiers validated against server-owned state. Never trust caller-provided pointers or CSpace slot numbers.
- Shared buffers, when used, are explicitly transferred or mapped capabilities with direction, bounds, lifetime, ownership and sequence/generation. A raw physical address is never passed in IPC.
- The first end-to-end implementation should use a read-only block backend and a read-only filesystem server. Writes, journal replay, discard, formatting and partition mutation are separate later gates.
- An integrity identity (for example SHA-256) identifies bytes at a particular version. Mutation creates a new version/identity. Names, paths and metadata labels are mutable aliases, not stable identities.

## Historical filesystem-format proposal (superseded by the owner decision)

The earlier proposal below considered a HIOS-native filesystem inspired by APFS semantics and Btrfs as a research/donor reference. It is retained as historical context only; it does not replace the selected first ready-made integration (FatFs R0.16, FAT32 read-only) or decide the permanent HIOS volume format.

Rationale:
- APFS is the closest conceptual match to the desired Apple-like storage experience: copy-on-write metadata, snapshots, cloning, space sharing, encryption, and atomic safe-save primitives. Apple describes these properties in its Platform Security documentation: https://support.apple.com/en-asia/guide/security/seca6147599e/web
- APFS is proprietary. Its format, cryptographic choices, recovery model and full compatibility surface are not appropriate to clone blindly; no claim of APFS compatibility is intended.
- Btrfs is a publicly developed, open-source comparison point for copy-on-write, snapshots, subvolumes, checksums and compression. It is a donor/research candidate only; exact revision, code dependencies, licensing notices, security history, feature subset and recovery behavior require file-level review before import.
- A custom HIOSFS can match the intended semantics more directly, but building a robust writable filesystem and crash recovery is a large TCB and long-term maintenance commitment. Do not start that implementation until requirements, block/VFS interfaces, DMA gates and image-backed tests are stable.

**Initial ready-made integration is FatFs R0.16 configured for read-only FAT32**, exercised only with host fixtures and disposable images. This is not a permanent writable root-format decision; no writable format or physical-disk operation is authorized.

### Candidate decision summary

| Role | Recommendation | Status |
|---|---|---|
| UEFI removable/test image | FatFs R0.16, FAT32 read-only | Selected first ready-made integration |
| Long-term Apple-like semantics | HIOSFS, APFS-inspired, evaluate Btrfs as reference | PROPOSED; no format frozen |
| Direct APFS compatibility | Not a target; proprietary format, no Apple code | Rejected for current scope |
| ext2 | Read-only comparison candidate | Secondary candidate |
| Writable system volume | Deferred pending crash-consistency and recovery design | Not selected |

## Proposed initial implementation strategy

1. Build a host-testable block-device contract and deterministic memory/file-backed test provider. Keep the interface internal and versioned only for the prototype.
2. Implement a bounded, read-only GPT parser with protective-MBR handling, header and partition-array CRC validation, overflow-safe range arithmetic, duplicate/overlap checks and explicit handling of unsupported layouts.
3. Port FatFs R0.16 as the first read-only FAT32 filesystem service against disposable image fixtures. Keep ext2 as an optional additional read-only parser/comparison; do not treat it as the selected first integration. No writable filesystem is selected.
4. Implement a minimal VFS mount/name-lookup/open/read/close contract and bind handles to per-client authority and generations.
5. Run parser fuzzing, corruption tests, host sanitizers and QEMU with disposable image files.
6. Only after the device DMA/interrupt gate is independently demonstrated, define a read-only Target 001 NVMe identification and block-read experiment. Do not access user data or issue write/format/sanitize/firmware commands against the installed BC511.
7. Select a writable root filesystem only after requirements for crash consistency, journaling, permissions, extended attributes, hard links, symlinks, case handling, quotas, snapshots, encryption, recovery and licensing are documented.

## Options considered

- **FatFs R0.16 / FAT32 read-only first:** selected for the initial ready-made integration because it is portable and broadly interoperable. Limitations include no journaling, constrained metadata/permission semantics and no conclusion that FAT32 is suitable as the permanent writable HIOS root.
- **ext2 read-only:** offers Unix-like inode and directory semantics without journal replay, but still has nontrivial metadata and corruption handling. It is an optional additional parser/comparison, not the selected first integration.
- **ext4, UFS/FFS, NTFS, exFAT, APFS, ReFS and other formats:** possible future research/donor candidates. Complexity, feature subsets, journal/recovery semantics, encryption, licensing and dependency closure must be compared against explicit HIOS requirements before selection.
- **Custom HIOS filesystem:** maximum control over semantics but creates a large, long-lived format and recovery burden; not justified before real requirements and proven block/VFS layers exist.
- **Monolithic kernel filesystem:** rejected for the initial architecture because parsing untrusted on-disk metadata in the kernel would expand the TCB and violate the component-isolation direction.
- **Driver-owned filesystem/path APIs:** rejected as a boundary because a device driver should export block operations, not own names, mount policy or file permission semantics.

## Security consequences

Positive consequences:
- Separating controller, block, partition, filesystem and VFS layers limits the authority of each service.
- A read-only initial path avoids write-ordering, journal and recovery risks while the block contract is being validated.
- Host-side image fixtures allow aggressive fuzzing without touching physical media.
- Object handles and generation binding reduce confused-deputy and stale-handle risks.

Risks and required controls:
- The block service and NVMe driver are high-impact components; malicious or malformed requests can cause DMA, memory corruption or controller state corruption.
- seL4 17.0.0's Target 001 DMA/interrupt support remains unqualified. Do not enable bus mastering or delegate the NVMe controller to an untrusted driver before a complete DMA, IOMMU invalidation, interrupt containment, reset and recovery design is proven.
- Filesystem and partition parsers process attacker-controlled metadata. They require bounds checks, fuzzing, memory/CPU limits, fault containment and fail-closed mount behaviour.
- Shared-memory buffers can introduce lifetime, TOCTOU, cache-coherency and stale-generation defects; use explicit ownership/sequence rules and bounded mappings.
- VFS path resolution can introduce traversal, symlink, mount-crossing and TOCTOU errors. Define path normalization, lookup semantics and capability checks before implementing.
- A read-only mount is not equivalent to safe parsing. It prevents writes through that mount, but malicious metadata can still exploit a parser.
- Hashes and signatures identify content and provenance relative to keys; they do not prove safety or authorize execution.

## Licensing consequences

No filesystem or driver donor is selected or imported by this ADR. Existing research identifies FreeBSD's NVMe driver as a promising BSD-2-Clause candidate for controller mechanics, but its FreeBSD kernel dependencies need replacement and the complete file/dependency closure must be audited. The L4Re NVMe server is another service-architecture candidate with an inspected package manifest declaring MIT; its dependencies and DMA/IRQ lifecycle still require review. These are research leads, not import approvals.

Any FAT, ext, UFS, NTFS, exFAT or other implementation must be checked at exact upstream revision and file level. Preserve copyright/SPDX notices, verify dependency/license compatibility, review security history and write a `docs/components/<name>.md` record before code import. HIOS's repository licensing and redistribution policy must be resolved for every donor component and firmware blob.

## Dependencies and decision gates

- ADR-0002 must define the native internal IPC, object/capability transfer, cancellation, timeout, request limits and generation model before a stable block/VFS ABI is exposed.
- ADR-0003 must define device ownership, driver lifecycle, BAR/IRQ/DMA grants and reset/quiesce semantics before a real NVMe driver is assigned.
- ADR-0004 must resolve the seL4 17.0.0 VT-d/MSI-X interrupt-remapping limitations or explicitly keep the NVMe device outside HIOS driver ownership.
- ADR-0007 isolation/ASID status and current VSpace rollback issues must be checked before filesystem, block or parser services are treated as isolated production domains.
- ADR-0006 package transactions must consume VFS/object capabilities; this ADR does not define a package CLI or package ABI.

## Reversal and migration

Keep the first filesystem behind a filesystem-server interface and the block transport behind a block-session interface. A later format or driver can replace either implementation without changing application file handles or granting applications device authority. If the chosen first filesystem is inadequate, remove the read-only mount and replace it; do not make its on-disk format a permanent system ABI.

## Acceptance gate

The owner may accept or supersede this ADR only after reviewing the implementation plan, the block/VFS interfaces, Target 001 DMA residual risk, filesystem donor/license report, parser test matrix and recovery requirements. This ADR remains **PROPOSED** and authorizes no code import, physical NVMe access, bus mastering, partition operation, write, format or firmware operation.
