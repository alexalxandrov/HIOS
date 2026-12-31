# FS-10 complete source review — Bootstrap child payload and service-mode dispatch

**Review date:** 2026-12-31 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted technical self-review.  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**File:** `bootstrap/child/payload.c`  
**Baseline blob SHA:** `25707b627914c82f2a67e0fb5e60da864eee849f`  
**File length:** 1,083 lines / 45,415 bytes.  
**Review coverage:** complete file, inspected in contiguous ranges 1–220, 221–440, 441–560, 561–680, 681–900 and 901–1083.  
**Disposition:** complete initial manual read; not security sign-off.

## Scope reviewed

The complete freestanding child payload includes:
- service-role dispatch and CSpace slot-type checks;
- server/client request handling, generation checks, shared-page descriptors and Notification use;
- the child-side VFS RPC test client, read-only and mutation paths, replay and peer-session negative checks;
- Supervisor shared-page request/response loop and service generation handling;
- Display service IPC loop and STOP/PING handling;
- generic isolated child entry, deliberate parent-memory isolation probe and guard-page probe.

## Observations

1. The VFS child-side test path uses fixed, compile-time paths and operation sequences. It is a bootstrap/service integration test, not a general application-supplied filesystem API. The main request helpers populate a shared-page request and synchronously invoke the VFS endpoint; the helper checks reply label, message length, transport status, response magic/version and sequence.
2. The service-mode client verifies a page cookie, nonzero distinct own/peer session tokens, performs a READY handshake, tests read and (for the RW test client) create/write/append/truncate/rename/sync/unlink/mkdir/rmdir operations, checks duplicate-sequence rejection and attempts to use the peer session under its own badge. The peer-session attempt is expected to be denied. This is useful isolation-test evidence, but the shared page and badge pairs are fixed by Bootstrap; it does not provide dynamic PM join.
3. The server and client paths use bounded polling while waiting for READY/ACTIVE/DONE markers. That polling does **not** make the subsequent `seL4_CallWithMRs()` nonblocking or cancellable. Calls occur in the shared VFS RPC test helpers at lines 278–281, 334–337 and 383–386. Once inside a synchronous Call, the client cannot execute its post-call validation or return path until the peer replies.
4. The synchronous VFS-call behavior is not a new finding: it corroborates **HIOS-AUDIT-IPC-001 (P2, OPEN)**. See `FS10-FINDINGS-20261231.md` and the targeted PR #162 review of the VFS→FS backend Call path. The present file adds the child/client side of that same availability boundary.
5. The VFS RPC test path is deliberately a finite integration experiment. After the mutation/replay/cross-client checks it waits for the service's DONE/FAILED marker. The two client roles use static page cookies and preconfigured service roles; this does not prove a persistent, dynamically joined process population or PM-3/PM-5 lifecycle.
6. Several local RPC helper arguments are not validated as a reusable public ABI would require (for example, the simpler `hios_vfs_rpc_client_call()` relies on its current fixed internal call sites for path bounds and pointer validity). Those helpers are static to this test payload and currently receive compile-time test constants; no untrusted caller path was established in this review. This is recorded as a maintenance boundary, not a confirmed exploitable issue.

## Finding disposition

- **No new confirmed finding** is opened from this complete read.
- **HIOS-AUDIT-IPC-001 remains OPEN**; the blocking child-side VFS Call path corroborates it.
- This file is marked `CARRIED FORWARD - COMPLETE WITH FINDINGS` because it contains evidence relevant to an existing open finding. It is not marked `AUDIT COMPLETE`.

## Validation limits

This record is a complete source read on the immutable baseline. It does not claim a new compile, sanitizer, fuzz, QEMU, OVMF, hosted refinement, formal-proof or physical-target result for this file. No emulator result is treated as physical Target 001 qualification. FS-10 remains OPEN; this is owner-directed AI-assisted self-review, not independent third-party assurance or certification.
