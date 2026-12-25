# HIOS read-only VFS RPC

**Status:** host-tested badge-bound policy core and bootstrap seL4 endpoint prototype. The RPC receiver is still temporarily hosted by the bootstrap root task; it is not yet a separately isolated VFS service TCB.

## Operations

| Opcode | Operation | Request fields | Response |
|---|---|---|---|
| STAT | Read metadata | canonical path | node type, size, flags |
| OPEN | Open regular file | canonical path | generation-tagged file token |
| READ | Bounded read | file token, offset, length (1–256 bytes) | bytes read and data |
| CLOSE | Close file | file token | status |
| OPENDIR | Open directory | canonical path | typed directory token |
| READDIR | Read next entry | directory token | name, type, size, flags; explicit END_OF_DIRECTORY |
| CLOSEDIR | Close directory | directory token | status |

Directory handles are per-session and fixed-capacity. Session revocation closes all open files and directories before invalidating the session. File and directory tokens use distinct high-bit type tags, so a file token cannot be reinterpreted as a directory token or vice versa.

## Security and protocol rules

- The caller badge is taken from kernel IPC receive metadata on a dedicated VFS endpoint. The client's endpoint capability is minted with CanWrite and CanGrantReply, permitting Call/Reply while binding the badge. The badge is never accepted from the shared packet.
- The VFS endpoint is separate from the legacy service request/response and monitor/fault endpoints.
- The isolated client uses explicit-register seL4_CallWithMRs; the root receiver uses the one-shot kernel reply capability via seL4_Reply. There is no blocking response-endpoint send.
- Receive polling has a finite invariant-TSC deadline and poll budget, yields at child priority, and restores root priority on every exit.
- Session generation, badge ownership, rights and strictly increasing sequence are validated before dispatch. Replayed requests are rejected.
- Request and response are fixed-width shared-page structures; reads are capped at 256 bytes and directory names at 255 bytes.
- The policy core is read-only and serialized. Physical storage, device authority, and concurrent server execution are not implied.

## Validation

Host tests cover authorization, rights, replay, file ownership, directory ownership, token type separation, EOF, close, and session revocation of both file and directory handles. The disposable QEMU path exercises STAT/OPEN/READ/CLOSE/OPENDIR/READDIR/CLOSEDIR and replay rejection over the dedicated endpoint. No physical hardware qualification is claimed.
