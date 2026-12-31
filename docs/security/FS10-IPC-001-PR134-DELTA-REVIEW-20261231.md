# FS-10 targeted IPC finding review — PR #134 asynchronous VFS transport

**Review date:** 2026-12-31 UTC  
**Reviewer:** ChatGPT GPT-6, owner-assigned AI-assisted technical self-review.  
**Review type:** targeted delta review of the IPC-001 remediation claim; not a complete review of all 25 files in PR #134.  
**PR:** [#134](https://github.com/alexalxandrov/HIOS/pull/134), draft, unmerged.  
**PR base:** `39baddd5285347d0528154bbf57c82c2f459ec24`.  
**Reviewed PR head:** `550ae728fd53a07aec26f0d8fa074e8a5bb1515c`.  
**Current main at review:** `792928125ef89c113f247e6538ed5e88df59f7ca`.

## Scope and exact source identities

The following exact PR-head blobs were inspected for the VFS client-to-server deadline path and the server's backend dispatch path:

| File | Blob SHA | Lines | Inspection |
|---|---|---:|---|
| `services/vfs/src/hios_vfs_rpc_sel4_transport.c` | `2161c8034d1927bdeb4c108339720e3f3054cac3` | 186 | Complete file |
| `bootstrap/child/hios_vfs_service.c` | `37c7276f374204f8d40bafe4b51c0910e861ed97` | 490 | Complete file |
| `bootstrap/child/hios_fs_service_proxy.c` | `00f307c194526ccbb0da786339bc2787efcfbc4e` | 88 | Complete file; unchanged by PR #134 |
| `bootstrap/child/payload.c` | `d79c3d4052644feacd50c1f331c1995989b4fd67` | 1,170 | Targeted ranges 250–385 and 900–1120 |
| `bootstrap/src/main.c` | `279658b847e53b46c7c0f03255220fcece9fab89` | 9,634 | Targeted VFS capability-provisioning and startup ranges |

The PR file list confirms that `bootstrap/child/hios_fs_service_proxy.c` and `bootstrap/child/hios_fs_service.c` are not modified by PR #134. The proxy blob is byte-identical to the baseline carry-forward record.

## What PR #134 improves

The client-facing VFS transport replaces the previous blocking VFS Call/Reply exchange with a shared-page plus Notification protocol. It uses a per-client reply Notification, a monotonically increasing transport sequence, service generation checks, a bounded poll budget, a TSC deadline, and quarantine for timeout or stale/late responses. The VFS server validates the request badge, generation, sequence, request state and deadline before dispatch. This is a meaningful mitigation for a caller waiting indefinitely on the VFS RPC endpoint.

The change remains a **fixed two-client finite integration harness**: `HIOS_VFS_SERVICE_CLIENTS` is 2, badges and shared-page addresses are fixed, and the service exits after a predetermined request count before revoking both sessions. It is not the persistent dynamic join/revoke design required by PM-3.

## IPC-001 remains OPEN

The asynchronous client transport does **not** remove the synchronous call from the VFS service to the filesystem service.

In the unchanged `bootstrap/child/hios_fs_service_proxy.c`, `fs_call()` executes `seL4_CallWithMRs()` on the FS endpoint. The VFS namespace/backend dispatch reaches this proxy when the FS-backed mount is active. No deadline, cancellation, or nonblocking completion path is implemented in that proxy.

The new deadline handling in `bootstrap/child/hios_vfs_service.c` surrounds `hios_vfs_rpc_dispatch()`: it checks the deadline before dispatch and checks again **after dispatch returns**. If dispatch is blocked inside the FS proxy's `seL4_CallWithMRs()`, the post-dispatch check is unreachable until the FS service replies. A client can time out and quarantine its shared page, but this does not cancel the in-flight server-side FS call or make the serialized VFS service available for another request. The PR therefore does not demonstrate bounded completion of the full VFS → FS → storage path.

This is the same unresolved liveness boundary already described by **HIOS-AUDIT-IPC-001 (P2)**. No exploit is asserted; the source-level blocking path is sufficient to keep the finding open.

### Required remediation and regression evidence

1. Replace or bound the VFS-to-FS backend request path so the VFS service can observe deadlines and service-generation changes without waiting indefinitely inside `seL4_CallWithMRs()`. Apply the same reasoning to any downstream FS-to-Block synchronous wait.
2. Define explicit cancellation/quiescence semantics. A deadline expiring is not proof that the remote TCB stopped using the shared page; do not recycle the page, endpoint, session, or handles until the owning TCB is quiesced and capabilities/session state are retired.
3. Add a deterministic test where the FS service never replies, then verify that the VFS server detects/faults the service, unrelated clients do not hang behind it, late replies cannot mutate a reused page, and cleanup/restart creates a fresh generation.
4. Re-run exact-head strict host tests, sanitizers, QEMU fault-injection and UEFI/OVMF boot checks after rebasing the draft PR onto current `main`.

## Exact-head CI observations

For PR head `550ae728fd53a07aec26f0d8fa074e8a5bb1515c`:

- Python tests: [#52943904329](https://github.com/alexalxandrov/HIOS/actions/runs/52943904329) — PASS.
- seL4 17.0.0 hosted refinement: [#52943904333](https://github.com/alexalxandrov/HIOS/actions/runs/52943904333) — PASS (workflow checks; no X64 formal-proof claim).
- Storage Host Core: [#52943904361](https://github.com/alexalxandrov/HIOS/actions/runs/52943904361) — PASS.
- QEMU bootstrap: [#52943904446](https://github.com/alexalxandrov/HIOS/actions/runs/52943904446) — PASS.
- UEFI/GRUB2/OVMF: [#52943904369](https://github.com/alexalxandrov/HIOS/actions/runs/52943904369) — CANCELLED, not a pass.

These are functional checks for the PR head, not proof that the unresolved synchronous FS call is bounded. The PR is still draft/unmerged and its base is older than current `main`; it must be rebased and retested before merge.

## Disposition

**HIOS-AUDIT-IPC-001: OPEN — NOT REMEDIATED.** PR #134 narrows one blocking edge (app/client → VFS) but leaves the VFS → FS synchronous Call path intact. No file is marked `AUDIT COMPLETE`; FS-10 remains OPEN.

This record is a targeted AI-assisted source review, not an independent third-party audit, certification, formal verification, or release assurance.
