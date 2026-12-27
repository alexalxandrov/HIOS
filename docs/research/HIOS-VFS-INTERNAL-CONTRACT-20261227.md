# HIOS internal VFS contract v1

- Status: **FS-02 COMPLETE (2026-12-27): host, QEMU and UEFI/OVMF exit gates passed**
- Date: 2026-12-27
- Scope: internal kernel/service contract for the current read-only VFS stack
- Related: ADR-0009, FS-00 baseline audit, FS end-to-end roadmap, `hios_vfs.h`, `hios_vfs_namespace.h`, `hios_vfs_rpc.h`

This document records the current bounded VFS behavior and the decisions needed to make the low-level path layer, namespace, backends and RPC service agree. It is not a public ABI promise. Write operations, persistent storage and crash recovery are explicitly outside v1.

## 1. Authority and execution model

- The VFS namespace and backend objects are owned by the VFS service. Client packets never supply trusted rights or an IPC badge.
- The kernel-received endpoint badge is out-of-band transport metadata and is matched to a session created by the trusted control plane.
- A session token selects a slot/generation; it is not authority without the matching badge.
- Client sessions receive rights only through trusted `grant_client` setup. There is no client RPC for granting or revoking rights.
- The v1 service is single-threaded and serialized. Namespace/backend callbacks are not re-entrant and contain no locks or heap allocation.
- Backend operation tables and contexts are borrowed. They must remain alive and unchanged while mounted and until every file/directory handle is closed and unmount succeeds.

## 2. Path contract

### 2.1 Canonical namespace paths

All namespace and RPC paths are length-delimited byte strings, not NUL-terminated wire strings. The namespace requires a canonical absolute path:

- Root is exactly `/`.
- Non-root paths begin with one `/` and contain non-empty components.
- Repeated separators, trailing separators, `.`, `..`, relative paths, embedded NUL, backslash, colon and C0 control bytes are rejected.
- The namespace does not normalize or repair paths. It rejects aliases instead.
- Maximum full path length: 1024 bytes.
- Maximum component count: 32.
- Maximum generic component length: 255 bytes.
- Mount path maximum: 128 bytes.
- Mount root `/` is allowed; a non-root mount path follows the same canonical component rules.

The shared internal validator now enforces this policy in both low-level VFS lookup and namespace/RPC paths, including DEL (0x7f). Regression tests cover the rejected forms through both low-level and namespace entry points.

### 2.2 Encoding and case

The internal path contract is byte-oriented. It does not currently promise UTF-8:

- ext2 names are treated as filesystem-provided byte sequences.
- The pinned FatFs configuration uses code page 866, disables long-file-name support (`FF_USE_LFN=0`) and therefore exposes the short-name path subset.
- The namespace does not perform Unicode normalization, case folding or locale conversion.
- Lookup case behavior is backend-defined: ext2 remains byte/case-sensitive; FAT follows the pinned FatFs short-name semantics.
- A future UTF-8/Unicode contract requires explicit conversion policy and FatFs configuration change; it must not be inferred from the current `char *` API.

### 2.3 Root confinement and mount-relative paths

- `..` is rejected before mount resolution; it is never used to escape a mount.
- Mount resolution selects the longest matching mount prefix and requires a component boundary. For example, `/sub` matches `/sub/file` but not `/submarine/file`.
- A nested mount overrides its parent only for paths within the nested mount boundary.
- The backend receives a canonical path relative to its mounted root. A request for the mount point itself maps to backend root `/`.
- Low-level `hios_vfs_lookup`, namespace and RPC now share the same canonical path validator. The ext2 directory adapter obtains entry metadata directly by inode, so it can enumerate on-disk `.` and `..` entries without constructing non-canonical lookup paths.

## 3. Mount contract

- Fixed capacity: 8 mount slots.
- A mount is read-only in v1. The backend contract has `stat`, `read` and optional directory callbacks; no write/create/remove/rename/format operation exists.
- Mount paths are canonical absolute paths. Exact duplicate mount paths return `HIOS_VFS_ALREADY_MOUNTED`.
- Nested mount paths are allowed. Resolution is longest-prefix with a component-boundary check.
- Mount identity is a generation-tagged token containing slot identity and generation. A stale token cannot unmount a later occupant of the same slot.
- Mount generation increments after successful unmount. A slot is permanently retired at generation exhaustion rather than wrapping.
- `open_handles` counts both file and directory handles. Unmount returns `HIOS_VFS_BUSY` until all such handles are closed.
- Successful unmount clears the path, callbacks and context before advancing generation.
- The backend and its context are borrowed, not copied or owned by the namespace.

## 4. File and directory objects

### 4.1 Namespace handles

- Fixed capacity: 16 file handles and 16 directory handles.
- File handles identify regular files only; opening a directory as a file returns `HIOS_VFS_NOT_REGULAR`.
- Namespace file and directory handle generations are 31-bit because bit 63 tags directory tokens; a slot retires at generation `0x7fffffff` rather than wrapping. Mount tokens use the same 31-bit generation ceiling.
- Directory handles are distinct from file handles and carry a directory tag plus generation/slot identity.
- Every handle is bound to the mount slot and mount generation that created it.
- Close/closedir retires the handle generation. Reuse never revives an old token.
- A stale, wrong-type or closed token returns `HIOS_VFS_STALE_HANDLE`.
- Backend directory state is handle-owned and bounded to 512 bytes; a backend directory adapter must fit this fixed buffer.

### 4.2 Read and enumeration semantics

- File reads are read-only and bounded by caller-provided capacity.
- A read at or beyond EOF succeeds with `bytes_read == 0`; short reads are valid.
- Directory enumeration returns one entry per call. End of enumeration is `HIOS_VFS_END_OF_DIRECTORY`, not an empty successful entry.
- Directory entries contain a regular/directory type, size, flags and a bounded name (1..255 bytes plus NUL terminator).
- Symlink following is unsupported in the current ext2 VFS layer. Unsupported inode types fail closed.
- A mount remains busy while either a file or directory handle is open.

## 5. RPC/session contract

- Maximum active client sessions: 8.
- A nonzero kernel-derived badge is bound to each session by trusted setup.
- Session, file and directory tokens are generation-tagged. Session generations are 32-bit and retire at `UINT32_MAX`; file and directory RPC handle generations are 31-bit and retire at `0x7fffffff`. File and directory RPC handles are owner-bound to both client slot and client generation.
- Session revoke closes every RPC-owned file and directory handle before retiring the session; it clears rights and advances/retire the generation.
- Rights are independent bits: `STAT`, `OPEN`, `READ`, `CLOSE`, `OPENDIR`, `READDIR`, `CLOSEDIR`. There are no write, create, remove, rename or mount-admin rights in v1.
- Request envelope requires the fixed magic/version, nonzero sequence/session, zero reserved words and bounded path length.
- Path is meaningful only for `STAT`, `OPEN` and `OPENDIR`. `READ` requires a nonzero handle and 1..256 bytes. Other handle operations require a nonzero handle and no path/data payload.
- Request sequence must be strictly greater than the previous authenticated sequence for that session. It need not be contiguous. A replay or lower sequence is rejected.
- A syntactically valid, authenticated request consumes its sequence even if the requested right is absent or the namespace operation fails. Invalid envelopes and unauthenticated badges do not consume it.
- RPC read payload maximum: 256 bytes.
- The service snapshots the fixed request packet before validating client-controlled fields.
- Dispatch validates that request and response buffers are disjoint from one another and from server/namespace storage. Overlap is rejected with transport status `HIOS_VFS_RPC_BAD_ARGUMENT` before packet snapshot or response initialization. Server initialization likewise rejects overlapping server/namespace objects.

## 6. Metadata, errors and output semantics

### 6.1 Metadata v1

- Generic namespace node metadata is `type`, `size` and opaque backend `flags`; directory entries add a bounded byte-name and `name_length`.
- `flags` are not portable POSIX mode or permission bits. ext2 inode flags and FAT attributes retain backend-specific meanings; callers must not interpret them as a common permission model.
- The low-level ext2 `hios_vfs_stat_t` exposes its inode number. The generic namespace/RPC node does not promise a cross-backend stable object ID: FatFs v1 does not expose a portable stable file ID.
- FatFs supplies packed FAT date/time values, but the VFS adapter intentionally does not publish them as portable timestamps. No owner/group, ACL, POSIX mode, birthtime or normalized timestamp contract exists in v1.
- This is an explicit bounded v1 contract, not an accidental omission. A common stable ID/timestamp/permission extension is deferred until the writable filesystem and its identity/durability semantics are selected.

### 6.2 Backend status mapping

- ext2: `NOT_FOUND`, `NOT_DIRECTORY`, `NOT_REGULAR`, `UNSUPPORTED`, `BUFFER_TOO_SMALL` and `BAD_ARGUMENT` map to their same-named VFS categories; `BLOCK_ERROR` maps to `IO_ERROR`; `BAD_SUPERBLOCK`, `OUT_OF_RANGE` and `CORRUPT_METADATA` map to `CORRUPT`. Unknown ext2 statuses fail closed as `CORRUPT`. Directory EOF is handled by the directory adapter as `END_OF_DIRECTORY`.
- FatFs: `BAD_ARGUMENT`, `BAD_PATH`, `NOT_FOUND`, `NOT_DIRECTORY`, `BUFFER_TOO_SMALL`, `IO_ERROR`, `UNSUPPORTED` and `BUSY` map to their corresponding VFS categories; `NOT_MOUNTED` maps to `NO_MOUNT`; `NO_FILESYSTEM`, `GPT_ERROR` and `CORRUPT` map to `CORRUPT`; read-only mutation status maps to `UNSUPPORTED`. Unknown FatFs statuses fail closed as `CORRUPT`.
- Transport/RPC status is separate from namespace operation status. A denied operation may have transport status `OK` while the response carries `HIOS_VFS_PERMISSION_DENIED`.
- File EOF is `OK + bytes_read=0`; directory EOF is `END_OF_DIRECTORY`.

### 6.3 Buffer ownership and output guarantees

- `hios_vfs_init` rejects overlap among its VFS object, volume descriptor and workspace. Low-level lookup/read reject result or destination overlap with path and VFS/volume/workspace storage.
- Namespace mount/stat/open/opendir reject the input/output overlap they could otherwise retain or overwrite. Namespace storage must remain disjoint from caller buffers.
- Namespace `stat` stages backend output in a local candidate and publishes the node only after a successful status and valid node type; on backend error or invalid type the caller's result remains unchanged.
- Namespace `read` sets `bytes_read=0` before dispatch and keeps it zero on error. A backend may have partially modified the destination before reporting an I/O error; callers must discard that buffer on error.
- Directory enumeration stages and validates each candidate before publishing it. RPC dispatch snapshots the fixed request packet before parsing client-controlled fields.
- Session revoke is the authoritative cleanup boundary for RPC-owned handles. Service restart invalidates sessions and all client-visible handles through generation advancement. No pre-restart token may become valid again.
- Supervisor timeout is a lifecycle deadline, not cancellation of synchronous IPC. Resources are not reused until the old service is quiescent and capabilities/pages are revoked.

## 7. FS-02 implementation checkpoint

**Status: COMPLETE (100%) — 2026-12-27.** The internal contract is aligned with the implementation and the required host, sanitizer, CMake/CTest, QEMU and UEFI/OVMF gates have passed.

1. **Canonical path policy — RESOLVED:** low-level VFS and namespace/RPC use the shared validator. Repeated separators, dot/dot-dot, trailing slash, NUL, backslash, colon, C0 and DEL are rejected. ext2 directory iteration reads child metadata by inode without non-canonical lookup paths.
2. **Mount/file/directory generation exhaustion — RESOLVED:** all namespace/RPC token pools retire at their encoded generation ceiling; tests verify the next allocation uses a different slot.
3. **Fixed-pool exhaustion and rollback — RESOLVED:** tests fill 8 namespace mounts, 16 namespace file handles, 16 namespace directory handles, 8 RPC clients and both 16-entry RPC handle tables. Failed RPC handle allocation closes the temporary namespace object.
4. **Read-only rights and ownership — RESOLVED:** STAT-only clients are denied all six other operations; the all-rights client exercises every supported operation. File and directory tokens are bound to client slot and generation; peer use is denied; revocation closes owned handles. Unknown rights bits and duplicate active badges are rejected.
5. **Encoding and backend constraints — RESOLVED for v1:** ext2 tests confirm byte/case-sensitive lookup and a non-UTF-8 high-byte name. FatFs tests confirm the pinned code-page-866 short-name path, directory display, ASCII case-insensitive lookup and LFN-disabled 8.3 constraints. The namespace does not convert or normalize Unicode.
6. **Buffer ownership/aliasing — IMPLEMENTED:** low-level VFS, namespace and RPC reject overlapping input/output and protected-storage ranges. RPC server initialization rejects overlapping server/namespace objects; dispatch rejects packet overlap with server/namespace and request/response overlap. Tests cover partial overlap and stat output preservation.
7. **Metadata and errors — CONTRACTED:** generic v1 metadata is type/size/opaque backend flags; stable ID, portable timestamps and permission semantics are explicitly deferred. ext2 corrupt-metadata and block-I/O errors are tested through VFS mapping. FatFs missing-path and unmounted-volume statuses are tested through the namespace adapter.
8. **Host evidence:** Storage Host Core [#52136396877](https://github.com/alexalxandrov/HIOS/actions/runs/52136396877) passed with VFS 242 assertions, RPC 145 assertions/0 failures, ASan/UBSan, FatFs integration and CMake/CTest 6/6. The VFS implementation and test files remained unchanged from that host-tested revision through current integration checkpoint `577c4d4`.
9. **QEMU and Supervisor evidence:** QEMU [#52141813827](https://github.com/alexalxandrov/HIOS/actions/runs/52141813827) passed on `577c4d4`: 10/10 cold boots, both isolated VFS clients, Supervisor timeout/rollback and all six fault-injection scenarios.
10. **UEFI/OVMF evidence:** UEFI/GRUB2/OVMF [#52141813915](https://github.com/alexalxandrov/HIOS/actions/runs/52141813915) passed on `577c4d4`: 10/10 cold boots, GOP banner readback (588 pixels), full-color desktop and PS/2 keyboard/mouse event-path tests.
11. **CI observability correction:** the prior OVMF false negative [#52136396844](https://github.com/alexalxandrov/HIOS/actions/runs/52136396844) came from serial characters emitted concurrently by multiple TCBs; strings could interleave even though the synchronized shared-page results showed both clients had completed revocation/unmount. Those per-TCB debug prints were removed, and CI now checks the root-side result after it validates both client/service terminal states. The corrected exact-checkpoint QEMU and OVMF workflows passed.

**FS-02 exit gate: COMPLETE.** No physical storage, DMA/IRQ/MMIO/PCI/NVMe authority, disk writes or Docker were used. Next: FS-03, the isolated block-service contract. The permanent writable filesystem format remains undecided and requires explicit owner acceptance.

## 8. Explicitly deferred

- Writable opens, create/remove/rename, metadata mutation, mount-admin RPC.
- FAT long filenames, UTF-8 conversion and Unicode normalization.
- Symlink traversal, hard-link policy beyond filesystem inode identity, ACLs and POSIX permission enforcement.
- Persistent block service, write ordering/flush, journaling, crash recovery, fsck and durability guarantees.
- Concurrent namespace/backend access and worker queues.
- Public stable ABI; the current packet remains internal and versioned.

## 9. FS-02 exit gate

**COMPLETE (2026-12-27).** This contract matches the implementation and API comments; low-level VFS, namespace and RPC enforce one canonical path policy; host tests cover path rejection, mount-prefix boundaries, handle ownership/generation, EOF, rights mismatch, replay, capacity exhaustion and revocation cleanup; ext2/FatFs read-only behavior remains compatible; Storage Host Core, ASan/UBSan, CMake/CTest, 10/10 QEMU and 10/10 UEFI/OVMF validation passed on the documented source/test checkpoints.

