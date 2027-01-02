# FS-10 partial review — Bootstrap Display and Block service paths

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Baseline tree:** `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`  
**Path:** `bootstrap/src/main.c`  
**Git blob SHA:** `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`  
**File size:** 436,648 bytes / 9,510 lines  
**Coverage added:** lines `6356-7600` inclusive; 1,245 lines.

This is exact-range manual review against the immutable FS-10 baseline. It extends the partial coverage of `bootstrap/src/main.c`; it does not complete the file and is not final security sign-off, independent assurance, certification or formal verification.

## Trust boundaries and reviewed components

The range covers the root-side Display service notification/command protocol and TCB startup/rollback; Block TCB request/response transport; Block service Untyped source selection, per-service CSpace/TCB/Endpoint construction, shared-page and volume-frame setup; read/write/flush/bounds smoke operations; VFS-to-Block read-only integration; service shutdown and rollback.

## Review observations

### Display service

- The root verifies the notification badge and generation/sequence fields after the acquire barrier. The command wrapper also validates response status and value, so a notification alone is not accepted as command success.
- The notification wait is bounded by both `HIOS_SUPERVISOR_IPC_MAX_POLLS` and elapsed TSC ticks. Startup and normal command paths use this bounded wait rather than an unbounded blocking receive.
- The Display child is assigned a separate CSpace and VSpace, private IPC page and a single response-notification capability; the path explicitly retains zero GOP/framebuffer capabilities in the child.
- The TCB-running flag is set before Resume so a subsequent failure during priority setup or READY wait enters the rollback suspension path. If Resume itself fails, the flag is reset before rollback.
- Expected-fault rollback verifies that the original Untyped source is reclaimed, all reserved root slots are NULL and Display resource usage returns to zero. Normal error handling attempts to retire the registered Supervisor state and returns failure to Bootstrap.

### Block service construction and capabilities

- The Block server receives a dedicated RAM Untyped source selected away from all tracked sources; the code additionally checks physical disjointness against the initial bootstrap pools and every previously used service source.
- Every root destination in the Block-specific CSpace reservation is verified NULL before construction. The child receives a receive-only endpoint; distinct root-side send capabilities are minted for general client, read-only client and VFS write/recovery use with separate badges.
- The root-owned Block volume frame set is allocated through a pre-reserved grouped rollback action and is mapped into the isolated Block VSpace through a separately pre-reserved grouped unmap action. Per-frame bit masks track partial create/map progress and allow retryable cleanup.
- Block service memory is exposed through a bounded shared page and a fixed volume-frame set. The tests exercise INFO, READ, WRITE, FLUSH and out-of-range rejection; the VFS integration is explicitly described as a RAM-backed image and no physical device access is claimed.
- The read-only adapter requires the dedicated read-only badge and session and accepts only READ operations. The VFS receives separate read and write endpoint/session grants, and the temporary VFS recovery/write session is sealed/revoked before the final read-only integration assertion.
- Graceful shutdown uses a synchronous Call stop handshake, then invokes the rollback journal and verifies the source cap, root-slot emptiness and transient resource counts. Failure cleanup also suspends/revokes through the journal before releasing source accounting; unrecoverable cleanup intentionally remains fail-closed.

### Synchronous Block IPC — existing finding IPC-001

- `hios_block_tcb_call()` publishes a bounded request in the private shared page and then uses `seL4_CallWithMRs()` to wait for the Block service response. The transport wrapper validates caller badge, session, READ-only rights for the read-only client, sequence and response contents, but the call itself has no local deadline/cancellation path.
- The Block service stop handshake also uses `seL4_CallWithMRs()` without a deadline. A non-responsive or internally blocked Block worker can therefore stall its caller; the shared-page protocol's bounds do not make the synchronous kernel call cancellable.
- This is additional exact-baseline evidence for the already-open `HIOS-AUDIT-IPC-001`; it is not counted as a separate finding. Higher-level command deadlines do not prove that a thread blocked inside this transport has stopped or that a remote service can process revoke while blocked.

## Findings

No new standalone finding is opened from these ranges at PASS-1 manual-triage depth. Existing finding `HIOS-AUDIT-IPC-001` remains OPEN and is corroborated by the synchronous Block request and stop paths described above.

## Validation limits

- Manual review: complete for lines `6356-7600` of the exact immutable baseline blob listed above.
- No new build, static analysis, sanitizer, fuzz, QEMU, OVMF or physical Target 001 run was executed as part of this source-review checkpoint.
- This review does not qualify the Block service for physical storage, DMA/IOMMU, interrupt-remapping or hardware use.
- `bootstrap/src/main.c` remains PARTIAL; no `AUDIT COMPLETE` designation is made. FS-10 remains OPEN.
- This is owner-directed AI-assisted self-review, not independent third-party assurance. No owner risk disposition is implied.
