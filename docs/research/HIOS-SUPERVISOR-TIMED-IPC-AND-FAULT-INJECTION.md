# Resident Supervisor timed IPC and operation fault injection

**Status:** implementation submitted for review; exact-head native/QEMU and UEFI/OVMF evidence pending.  
**Date:** 2026-12-24  
**Branch:** `security/supervisor-timed-ipc-fault-injection-20261224`  
**Dependency:** PR #63 (which is stacked on PR #47).

## Objective

Remove unbounded blocking IPC from the root task's resident-Supervisor READY handshake and request/response path. Add deterministic, one-shot failures at Bootstrap/seL4 operation boundaries so rollback can be exercised in host tests and disposable QEMU.

## IPC architecture

The Supervisor transport is a single-writer shared-page protocol with one response Notification capability.

- Bootstrap owns and maps one shared 4 KiB Frame at root VA `0x00580000`; the same Frame is mapped into the isolated Supervisor VSpace at `HIOS_SERVICE_SHARED_VADDR`.
- Request data (`wire`, request ID, service generation and value) is written by the root task. A memory barrier is followed by publication of a monotonically increasing 64-bit request sequence.
- The freestanding Supervisor continuously checks that sequence, copies and validates the request tuple, executes the existing registry state machine, writes response fields, then publishes the response sequence after a memory barrier.
- The Supervisor sends a badge on the sole response Notification. Bootstrap polls it using `seL4_NBRecv`; there is no blocking `seL4_Recv`/Endpoint rendezvous in this RPC path and no request-side Notification that could remain unconsumed.
- READY uses the same shared-page/Notification channel and includes protocol version, generation and a child TSC timestamp.
- A mismatched badge, stale response sequence, malformed READY, unsupported counter, exhausted sequence or failed poll is rejected.

The design intentionally allows only one outstanding RPC at a time. The root task is the single request publisher; the Supervisor is the single response publisher. This is not a concurrent multi-client queue.

## Deadline semantics

The root task requires CPUID-reported invariant TSC support and uses `lfence; rdtsc; lfence` for its monotonic tick source. Each READY or RPC wait is bounded by both:

- `HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS = 250000000`
- `HIOS_SUPERVISOR_IPC_MAX_POLLS = 1000000`

The deadline is expressed in TSC ticks, **not milliseconds**. The constant is a finite fail-safe bound, not a calibrated real-time guarantee. TSC frequency accuracy, cross-core synchronization, SMP migration, sleep-state behavior and Target 001 physical timing remain separate qualification work.

The root task temporarily lowers its priority while polling and yields between polls so the equal-priority child can execute. If the Supervisor stops servicing requests after READY, Bootstrap regains control on timeout and enters the existing fail-closed rollback path.

## Freestanding child image and W^X

The Supervisor's freestanding payload outgrew the original one-page RX section. The implementation did not weaken the ELF validator or combine code/data permissions. Instead, the child image now uses two distinct RX pages:

| Virtual address | Permission | Purpose |
|---|---|---|
| `0x00600000` | RX | Entry and dedicated guard probe |
| `0x00601000` | RX | Remaining Supervisor/service routines |
| `0x00602000` | R / NX | Read-only data |
| `0x00603000` | RW / NX | Writable data/BSS |

The linker retains a one-page maximum for each PT_LOAD. The C and Python validators require exactly two RX, one R/NX and one RW/NX segment at these exact addresses, reject duplicate load pages and enforce the four-page image window. The root maps each segment to a separate 4 KiB Frame with matching rights. The private server test page is moved outside the image to `0x00604000`.

The existing ELF validation remains metadata validation; it does not itself prove the kernel's permission enforcement. QEMU still needs to pass the existing execution/W^X tests.

## Fault injection

The optional cache variables are disabled by default:

- `HIOS_FAULT_INJECT_OPERATION=0` — no injected failure.
- `HIOS_FAULT_INJECT_OCCURRENCE=1` — matching operation occurrence to fail.
- `HIOS_FAULT_INJECT_STARTUP_ABORT=ON` — enter rollback immediately after valid READY.
- `HIOS_FAULT_INJECT_SUPERVISOR_HANG_AFTER_READY=ON` — child sends READY, then deliberately stops servicing the shared-page request loop.

The one-shot operation controller has stable IDs:

| ID | Operation boundary |
|---:|---|
| 1 | Untyped Retype |
| 2 | CNode Mint |
| 3 | Frame Map |
| 4 | Page-table Map |
| 5 | TCB Configure |
| 6 | TCB SetPriority |
| 7 | TCB WriteRegisters |
| 8 | TCB Resume |
| 9 | TCB Suspend during rollback |
| 10 | Frame Unmap |
| 11 | Page-table Unmap |
| 12 | Root CNode Delete |
| 13 | Child CNode Delete |
| 14 | Source Untyped Revoke |
| 15 | Notification poll (`seL4_NBRecv`) |

The injector returns a synthetic error at the Bootstrap syscall boundary before invoking the selected seL4 operation (or before accepting a poll result). It does **not** modify seL4 kernel code and is not an internal kernel fault injector. It is compiled into the Bootstrap test build and is disabled by default.

## QEMU fault scenarios

The native disposable-QEMU workflow now builds and runs separate variants:

1. **Supervisor hang after READY:** require READY, then stop child request servicing. The first RPC must return `HIOS_SUPERVISOR_IPC_TIMEOUT` (status `-6`) and the complete startup rollback marker must appear.
2. **Suspend failure:** force rollback after READY and fail the first TCB Suspend attempt (operation 9). The journal must preserve the pending action, retry, then report completed cleanup and source revoke.
3. **Notification poll failure:** fail the first response Notification poll (operation 15). READY handling must reject the failed poll and roll back all created objects.
4. **Mint failure:** fail the first child Notification Mint (operation 2). The child TCB must not be resumed, and root-created objects/source must be rolled back.

Every scenario waits for the full rollback marker before stopping its disposable QEMU guest. A fault marker alone does not count as a pass.

## Host tests

- `tests/c/hios_supervisor_ipc_test.c`: shared-page round trip, request sequence progression, TSC deadline, poll-budget deadline, late/stale responses, badge validation, poll failure, READY generation and sequence exhaustion.
- `tests/c/hios_fault_injection_test.c`: one-shot matching, occurrence selection, unrelated operations, disabled mode and operation-name mapping.
- Existing rollback journal test remains under ASan/UBSan.
- Existing Python suite remains part of the host workflow.

## Remaining limitations

- Runtime proof is pending until the exact branch head passes host tests and the disposable QEMU scenarios. UEFI/OVMF verifies the existing boot-chain path; it is not a physical target test.
- The request protocol is single-in-flight. There is no queue, concurrency control or cancellation/replay protocol for multiple callers.
- The deadline's unit is invariant-TSC ticks. It is not a calibrated duration and does not prove physical Target 001 timing or cross-core monotonicity.
- The Supervisor child still busy-polls shared state and yields. A future interrupt/event-driven wait needs an API that is valid for the selected classic non-MCS configuration and the freestanding child ABI; MCS-only `seL4_NBWait` is not assumed.
- The existing cleanup remains fail-closed. If a real inverse syscall fails permanently, the root retries indefinitely; this work tests a one-shot transient error, not permanent hardware/kernel failure.
- Fault hooks model operation-boundary errors. They do not inject faults inside the kernel and do not replace formal verification or a broader syscall fault-injection framework.
- No public service protocol ABI, Guardian authority, device permissions, DMA policy, physical disk, firmware or EFI setting is changed.

## Validation status

The current branch workflows are the source of truth for build/runtime claims:
- Host C/Python tests must pass on the exact final branch head.
- Native x86_64/QEMU must pass the normal ten cold-start suite and all four fault scenarios.
- UEFI GRUB2/OVMF must pass using the matching successful bootstrap artifact from the same source commit.
- QEMU/OVMF are emulation evidence only. No Target 001 physical qualification or security sign-off is claimed.
