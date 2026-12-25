# HIOS read-only VFS directory handles

**Status:** host-testable namespace API with an ext2 backend adapter. This is not yet a directory RPC operation or a dedicated VFS service process.

## Contract

- Directory handles are fixed-capacity, generation-tagged tokens separate from regular-file handles.
- Opening a directory requires the resolved node to be a directory and the backend to expose the optional readdir callback.
- Each directory handle owns an aligned, fixed-size backend state block. ext2 stores its inode/cursor; FatFs stores its open DIR/FILINFO state. The namespace does not interpret backend state.
- Returned names are bounded to 255 bytes, NUL-terminated, and rejected if they contain NUL or slash bytes. Entry types are limited to regular files and directories.
- Directory handles increment the mount's open-handle count. Unmount remains BUSY until both file and directory handles are closed.
- Closing a directory invalidates its token; stale generations are rejected. Directory tokens carry a distinct high-bit type tag, so file tokens cannot be accepted by directory APIs and vice versa.
- The ext2 adapter uses the bounded ext2 byte cursor and resolves each entry for type/size metadata. The FatFs adapter uses its native open/next/close API and returns bounded 8.3 names under the current FF_USE_LFN=0 configuration.
- Access is serialized by the caller. No allocation, write support or physical device authority is added.

## Validation

The VFS host regression test covers ext2 root enumeration, nested fixture enumeration, entry metadata, end-of-directory, stale handles and busy-unmount behavior. The FAT32 synthetic image test also enumerates the root through the VFS namespace and verifies that close releases the backend directory object. The storage-host workflow already runs the VFS test with strict warnings, ASan/UBSan and CMake/CTest.

## Next integration

The directory operations are now exposed through the badge-bound VFS RPC policy with per-client ownership and session-revocation cleanup; the dedicated seL4 Call/Reply endpoint integration is being validated separately. FatFs directory iteration remains a separate backend task.
