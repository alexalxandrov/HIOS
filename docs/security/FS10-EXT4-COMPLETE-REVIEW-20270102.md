# FS-10 baseline source review — ext4 backend full-file read and finding

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/storage/src/hios_ext4.c`  
**Git blob SHA:** `233e937581bd52e32afe4597d76312b16f70df66`  
**File size:** 92,603 bytes / 2,213 lines  
**Coverage:** lines `1-2213` (complete file-level manual read).

This completes the manual read of the immutable-baseline ext4 backend. It is PASS-1 source triage, not security sign-off, independent assurance, certification or formal verification.

## Trust boundary and reviewed functions

The backend parses an untrusted ext4 image supplied through a Block-device read callback. The VFS adapter resolves names/inodes using the backend and forwards ordinary file reads to `hios_ext4_read()`. The review covered superblock and journal binding, mount/probe, group and bitmap audit, inode lookup, extent trees, directory parsing, data reads, journal-inode validation, JBD2 plan validation and recovery snapshot construction.

## Finding HIOS-AUDIT-EXT4-001 — P2 — ordinary ext4 reads do not enforce inode/block allocation and metadata exclusion

**Status:** OPEN.  
**Baseline file:** `services/storage/src/hios_ext4.c`, blob `233e937581bd52e32afe4597d76312b16f70df66`.  
**Current-main confirmation:** commit `114737441ed190e5a662ea7a3104e7e83066eb5e`, current blob `8c0ec54530cff8b3c4c23f61de76e689e2983844`.

### Evidence

1. Ordinary inode lookup (`hios_ext4_inode_read`, baseline approximately lines 859-939) validates the inode number and group, reads the group descriptor and inode-table block, then parses the inode. It does not call the existing `inode_bitmap_is_set()` helper before returning the inode. That helper is used by the private journal-inode path, not the general inode-read path. Consequently, an inode whose allocation bit is clear can still be read by normal `lookup`, `readdir`, `stat` and file-read paths.
2. Ordinary file reads (`read_inode_bytes`, baseline lines 1196-1257) call `extent_map_block()` with `logical_block_limit == 0` and `validator == NULL`. This disables the external extent-index-node allocation/metadata check guarded by `logical_block_limit != 0` and does not run `journal_validate_physical_block()` on the final leaf data block.
3. The normal extent path still verifies extent-tree syntax, depth, logical ordering and that physical extents fall within the filesystem. It does not verify that ordinary data blocks are allocated in the block bitmap or that they avoid the primary/backup superblock, group descriptor, bitmap or inode-table blocks.
4. A stronger validator already exists: `journal_validate_physical_block()` checks physical range, group membership, group bitmap allocation, and excludes primary and backup superblock/GDT regions plus block bitmap, inode bitmap and inode-table blocks. `hios_ext4_inode_map_block()` already invokes it for external index blocks and final data blocks. The ordinary `read_inode_bytes()` path does not.
5. The special journal-inode path explicitly checks inode allocation and validates every journal extent/index block. The tests around `test_internal_journal_full_extent_map_rejections()` and `test_journal_rejects_primary_backup_and_reserved_metadata()` exercise this stricter journal-only path. The ordinary-file tests cover malformed extent syntax and out-of-range physical addresses, but not ordinary-file extents aimed at free blocks or reserved filesystem metadata, nor ordinary reads of an unallocated inode.
6. The VFS ext4 adapter (`services/vfs/src/hios_vfs_ext4_backend.c`, baseline blob `f14c253ad25d50cf219c38042ae090509b0b85ad`) calls `hios_ext4_inode_read()` during path resolution and calls `hios_ext4_read()` for regular-file data. The gap is therefore reachable through normal VFS operations, not only a private diagnostic API.

### Security impact and assumptions

A malformed or hostile on-disk filesystem can describe a regular file whose data extent points at a free block or at allocated metadata such as the primary superblock, GDT or inode table. The current ordinary read path can return those raw bytes as file contents. An inode whose bitmap bit is clear can likewise be parsed and exposed as a live file or directory. Depending on the filesystem image, this can disclose filesystem metadata, inode records or stale contents from blocks that are not allocated to the file.

This is a read-integrity and information-disclosure issue at the untrusted filesystem boundary. The evidence does not demonstrate code execution, privilege escalation or a write primitive. The severity is assessed P2 pending owner review and exact threat-model disposition.

### Required remediation

- Enforce inode bitmap allocation in the general `hios_ext4_inode_read()` path before returning inode metadata; reject unallocated inodes as corrupt metadata.
- Give `read_inode_bytes()` a nonzero logical block limit derived safely from the inode size.
- Validate every external extent-index block and every final physical data block with the existing allocation/metadata validator, using the second workspace block as bounded scratch and invalidating any cached bitmap view after it is overwritten with file data.
- Preserve the existing journal-specific semantics: JBD2 replay destinations may legitimately include metadata, so do not apply the ordinary file-data exclusion rules to journal plan targets.
- Add negative tests for an ordinary inode mapped to a free data block, primary superblock, GDT, inode table, an external extent node in a free block, and an inode whose allocation bit is clear. Verify mount/read outcomes and no data is returned.

### Validation status

- Baseline manual review: complete for all 2,213 lines of the exact blob above.
- Current-main confirmation: the same bypasses remain in the current ext4 source blob listed above.
- Existing tests were inspected selectively to establish the gap; no new regression test, build, sanitizer, fuzz, QEMU, OVMF or physical-storage run has yet been performed for this finding.
- This finding is not owner-dispositioned. FS-10 remains OPEN; this is owner-directed AI-assisted self-review, not independent third-party assurance.
