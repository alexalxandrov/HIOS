# HIOS writable filesystem format comparison

- **Status:** FS-04 research deliverable; informs PROPOSED ADR-0012. No format is accepted here.
- **Date:** 2026-12-27. **Decision owner:** HIOS project owner.
- **Scope:** permanent writable root/user-data format and separate small system-state/removable-media roles.

## 1. Executive summary

HIOS has a bounded Block Service engineering prototype, but no writable filesystem, filesystem transaction layer, formatter, offline checker or crash-recovery implementation. Block WRITE/FLUSH tests do not establish filesystem crash consistency.

The comparison supports a role-separated strategy rather than one format for every volume:
1. Keep FAT32/FatFs R0.16 read-only for UEFI-compatible boot and interchange media.
2. Evaluate littlefs only as a small, isolated system-state/recovery-volume candidate; it is not a complete desktop root recommendation.
3. Keep the primary general-purpose writable root/user-data format undecided between an HIOS-owned CoW design and an explicit ext4-compatible feature subset. Compare both with the same workload and crash matrix.
4. Do not import Btrfs for the first writable release. Retain it as a feature/reference comparison unless a concrete requirement justifies its complexity and GPL-2.0 dependency closure.

**Proposed recommendation:** accept a role-separated evaluation policy, not a permanent on-disk format. FS-04 research is complete when this comparison and ADR-0012 are ready; FS-05 implementation remains blocked on owner acceptance.

## 2. HIOS requirements and constraints

The eventual general-purpose root/user-data format must support:
- 64-bit file sizes and volume addressing, with a forward-compatible version/feature scheme;
- bounded, fail-closed metadata parsing, corruption containment and deterministic offline checking;
- explicit crash consistency for create, replace, rename, truncate, directory updates and package transactions;
- a stable-storage barrier built on Block Service FLUSH; no transaction is durable until every required data/metadata write and commit record is flushed;
- an explicit directory/name/Unicode/case policy and defined symlink, hardlink, permissions, ACL and xattr subset;
- per-volume/session capability boundaries, quotas, mount generations and safe unmount/recovery;
- formatter, image builder, checker and recovery tools operating on disposable files;
- tractable memory/CPU/TCB cost, host sanitizers, parser fuzzing and repeatable emulator tests;
- exact donor revisions, file-level SPDX review and redistribution compatibility.

Optional features (snapshots, reflinks, compression, data checksums, encryption, quotas, multi-volume pooling) must be ranked by product value, not imported merely because a format advertises them.

Hard constraints: FatFs R0.16/FAT32 is the first read-only integration; ext2 remains optional read-only; the permanent root format is undecided; APFS-inspired semantics are research only, not permission to clone APFS code/structures; no physical NVMe/DMA/IRQ/MMIO/PCI/IOMMU path is qualified; the Block Service TCB currently uses one outstanding request and a 512-byte data region.

## 3. Candidate analysis

### 3.1 FatFs R0.16 / FAT32

**Role:** retain as current read-only UEFI/removable/interchange integration, not permanent writable root.

Strengths: portable C with a separate block-device interface; HIOS already pins the R0.16 patch-2 source from Zephyr mirror commit `4f60a12c58c3de4246857ad87c40239ecd93349b`; original one-condition BSD-style notices are retained; excellent firmware/removable-media interoperability.

Limits: FAT has no journal or CoW transaction model. FatFs `f_sync` flushes cached file information and reduces the loss window but does not make multi-step metadata changes atomic. Official FatFs documentation lists a `2^32−1` byte maximum file size on FAT volumes and a `2^32−1` sector limit with 32-bit LBA. HIOS currently compiles out writes, exFAT and LFN (short 8.3 names only). FAT has no native Unix ownership/ACL, hardlink, symlink or rich xattr model.

A writable FAT32 root would require an explicit FAT-copy, directory-entry, allocation-chain and FSInfo consistency/recovery protocol. A successful block FLUSH alone cannot make a multi-sector FAT metadata update atomic.

**Conclusion:** retain for boot and exchange media; do not expand the read-only path into the permanent root merely because the boot image already uses FAT32.

### 3.2 littlefs

**Role:** candidate for a small system-state, recovery-state or configuration volume; not the current recommendation for the full desktop root.

Strengths: BSD-3-Clause; bounded static RAM, no unbounded recursion and configurable static buffers; copy-on-write metadata pairs use two-block logs, revision counters and CRCs; designed for recovery from random power loss; uses a block-device callback interface.

Limits: its on-disk block pointers are 32-bit, so the addressable block count is below `2^32` (before overhead): roughly 2 TiB at 512-byte blocks or 16 TiB at 4096-byte blocks. This fits today's target scale but is a format ceiling, not an unbounded 64-bit volume model. littlefs is microcontroller/flash-oriented and is not a drop-in desktop POSIX filesystem; hardlinks, symlinks, ACLs, xattrs, snapshots/reflinks and rich administration are not its target feature set. Its guarantees still depend on correct read/program/sync callbacks and trustworthy lower-level FLUSH semantics.

**Conclusion:** include in a limited pilot for small isolated service state if needed. Do not treat as the permanent desktop root without a separate requirements decision.

### 3.3 ext4 feature subset

**Role:** strongest interoperability-oriented candidate for a general-purpose writable data/root volume, subject to implementation and license review.

Strengths: mature format/tooling (`mkfs`, e2fsprogs, offline check/recovery), broad Linux interoperability, extents, large-file/volume support, metadata checksums and JBD2 journaling. A constrained HIOS implementation can use an explicit feature allow-list and reject everything else. The on-disk format may be implemented independently; doing so does not require copying Linux source.

Crash-consistency nuance: Linux ext4 defaults to `data=ordered`; metadata is journaled and associated data blocks are written before the metadata commit, but file data itself is not fully journaled. `data=writeback` has weaker ordering. `data=journal` journals data and metadata, but current Linux documentation marks it deprecated with removal scheduled for January 2028. HIOS must specify its own semantics for file contents, fsync, rename, directory durability and block flushes; journal replay alone is not an application transaction.

Costs: ext4 has many feature interactions (extents, 64-bit descriptors, checksums, flex_bg, bigalloc, inline data, encryption, casefold, journal feature flags). Correct JBD2 replay and writer behaviour are substantial. Importing Linux ext4 source creates GPL-2.0 and Linux dependency obligations; exact files/dependencies require review. Independent HIOS implementation avoids copying GPL source but not the format complexity.

**Conclusion:** keep as the leading interoperability comparator. Do not import or implement it until the supported feature subset, journal/replay rules, memory budget and licensing route are defined.

### 3.4 Btrfs

**Role:** reference/donor comparison only; not recommended for first writable release.

Strengths: CoW, snapshots/subvolumes, checksums for data and metadata, compression, reflinks/deduplication, scrub, quotas, multi-device support and offline checking.

Costs: large Linux filesystem subsystem with substantial transaction/tree/allocator/repair and dependency surface. Linux Btrfs implementation is GPL-2.0. Multi-device RAID, send/receive, compression and advanced quotas are not first-release HIOS requirements.

**Conclusion:** use as an architectural reference for CoW/snapshots/checksums. No direct Btrfs import in FS-05 unless a concrete requirement and separate licensing/security review justify it.

### 3.5 HIOS-native copy-on-write

**Role:** long-term candidate if HIOS-specific atomic updates, package rollback and snapshots justify owning a new format.

Strengths: can fit HIOS capability/session generations, package rollback and atomic replace without inheriting a donor's legacy feature surface; no donor code licensing burden if implemented independently; complete control over format/versioning/tooling.

Costs: HIOS owns compatibility, corruption handling, recovery, formatter/checker, fuzzing, migration and maintenance indefinitely. COW is not automatically crash-safe: checkpoint selection, commit ordering, free-space allocation, block reuse, checksums, reference accounting and reclamation need precise specification and fault proof. Must choose one coherent commit model (COW checkpoint/root switch or journal), not mix them vaguely.

**Conclusion:** retain as a serious long-term candidate, but do not start writable format code before a versioned on-disk specification and recovery/fault model are reviewed.

## 4. Cross-candidate summary

| Criterion | FAT32/FatFs | littlefs | ext4 subset | Btrfs | HIOS-native CoW |
|---|---|---|---|---|---|
| Existing HIOS integration | Read-only | None | None | None | None |
| General desktop root fit | Weak | Limited | Strong | Strong | Potentially strong |
| Small service-state fit | Acceptable | Strong candidate | More than needed | More than needed | Possible |
| Metadata crash model | No journal/COW | COW metadata pairs + CRC | JBD2 metadata journal | COW transaction trees | Must be designed |
| Data integrity checksums | No general data checksums | Metadata CRC; not general full-data checksums | Metadata/journal checksums; data not fully checksummed by default | Data + metadata checksums | Must be designed |
| Snapshots/reflinks | No | No general snapshot feature | No native snapshots | Built in | Must be designed |
| POSIX-like feature set | Limited | Embedded API | Broad | Broad | Must be designed |
| Implementation/TCB burden | Low | Low–moderate | High | Very high | Very high initially |
| External tools/ecosystem | Very high | Limited | Very high | Strong on Linux | HIOS must build tools |
| Source license if imported | 1-condition BSD-style | BSD-3-Clause | Linux ext4 source GPL-2.0; exact files reviewed | GPL-2.0 | No donor license if independently written |
| Recommended role now | Read-only boot/interchange | Small-state pilot only | Primary-volume comparator | Research only | Long-term candidate |

Ratings are qualitative engineering judgement, not benchmark results. HIOS has not measured candidate image size, throughput, boot time, peak memory, write amplification or fsck/recovery time.

## 5. Proposed volume-role strategy

1. **EFI/boot and removable image:** retain FAT32 with the current read-only HIOS path. This is a firmware-compatibility choice, not a permanent root-format decision.
2. **Small system-state/recovery volume:** run a disposable littlefs pilot only if such a separate state volume is needed. Measure its block geometry, 32-bit count ceiling, atomic update and recovery behaviour using HIOS FLUSH semantics.
3. **Primary system/user-data volume:** keep open between HIOS-native CoW and an ext4-compatible feature subset. Test both with the same disposable block image and crash workload.
4. **Removable interchange:** FAT32 remains baseline; exFAT may be considered separately after patent/licensing, LFN/Unicode and parser review. It is disabled in the current FatFs build.
5. **Btrfs:** no first-release import; revisit only if snapshots/subvolumes/checksums are mandatory product requirements and dependency/licensing cost is accepted.

## 6. Common bake-off before accepting a writable root

All candidates must run against the same disposable block-image interface and operation log; no Target 001 physical disk.

Required workload: format/mount blank image; create/lookup/enumerate/read/append/truncate/rename/unlink/replace; atomically replace a config file and simulated package manifest; exercise explicit sync/FLUSH; inject power loss after each block-write/flush boundary; verify old or new committed state only; corrupt metadata/data blocks; exhaust free space/metadata/handles/memory; remount read-only and run offline checker on a copy; fuzz superblocks, allocation maps, directory records, extents/tree pointers, journal records and feature flags under ASan/UBSan.

Record per candidate: exact revision/license/dependency closure, feature allow-list, formatter/checker, max file/volume size, peak RAM/code size, latency/throughput, write amplification, crash matrix, corruption behaviour, recovery time and migration strategy.

Minimum acceptance: every success/failure has a defined visible/durable state; crash recovery never returns a false half-commit; unknown features fail closed; no cross-volume/session access; checker is deterministic and operates on disposable copies; all donor code passes exact-file provenance/security/license review.

## 7. Research references

Official documentation consulted 2026-12-27:
- Linux ext4 journal semantics: https://docs.kernel.org/filesystems/ext4/journal.html
- Linux ext4 features and data modes: https://docs.kernel.org/admin-guide/ext4.html
- Linux kernel source licensing rules: https://www.kernel.org/doc/html/latest/process/license-rules.html
- Linux Btrfs feature/license overview: https://docs.kernel.org/6.11/filesystems/btrfs.html
- littlefs design (metadata pairs, CRCs, bounded memory and power-loss model): https://github.com/littlefs-project/littlefs/blob/master/DESIGN.md
- littlefs specification v2.1 (32-bit block pointers): https://github.com/littlefs-project/littlefs/blob/master/SPEC.md
- littlefs README and BSD-3-Clause license: https://github.com/littlefs-project/littlefs/blob/master/README.md
- FatFs application note, FAT32 limits and source license: https://elm-chan.org/fsw/ff/doc/appnote.html
- FatFs `f_sync` semantics: https://elm-chan.org/fsw/ff/doc/sync.html
- HIOS pinned FatFs source and patch provenance: `third_party/fatfs-r0.16/README.md` and `patch-notes.md`.

## 8. Outcome

FS-04 comparison is complete. The recommendation is role-separated and deliberately does not select the permanent writable root: keep FAT32 read-only for boot/interchange, evaluate littlefs for small state, and compare ext4 subset against HIOS-native CoW for the primary desktop volume. ADR-0012 records this as PROPOSED; only the project owner may accept or supersede it.