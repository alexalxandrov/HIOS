# HIOS ext4 profile probe and read-only metadata backend

- **Status:** FS-05 IMPLEMENTING — read-only ext4 metadata/VFS backend, group audit and JBD2 superblock integrity parser.
- **Local provenance:** HIOS-owned code, SPDX-License-Identifier: MIT.
- **Upstream imported:** none. On-disk structure interpretation is based on published ext4/JBD2 format documentation; no Linux/e2fsprogs source was copied.
- **Related:** [ADR-0012](../adr/0012-writable-filesystem-format.md), [filesystem roadmap](../research/HIOS-FILESYSTEM-END-TO-END-ROADMAP.md), [JBD2 recovery design](../research/HIOS-EXT4-JBD2-RECOVERY-DESIGN-20261227.md).

## Supported ext4 read-only profile

The probe validates the primary ext4 superblock and requires FILETYPE + EXTENTS incompat bits, with SPARSE_SUPER and optional LARGE_FILE ro-compat. It rejects unreviewed feature bits, journaled/recovery-required volumes, 64-bit block-count mode, metadata checksums, flex_bg, HTree/indexed directories, xattrs and other unsupported feature combinations.

The current implementation:
- reads 32-byte group descriptors from the primary descriptor table;
- validates inode-table bounds and computes inode locations with checked 64-bit arithmetic;
- validates inline and bounded external extent-tree nodes, entry capacity, depth, sorted/non-overlapping logical ranges and physical block bounds;
- reads regular-file data via extents and returns zeroes for sparse holes;
- iterates classic linear directory entries and resolves names, checking record lengths, inode numbers, names and block boundaries;
- audits block/inode bitmaps and group descriptor metadata locations, reconciles bitmap free counts with group/superblock counters, checks metadata allocation bits and requires unused padding bits to be set.

The initial geometry profile uses 32-bit physical block addresses, caps ext4 volumes at 4096 block groups and currently assumes 32-byte non-64-bit group descriptors. Tests cover one group, a partial final group, a 33-group/two-block primary GDT and rejection of 8193 groups. The audit rejects flex_bg placement, uninitialized bitmap flags, exclude bitmap fields and descriptor/bitmap checksums until implemented.

## JBD2 superblock integrity boundary

The separate HIOS-owned `hios_jbd2_parse_superblock` parser accepts a bounded 1024-byte JBD2 v2 superblock. It validates:
- big-endian JBD2 magic/version and structural fields;
- expected block size, journal file capacity and ring bounds;
- single-user profile and caller-supplied UUID equality;
- feature mask and checksum-format consistency;
- CRC32C for checksum-v2/v3 superblocks.

For checksum-v2/v3 the checksum is read as big-endian at offset `0xFC) and calculated over all 1024 bytes after treating that four-byte field as zero. A mismatch returns `HIOS_JBD2_CHECKSUM_MISMATCH`; the caller's buffer is never modified. The test suite includes a fixed valid checksum vector and a mutated-superblock failure case.

For legacy checksum-v1, the parser records that checksum features exist but does not claim the JBD2 superblock CRC32C was verified. Its result has no clean/recovered flag. In particular, `s_start == 0` is not treated as proof of an empty or clean transaction history.

This is only structural/superblock integrity. The parser does not locate the ext4 internal journal inode, parse journal extents, verify per-transaction/tag/revoke/commit checksums, scan the journal ring, infer cleanliness, produce a replay plan or replay transactions. The ext4 mount path still rejects `HAS_JOURNAL` and `RECOVER`.

## Explicit non-goals

This is not a writable filesystem. It does not:
- write blocks or change inode/directory metadata;
- allocate/free blocks or update bitmaps;
- run JBD2 transactions, scan/replay the journal or recover interrupted writes;
- expose writable namespace operations;
- format an ext4 volume or run an offline checker;
- validate ext4 metadata checksums (metadata_csum remains rejected);
- access a physical storage device.

A writable mount remains prohibited until ext4 feature/checksum policy, journal binding and transaction scanner/recovery, write ordering/FLUSH semantics, allocator, formatter, offline checker and crash-injection gates are complete.

## Tests and exact-head validation

- `hios-storage-ext4-profile-test`: superblock, geometry, flags and partition bounds.
- `hios-storage-ext4-readonly-test`: inode tables, extents, sparse files, directories, bitmap auditing, multi-group geometries, malformed metadata and bounds.
- `hios-vfs-ext4-backend-test`: common namespace stat/open/read/opendir/readdir/close/unmount path on a synthetic image.
- `hios-jbd2-superblock-test`: JBD2 structure/UUID/geometry/feature parsing, checksum-v2/v3 CRC32C success, damaged-superblock rejection, and mutually-exclusive checksum feature refusal.

Exact source checkpoint `ef3f036ecfb1055c5c910ebd915be15786b66fb7`: Storage Host Core passed ASan/UBSan and CMake/CTest **12/12**. Markers: JBD2 `checks=37`, ext4 profile `checks=21`, ext4 read-only parser `checks=1119`, VFS adapter `checks=25`. The full current CI status is recorded in `docs/STATUS.md`.
