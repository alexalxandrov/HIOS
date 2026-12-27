# ADR-0012: Writable filesystem format and volume-role strategy

- **Status:** **PROPOSED — NOT ACCEPTED**
- **Date:** 2026-12-27
- **Decision owner:** HIOS project owner
- **Related:** ADR-0008 (PROPOSED), ADR-0002/0003/0004/0006 (PROPOSED), FS-03 Block Service prototype
- **Research:** [HIOS writable filesystem format comparison](../research/HIOS-WRITABLE-FILESYSTEM-FORMAT-COMPARISON-20261227.md)

## Context

HIOS has a read-only FatFs R0.16/FAT32 integration, an optional read-only ext2 parser, an isolated VFS service and an isolated Block Service engineering prototype. There is no writable filesystem, metadata transaction layer, formatter, offline checker or filesystem crash-recovery implementation. Successful Block Service WRITE/FLUSH policy tests are not filesystem crash-consistency evidence.

The product needs storage for boot, system state, applications, user data, package transactions, recovery and removable-media exchange. These roles do not necessarily need one format. ADR-0008 explicitly leaves the permanent writable root format undecided.

## Decision proposal

**Do not select one permanent writable root format yet. Adopt a role-separated evaluation strategy and run a common disposable-image bake-off before accepting the primary root format.**

Proposed roles:
1. **Boot/EFI and removable interchange:** retain FAT32 with the current FatFs R0.16 read-only configuration. No writable EFI or owner-media operation is authorized.
2. **Small service-state/recovery data:** evaluate littlefs as a candidate for a small dedicated state volume only. Its BSD-3-Clause license, bounded-memory model and COW metadata are attractive, but its embedded-system scope and 32-bit block pointers make it an unproven general desktop root.
3. **Primary general-purpose writable root/user data:** keep open between an HIOS-owned copy-on-write format and an ext4-compatible, explicitly allow-listed feature subset. Compare both using the same block-image workload and crash-injection matrix.
4. **Btrfs:** retain as research/reference. Do not import or begin a Btrfs port for the first writable release unless a concrete snapshot/checksum requirement justifies the implementation/dependency and GPL-2.0 review cost.

Proposed evaluation order:
- define the HIOS semantic requirements matrix (metadata model, permissions, names, links, atomic replace, package rollback, snapshots, encryption and migration);
- prototype the smallest useful ext4 feature subset against disposable images and existing external tools, while resolving whether HIOS would independently implement the format or import GPL-licensed source;
- prepare a versioned HIOS-native CoW design specification with checkpoints, checksums, allocator, commit protocol, recovery and offline tools, but do not implement the on-disk format yet;
- decide only after both are measured against the same fault/workload tests and the owner reviews the result.

## Options considered

### A — FAT32/FatFs as permanent writable root

**Not recommended.** FAT32 is broadly interoperable, but has no journal/COW transaction model, limited Unix metadata semantics and a 2^32−1-byte per-file ceiling. FatFs `f_sync` reduces the window of lost writes but does not provide atomic multi-operation transactions. Keep FAT32 for boot/removable use.

### B — littlefs as permanent desktop root

**Not recommended as the single general-purpose root; recommended for a bounded small-state pilot.** littlefs has static bounded RAM, a power-loss-oriented COW metadata design and BSD-3-Clause licensing. Its 32-bit block pointers impose a block-count ceiling below 2^32: approximately 2 TiB at 512-byte blocks or 16 TiB at 4096-byte blocks. Its embedded API does not provide the complete desktop metadata, link, snapshot and administration feature set that HIOS may require.

### C — ext4 feature subset for primary writable volume

**Leading interoperability comparator; not selected.** ext4 brings a mature format/tooling ecosystem, extents, large-volume support, metadata checksums and JBD2 journaling. Recovery semantics must be precise: default `data=ordered` journals metadata and orders associated data writes before metadata commit but does not journal all file data; `data=writeback` is weaker. Linux documentation marks `data=journal` deprecated with removal scheduled for January 2028, so it is not a sound long-lived HIOS design basis. Importing Linux ext4 source creates GPL-2.0 and dependency obligations; exact files need review. An independent HIOS implementation of a subset avoids copying GPL source but not format complexity.

### D — Btrfs donor

**Not recommended for first writable release.** Btrfs offers COW, snapshots/subvolumes, checksums, compression, reflinks, scrub and quotas. It is a large Linux filesystem subsystem with substantial transaction/tree/allocator/repair complexity; the Linux implementation is GPL-2.0. Treat it as a reference, not a drop-in donor.

### E — HIOS-native copy-on-write format

**Long-term candidate; not authorized for implementation yet.** It could fit HIOS capabilities, package rollback and atomic replace without donor legacy features, but HIOS owns format compatibility, corruption handling, tooling, fuzzing, migration and recovery indefinitely. It must choose one coherent transaction model (COW checkpoint/root switch or journal) and define every commit/recovery invariant.

## Consequences

Positive: avoids forcing EFI boot, small state and desktop data into one format; preserves FAT32 read-only interoperability; gives littlefs a narrow role where its bounded-memory model is valuable; keeps the primary root choice evidence-based; and makes crash consistency, offline checking, stable-storage ordering and donor licensing explicit.

Costs/risks: multiple volume roles increase installer/mount/recovery complexity; littlefs may prove unnecessary or unsuitable for SSD state; ext4 may be too complex or have an unsuitable donor license route; HIOS-native has the highest long-term maintenance burden; none of the emulated tests proves real NVMe durability or physical power-loss behavior.

## Required acceptance evidence before FS-05

All candidates must use disposable images and the same workload: format/mount, file/dir CRUD, atomic replace, package-manifest update, explicit sync/FLUSH, crash injection after every write/flush boundary, corruption of metadata/data, offline checking on a copy, quota exhaustion, fuzzing, sanitizers and repeatable QEMU/OVMF boots. Recovery must expose either the old committed state or the new committed state, never a falsely successful half-commit.

Record for each candidate: exact source revision, file-level SPDX and dependency closure, feature allow-list, formatter/checker, max sizes, peak RAM/code, throughput/latency, write amplification, crash results, recovery time and migration/export strategy.

Physical NVMe remains out of scope until ADR-0004's DMA/IOMMU and interrupt-remapping gates are separately accepted and qualified. The active Target 001 owner disk must never be used as a development or crash-test device.

## Reversal and migration

This proposal commits only to separate volume roles and comparative evaluation. FAT32 read-only boot remains usable. A later accepted ADR may replace the proposed littlefs pilot, select ext4, accept a HIOS-native format or choose another candidate. No on-disk user data may be committed to a trial format until export/migration and rollback tooling exist.

## Decision owner action

- [ ] Accept the role-separated evaluation policy and proposed candidate order.
- [ ] Approve littlefs as a disposable small-state pilot, or reject/defer it.
- [ ] Choose which primary-volume prototype to run first: ext4 feature subset or HIOS-native CoW.
- [ ] Confirm whether HIOS permits a GPL-2.0 filesystem component as a separately packaged service, subject to exact legal/dependency review.

Until the owner records acceptance, this ADR remains **PROPOSED**. It authorizes research and disposable-image experiments only; it does not authorize a writable root implementation, donor import, physical storage use or firmware/partition changes.

## References

- [HIOS ADR-0008: Storage and filesystem architecture](0008-storage-and-filesystem.md)
- [FatFs R0.16 pinned source provenance](../../third_party/fatfs-r0.16/README.md)
- [FatFs application note, limits and source license](https://elm-chan.org/fsw/ff/doc/appnote.html)
- [FatFs `f_sync` semantics](https://elm-chan.org/fsw/ff/doc/sync.html)
- [Linux ext4 journal semantics](https://docs.kernel.org/filesystems/ext4/journal.html)
- [Linux ext4 features and data modes](https://docs.kernel.org/admin-guide/ext4.html)
- [Linux kernel source licensing rules](https://www.kernel.org/doc/html/latest/process/license-rules.html)
- [Linux Btrfs feature/license overview](https://docs.kernel.org/6.11/filesystems/btrfs.html)
- [littlefs design and power-loss model](https://github.com/littlefs-project/littlefs/blob/master/DESIGN.md)
- [littlefs v2.1 specification](https://github.com/littlefs-project/littlefs/blob/master/SPEC.md)
- [littlefs project README and BSD-3-Clause license](https://github.com/littlefs-project/littlefs/blob/master/README.md)