# FS-10 baseline source review — ext2 backend full-file read and finding

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/storage/src/hios_ext2.c`  
**Git blob SHA:** `0ce66eddd0a706192b14ec6bb668dde8d443fe88`  
**File size:** 31,243 bytes / 669 lines  
**Coverage:** lines `1-669` (complete file-level manual read).

This completes the PASS-1 manual read of the ext2 backend and the matching parser test file. It does not constitute final security sign-off, independent assurance, certification or formal verification.

## Trust boundary and integration

The parser reads filesystem metadata and file data from an untrusted block-device image through the Block API. The storage layer exposes a GPT-to-ext2 mount path, and `services/vfs/src/hios_vfs_ext2_backend.c` adapts lookup/read/readdir operations into VFS namespace calls. This is an experimental read-only filesystem path, not the selected permanent writable root filesystem.

## Finding HIOS-AUDIT-EXT2-001 — P2 (provisional) — ext2 reads do not enforce inode/block allocation or metadata exclusion

**Status:** OPEN.  
**Exact immutable-baseline evidence:** `services/storage/src/hios_ext2.c`, blob `0ce66eddd0a706192b14ec6bb668dde8d443fe88` (31,243 bytes / 669 lines).  
**Current-main confirmation:** the ext2 source on current main has the same blob SHA.  
**Related test fixture:** `tests/c/hios_ext2_test.c`, blob `a8d889475482475b3f799e7d276d8c99ef5f6972` (209 lines).

### Evidence

1. `read_inode_internal()` validates inode number and group bounds, reads a group descriptor, and consumes only the `inode_table` field at descriptor offset `+8`. It does not read the descriptor's block-bitmap (`+0`) or inode-bitmap (`+4`) pointers, and it does not test the requested inode's allocation bit before reading the inode-table bytes.
2. The inode-table pointer is checked only for being nonzero and for the complete table extent to fit within that block group's physical range. It is not checked for overlap with the group's block bitmap, inode bitmap, backup superblock/GDT area, or other reserved structures. A corrupt group descriptor can therefore direct inode parsing into a non-inode metadata block within the same group.
3. `indirect_pointer()` checks that the indirect block and the loaded pointer are within `filesystem_block_count`, but it does not check that the indirect block is allocated or exclude superblock/GDT/bitmap/inode-table blocks before reading the pointer array.
4. `map_file_block()` checks direct and resolved indirect data pointers only against the filesystem block-count boundary. It does not verify the block bitmap allocation bit and does not reject primary/backup superblocks, group descriptor blocks, block/inode bitmaps or inode-table blocks.
5. `hios_ext2_read()`, `hios_ext2_lookup()` and `hios_ext2_readdir()` all consume `map_file_block()` results. Consequently the missing checks affect ordinary file data and directory contents, not only a private helper.
6. The VFS ext2 adapter `services/vfs/src/hios_vfs_ext2_backend.c`, baseline blob `d0753e1895861ec2d022ad7c7e1065f4e2a2091b`, calls the ext2 VFS namespace lookup/read/readdir path, so these parser results are exposed through the VFS adapter. `tests/c/hios_storage_mount_test.c`, blob `12215a33d4a90e007ee3712c3266faf29f959974`, exercises GPT-to-ext2 mount integration.
7. Existing `tests/c/hios_ext2_test.c` exercises caller-buffer overlap, mutated public volume descriptors, normal/sparse/indirect reads, malformed directory record lengths, unsupported feature bits and out-of-range pointers. Its fixture sets only the group descriptor inode-table pointer at `+8`; it does not supply or test block/inode bitmap allocation, metadata aliasing, free inode references, or indirect blocks that alias metadata/free blocks.

### Security impact and assumptions

A malformed or hostile ext2 image can present an inode whose allocation bit is clear, describe an inode table that overlaps another metadata block, or direct a file/directory block pointer or indirect pointer to an unallocated or reserved metadata block. The parser can then return the contents of such blocks as ordinary file data or interpret them as inode/directory/pointer structures.

This is a read-integrity and potential information-disclosure issue at the on-disk filesystem trust boundary. The code path is read-only and no write primitive, code execution or privilege escalation is demonstrated. P2 is provisional because ext2 is an experimental optional backend; the VFS adapter and GPT mount tests establish integration capability, not proof that it is enabled on the target production boot path. The project owner should confirm the severity and deployment assumptions.

### Required remediation

- Parse and validate the block bitmap, inode bitmap and inode-table locations from every group descriptor; ensure these structures are in their own group, mutually non-overlapping, and outside primary/backup superblock and GDT regions according to the accepted sparse-super profile.
- Reject inode reads when the corresponding inode-bitmap bit is clear.
- Validate every direct data block and every intermediate indirect block for allocation and metadata exclusion before reading it; validate the final indirect data block too.
- Preserve sparse-file semantics: a zero data pointer remains a hole, while a nonzero pointer to an unallocated/reserved block is corrupt metadata.
- Add negative tests for free inodes, free data blocks, primary superblock, GDT, block bitmap, inode bitmap, inode table, and indirect-pointer blocks aimed at metadata/free blocks. Include a backup-superblock group case for the supported sparse-super profile.
- Apply the same validation to directory block traversal, lookup and readdir, and retest the VFS ext2 adapter / GPT-to-ext2 mount path.

### Validation status

- Baseline manual read: complete for all 669 lines of `services/storage/src/hios_ext2.c`; the 209-line parser test and VFS adapter/mount integration source were also inspected as corroborating context.
- Current-main source blob is unchanged from the immutable baseline.
- No new regression tests, build, sanitizer, fuzz, QEMU, OVMF or physical-storage run has been performed for this finding.
- FS-10 remains OPEN. This is owner-directed AI-assisted self-review, not independent third-party assurance; the finding is not owner-dispositioned.
