# ADR-0012: Writable filesystem and primary-volume layout

- **Status:** **ACCEPTED — OWNER DECISION (2026-12-27); FS-05 IMPLEMENTATION IN PROGRESS (2026-12-28)**
- **Date:** 2026-12-27
- **Decision owner:** HIOS project owner
- **Related:** ADR-0008 (PROPOSED), ADR-0002/0003/0004/0006 (PROPOSED), FS-03 Block Service prototype
- **Research input:** [HIOS writable filesystem format comparison](../research/HIOS-WRITABLE-FILESYSTEM-FORMAT-COMPARISON-20261227.md)
- **Implementation record:** [HIOS ext4 profile probe](../components/hios-ext4-profile-probe.md)

## Context

HIOS has read-only FatFs R0.16/FAT32 and ext2 paths, an isolated read-only VFS service, and an internal Block Service engineering prototype with volume-scoped WRITE/FLUSH. There is no writable filesystem, ext4 journal engine, formatter, offline checker, writable mount, or filesystem crash-recovery implementation. Block Service WRITE/FLUSH tests do not establish filesystem crash consistency.

The project owner supplied explicit decisions on 2026-12-27. This ADR records those decisions and supersedes the FS-04 role-separated proposal.

## Decision

1. **One primary HIOS filesystem volume.** Use one ext4 filesystem volume for the HIOS root/system files, installed applications, service state, package data, and user data in the first writable release. Do not introduce separate littlefs state, system-data, and user-data volumes in this release.
2. **Boot partition exception.** Retain the separate EFI System Partition as FAT32 and keep the existing FAT32 boot/removable-media path read-only in HIOS. The EFI partition is a firmware boot-protocol partition, not a second general-purpose HIOS data volume. This does not authorize writing to EFI or changing firmware/boot entries.
3. **littlefs: REJECTED.** Do not implement or pilot littlefs for HIOS filesystem state in this architecture.
4. **Primary writable format: ext4.** Select ext4 as the sole writable filesystem format for the first HIOS release. HIOS must define and implement a strict, explicit ext4 feature subset; unsupported features must fail closed. Do not silently fall back to ext2/FAT32 for writable operations.
5. **GPL and donor code: case by case.** This decision does not blanket-approve or blanket-ban GPL-2.0 components. Each proposed donor component requires exact repository and revision, file-level SPDX/copyright and notice review, dependency closure, redistribution obligations, security history, maintenance assessment, and an explicit HIOS trust/ABI boundary. A GPL-2.0 component may be proposed for separately packaged use only after that review and an explicit owner decision for the component. The Linux kernel ext4/JBD2 implementation is not imported by this ADR.

## Required ext4 implementation properties

Before a writable mount is allowed, the FS-05 implementation must define and test:
- a fixed format profile and supported incompat/ro-compat/compat feature masks;
- 64-bit file offsets and explicit maximum volume/addressing limits;
- inode, extent, block-group and directory-entry validation with checked arithmetic and bounded workspaces;
- a single consistent journal/transaction model, including commit records, replay ordering, idempotence and recovery failure behavior;
- write ordering and the exact Block Service FLUSH barriers needed before acknowledging durable sync;
- metadata/data checksum policy and validation order;
- formatter, offline checker, clean unmount and recovery-tool interfaces;
- exact file-level provenance and license records for any donor source.

No writable mount may be exposed before journal/recovery, flush ordering and fault-injection gates pass. A successful block write or FLUSH operation is not a substitute for filesystem transaction correctness.

## Implementation direction

The default implementation direction is an independent HIOS implementation of the ext4 on-disk format and a constrained feature profile. External code may be considered only through the case-by-case donor process above. The bounded FS-05 writable backend prototype is implemented and host-validated on disposable images; see [HIOS bounded writable ext4 profile](../research/HIOS-EXT4-WRITABLE-PROFILE-20261228.md). It is not yet a viable first-release primary volume and does not close FS-05.

The implementation includes the bounded J0 internal-journal extent map, JBD2 v2 ring scanner and checksum-verified DATA/REVOKE manifest, sealed VFS recovery-store capture/replay, a single-descriptor transaction writer, bitmap/inode allocation and reclamation, root-level regular-file create/unlink, durable sync, clean unmount, and a formatter/check API. The supported ext4 masks are compat HAS_JOURNAL (0x0004), incompat FILETYPE|EXTENTS (0x0042), and ro-compat SPARSE_SUPER (0x0001); unsupported bits fail closed.

The writable mutators are currently limited to one block group, 1KiB blocks, 128-byte inodes, a 1,024-block internal journal, and one initialized extent with at most one block of file data. The formatter supports up to 64 groups with sparse-super copies, but those larger images are validated read-only only. Public VFS RPC remains read-only; create/unlink/write rights and session isolation belong to FS-06. The latest exact-head Storage Host Core run #52371178250 passed ASan/UBSan, CMake/CTest 17/17, 7 FLUSH-boundary and 19 write-boundary crash matrices, and independent e2fsck 1.47.2 checks over four disposable images. These results establish only the bounded backend prototype.

## Consequences

Positive:
- one general-purpose HIOS volume avoids a multi-volume system-state/user-data layout in the first release;
- ext4 preserves compatibility with established offline tooling and external Linux systems;
- a feature allow-list keeps the accepted implementation smaller than a full Linux ext4 port;
- exact donor review avoids treating public source or a format specification as automatic code-reuse permission.

Costs and risks:
- the current writable backend is a constrained one-group correctness prototype, not a full ext4 implementation or target-scale general-purpose data volume; FS-05 therefore remains open;
- multi-group formatting is implemented, but multi-group mutation is still rejected; create/unlink are limited to root-level regular files with one extent and at most one 1KiB data block;
- the runtime VFS TCB still uses a read-only fixture path and does not retain/replay a committed recovery snapshot; runtime volume recovery remains an FS-05 gap, while application-facing writable RPC, session rights, namespace confinement and quotas remain FS-06 work;
- a single filesystem volume increases the impact of its failure and makes recovery/backup important;
- the EFI System Partition remains separate and must never be modified without explicit authorization;
- GPL-2.0 donor components may be rejected after exact review.

## Safety boundaries

All development and crash tests use synthetic, disposable file-backed images or disposable QEMU images. Do not access the owner's active Kali NVMe as a development target. Do not write, format, repair, benchmark or repartition physical media. No physical NVMe controller, PCI, MMIO, IRQ, DMA or IOMMU authority is authorized by this ADR. Target 001 remains blocked on the existing seL4 DMA/IOMMU and MSI/MSI-X interrupt-remapping qualification gates.

## Reversal

A later owner-approved ADR may change the selected ext4 feature profile, donor component, or volume layout if implementation evidence makes the current choice unsafe or infeasible. The ext4 on-disk data must not be relied upon as a production store until the formatter, checker, migration/export and recovery path are accepted.
