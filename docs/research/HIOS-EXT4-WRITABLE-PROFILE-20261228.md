# HIOS bounded writable ext4 profile — FS-05

- **Date:** 2026-12-28
- **Status:** BOUNDED WRITABLE BACKEND PROTOTYPE — host test gate passed; overall FS-05 remains IN PROGRESS. This constrained profile is not accepted as the first-release primary-volume implementation.
- **Multi-group writable implementation checkpoint:** `a105ead719c5e544b9cba2e720b2377ccec07f80`
- **PR:** [#120 — storage + ext4 filesystem backend](https://github.com/alexalxandrov/HIOS/pull/120) (Draft; intentionally not merged).
- **Owner format decision:** [ADR-0012](../adr/0012-writable-filesystem-format.md), accepted 2026-12-27.

This document records the tested contract, not a claim of full upstream ext4 support or production storage qualification. The implementation is HIOS-owned; no Linux ext4/JBD2 or e2fsprogs implementation source was imported.

## Pinned on-disk profile

The formatter writes 1KiB ext4 filesystem blocks and an internal JBD2 journal bound to the filesystem UUID. The feature masks are deliberately small:

| Feature field | Accepted value | Meaning |
|---|---:|---|
| compat | 0x0004 | HAS_JOURNAL |
| incompat | 0x0042 | FILETYPE + EXTENTS |
| ro-compat | 0x0001 | SPARSE_SUPER |

Other compat/incompat/ro-compat features are rejected by the profile probe before mount or mutation. In particular, this profile does not enable 64-bit block numbers, metadata_csum, flex_bg, directory indexing, external journals, xattrs, encryption, bigalloc, or fast commits. Extent and directory validation remains bounded by the parser's fixed workspaces and supported depth/record rules.

The internal JBD2 journal has 1,024 filesystem blocks (1MiB at the selected block size), meeting the minimum size accepted by the independently used e2fsprogs checker. It uses REVOKE + checksum-v2, CRC32C, one internal journal user, no external journal, and the filesystem UUID. JBD2 descriptor/data/commit records and the journal superblock are checksum-validated.

## Geometry and write boundary

The formatter supports up to 64 block groups of 8,192 1KiB blocks each (512MiB maximum), with 32-bit block addressing and sparse-super backup superblocks/GDT copies. The writable allocator scans audited groups and selects a group with both a free inode and free data block; the inode and data block are kept in that same group so the metadata transaction remains bounded to six metadata images. A two-group writable fixture fills group zero, creates a file in group one (inode 129), remounts and verifies the contents, then unlinks it and verifies free counts. Storage Host Core #52375019494 passed this test under ASan/UBSan.

This does **not** make the profile a general-purpose primary filesystem yet. The current mutation surface remains root-only, with one extent and at most one 1KiB data block per file. Existing-file overwrite/append, truncate, sparse allocation, multi-extent files, mkdir/rmdir, rename, links, permissions/ownership changes, and concurrent writers are not implemented.

The current mutation surface is narrower than POSIX:
- create a new regular file in the root directory, with one initialized extent and at most one 1KiB data block;
- unlink a regular file created under that same profile, atomically releasing its inode and one data block;
- durable sync and clean unmount.

Existing-file overwrite/append, truncate, sparse allocation, multi-extent files, mkdir/rmdir, rename, links, permissions/ownership changes, concurrent writers are not implemented by this FS-05 backend. Unsupported shapes return an error before side effects. Public VFS RPC remains read-only (STAT/OPEN/READ/CLOSE/OPENDIR/READDIR/CLOSEDIR); exposing create/unlink/write operations, handle rights and session isolation is FS-06, not this phase.

## Transaction and recovery contract

A metadata transaction is bounded to one JBD2 descriptor and at most eight metadata targets; ordered data is bounded to four full blocks. The supported create/unlink operations each use one ordered data block (create) or none (unlink), and six metadata images.

The create transaction order is:
1. Set ext4 RECOVER and FLUSH.
2. Write ordered data and FLUSH.
3. Write descriptor, journaled metadata data and commit record; FLUSH.
4. Publish JBD2 s_start; FLUSH.
5. Rescan the on-disk log, validate the fresh manifest, and checkpoint metadata to home blocks; FLUSH.
6. Mark the journal empty; FLUSH.
7. Clear ext4 RECOVER; FLUSH.

An error after RECOVER is made durable leaves the in-memory volume unusable for further mutations; a new service generation must capture/validate the recovery snapshot and replay the committed state before clean mount. hios_ext4_mount_clean_journal() / hios_ext4_check_clean() refuse to present a recovery-required image as a clean writable volume. The recovery path uses the bounded VFS-private recovery store/capture/replay interfaces. Ambiguous or invalid manifests fail closed.

hios_ext4_sync() validates that the JBD2 log is empty and then issues provider FLUSH. hios_ext4_unmount() syncs first and invalidates the reader and volume objects. hios_ext4_check_clean() plus hios_ext4_audit() provide the bounded non-mutating mount/check path. These are library APIs; this phase does not add a standalone user-facing fsck/repair program.

## Exact validation evidence

Storage Host Core Actions run [#52369978137](https://github.com/alexalxandrov/HIOS/actions/runs/52369978137), on exact commit 5dd8b408e42b4dabab7aebebaff587cdb801cdc7, completed successfully:
- C host parser/storage/recovery and VFS regressions passed.
- ASan and UBSan passed, including the new ext4 writer and formatter tests.
- CMake/CTest: **17/17 passed**.
- HIOS_EXT4_FLUSH_FAULT_MATRIX_PASS: all 7 durable FLUSH boundaries; 4 pre-commit rollback cases and 3 post-commit recovery cases.
- HIOS_EXT4_WRITE_FAULT_MATRIX_PASS: all 19 transaction write boundaries; 11 pre-commit rollback cases and 8 committed-recovery cases.
- HIOS_EXT4_WRITE_TEST_PASS: 496 checks covering create, ordered data, JBD2 commit, home checkpoint, recovery, sync/unmount and allocator reuse.
- Formatter test: 49 checks, including three-group sparse-super/GDT formatting and group audit.
- Independent e2fsprogs e2fsck 1.47.2 -fn completed all five passes without repair on four exported disposable images: clean one-group image, image after create, image after unlink, and a three-group read-only image. The multi-group check also caught and led to correction of an inode-bitmap reservation error before this passing run.

Host CI uses a deterministic durable-image fixture: bytes become durable only on successful FLUSH; the simulated power loss restores the last successfully flushed image and discards volatile state. This is a crash-model test, not a physical power-cut or storage-controller test.

## Residual limits and next phases

- Writable multi-group allocation is not implemented. The formatter's 64-group support is validated read-only only.
- The one-group write profile has a hard 8MiB geometry ceiling and very small per-file limits; it is a correctness prototype, not the final target-scale primary volume.
- The mutators are not routed through the runtime VFS RPC endpoint. FS-06 must define write/create/unlink RPC, open rights, directory confinement, session ownership/revocation and quotas before clients can use them.
- Fault injection covers every write and FLUSH point of the current bounded create transaction and recovery at the implemented committed-log checkpoint. It does not constitute exhaustive testing of every future transaction shape.
- No physical disk, NVMe, PCI/MMIO, IRQ, DMA/IOMMU, EFI, firmware, Secure Boot or owner-machine configuration was accessed or modified.
- No whole-HIOS formal verification or production/hardware qualification is claimed.

**Prototype acceptance:** the pinned, bounded HIOS-owned ext4/JBD2 disposable-image backend passes its current host test contract. **Overall FS-05 remains OPEN**: the 8MiB one-group write ceiling, one-block/root-file mutation limits, lack of persistent runtime VFS recovery, and absence of multi-group mutation prevent treating this as the selected first-release primary volume. FS-06 owns client-visible writable RPC, but does not waive these FS-05 backend/runtime recovery gaps.
