# HIOS ext4 profile probe

- **Status:** IMPLEMENTING — FS-05 initial probe only.
- **Local provenance:** HIOS-owned code, SPDX-License-Identifier: MIT.
- **Upstream imported:** none. The implementation is based on the published ext4 on-disk format documentation, not copied Linux/e2fsprogs source.
- **Related:** [ADR-0012](../adr/0012-writable-filesystem-format.md), [filesystem roadmap](../research/HIOS-FILESYSTEM-END-TO-END-ROADMAP.md).

## Current scope

`services/storage/src/hios_ext4.c` reads the primary ext4 superblock from a bounded read-only block device and validates:
- ext4 magic and dynamic revision;
- filesystem and device block-size relationship;
- partition bounds and filesystem block count;
- group and inode geometry;
- clean-state marker and primary-superblock group number;
- a strict feature profile: `FILETYPE` + `EXTENTS`, optional `LARGE_FILE`, and `SPARSE_SUPER`.

It rejects journaled filesystems, journal-recovery-required images, 64-bit block-count mode, metadata checksums, bigalloc, flex_bg, directory indexing, xattrs, and all other features not in the explicit allow-list. That is an intentionally small **probe profile**, not the final writable feature set.

## Non-goals and limitations

- Does not mount a filesystem, traverse extents, read or write inodes, allocate blocks, modify directories, format images, or replay a journal.
- Does not write to the device; `hios_block_device_t` exposes read only.
- Does not verify metadata checksums because metadata_csum is rejected.
- Does not establish crash consistency, durability, power-loss recovery, or suitability as a root filesystem.
- No GPL-2.0 source has been imported. Donor code remains subject to exact file, revision, license, notice, dependency and security review under the case-by-case owner decision.

## Test coverage added

`hios-storage-ext4-profile-test` exercises 512-byte and 4096-byte device sectors, valid ext4 superblocks, unsupported features, journal recovery state, malformed geometry, partition bounds, short workspace, block errors and bad magic. The exact-head CI result is recorded in `docs/STATUS.md` after the workflow completes.
