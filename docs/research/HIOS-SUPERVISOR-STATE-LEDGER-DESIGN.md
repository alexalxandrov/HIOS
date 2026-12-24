# HIOS resident supervisor — bounded state-ledger prototype

**Status:** bounded metadata ledger merged in PR #35 (`bd9ec4d`); guardian-intent extension is a separate prototype in review. Not a frozen public ABI; ADR-0002 remains PROPOSED. Physical validation of the ledger image is still pending.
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

## Explicitly out of scope

This is not a service manager or general service registry. It does not implement or authorize TCB creation/configuration/suspension/resume/deletion/restart; CSpace construction or capability minting/transfer/revocation; frame, Untyped, virtual-memory or ASID allocation; timeout/cancellation/deadline semantics; bounded event queues or backpressure; health-check scheduling; restart policy/backoff; quotas/accounting/admission control; driver/device/IRQ/MMIO/I/O-port/DMA authority; or public ABI stability.

These features require separate threat analysis, lifecycle ownership and an owner-reviewed capability design. ADR-0002 remains PROPOSED; this document does not accept it.
