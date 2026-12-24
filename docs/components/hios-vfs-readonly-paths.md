# HIOS read-only VFS path resolver

**Status:** bounded host-testable path lookup and regular-file read prototype over the ext2 reader.

## Implemented behavior

- Absolute paths only, bounded to 1024 bytes and 32 directory components.
- Repeated separators are collapsed. `.` is ignored and `..` pops a directory stack but never escapes above the mounted root.
- Component length is bounded by ext2's 255-byte name limit.
- Every traversed component is resolved through the ext2 directory reader and inode metadata is checked. Directories and regular files are accepted; symlinks and other inode types are explicitly unsupported.
- A trailing slash requires a directory. A regular file cannot be traversed as a directory.
- Regular files can be read by absolute path and 64-bit offset.
- No heap allocation, mutable filesystem operation, directory enumeration, file descriptor table or permission policy is present.

## Memory and trust boundaries

The VFS borrows an already validated ext2 volume and caller-owned scratch space. It rejects overlap between the caller's path/destination memory and its scratch buffer, and rejects workspace overlap with the volume descriptor. The ext2 layer revalidates its volume descriptor on each read. There is no symlink following, so path resolution cannot be redirected through symlink loops or escape via link targets.

## Not implemented

No write/create/unlink/rename, metadata updates, mount namespaces, multiple mounts, permission checks, ACLs, ownership policy, hard-link semantics, directory enumeration, UTF-8 validation, Unicode normalization, symlink support, page cache or IPC service. This is not yet the system root service.

## Validation

Synthetic ext2 fixtures exercise root and nested paths, dot/dot-dot handling, root clamping, repeated separators, not-found, not-directory, trailing slash, long paths, regular-file reads and scratch alias rejection. Strict GCC, ASan/UBSan and CMake/CTest run in CI.
