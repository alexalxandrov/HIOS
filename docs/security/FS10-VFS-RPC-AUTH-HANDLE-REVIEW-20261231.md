# FS-10 complete source review — VFS RPC authorization and handle lifecycle

**Review date:** 2026-12-31 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted technical self-review.  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**File:** `services/vfs/src/hios_vfs_rpc.c`  
**Baseline blob SHA:** `e2d54a1183ace9d218727e9cecfe62800840b55b`  
**Inventory length:** 874 lines / 35,060 bytes (873 source lines plus terminal line break).  
**Review coverage:** source lines 1–873, in consecutive ranges 1–220, 221–440, 441–660 and 661–873.  
**Disposition:** complete initial manual read; not security sign-off.

## Scope reviewed

The complete RPC service implementation was inspected: generation-tagged session and file/directory tokens; server/session validity checks; badged caller authentication; handle ownership; file/dir retirement; server initialization; client grant/revoke; wire envelope validation; per-client handle quota; request snapshotting; sequence/replay control; namespace dispatch for STAT, OPEN, READ, CLOSE, OPENDIR, READDIR, CLOSEDIR, CREATE, MKDIR, WRITE, APPEND, TRUNCATE, RENAME, UNLINK, RMDIR and SYNC.

## Observations

1. A session token selects a fixed client slot/generation but is not authority by itself: dispatch also requires the out-of-band caller badge to match the active client slot. A packet cannot supply its own effective badge.
2. Request and response buffers must not overlap each other, the server, or namespace state. The request is copied into a local fixed-size snapshot before client-controlled fields are parsed. Wire magic/version, sequence, session, reserved field, path lengths, data lengths and opcode-specific field combinations are validated before dispatch.
3. Per-client sequence numbers are strictly monotonic; stale/replayed sequence values are rejected. The sequence is consumed before rights/path/opcode execution, so an operation-level permission denial cannot be replayed with the same sequence.
4. File and directory handles carry slot, generation and type information. Every use checks that the handle is active, current-generation and owned by the calling client generation. Close/revoke retires handle generations, and exhausted generations permanently retire slots rather than wrap.
5. The server applies a per-client rights mask at each operation. OPEN additionally checks READ/WRITE rights implied by open mode; READ/WRITE/APPEND re-check the handle owner and open mode; directory operations check their own rights. Revoke attempts to close every client-owned file/directory handle before disabling the client and advancing/retiring its generation.
6. The baseline path-scope check only checked that the canonical path resolved to the granted namespace mount ID. It did **not** enforce a per-application path prefix. This is a concrete policy limitation when PM manifests carry a subdirectory mount scope on a broader namespace mount. The D2 implementation on PR #165 adds path-prefix grants and component-boundary checks in the working branch; that future diff is not retroactively treated as present in this immutable-baseline review.
7. RENAME has two path inputs. The baseline dispatch checks both supplied paths against the mount-level session scope before the operation. The D2 working-branch regression tests extend this to ensure both source and destination remain within a per-app prefix.
8. No new independently confirmed vulnerability is opened from this source read. The mount-only scope limitation is tracked as an FS-09 PM-3 policy-integration requirement and is addressed by the path-prefix work in PR #165; it is not silently marked closed until exact-head tests and Bootstrap integration pass.

## Finding disposition

- No new security finding is opened from this complete read.
- Existing IPC-001 remains separate: this file implements policy dispatch, while the synchronous seL4 transport and downstream FS proxy have their own blocking behavior.
- The file remains CARRIED FORWARD - COMPLETE; the read is source coverage, not final security sign-off.

## Validation limits

This record is a complete source read on the immutable baseline. It does not claim a new compile, sanitizer, fuzz, QEMU, OVMF, hosted refinement, formal-proof or physical-target result for this file. FS-10 remains OPEN; this is owner-directed AI-assisted self-review, not independent third-party assurance or certification.
