# HIOS read-only VFS directory handles

**Status:** host-testable namespace API with an ext2 backend adapter. This is not yet a directory RPC operation or a dedicated VFS service process.

## Contract

- Directory handles are fixed-capacity, generation-tagged tokens separate from regular-file handles.
- Opening a directory requires the resolved node to be a directory and the backend to expose the optional readdir callback.
- The backend cursor is opaque to the namespace. Each successful entry must advance it; end-of-directory is a distinct status.
- Returned names are bounded to 255 bytes, NUL-terminated, and rejected if they contain NUL or slash bytes. Entry types are limited to regular files and directories.
- Directory handles increment the mount's open-handle count. Unmount remains BUSY until both file and directory handles are closed.
- Closing a directory invalidates its token; stale generations are rejected.
- The ext2 adapter uses the bounded ext2 byte cursor and resolves each entry for type/size metadata. FatFs currently advertises no directory callback, so opendir returns UNSUPPORTED rather than pretending enumeration works.
- Access is serialized by the caller. No allocation, write support or physical device authority is added.

## Validation

The VFS host regression test covers ext2 root enumeration, nested fixture enumeration, entry metadata, end-of-directory, stale handles and busy-unmount behavior. The storage-host workflow already runs the VFS test with strict warnings, ASan/UBSan and CMake/CTest.

## Next integration

The next increment is to expose OPENDIR/READDIR/CLOSEDIR through the badge-bound VFS RPC policy, preserve per-client ownership and close directory handles on session revocation, then test the operations through the real seL4 Call/Reply endpoint. FatFs directory iteration remains a separate backend task.
