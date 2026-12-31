# FS-10 AI-led review checkpoint — VFS, RPC and File Manager boundary

**Review date:** 2026-12-31 UTC  
**Reviewer:** ChatGPT GPT-6, owner-assigned AI-assisted technical self-review. This is not an independent third-party audit, certification, formal verification, or guarantee of safety.  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Baseline tree:** `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`

## Scope and complete-file coverage

Sixteen additional files were read completely at the immutable baseline: **4,343 lines**. Together with the prior 10 reviewed files / 1,931 lines, the recorded unique coverage is **26 files / 6,274 lines**. All inventory updates below are against the immutable baseline, not the current PM-3 feature branch.

| File | Baseline blob SHA | Lines | Status |
|---|---|---:|---|
| `bootstrap/child/hios_vfs_service.c` | `efe5827f356e7a5149eb95055ee81aa333d468c3` | 441 | PASS 1 — manual read; no sign-off |
| `bootstrap/child/hios_vfs_service.h` | `008a5ac1628c681ba1e279d189ce407778b7deb0` | 8 | PASS 1 — manual read; no sign-off |
| `bootstrap/child/hios_fs_service_proxy.c` | `00f307c194526ccbb0da786339bc2787efcfbc4e` | 88 | PASS 1 — manual read; no sign-off |
| `bootstrap/include/hios_vfs_rpc_transport.h` | `811e77f55e54b38a7268fac4d1c93e348ce02533` | 41 | PASS 1 — manual read; no sign-off |
| `services/vfs/src/hios_vfs.c` | `1742a8796802e66e2dd9da5f1938e0b0aff2bc0b` | 152 | PASS 1 — manual read; no sign-off |
| `services/vfs/src/hios_vfs_internal.h` | `0eddb9463333c746d75e49fc87bedaaf456d9dd2` | 51 | PASS 1 — manual read; no sign-off |
| `services/vfs/src/hios_vfs_namespace.c` | `065d717492d777bfbfd41f6598aa8fffdafb2c25` | 865 | PASS 1 — manual read; no sign-off |
| `services/vfs/src/hios_vfs_rpc.c` | `e2d54a1183ace9d218727e9cecfe62800840b55b` | 874 | PASS 1 — manual read; no sign-off |
| `services/vfs/src/hios_vfs_rpc_client.c` | `884e96a4bbd81360a91e2da8e2dec7f1b9f791a8` | 535 | PASS 1 — manual read; no sign-off |
| `services/vfs/src/hios_vfs_rpc_sel4_transport.c` | `e8cbbcf1654c6c596805763faac4a50414244d56` | 101 | PASS 1 — manual read; no sign-off |
| `services/vfs/src/hios_vfs_file_manager.c` | `f7de5ca600ee1d8f1532ce55ff52f5ffe5996475` | 461 | PASS 1 — manual read; no sign-off |
| `services/vfs/include/hios_vfs_rpc.h` | `f464ca7b51571f842a2d2493aab8c6e674bd2cac` | 208 | PASS 1 — manual read; no sign-off |
| `services/vfs/include/hios_vfs_namespace.h` | `9823a5d858caf29546b92aff59a9eda6887df4ee` | 245 | PASS 1 — manual read; no sign-off |
| `services/vfs/include/hios_vfs_rpc_client.h` | `68dab1ddf771338e87dda18d38eb2034c136c71d` | 149 | PASS 1 — manual read; no sign-off |
| `services/vfs/include/hios_vfs_rpc_sel4_transport.h` | `b6e788bfbcbc496cb0bcbb40d7b5e8e9f3eda576` | 35 | PASS 1 — manual read; no sign-off |
| `services/vfs/include/hios_vfs_file_manager.h` | `7e8fabc9fe134209d871b562f0f545b681165d03` | 89 | PASS 1 — manual read; no sign-off |

**Method:** complete-file manual source/header review against exact baseline blobs. Reviewed canonical-path parsing, longest-prefix mount resolution, mount-protection rules, mount and handle generations, RPC envelope validation, per-client badge/session matching, monotonic request sequences, path-scoped mount rights, per-client handle ownership and quotas, revoke cleanup, client fail-closed behavior, seL4 Call/Reply envelope checks, and the bounded File Manager model. Cross-referenced the baseline Bootstrap VFS endpoint construction and the existing host tests. No static-analysis, fuzz, full seL4 adversarial-runtime, physical-target, formal-proof, or independent third-party audit is claimed in this checkpoint.

## Positive controls observed

- RPC authorization uses the kernel-derived endpoint badge as well as the session token; the packet's token alone is not treated as authority (`services/vfs/src/hios_vfs_rpc.c:84-103`).
- The server snapshots the request before validation and rejects request/response aliases with the server and namespace objects (`hios_vfs_rpc.c:482-509`).
- Request validation bounds path and data sizes, validates opcode-specific field combinations and reserved fields, enforces monotonically increasing per-session sequences, checks path-to-mount scope, checks per-operation rights, and binds file/directory handles to the owning client generation (`hios_vfs_rpc.c:314-401, 511-546, 565-870`).
- Revocation closes outstanding file and directory handles, clears rights/badge/scope and increments or retires the client generation (`hios_vfs_rpc.c:266-312`).
- Namespace lookup validates canonical absolute paths, rejects dot/dot-dot, separators and control bytes, resolves the longest matching mount prefix, protects mount roots, prevents cross-mount rename, and uses generations for mount and handle tokens (`hios_vfs_internal.h:13-50`; `hios_vfs_namespace.c:67-114, 235-257, 593-610, 763-797`).
- The client consumes sequence numbers before exchange and poisons itself on transport or malformed-response failure, accounting for ambiguous lost replies (`hios_vfs_rpc_client.c:42-88`). The seL4 adapter checks the active marker, session, page cookie, reply label/length/extra-cap count, and transport status (`hios_vfs_rpc_sel4_transport.c:13-59`).
- The File Manager model uses bounded in-memory state and the RPC client; its own header explicitly says it is UI-independent and does not claim crash-atomic multi-operation saves. It is not evidence of a registered native GUI application.

## Finding — OPEN, not an exploit reproduction

### HIOS-FS10-VFS-001 — P2 — VFS session identity is not bound to a service incarnation

**Locations:** `services/vfs/src/hios_vfs_rpc.c:23-26, 190-211, 244-263`; `bootstrap/child/hios_vfs_service.c:224-230, 275-298, 317-322`; Bootstrap endpoint construction cross-reference: `bootstrap/src/main.c:5295-5301, 5513-5524`.

The RPC session token consists only of the client's slot generation and slot index. Each fresh `hios_vfs_rpc_server_init()` zeroes the server and resets every client generation to 1. The VFS service accepts any nonzero service generation but explicitly discards the supplied `mount_generation`; its two page cookies are compile-time constants. The root task owns the VFS endpoint capability and mints client endpoint capabilities with fixed badge values.

**Reachability condition:** if a VFS service is restarted/reinitialized while the endpoint object, client endpoint capability, shared-page mapping/cookie and client process survive or are reused, the new server can recreate the same session token for the same slot and badge. The old client then has no server-incarnation discriminator to distinguish the new instance from the old one. The current baseline does not implement a general PM-controlled VFS restart with surviving application processes, so this is recorded as a conditional lifecycle/design risk, not as a demonstrated exploit in the current single-boot harness.

**Effect if the condition occurs:** a session intended to be stale after VFS restart may be accepted again under the same badge and slot, preserving the old client's authority across the service boundary. This conflicts with the FS-09 PM-5 stale-session invalidation requirement.

**Required remediation:** bind every session to a root-issued, non-repeating service-incarnation value (or cryptographically unpredictable nonce) that is validated by the server; use the supplied mount/service generation rather than discarding it; rotate or revoke old endpoint badges/capabilities and page cookies before publishing a restarted service; clear shared pages; and add a restart test that retains the old client TCB/cap/page and proves the old token cannot perform any operation after reinitialization. The test must exercise the real seL4 endpoint path, not only reinitialize the host server model.

## Test and runtime limitations

- `tests/c/hios_vfs_rpc_test.c` exercises direct host dispatch and its policy logic; it is not a kernel capability test.
- `tests/c/hios_vfs_rpc_sel4_transport_test.c` replaces `seL4_CallWithMRs` with a host stub and directly calls the dispatch function. It validates adapter behavior and envelope failures, not real CSpace badge derivation or kernel endpoint lifecycle.
- The baseline `hios_vfs_service.c` remains a finite, two-client integration harness: two fixed badges, two fixed shared-page addresses, a finite ready handshake and a finite request budget. Its service initialization ignores `mount_generation`. This is not a dynamic Process Manager-to-application VFS join implementation.
- The File Manager source is a state/model library over the RPC client. No native GUI application, process registration, app-launch consumer, or PM-owned live VFS session is established by this review.

## Disposition

- Sixteen files: **PASS 1 — complete manual read; no security sign-off**.
- HIOS-FS10-VFS-001: **OPEN**, conditional lifecycle risk; no exploit reproduction or fix verification claimed.
- Existing PM-001…PM-005 and SUP-001 remain OPEN.
- Repository inventory remains 273 candidates / 3,802,800 bytes. Recorded unique complete-file coverage is now **26 / 273 candidates and 6,274 lines**; the remaining inventory is not reviewed.
- No file is `AUDIT COMPLETE`; FS-10 remains **OPEN**.
