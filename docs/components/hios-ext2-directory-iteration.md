# HIOS bounded ext2 directory iteration

**Status:** host-testable read-only storage primitive. This is not yet a VFS directory handle or an IPC operation.

## API

`hios_ext2_readdir` enumerates one entry at a time from a directory inode. The caller starts with byte cursor zero and feeds back the returned next cursor. The API returns the inode number, ext2 file type when the FILETYPE feature is present, and a bounded NUL-terminated name. Deleted entries are skipped. End-of-directory is a distinct non-error status.

## Bounds and validation

- Uses the existing validated ext2 volume and two-block caller-owned workspace.
- Validates directory inode type, cursor range, block mapping, record alignment/length, name length and inode bounds.
- Rejects records that cross the valid portion of a filesystem block.
- Does not follow symlinks, allocate memory, retain hidden state or mutate the volume.
- A cursor is an opaque continuation value for the same directory; callers should only reuse cursors returned by this API.
- No physical device authority is added. The existing block-device read callback remains the only storage boundary.

## Validation

The existing VFS/storage host test now enumerates the synthetic ext2 root and nested directory, verifies names/inodes/types and terminal cursor behavior, and checks out-of-range cursors, regular-file rejection and undersized workspace. The storage workflow already runs this test under strict compiler warnings, ASan/UBSan and CMake/CTest.

## Next integration

The next increment is to extend the generic VFS backend contract with bounded directory enumeration, add generation-tagged directory handles to the namespace, and then expose directory-open/read/close through the badge-bound RPC policy and seL4 transport. That work must preserve per-client ownership, replay protection, revocation cleanup and mount busy semantics.
