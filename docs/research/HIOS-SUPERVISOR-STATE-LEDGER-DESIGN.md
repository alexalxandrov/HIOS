# HIOS resident supervisor — bounded state-ledger prototype

**Status:** bounded metadata ledger, guardian advisory and protocol-v4 event queue merged in PRs #35/#36/#38; latest main is `b3da87685383efe330c3676acac667c9b7c3c46c`. Host, QEMU and UEFI/OVMF passed, including ten independent cold boots. Not a frozen public ABI; ADR-0002 remains PROPOSED. Physical validation of the current main image is tracked in docs/STATUS.md.
**Kernel profile:** standalone seL4 17.0.0, classic X64, single-core, non-MCS.

## Goal

Advance the resident supervisor beyond a PING-only loop without granting it process-management or resource-allocation authority. The first increment is a fixed-size metadata ledger for two services already created by the bootstrap experiment: service ID 1 is the test server; service ID 2 is the test client.

## Authority boundary

The supervisor retains exactly the two existing Endpoint capabilities in its separate CSpace: slot 1 is receive-only for requests, and slot 2 is send-only for replies. It receives no Untyped, TCB, CNode, Frame, PageTable, ASIDControl, device, IRQ, I/O-port, MMIO, DMA or Notification capability. The bootstrap remains the only creator/guardian and retains all object caps, source Untypeds and authority to suspend, resume, revoke and destroy the experiment's service objects.

A compromised ledger can falsify its own metadata or stop replying, but it cannot use this capability set to start, stop, restart, kill, remap or allocate a service. This is a control-plane metadata experiment, not a manager.

## State machine

| Value | State |
|---:|---|
| 0 | STOPPED |
| 1 | STARTING |
| 2 | RUNNING |
| 3 | FAULTED |
| 4 | STOPPING |

Legal transitions are STOPPED → STARTING, STARTING → RUNNING, RUNNING → FAULTED, RUNNING → STOPPING, FAULTED → STOPPING, and STOPPING → STOPPED. Every other transition is rejected without modifying the record. In particular, STOPPED → RUNNING and RUNNING → STOPPED are invalid shortcuts.

## Private IPC contract v2 baseline (v3 extension below)

The transport is a private prototype, not a frozen public ABI. It uses the four standard seL4 message registers and does not require an IPC-buffer TLS mapping. Request MR0 packs protocol version, opcode and fixed service ID (zero only for PING); MR1 is request ID; MR2 is service generation; MR3 is opcode-specific value (target state for TRANSITION or REGISTER).

A reply also uses four MRs: MR0 packs protocol version, opcode and service ID; MR1 echoes request ID; MR2 packs status and state into separate low-order bytes; MR3 carries the authoritative current generation.

The transport validates the IPC label, exact word count, absence of extra capabilities and sender badge before calling the state module. The state module separately validates protocol version, service ID, opcode, state, registration status and generation.

| Operation | Behaviour |
|---|---|
| PING | Checks supervisor generation; service ID and value must be zero. |
| REGISTER | Registers one of the two fixed IDs at a strictly newer generation, initially STARTING. |
| TRANSITION | Applies exactly one legal state transition to the current generation. |
| QUERY | Returns the current record; generation zero is a wildcard, otherwise it must match. |
| UNREGISTER | Removes metadata only while STOPPED; the last generation is retained. |

## Generation and failure rules

- A registered record cannot be registered a second time.
- A generation must be nonzero and strictly greater than the last generation stored for that service.
- A stale generation never changes a record.
- Unregistering a STARTING, RUNNING, FAULTED or STOPPING record fails.
- A query of an unregistered record returns NOT_FOUND.
- Unknown service IDs, opcodes, protocol versions and state values fail closed.
- The ledger uses two compile-time records; no heap, allocator, unbounded queue or user-controlled array index exists.
- Request IDs are correlation values here, not replay protection or authentication. The only sender in this experiment is the bootstrap-held endpoint.

## Validation

The same hios_supervisor_state.c source is built into the freestanding child ELF and compiled by host-side unit tests. The host matrix covers legal and illegal transitions, duplicate registration, monotonic generation, stale generation, queries, unregister-only-when-stopped, invalid service IDs, unknown operations, protocol-version mismatch and null-pointer handling.

The disposable QEMU runtime test exercises the real IPC transport end-to-end, including the four-MR request/reply layout, and requires a HIOS_SUPERVISOR_LEDGER_PASS marker. UEFI/OVMF cold-boot tests require the same marker before the final idle-loop checkpoint.

## 8. Guardian-mediated fault escalation intent — protocol v3 prototype

On an accepted `RUNNING → FAULTED` metadata transition, the supervisor reply carries `ESCALATE_FAULT_TO_GUARDIAN` in the third byte of response MR2. Every other operation and every rejected transition returns `ACTION_NONE`. The protocol version increments to 3 because the response semantics changed.

This is an advisory policy result, not a command or capability:

- The supervisor does not suspend, resume, configure, delete or restart a TCB.
- No TCB, CNode, Untyped, Notification, device, IRQ or DMA capability is added to the supervisor.
- The bootstrap/guardian must independently validate service identity, generation and its own observed state before any future lifecycle operation. It must not blindly execute this advisory byte.
- The QEMU test drives a synthetic metadata transition to FAULTED. It does not claim that the supervisor independently observed or detected a real child fault.
- The current runtime only checks and logs the intent (`guardian_executes=0`). Actual guardian execution is a separate design and test gate.

Host tests assert that the intent appears exactly for a successful RUNNING-to-FAULTED transition and remains zero for stale generations, illegal transitions, malformed requests, queries and all ordinary lifecycle transitions. QEMU/OVMF assert the same behaviour through the live four-MR IPC path.

## 9. Bounded Guardian event queue — protocol v4 prototype

PR #38 merged protocol v4 as main commit `b3da87685383efe330c3676acac667c9b7c3c46c`. Post-merge host, QEMU and UEFI/OVMF tests passed; ten independent cold OVMF boots. Protocol v4 adds EVENT_PUSH, EVENT_PEEK and EVENT_ACK over the existing four-standard-MR request/reply Endpoint pair. The fixed ring has four slots and is stored inside the resident Supervisor registry; it uses no heap, allocator, additional CSpace slot or capability.

This prototype is deliberately single-writer: the bootstrap/Guardian is the only sender on the existing request Endpoint and submits service events to the Supervisor. It is not yet a direct asynchronous delivery path from server/client service TCBs. The transport continues to validate request label, exact MR count, absence of extra caps and sender badge zero before the state module receives an operation.

| Event | Ledger state required |
|---|---|
| STARTING | STARTING |
| RUNNING | RUNNING |
| HEALTHY | RUNNING |
| FAULTED | FAULTED |
| STOPPING | STOPPING |
| STOPPED | STOPPED |

Event MR1/request_id is a nonzero, strictly increasing global event sequence. EVENT_PUSH accepts only a currently registered fixed service ID at its current generation and an event type consistent with its recorded state. The queue tail is computed from head plus count modulo four. On a full queue it returns QUEUE_FULL without advancing the sequence, allowing the Guardian to retry the same sequence after draining space. Sequence reuse or rollback returns STALE_EVENT.

EVENT_PEEK is non-destructive and returns the current head tuple (sequence, service ID, generation, event type). EVENT_ACK removes only an exact head tuple. An out-of-order or mismatched ACK returns STALE_EVENT and leaves the head unchanged. PEEK/ACK on an empty queue return QUEUE_EMPTY. For these two opcodes, response MR2's state byte carries the event type rather than a service lifecycle state.

An accepted FAULTED push returns the existing advisory ESCALATE_FAULT_TO_GUARDIAN action. It does not authorize the Supervisor to stop or restart a TCB: guardian_executes=0, and the same endpoint-only capability boundary remains. The queue is metadata transport only; the bootstrap still validates event identity/generation and owns lifecycle execution.

Host and live IPC matrices passed on PR #38 and post-merge main. They cover ordered delivery, non-destructive peek, exact-head ACK, stale/out-of-order ACK preservation, four-slot saturation, queue-full backpressure, retry of an unconsumed sequence after ACK, ring wraparound, sequence replay rejection, invalid event rejection and FAULTED advisory escalation. Ten independent OVMF cold boots required the same event-queue PASS marker.

Not implemented by this prototype: direct service-to-supervisor asynchronous event delivery, Notification multiplexing, timeouts, cancellation, event deadlines, priority scheduling, persistent audit storage or Guardian lifecycle execution. Those remain separate design and validation gates. ADR-0002 remains PROPOSED.

## Explicitly out of scope

This is not a service manager or general service registry. It does not implement or authorize TCB creation/configuration/suspension/resume/deletion/restart; CSpace construction or capability minting/transfer/revocation; frame, Untyped, virtual-memory or ASID allocation; timeout/cancellation/deadline semantics; bounded event queues or backpressure; health-check scheduling; restart policy/backoff; quotas/accounting/admission control; driver/device/IRQ/MMIO/I/O-port/DMA authority; or public ABI stability.

These features require separate threat analysis, lifecycle ownership and an owner-reviewed capability design. ADR-0002 remains PROPOSED; this document does not accept it.


## 10. Root-owned Guardian runtime integration — 2026-12-24 (PR #39 draft)

The follow-on branch integrates the existing protocol-v4 state ledger/event queue into the live disposable two-service root-task experiment:

- The root task constructs the resident Supervisor before service generations, then registers service IDs only at strictly newer generations.
- Root-owned service lifecycle transitions are mirrored into the Supervisor's state ledger and event queue.
- A controlled client VMFault is received and validated by the root task. Bootstrap transitions the registered record to FAULTED, pushes a monotonic event, PEEKs and verifies the exact queue head, calls the Guardian policy helper with expected sequence/service/generation and observed state, and ACKs only after the policy authorizes the exact event.
- After that ACK, and not before, Bootstrap performs suspend, address-space cleanup, source Untyped revoke, old-generation unregister and replacement generation creation. The server remains running during the client's independent recovery.
- The existing Supervisor capabilities remain endpoint-only. The Supervisor does not execute the lifecycle operation or receive TCB/CNode/Untyped/Frame/ASID/device/IRQ/DMA rights.
- The Resource Accounting ledger is linked into Bootstrap and brackets the service-owned TCB, CNode capacity and frame retypes; the full owned source-Untyped pool is reserved by byte capacity. Counters are released only after successful source revoke.

This closes the earlier synthetic-only Guardian test limitation for the controlled root-task fault path: exact-head native/QEMU and UEFI/OVMF validation passed, including ten cold runs in each emulator. It still does not make the Supervisor a process manager, does not establish an independently scheduled Guardian service, and does not prove general concurrent service management.

The branch changes are not merged. The PR remains draft pending exact-head host/QEMU/OVMF checks and review. ADR-0002 remains PROPOSED. Physical Target 001 qualification, hardware IPC latency, malformed-transport fuzzing, cancellation/timeouts and a recovery journal for arbitrary partial-construction failures remain open.
