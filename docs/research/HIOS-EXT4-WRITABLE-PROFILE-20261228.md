# HIOS bounded writable ext4 profile — FS-05

- **Close-out date:** 2026-12-29
- **Phase status:** COMPLETE for the declared bounded HIOS ext4/JBD2 profile.
- **Exact validated source SHA:** `28907250f7a664459b1bc9dbfc9f0b43773ba8d6`
- **Implementation branch:** `feature/fs01-isolated-vfs-20261227`
- **Draft PR:** [#120 — storage + ext4 filesystem backend](https://github.com/alexalxandrov/HIOS/pull/120) (kept draft; not merged).
- **Owner format decision:** [ADR-0012](../adr/0012-writable-filesystem-format.md), accepted 2026-12-27.

This record documents the accepted HIOS-owned profile and its exact limitations. It is not a claim of full upstream ext4/POSIX support or production/physical-storage qualification. No Linux ext4/JBD2 or e2fsprogs implementation source was imported.

## Pinned on-disk profile

The formatter writes 1KiB ext4 filesystem blocks and an internal JBD2 journal bound to the filesystem UUID. Feature masks are deliberately restricted:

| Feature field | Accepted value | Meaning |
|---|---:|---|
| compat | 0x0004 | HAS_JOURNAL |
| incompat | 0x0042 | FILETYPE + EXTENTS |
| ro-compat | 0x0001 | SPARSE_SUPER |

Other compat/incompat/ro-compat features are rejected before mount or mutation. The profile does not enable 64-bit block numbers, metadata checksums, flex_bg, directory indexing, external journals, xattrs, encryption, bigalloc, or fast commits. Extent and directory traversal is bounded by fixed workspaces and supported-depth/record validation.

The internal JBD2 journal contains 1,024 filesystem blocks (1MiB). It uses REVOKE plus checksum-v2/CRC32C, one internal journal user, no external journal and the ext4 filesystem UUID. Descriptor/data/commit records and the journal superblock are checksum-validated.

## Geometry and allocator

- Filesystem block size: 1KiB.
- Blocks per group: 8,192 (8MiB per group).
- Source ceiling: 4,096 block groups and 32-bit filesystem block addressing, approximately 32GiB maximum geometry. The formatter also rejects a total block count above `UINT32_MAX`.
- GDT size at the source ceiling: up to 128 blocks; formatter workspace must cover the GDT and its scratch blocks.
- Sparse-super backup superblocks and byte-identical backup GDT copies are written for the groups selected by the profile's sparse-super rule.
- The host large-geometry fixture exercises the formatter's 65-group path (545,260,544 bytes, above 512MiB) with sparse/counting I/O callbacks. It does not persist a 545MiB image or run e2fsck over that counted fixture; it validates geometry acceptance and the multi-group formatter loop, not a full 4,096-group / 32GiB format-and-check stress run.
- The writable allocator audits groups and can allocate an inode and data run outside group zero. A deterministic two-group fixture fills group zero and forces the file allocation into group one (inode 129).

## Bounded mutation contract

The selected writer supports root-level regular files with one contiguous initialized extent containing at most four 1KiB blocks (4KiB total per file). It implements:

- regular-file create and unlink;
- copy-on-write overwrite;
- append;
- shrink truncate, including zero-length truncate;
- create of a single-block child directory directly under root;
- removal of an empty root child directory;
- root-level regular-file rename without changing the inode or data;
- durable sync and clean unmount.

Unsupported file shapes or feature combinations fail closed before side effects. This profile does not implement nested directory trees, multiple extents, sparse file allocation, hard links, symlink creation, ownership/permission changes, or concurrent writers. Directory create/remove is root-child-only. These are explicit boundaries of this bounded profile, not silently emulated operations.

The public VFS RPC interface remains read-only in FS-05 (STAT/OPEN/READ/CLOSE/OPENDIR/READDIR/CLOSEDIR). Client-visible create/write/append/truncate/rename/unlink rights, per-handle permissions, namespace confinement and quotas are FS-06. The backend mutation APIs are present and host-tested; FS-05 does not expose them directly to untrusted clients.

## Transaction and recovery contract

A bounded transaction uses ordered data writes and one JBD2 descriptor/commit sequence. At most four ordered data blocks and eight metadata update entries are accepted by the writer; current file mutators use a bounded subset of that capacity.

Commit order:

1. Set ext4 RECOVER and FLUSH.
2. Write ordered data and FLUSH.
3. Write descriptor, journaled metadata data and commit record; FLUSH.
4. Publish JBD2 `s_start` and FLUSH.
5. Independently rescan the on-disk log and validate the fresh manifest.
6. Checkpoint metadata to home blocks and FLUSH.
7. Mark the journal empty and FLUSH.
8. Clear ext4 RECOVER and FLUSH.

After any error once RECOVER is durable, the old in-memory mount cannot be reused for another mutation or clean mount. The restart path captures a fresh recovery manifest, verifies the on-disk journal again, replays committed records, flushes and seals the recovery write capability before calling the clean-journal mount path. Ambiguous or invalid manifests fail closed.

The VFS TCB owns a private 4KiB recovery-store frame at `0x00611000`, separate workspace at `0x00612000`, and I/O scratch at `0x00613000`. The recovery store uses 3,960 bytes and supports up to 192 entries; it copies summary/entries in and out, validates generations, and scrubs/retire state after replay. Client CSpaces receive neither the private frame capability nor a mapping at that address.

At runtime, VFS uses a dedicated Block Service recovery capability/session for the recovery scan/replay write+FLUSH path. It seals that capability, then mounts the clean ext4 volume and serves read-only VFS operations over a separate READ+INFO session. QEMU verifies the actual HIOS VFS TCB, Block TCB, recovery-before-mount path and ext4 lookup/read marker. The runtime test uses a disposable RAM-backed ext4 fixture (96 filesystem blocks); it is integration evidence, not a physical or target-sized storage test.

## Offline checker and recovery utility

`tools/hios_ext4_offline.c` builds the `hios-ext4-offline` utility:

- `hios-ext4-offline check IMAGE` performs a non-mutating clean-journal check/audit.
- `hios-ext4-offline recover IMAGE` captures and validates the journal, replays committed updates to the regular-file image, then runs the clean-image check.

The utility intentionally operates on regular-file images and does not access physical block devices.

## Exact validation evidence

All runs below use exact source SHA `28907250f7a664459b1c9dbfc9f0b43773ba8d6`:

- Storage Host Core [#52497440138](https://github.com/alexalxandrov/HIOS/actions/runs/52497440138): ASan/UBSan passed; CMake/CTest **19/19** passed. Ext4 writer: **678 checks**.
- Formatter: multi-group sparse geometry passed at 65 groups; blank preflight, durable barriers and offline check passed.
- Multigroup writer: forced allocation into group 1, multi-block create/COW overwrite/append/truncate/readback/unlink passed.
- Directory mutation: mkdir, empty rmdir, dot entries and root-level rename passed; rename preserved the inode and collision was rejected.
- Recovery: 7 FLUSH boundaries (4 pre-commit rollback, 3 committed recovery) and 19 write boundaries (11 pre-commit rollback, 8 committed recovery) passed against a deterministic durable-image model.
- Interoperability: e2fsprogs `e2fsck -fn` 1.47.2 passed the exported one-group, created-file, unlinked-file, multi-group read-only, directory-created, directory-removed and directory-renamed images without repair.
- Recovery store: **4,000 checks**, 3,960 bytes and 192-entry capacity passed.
- Resource Accounting [#52497440083](https://github.com/alexalxandrov/HIOS/actions/runs/52497440083): 1,506 checks passed. Host Python [#52497440076](https://github.com/alexalxandrov/HIOS/actions/runs/52497440076) and hosted refinement [#52497440067](https://github.com/alexalxandrov/HIOS/actions/runs/52497440067) passed.
- Exact-head QEMU [#52497440107](https://github.com/alexalxandrov/HIOS/actions/runs/52497440107): **10/10** cold boots passed, including runtime VFS recovery/mount/read, Block TCB cleanup, Supervisor timeout/rollback, and Display startup rollback/ready-timeout scenarios.
- Exact-head UEFI/GRUB2/OVMF [#52497440130](https://github.com/alexalxandrov/HIOS/actions/runs/52497440130): **10/10** cold boots passed. Removable GPT/FAT32 provenance, GOP 1280×800 and 1920×1080 paths, UC/NX PTE audit, and all 588 banner pixels read back successfully.

Host crash simulation is a deterministic durable-image fixture: bytes become durable only on successful FLUSH, and injected power loss restores the last successfully flushed image. It is not a physical power-cut, drive-cache, storage-controller or device-firmware test.

## Acceptance and deferred qualification

**FS-05 bounded backend gate: COMPLETE.** The selected HIOS ext4/JBD2 profile, multigroup writer, supported bounded mutation contract, offline check/recovery utility, runtime VFS recovery-before-mount integration and exact-head host/QEMU/OVMF evidence are complete.

This acceptance does not claim full ext4/POSIX compatibility, arbitrary file sizes, nested directories, multiple extents, client-visible writable VFS RPC, physical disk support, Secure Boot qualification, formal verification or production readiness. Public VFS write RPC and session/handle policy are FS-06. Broader adversarial-image fuzzing, long-duration workloads and physical-storage qualification remain later work. No physical disk, NVMe, PCI/MMIO, IRQ, DMA/IOMMU, EFI partition, firmware or owner-machine configuration was accessed or modified.
