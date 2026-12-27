# HIOS internal VFS contract v1

- Status: **FS-02 working contract; implementation alignment in progress**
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
- Request and response buffers must be disjoint from one another and from server/namespace storage for the duration of dispatch.

## 6. Error and lifecycle semantics

- Namespace status codes are stable internal categories: invalid argument/path, bounds/depth, not found/not directory/not regular, unsupported/corrupt, buffer/IO, busy/no mount/stale handle, duplicate mount/no capacity/permission denied/end-of-directory.
- Transport/RPC status is separate from the namespace operation status. A denied operation may have transport status `OK` while the response carries `HIOS_VFS_PERMISSION_DENIED`.
- File EOF is `OK + bytes_read=0`; directory EOF is `END_OF_DIRECTORY`.
- Session revoke is the authoritative cleanup boundary for RPC-owned handles.
- Service restart invalidates sessions and all client-visible handles through generation advancement. No pre-restart token may become valid again.
- Supervisor timeout is a lifecycle deadline, not cancellation of synchronous IPC. Resources are not reused until the old service is quiescent and capabilities/pages are revoked.

## 7. Current implementation deltas to close in FS-02

1. **Canonical path policy — RESOLVED:** low-level `hios_vfs_lookup` and namespace/RPC call one shared validator. Repeated separators, dot/dot-dot, trailing slash, NUL, backslash, colon, C0 and DEL are rejected. The ext2 directory adapter obtains child metadata by inode, preserving on-disk `.`/`..` entries without non-canonical path traversal.
2. **Mount/file/directory generation exhaustion — RESOLVED:** namespace mount, file and directory slots retire at their encoded generation ceiling. RPC session slots retire at `UINT32_MAX`; RPC file/directory slots retire at `0x7fffffff`. Tests exercise all six cases and verify the next allocation uses another slot.
3. **Fixed-pool exhaustion — RESOLVED:** tests fill all 8 namespace mount slots, 16 namespace file handles, 16 namespace directory handles and 8 RPC client slots. White-box tests also saturate all 16 RPC file/directory table slots, verify `NO_CAPACITY`, and verify the temporary namespace object is closed on allocation rollback.
4. **Read-only rights matrix — RESOLVED:** STAT-only clients may STAT and are denied OPEN, READ, CLOSE, OPENDIR, READDIR and CLOSEDIR. The all-rights client exercises every supported operation. Unknown rights bits are rejected; no write/admin operation is part of v1.
5. **Encoding and backend constraints — PARTIALLY RESOLVED:** contract is byte-oriented, not UTF-8. ext2 tests confirm case-sensitive lookup and acceptance of high-byte path data at the VFS parser boundary. FatFs v1 remains 8.3/code-page-866 only with LFN disabled; add a direct FatFs case/code-page regression and document per-backend limits.
6. **Ownership/aliasing and metadata — IN PROGRESS:** transport buffer disjointness and request snapshot are enforced; document exact output-preservation guarantees, node/dirent metadata and backend error mapping. Stable identity is ext2 inode-backed; FatFs v1 does not yet expose a portable stable file ID.
7. **Host evidence:** Storage Host Core [#52133068485](https://github.com/alexalxandrov/HIOS/actions/runs/52133068485) passed on `f8ea079`: VFS 222 assertions, RPC 140 assertions/0 failures, ASan/UBSan, FatFs integration and CMake/CTest 6/6. The later encoding assertions are covered by [#52132969397](https://github.com/alexalxandrov/HIOS/actions/runs/52132969397). QEMU [#52132359125](https://github.com/alexalxandrov/HIOS/actions/runs/52132359125) passed on the same executable source tree; subsequent changes were test/documentation-only.


## 8. Explicitly deferred

- Writable opens, create/remove/rename, metadata mutation, mount-admin RPC.
- FAT long filenames, UTF-8 conversion and Unicode normalization.
- Symlink traversal, hard-link policy beyond filesystem inode identity, ACLs and POSIX permission enforcement.
- Persistent block service, write ordering/flush, journaling, crash recovery, fsck and durability guarantees.
- Concurrent namespace/backend access and worker queues.
- Public stable ABI; the current packet remains internal and versioned.

## 9. FS-02 exit gate

FS-02 is complete only when:
- This contract matches the code and all public-internal comments.
- Low-level VFS, namespace and RPC enforce one canonical path policy.
- Host tests cover canonical path rejection, mount prefix boundaries, handle ownership/generation, EOF, rights mismatch, replay, capacity exhaustion and revocation cleanup.
- Existing read-only ext2/FatFs backend behavior remains compatible.
- Host, ASan/UBSan and CMake/CTest gates pass.

