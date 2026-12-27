# HIOS ext4 profile probe and read-only metadata backend

- **Status:** FS-05 IMPLEMENTING — read-only ext4 metadata, multi-group allocation-bitmap audit with bounded geometry, file/directory and VFS namespace path.
- **Local provenance:** HIOS-owned code, SPDX-License-Identifier: MIT.
- **Upstream imported:** none. On-disk structure interpretation is based on published ext4 format documentation; no Linux/e2fsprogs source was copied.
- **Related:** [ADR-0012](../adr/0012-writable-filesystem-format.md), [filesystem roadmap](../research/HIOS-FILESYSTEM-END-TO-END-ROADMAP.md).

## Supported read-only profile (initial subset)

The probe reads and validates the primary ext4 superblock. The current profile requires FILETYPE and EXTENTS incompat bits and permits SPARSE_SUPER plus optional LARGE_FILE ro-compat. It deliberately rejects unreviewed compat/incompat/ro-compat bits, journaled volumes, recovery-required volumes, 64-bit block-count mode, metadata checksums, flex_bg, directory indexing, xattrs and other unsupported feature combinations.

After probe, the read-only mount path:
- reads 32-byte group descriptors from the primary descriptor table;
- validates inode-table range and computes inode location with checked 64-bit arithmetic;
- parses the base inode fields and requires extent-based mapping;
- validates inline extent headers, entry capacity, sorted/non-overlapping logical extents and physical block bounds;
- follows bounded external extent-index blocks with strictly decreasing depth, rejecting malformed pointers and unsupported uninitialized extents;
- reads regular-file data by extents and returns zeroes for sparse holes;
- audits each supported block group descriptor, bitmap and inode table; reconciles bitmap free-bit counts with group and superblock counters, verifies allocation bits for metadata and requires padding bits to be marked allocated;\n- iterates classic linear directory entries and resolves a name within one directory, validating record lengths, names, inode numbers and block boundaries.

The current profile has 32-bit physical block addresses and a maximum ext4 filesystem size below 2^32 blocks. The final volume feature profile is not frozen. 64-bit file sizes are accepted when LARGE_FILE is set; only classic linear directory entries are supported. HTree/indexed directories, symlinks, device nodes, xattrs and metadata-checksummed directories remain unsupported.

## Current allocation metadata audit\n\nThe initial profile caps the volume at 4096 block groups and has 32-byte, non-64-bit group descriptors and has been tested with multiple block groups, distinct bitmap/inode-table locations, a partially populated final group, and 33 groups whose primary descriptor table spans two blocks; a partially populated final group and a maximum-group-count rejection are covered. The read-only audit rejects non-zero group flags, flex_bg placement, uninitialized bitmaps, exclude bitmaps and bitmap/descriptor checksums until those formats are implemented. Metadata blocks must remain inside their own block group. The audit validates counts and locations but **does not allocate or free anything**.\n\n## Journal safety boundary\n\nThe ext4 mount profile continues to reject `HAS_JOURNAL` and `RECOVER`. A separate HIOS-owned parser, `hios_jbd2_parse_superblock`, now decodes a bounded JBD2 v2 superblock supplied from a synthetic/previously-read buffer. It validates the JBD2 magic/type, big-endian fields, block size, journal-file capacity, log ring bounds, single-user assumption, UUID binding and known feature encodings. It records checksum flags but does not verify the superblock checksum. It does not parse journal inode extents, scan descriptor/data/revoke/commit records, validate transaction checksums, classify the log as clean, or replay it. Its output deliberately contains no `clean` flag; `s_start == 0` is not a clean-log proof.\n\n## Explicit non-goals

This is not a writable filesystem. It does not:
- write blocks or change inode/directory metadata;
- allocate/free blocks or update bitmaps;
- journal, replay JBD2, commit transactions or recover an interrupted write;
- expose writable namespace operations;
- format an ext4 volume or run an offline checker;
- validate metadata checksums (metadata_csum is rejected);
- integrate writable operations with VFS;
- access a physical storage device.

A writable mount remains prohibited until the final format profile, JBD2 transaction scanning/replay, checksum policy, stable-storage ordering, formatter/checker/recovery and crash-injection gates are complete.

## Tests

- `hios-storage-ext4-profile-test`: superblock, geometry, flags and partition bounds.
- `hios-storage-ext4-readonly-test`: synthetic inode tables, root validation, regular-file read, inline and external extent trees, sparse holes, linear directory iteration/lookup, malformed directory records, group bitmap auditing across multiple groups, group-1 inode lookup/read, mismatched free counters, non-allocated padding bits, invalid bitmap locations/flags, partial last group, 33-group/two-block descriptor table and group-32 descriptor lookup, 8193-group geometry rejection, unsupported unwritten extents, out-of-range pointers and buffer/range bounds.
- `hios-vfs-ext4-backend-test`: connects the backend to the common VFS namespace and exercises stat/open/read/opendir/readdir/end-of-directory/close/unmount on a synthetic disposable image.
- `hios-jbd2-superblock-test`: big-endian JBD2 v2 structure, identity/UUID, geometry, flags, checksum-profile reporting and refusal cases. It asserts that the parser never claims a clean log or replay support.\n- The storage CI runs the ext4 and JBD2 parsers and VFS adapter suites under ASan and UBSan. The exact-head results are recorded in `docs/STATUS.md`.
