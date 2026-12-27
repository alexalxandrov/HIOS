# ADR-0012: Writable filesystem and primary-volume layout

- **Status:** **ACCEPTED — OWNER DECISION (2026-12-27); IMPLEMENTATION IN PROGRESS**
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

The default implementation direction is an independent HIOS implementation of the ext4 on-disk format and a constrained feature profile. External code may be considered only through the case-by-case donor process above. FS-05 now includes a read-only ext4 metadata/VFS backend, a JBD2 v2 superblock parser that verifies CRC32C for checksum-v2/v3, ext4 journal-reference extraction, and an inspection-only internal journal inode reader. The reader validates inode allocation/type/links/size/i_blocks and the complete logical extent map (bounded to 32,768 blocks), requires every data/index block to be allocated and rejects aliases to primary/backup filesystem metadata. It reads the first JBD2 superblock and binds JBD2 s_uuid to ext4 filesystem s_uuid; transaction scanning/replay remain unimplemented. Journaled ext4 volumes remain rejected by the active mount path.

## Consequences

Positive:
- one general-purpose HIOS volume avoids a multi-volume system-state/user-data layout in the first release;
- ext4 preserves compatibility with established offline tooling and external Linux systems;
- a feature allow-list keeps the accepted implementation smaller than a full Linux ext4 port;
- exact donor review avoids treating public source or a format specification as automatic code-reuse permission.

Costs and risks:
- ext4/JBD2 correctness, transaction scanning/replay, metadata checksums, extents, directories, allocation, formatting and recovery remain substantial implementation work;
- ext4 is not yet mounted or writable by HIOS;
- a single filesystem volume increases the impact of its failure and makes recovery/backup important;
- the EFI System Partition remains separate and must never be modified without explicit authorization;
- GPL-2.0 donor components may be rejected after exact review.

## Safety boundaries

All development and crash tests use synthetic, disposable file-backed images or disposable QEMU images. Do not access the owner's active Kali NVMe as a development target. Do not write, format, repair, benchmark or repartition physical media. No physical NVMe controller, PCI, MMIO, IRQ, DMA or IOMMU authority is authorized by this ADR. Target 001 remains blocked on the existing seL4 DMA/IOMMU and MSI/MSI-X interrupt-remapping qualification gates.

## Reversal

A later owner-approved ADR may change the selected ext4 feature profile, donor component, or volume layout if implementation evidence makes the current choice unsafe or infeasible. The ext4 on-disk data must not be relied upon as a production store until the formatter, checker, migration/export and recovery path are accepted.
