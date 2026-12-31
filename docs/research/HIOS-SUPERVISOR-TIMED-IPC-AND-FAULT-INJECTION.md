# Resident Supervisor timed IPC and operation fault injection

**Status:** implementation submitted in a stacked Draft PR; host validation passed; QEMU serial reached full bootstrap readiness; exact-head cold-boot acceptance and fault matrix are pending GitHub runner execution.  
**Date:** 2026-12-24  
**Branch:** `security/supervisor-timed-ipc-fault-injection-20261224`  
**Dependency:** PR #63 (itself stacked on PR #47).

## Objective

Remove unbounded blocking Endpoint IPC from the resident Supervisor READY and request/response path. Add deterministic one-shot failures at Bootstrap's seL4 operation boundaries so lifecycle rollback can be exercised in host tests and disposable QEMU.

## IPC architecture

The Supervisor transport is a single-writer shared-page protocol with one response Notification capability.

- Bootstrap owns one shared 4 KiB Frame, mapped at root VA `0x00580000` and in the isolated Supervisor VSpace at `HIOS_SERVICE_SHARED_VADDR`.
- Request data (`wire`, request ID, service generation and value) is written by the root task. A memory barrier is followed by publication of a monotonically increasing 64-bit request sequence.
- The freestanding Supervisor polls that sequence, validates and copies the request tuple, executes the existing registry state machine, writes response fields, then publishes the response sequence after a memory barrier.
- The Supervisor signals its sole response Notification. Bootstrap polls it non-blockingly using `seL4_NBRecv` (the libsel4 notification Poll path) and yields between polls. There is no blocking Endpoint rendezvous in this READY/RPC path and no request-side Notification to leave unconsumed.
- READY uses the same shared-page/Notification channel and includes protocol version, generation and a child TSC timestamp.
- Mismatched badges, stale response sequences, malformed READY, unsupported counters, exhausted sequences and failed polling are rejected.

Only one request may be outstanding. Bootstrap is the single request publisher; the Supervisor is the single response publisher. This is not a multi-client concurrent queue.

## Deadline semantics

Normal HIOS builds require CPUID-reported invariant TSC support and use `lfence; rdtsc; lfence` for the root task's monotonic tick source. Every READY/RPC wait is bounded by both:

- `HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS = 250000000`
- `HIOS_SUPERVISOR_IPC_MAX_POLLS = 1000000`

The deadline is expressed in TSC ticks, **not milliseconds**. The constant is a finite fail-safe bound, not a calibrated real-time guarantee. TSC frequency accuracy, cross-core synchronization, sleep-state behavior and Target 001 physical timing remain separate qualification work.

### Emulator-only clock exception

The pinned disposable QEMU workflow uses CPU model Nehalem, which in this QEMU profile exposes TSC but does not advertise the invariant-TSC CPUID bit. To test the transport in the emulator, the QEMU workflow explicitly sets:

`HIOS_ALLOW_NONINVARIANT_TSC_TEST_ONLY=ON`

This CMake option defaults to **OFF**. It is enabled only in the disposable single-vCPU emulator build and its fault variants. The log marks this as `source=noninvariant_tsc test_only=1 vcpus=1`; the normal build rejects non-invariant TSC and remains fail-closed. This exception does not qualify a production clock or Target 001 hardware.

The root temporarily lowers its priority while polling and yields so the equal-priority child can execute. A child that stops servicing requests after READY must cause Bootstrap to regain control on timeout and enter the existing fail-closed rollback path.

## Freestanding child image and W^X

The Supervisor's freestanding payload no longer fits one RX page. Instead of weakening the ELF validator or combining code/data permissions, the child image uses four separate page-aligned PT_LOADs:

| Virtual address | Permission | Purpose |
|---|---|---|
| `0x00600000` | RX | Entry and dedicated guard probe |
| `0x00601000` | RX | Remaining routines |
| `0x00602000` | R / NX | Read-only data |
| `0x00603000` | RW / NX | Writable data/BSS |

The linker and C/Python validators enforce the four-page layout, page-level separation and non-executable GNU_STACK. Root Bootstrap maps each segment to its own Frame with matching rights. The private server test page is at `0x00604000`.

The early VSpace regression harness was also updated to allocate an independent Frame cap for each RX segment. A single frame cap cannot be mapped simultaneously into two VSpaces for staging and child execution. Its rollback journal and CSpace reservation now account for the additional frame. The harness observed:
- both RX pages mapped independently;
- RO and RW/NX segments mapped;
- parent-memory isolation fault;
- stack guard-page fault;
- complete VSpace cleanup.

This is runtime evidence from disposable QEMU, not a proof of physical Target 001 behavior.

## Fault injection

CMake options are disabled by default:

- `HIOS_FAULT_INJECT_OPERATION=0` — no injected operation failure.
- `HIOS_FAULT_INJECT_OCCURRENCE=1` — fail the selected matching occurrence.
- `HIOS_FAULT_INJECT_STARTUP_ABORT=ON` — enter rollback immediately after valid READY.
- `HIOS_FAULT_INJECT_SUPERVISOR_HANG_AFTER_READY=ON` — publish READY, then stop servicing requests.

Stable operation IDs:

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
| 16 | TCB TLS-base setup (`seL4_TCB_SetTLSBase`) |

The injector returns a synthetic error at the Bootstrap syscall boundary before invoking the selected seL4 operation (or before accepting a poll result). It does **not** modify seL4 kernel code and is not an internal kernel fault injector. It is compiled into the Bootstrap test build and disabled by default.

## QEMU fault scenarios

The disposable-QEMU workflow contains four independent variants:

1. **Supervisor hang after READY:** require READY, then stop request servicing. The first RPC must return timeout status `-6` and complete startup rollback.
2. **Suspend failure:** force rollback after READY and fail the first TCB Suspend attempt (operation 9). The rollback journal must retain the action, retry and complete cleanup/source revoke.
3. **Notification poll failure:** fail the first response Notification poll (operation 15). READY handling must reject the poll error and roll back all objects.
4. **Mint failure:** fail the first child Notification Mint (operation 2). The TCB must not be resumed and all root-owned objects/source must be rolled back.

Each scenario waits for the full rollback marker:
`HIOS_SUPERVISOR_STARTUP_ROLLBACK_PASS source_revoked=1 root_caps_deleted=1 child_caps_deleted=1 tcb_stopped=1`.
A failpoint marker by itself does not count as a pass.

## Host tests

- `tests/c/hios_supervisor_ipc_test.c`: shared-page round trip, sequence progression, TSC deadline, bounded poll budget, wraparound, late/stale responses, badge validation, READY generation and poll failures.
- `tests/c/hios_fault_injection_test.c`: one-shot matching, occurrence selection, unrelated operations, disabled mode and operation-name mapping, including operation 16 (`tcb_set_tls_base`).
- Existing rollback-journal test remains under ASan/UBSan.
- Existing Python suite remains part of the host workflow.

Latest completed host workflow: [run #51662203420](https://github.com/alexalxandrov/HIOS/actions/runs/51662203420), with 44 IPC checks, 459 fault-injector checks, 187 rollback checks, ASan/UBSan and 103 Python tests passing. That run predates a handful of main.c-only integration/diagnostic updates; exact-head QEMU is the current integration gate.

## Observed QEMU runtime evidence and pending gates

A disposable QEMU serial capture reached the complete runtime path:
- child VSpace READY with two distinct RX pages and cleanup;
- Supervisor READY and resident loop READY;
- Guardian runtime pass and exact event validation;
- two-service lifecycle, recovery and selective revoke;
- resource ledger pass;
- `HIOS_BOOTSTRAP_READY`.

The associated workflow run was marked failed because its old assertion still expected the prior `private_segments=3` marker, while the updated runtime correctly emitted `private_segments=4 private_rx_pages=2`. The matcher has since been updated. Exact-head ten-cold-boot acceptance, the four fault scenarios and matching UEFI/OVMF chain are still pending a fresh GitHub runner result. Do not treat the earlier serial as a pass for those workflow gates.

## Remaining limitations

- Request/response transport permits only one in-flight call; no concurrent client queue, cancellation or replay protocol is implemented.
- TSC deadline units are ticks. The test-only Nehalem fallback is for one vCPU in QEMU only; it is not a calibrated duration or hardware qualification.
- The Supervisor child currently polls shared state and yields. A future event-driven wait must be matched to the pinned classic non-MCS configuration and freestanding ABI.
- The cleanup path remains fail-closed. A permanently failing inverse syscall can still keep the root retrying indefinitely; current QEMU scenarios are one-shot transient errors.
- Fault hooks model operation-boundary errors and do not inject faults inside the kernel. They do not replace syscall-level kernel testing or formal verification.
- No public service protocol ABI, Guardian authority, device permissions, DMA policy, physical disk, firmware, EFI or host setting is changed.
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

## 2026-12-31 — VFS/FS/Block asynchronous request lifecycle addendum

The resident Supervisor's own shared-page channel remains a separate control-plane protocol. For application-facing VFS/FS/Block requests, the owner approved a second bounded asynchronous contract. The current prototype is on `feature/fs09-async-rpc-contract-20261231`.

- The VFS service receives a badge-aggregated request Notification; request badges are independent bits for the two fixed test clients. Each service TCB gets its FS base through the separate `seL4_TCB_SetTLSBase` invocation: `seL4_TCB_WriteRegisters` is bounded to the first nine `UserContext` fields in this startup path and does not establish the TLS base.
- Each client owns a distinct reply Notification object. The VFS service signals only the matching reply object after publishing transport status, response generation and request sequence; each client validates its own TSC deadline when it observes the reply.
- Clients use Signal + Poll + Yield with both a finite poll budget and an invariant-TSC tick deadline. The configured value is ticks, **not milliseconds**; it is not a physical real-time guarantee.
- A successful reply must match the per-client kernel badge, private page cookie, service generation and transport sequence. Stale/mismatched/late results quarantine the page and poison the client.
- Timeout does not cancel server work. The page and its session/capability state stay quarantined until the owning client/service TCB is stopped, endpoint descendants are revoked, server-owned handles are retired and the generation is invalidated.
- A reported timeout/stale response causes the Supervisor to transition the VFS service to FAULTED and execute the existing fail-closed cleanup path.

The initial server is deliberately a fixed two-client finite QEMU integration harness. It is not the persistent dynamic join/accept service. The host-side asynchronous seL4 adapter test passed with strict warnings and sanitizers; exact-head QEMU/OVMF remains the live seL4 integration gate. The earlier sections in this historical document that describe the old application VFS adapter as Call/Reply are superseded for the new branch by this addendum; the resident Supervisor control-plane protocol itself has not been replaced by this VFS transport.
