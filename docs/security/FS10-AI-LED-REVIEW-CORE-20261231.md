# FS-10 AI-led review checkpoint — Bootstrap integrity and Supervisor lifecycle

**Review date:** 2026-12-31 UTC  
**Reviewer:** ChatGPT GPT-6, owner-assigned AI-assisted technical self-review.  
**Assurance limitation:** This is not an independent third-party audit, certification, formal verification, or guarantee of safety.  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Baseline tree:** `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`

## Scope and complete-file coverage

Four additional files were read completely at the immutable baseline. Together with the six files in [the PM-1 review checkpoint](FS10-AI-LED-REVIEW-PM1-20261231.md), the inventory now records **10 unique complete-file reviews / 1,931 lines**. The Process Manager implementation is one of the previously reviewed files and is not double-counted.

| File | Blob SHA | Bytes | Lines | Review status |
|---|---|---:|---:|---|
| `bootstrap/src/hios_elf.c` | `d5e2d70b6201a8d4c9e8536c016b68544afa3784` | 8,610 | 242 | PASS 1 — manual read; no sign-off |
| `bootstrap/src/hios_rollback.c` | `7632d26f71e52cb1958697dc0b71338743b1a138` | 7,105 | 230 | PASS 1 — manual read; no sign-off |
| `bootstrap/child/hios_resource_accounting.c` | `696b65185660117b44c8dd1528edae64c969891f` | 5,956 | 100 | PASS 1 — manual read; no sign-off |
| `bootstrap/child/hios_supervisor_state.c` | `35a44daf8f1d9ff7052fd2e91d9b55442acc1e82` | 11,220 | 286 | PASS 1 — manual read; no sign-off |

**Method:** complete-file manual reading; checked arithmetic and input bounds in the ELF parser; resource/object lifetime and dependency ordering in rollback; quota overflow, underflow and pointer aliasing in resource accounting; service generations and ring-buffer state transitions in Supervisor. Cross-referenced Supervisor transport/wire decoding and the state-machine host test. This is source triage, not final approval. No new static-analyzer, fuzz, whole-system runtime, physical-target or formal-proof run is claimed.

## Finding

### HIOS-FS10-SUP-001 — P2 — Stale Supervisor event can permanently block the bounded event queue

**Locations:** `bootstrap/child/hios_supervisor_state.c:88-136` (PEEK/ACK), `bootstrap/child/hios_supervisor_state.c:228-278` (REGISTER/UNREGISTER); event insertion in `handle_event_push()`.

A service can push an event for generation N, transition to STOPPED, and be unregistered while that event remains in the four-entry global ring. A later REGISTER accepts a strictly newer generation N+1 but does not remove or retire the old event. PEEK and ACK require the request sequence, service ID and generation to match the exact queue head; when the caller supplies generation N+1 for the stale head from N, the handlers return STALE_EVENT without advancing the head. There is no stale-head discard operation. Subsequent events, including a future FAULTED notification, remain behind that head and the queue can fill.

This is a bounded-queue liveness/availability failure in the Supervisor/Guardian notification path. It does not itself grant capabilities or directly authorize lifecycle actions. The affected scenario is reachable through the implemented STOPPED → UNREGISTER → newer REGISTER state flow while the queue is non-empty. The existing tests exercise restart only after draining events, so they do not cover this sequence.

**Required remediation:** when registering a strictly newer service generation, safely compact/remove queued events for older generations of that service while preserving the order and identity of events belonging to other services. Keep the global event sequence monotonic. Add a regression test with a stale head plus a live event for another service, then verify new-generation events can be pushed, peeked and acknowledged.

**Status:** OPEN — not yet remediated or retested.

## Cross-file observations

- `hios_elf_validate_child()` uses bounded counts, checked ranges, memcpy-based header reads, fixed virtual-address windows, exact segment permissions, page-overlap rejection and relocation/dynamic/interpreter/TLS rejection. It is a deliberately narrow child-image profile, not a general ELF loader; no confirmed memory-safety finding was established in this file read.
- The rollback journal validates the full dependency graph before cleanup, respects dependency completion, attempts each callback at most once per invocation, retains failed actions for a later retry, and refuses to clear pending actions. Retry safety of caller-supplied callbacks remains a contract that each integration must satisfy.
- Resource accounting performs checked addition/subtraction and rejects output aliasing with the ledger and between output words. It is metadata only and must not be represented as proof of real kernel-object ownership or allocation enforcement.
- The Supervisor queue has strict global monotonic sequence checks and exact-head ACK semantics; those properties do not resolve the stale-generation head problem above.

## Updated review totals and limitations

- Refreshed immutable-baseline inventory: 273 candidate files; 3,802,800 bytes; every row bound to the baseline tree's exact blob SHA.
- Unique complete-file manual review coverage: **10 files / 1,931 lines** (six from PM-1 checkpoint plus four above).
- Open findings recorded in the PM-1 checkpoint plus this checkpoint: PM-001…PM-005 and SUP-001. No fix is marked verified.
- No file is `AUDIT COMPLETE`; no static analyzer, fuzz campaign, full integration test, hardware test or third-party review is implied. FS-10 remains OPEN.
