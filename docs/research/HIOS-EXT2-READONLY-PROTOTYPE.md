# HIOS ext2 read-only prototype

**Status:** implementation submitted for review; exact-head host CI PASS.  
**Date:** 2026-12-24  
**Branch:** `feature/ext2-ro-readonly-20261224`  
**Base:** block/GPT prototype PR #65, which is stacked on storage design PR #62.

## Scope

This is the first read-only filesystem parser/server core for HIOS. It is host/image-backed only and is not linked into the kernel or Bootstrap. It has no physical storage provider, IPC ABI, VFS namespace, mount manager, write, repair or journal replay path.

Files:
- `bootstrap/include/hios_ext2.h`
- `bootstrap/child/hios_ext2.c`
- `tests/c/hios_ext2_test.c`

The parser consumes the existing bounded read-only block-session API. The session holds a generation, read-only right and transfer limit. Every disk read is routed through `hios_block_read`; ext2 code cannot write to the provider.

## Supported ext2 subset

- ext2 revision 0 and revision 1, little-endian metadata.
- Filesystem blocks of 1, 2 or 4 KiB, provided the logical block provider sector is 512 or 4096 bytes and divides the filesystem block size.
- Clean filesystem state only; Linux creator OS only.
- 32-bit block numbers and group descriptors.
- 128- or 256-byte inodes.
- Direct, single-indirect, double-indirect and triple-indirect block maps.
- Regular files and directories only.
- Linear directory records with bounded record length/name validation.
- Large regular file sizes through the ext2 LARGE_FILE read-only-compatible feature, with 64-bit byte offsets/sizes.
- Sparse file holes read as zeroes.
- A conservative feature mask. Unknown incompat/ro-compat bits, journal presence, resize_inode/reserved-GDT blocks and unsupported inode flags are rejected.
- Inode-bitmap validation before inode-table reads; block-bitmap validation before direct, indirect and data-block reads. Referenced blocks must be marked allocated and may not point into the group's superblock/GDT prefix, block/inode bitmap or inode table.
- Read-only lookup of one exact directory-name component, followed by inode loading and directory-entry type/inode-type consistency checking.

## Explicitly unsupported

- ext3/ext4 journal/recovery, extents, 64-bit block numbers, meta_bg, flex_bg and all unrecognized mandatory features.
- HTree/indexed directories (the inode index flag is rejected).
- External ACL blocks (they are rejected rather than ignored).
- Symlinks, device nodes, sockets, FIFOs, inline data, xattrs, file mutation, allocation, truncate, rename, delete, format, repair and journal replay.
- ACL/Unix access-control semantics, Unicode normalization and VFS namespace policy are not implemented here.

A directory entry's name is returned as bounded bytes with a terminating NUL in the output buffer. The parser rejects embedded NUL and slash bytes. It does not infer or grant access rights from a name or inode.

## Bounded parsing rules

- Superblock is read at byte offset 1024; every offset and length is range-checked against the block session's device capacity.
- Checked 64-bit arithmetic is used for volume size, inode-table location and data block offsets.
- Block-group count is bounded to 4096 and cross-checked against inode-group geometry.
- Group descriptors must place bitmap and inode-table metadata within their group, without bitmap/table overlap. Backup-superblock groups reserve their superblock/GDT prefix; sparse-super layout is handled explicitly. resize_inode/reserved GDT blocks are rejected.
- Inode numbers are checked against the inode count and reserved-inode boundary, except the root inode. Inode type, link count, deletion state, block count, ACL block, feature-dependent large-file size and block-map capacity are validated.
- Direct and indirect block pointers are checked against volume capacity at the point of use. Pointer-tree traversal has fixed depth (at most triple indirect).
- Directory records must be at least 8 bytes, 4-byte aligned, remain inside the current filesystem block and directory size, and reference valid inode numbers. Deleted entries (inode 0) are skipped using their validated record length without interpreting stale name/type bytes.
- No parser recursion or heap allocation is used. The caller supplies an 8 KiB workspace.

## Generated host fixture

The C test constructs a 64-block, 1 KiB ext2 volume in memory with one group, its superblock, group descriptor, inode table, root directory and a small regular file. It checks:
- mount and root inode;
- enumeration of `.`, `..` and `hello.txt`;
- direct file reads and EOF-short reads;
- 64-bit large-file size above 4 GiB with a sparse triple-indirect region;
- single, double and triple indirect resolution;
- bad magic, unsupported feature bits/journal, unclean state, invalid group bitmap, too-small workspace, reserved inode number, out-of-range inode, invalid data pointer and malformed directory record;
- deleted directory entries with deliberately stale name bytes are skipped without reading them as names.

The volume exists only as a C array in the test process. No host disk, loop device, filesystem mount, NVMe namespace or user data is opened.

## Known limitations / next gates

- The parser is not fuzzed yet. ASan/UBSan for this parser and property/fuzz corpus are required before the next acceptance gate.
- Group metadata validation is intentionally conservative and supports only the documented feature mask. Real ext2 images using other layouts/features may be rejected; this is expected and fail-closed.
- External ACLs are rejected. A later VFS permission model must not expose files without a clear policy.
- No bitmap validation is used to prove that every referenced data block is allocated; the parser checks pointer bounds but is not a filesystem consistency checker.
- A valid block pointer can reference metadata or another file's block in a maliciously forged image. Content correctness/authenticity is not claimed. A future service should consider allocation bitmap and metadata-range validation, plus quarantine/provenance at ingestion.
- Read errors return an error and the output buffer must be discarded; a provider may have copied part of a requested range before reporting an I/O failure.
- No concurrency is implemented. Filesystem session reads must be serialized by the future service or protected by a separate synchronization design.
- This does not choose a permanent HIOS root filesystem. ext2 is the first read-only parser proof only; ext4/UFS/NTFS/exFAT/custom options remain later studies.

## Acceptance

Exact-head host workflow [#51669573912](https://github.com/alexalxandrov/HIOS/actions/runs/51669573912) passed on commit `a3645dfa6d7474ee07369b6bf038f5b7104cc058`: **91 ext2 checks**, ext2 ASan/UBSan, 37 block tests, 28 GPT tests, 136 rollback tests, rollback ASan/UBSan and 103 Python tests. No QEMU/UEFI or hardware acceptance is required for this host-only parser tranche. No physical NVMe operation is part of the test.
