# ADR-0012: Writable filesystem and primary-volume layout

- **Status:** **ACCEPTED — OWNER DECISION (2026-12-27); FS-05 IMPLEMENTATION COMPLETE FOR THE BOUNDED HIOS PROFILE (2026-12-29)**
- **Date:** 2026-12-27
- **Decision owner:** HIOS project owner
- **Related:** ADR-0008 (PROPOSED), ADR-0002/0003/0004/0006 (PROPOSED), FS-03 Block Service prototype
- **Research input:** [HIOS writable filesystem format comparison](../research/HIOS-WRITABLE-FILESYSTEM-FORMAT-COMPARISON-20261227.md)
- **Implementation record:** [HIOS ext4 profile probe](../components/hios-ext4-profile-probe.md)

## Context

At the time of the owner's decision on 2026-12-27, HIOS had read-only FatFs R0.16/FAT32 and ext2 paths, an isolated read-only VFS service, and an image-backed Block Service prototype with volume-scoped WRITE/FLUSH. Block Service WRITE/FLUSH tests alone did not establish filesystem crash consistency.

The project owner supplied the format and volume-layout decisions on 2026-12-27. This ADR records those decisions and supersedes the earlier FS-04 role-separated proposal. The subsequent FS-05 implementation and its bounded acceptance evidence are recorded below and in [the FS-05 profile](../research/HIOS-EXT4-WRITABLE-PROFILE-20261228.md).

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

## Implementation status — FS-05 bounded profile (2026-12-29)

**FS-05 is COMPLETE for the documented bounded HIOS ext4/JBD2 profile.** This is a phase-gate acceptance, not a claim of full ext4/POSIX compatibility or production readiness.

HIOS independently implements the selected ext4 on-disk profile and JBD2 path. No Linux ext4/JBD2 or e2fsprogs implementation source was imported. The supported masks remain compat HAS_JOURNAL (0x0004), incompat FILETYPE|EXTENTS (0x0042), and ro-compat SPARSE_SUPER (0x0001); unknown or unsupported features fail closed.

The bounded implementation now includes:
- a 1KiB-block formatter and multi-group allocator, with a 1,024-block (1MiB) internal JBD2 v2 journal;
- root-level regular-file create, COW overwrite, append, shrink/zero truncate, unlink and rename; root-child directory creation and empty-directory removal;
- one contiguous initialized extent per regular file, capped at four 1KiB blocks (4KiB); nested directory trees, multiple extents, sparse files, links, ownership/permission updates and concurrent writers remain unsupported;
- ordered data writes, JBD2 commit/checkpoint, explicit Block Service FLUSH barriers and fail-closed recovery;
- runtime VFS recovery-before-mount using a private 4KiB/3,960-byte/192-entry recovery store and a dedicated recovery Block Service capability;
- offline `hios-ext4-offline check IMAGE` and `hios-ext4-offline recover IMAGE` commands, restricted to regular-file images.

The theoretical source geometry ceiling is 4,096 groups × 8,192 blocks (approximately 32GiB with 32-bit block addressing). Hosted tests exercise the formatter at 65 groups using sparse/counting callbacks; they do not constitute a full 545MiB or 32GiB stress format/check.

### Exact-head validation

The implementation is on branch `feature/fs01-isolated-vfs-20261227`, exact tested HEAD `6c4db702987cb43c569cd57926981867ebf7db75`, in [draft PR #120](https://github.com/alexalxandrov/HIOS/pull/120).

- Storage Host Core [run #52501019840](https://github.com/alexalxandrov/HIOS/actions/runs/52501019840): **PASS**; ASan/UBSan passed and CMake/CTest **19/19** passed, including ext4 format/write, offline check/recover and VFS recovery-store targets. Independent `e2fsck -fn` 1.47.2 checks passed for the exported disposable images without repair.
- QEMU [run #52501019906](https://github.com/alexalxandrov/HIOS/actions/runs/52501019906): **PASS** on the exact branch HEAD.
- UEFI/GRUB2/OVMF [run #52501019831](https://github.com/alexalxandrov/HIOS/actions/runs/52501019831): **PASS** on the exact branch HEAD.
- Resource Accounting [run #52501019837](https://github.com/alexalxandrov/HIOS/actions/runs/52501019837) and Python [run #52501019836](https://github.com/alexalxandrov/HIOS/actions/runs/52501019836): **PASS**.
- Hosted refinement [run #52501019881](https://github.com/alexalxandrov/HIOS/actions/runs/52501019881): workflow/lint **PASS**; X64 proof checkpoint **SKIPPED**, so no formal-verification claim is made.

The latest branch HEAD is still a draft PR and is not merged into `main`. Public VFS RPC remains read-only; exposing backend mutation operations with per-handle rights, session confinement and quotas belongs to FS-06.

## Consequences

Positive:
- one general-purpose HIOS volume avoids a multi-volume system-state/user-data layout in the first release;
- ext4 preserves compatibility with established offline tooling and external Linux systems;
- a feature allow-list keeps the accepted implementation smaller than a full Linux ext4 port;
- exact donor review avoids treating public source or a format specification as automatic code-reuse permission.

Costs and risks:
- the accepted backend is intentionally bounded: root-level namespace mutation, one contiguous extent and a 4KiB per-file limit; it is not full ext4/POSIX support or a target-scale general-purpose data-volume qualification;
- public VFS RPC remains read-only; client-visible mutation, per-handle rights, namespace/session confinement and quotas remain FS-06 work;
- the 32GiB geometry is a source-level ceiling; the largest geometry fixture exercises the 65-group formatter path using sparse/counting callbacks, not a full 32GiB stress test;
- durability and recovery are validated against deterministic disposable-image fault models, not physical power cuts or storage-controller caches;
- a single filesystem volume increases the impact of its failure and makes recovery/backup important;
- the EFI System Partition remains separate and must never be modified without explicit authorization;
- GPL-2.0 donor components may be rejected after exact review.

## Safety boundaries

All development and crash tests use synthetic, disposable file-backed images or disposable QEMU images. Do not access the owner's active Kali NVMe as a development target. Do not write, format, repair, benchmark or repartition physical media. No physical NVMe controller, PCI, MMIO, IRQ, DMA or IOMMU authority is authorized by this ADR. Target 001 remains blocked on the existing seL4 DMA/IOMMU and MSI/MSI-X interrupt-remapping qualification gates.

## Reversal

A later owner-approved ADR may change the selected ext4 feature profile, donor component, or volume layout if implementation evidence makes the current choice unsafe or infeasible. The bounded FS-05 gate is accepted for engineering development and disposable images only. Do not treat it as production storage until broader namespace/file-size support, adversarial fuzzing, performance qualification, install/recovery integration and physical-storage qualification receive their own evidence and approvals.
