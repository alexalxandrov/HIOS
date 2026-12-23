# HIOS persistent supervisor architecture — proposal

**Status:** DESIGN PROPOSAL — NOT AN ACCEPTED ADR  
**Baseline:** pinned seL4 17.0.0-derived X64, classic non-MCS, single-core, disposable QEMU  
**Depends on:** PRs #25–#29 (isolated service VSpaces, resource ownership, independent restart, shared event Endpoint)

## 1. Purpose

Turn the tested finite supervisor experiment into a resident service-management authority that can start, observe, isolate, stop and restart HIOS services without restarting unaffected peers.

The current prototypes demonstrate separate service CSpaces/VSpaces/ASIDs; non-overlapping server, client and control Untyped domains; bounded IPC and shared memory; independent client replacement while the original server remains alive; one Endpoint for status events and TCB faults; badge/MessageInfo validation; selective revocation and cleanup.

They do **not** yet provide a resident supervisor TCB, persistent event loop, service registry, policy-driven restart/backoff, timeout/cancellation, resource quotas or a final ABI.

## 2. Supervisor placement — decision still open

### Option A — initial root task is the supervisor

The initial task owns the supervisor loop and manages service capabilities directly.

Advantages: least new bootstrap machinery; no second supervisor ELF or ASID assignment; reuses the existing root-task path.

Costs: bootstrap and operational supervisor authority remain in one TCB/address space; the initial CSpace is part of the trusted computing base; supervisor and bootstrap faults share a failure domain.

### Option B — dedicated supervisor TCB (recommended)

The initial task becomes a constrained bootstrap/guardian. It creates a dedicated supervisor TCB with its own CSpace, VSpace and ASID, maps a separate supervisor image, delegates a documented capability set and stops doing ordinary service-management work.

The guardian retains only the authority needed to detect supervisor failure and revoke/recreate a failed supervisor generation. The exact remaining cap set must be enumerated; device, IRQ, DMA and unrelated Untyped authority must not be silently retained or delegated.

This adds bootstrap complexity but gives a cleaner boundary between bootstrap and long-lived service management. This is the recommended direction for the first persistent-supervisor implementation, subject to an owner-approved ADR.

## 3. Proposed authority model

| Capability class | Supervisor authority | Bootstrap/guardian authority |
|---|---|---|
| Supervisor CSpace | Self-CNode capability and owned slots | Supervisor TCB/CNode recovery handles |
| Supervisor VSpace | Own PML4, page tables, frames and ASID | No ordinary mapping authority in supervisor VSpace |
| Event Endpoint | Receive service status and TCB fault events | Separate supervisor-fault endpoint |
| Service Untyped pools | Explicit non-device server/client/control pools | Recovery copies only if needed for whole-generation revoke |
| Service CNodes/TCBs | Create, configure, suspend, destroy and restart | No routine per-service control after handoff |
| Device/IRQ/DMA | None initially | Fail-closed; no device authority in service CSpaces |
| BootInfo/firmware/EFI | None | Bootstrap-only; physical boot remains separately gated |

The supervisor must not receive a copy of the bootstrap's entire initial CSpace. Capabilities are copied or minted individually into a documented destination map. Every source Untyped is checked as non-device RAM with a non-overlapping physical range. A supervisor-generation source pool must let the guardian revoke all descendants if the supervisor fails.

An implementation must document exact CPtrs, rights, badges and derivation ancestry. The table above describes capability classes, not a final slot ABI.

## 4. Event-channel contract

One supervisor Endpoint remains the common event channel.

- Service status send caps: `CanWrite` only, role-specific badge.
- TCB fault endpoint caps: `CanWrite + CanGrantReply`, role-specific badge.
- Supervisor receive cap: `CanRead` only.
- Dispatch by MessageInfo label first, then validate badge, service identity, generation, message length and payload bounds.
- VMFault events validate fault type, instruction pointer, address and access kind against the service's declared image/layout. Unknown or malformed events fail closed.
- The present four-MR record is a prototype format, not a public ABI. A future typed definition must specify version, service ID, generation, sequence number, payload bounds and errors.

seL4 Endpoint IPC is synchronous. A sender blocks until a receiver accepts the message; this is backpressure, not an unbounded message queue. The first manager keeps the number of service TCBs/outstanding senders bounded. A separate queue is not needed until there is a demonstrated requirement and overflow policy.

The supervisor must not wait on a second Endpoint for service faults. PR #29 validates the shared endpoint. A separate guardian endpoint is reserved for faults of the supervisor TCB itself.

## 5. Service lifecycle

The existing state model is the starting point:

`STOPPED → STARTING → RUNNING → FAULTED → STOPPING → STOPPED`

Normal shutdown may use `RUNNING → STOPPING → STOPPED`. Invalid transitions remain rejected.

Each bounded service-registry entry contains:
- stable internal service ID and role;
- generation and state;
- CNode/TCB handles;
- VSpace/ASID handles;
- source Untyped authority and memory budget;
- event badge and endpoint policy;
- bounded restart policy.

A service fault affects only that service: suspend its TCB, prevent further use of delegated caps, tear down mappings/ASID and CSpace, revoke its own Untyped derivation tree, then optionally restart at a new generation. Unaffected services continue running.

Restart must not be an unbounded tight loop. The initial policy should have a fixed retry limit and deterministic backoff. Reliable wall-clock backoff requires a qualified timer source; until then the supervisor fails closed rather than inventing timeouts.

## 6. Supervisor failure and guardian recovery

The guardian handles bootstrap completion, supervisor health/fault and whole-supervisor-generation recovery — not ordinary service management.

On supervisor TCB fault:
1. Guardian receives the fault on its dedicated endpoint.
2. Guardian suspends the supervisor TCB.
3. Guardian revokes the supervisor-generation Untyped source, invalidating derived supervisor objects and service resource trees owned by that generation.
4. Guardian checks that expected CSpace/TCB/VSpace caps disappeared and source caps remain valid.
5. Guardian starts a fresh supervisor generation from a bounded recovery pool, or halts in a documented fail-closed state.

The first implementation must not add complex automatic recovery unless each step is testable. Controlled fail-closed halt is preferable to unsafe recreation.

## 7. Persistent event loop

Conceptual supervisor loop:

```text
while (supervisor_state == RUNNING):
    receive one event from supervisor_event_endpoint
    decode MessageInfo label and badge
    validate service identity and generation
    dispatch service status / VMFault / shutdown event
    update bounded service registry
    apply lifecycle policy
    emit auditable state transition
```

The QEMU harness may use a finite scenario, but production code must not terminate the loop based on the number of expected prototype events. The first resident-loop test observes supervisor readiness after handoff, service start/events, one controlled fault and replacement, continued liveness after the finite test scenario, and a separate explicit test-stop or QEMU-termination path.

No wall-clock timeout is introduced before a timer source has been designed and validated.

## 8. Implementation gates

1. **ADR and capability map:** owner-accept placement, guardian role, CSpace map, endpoint rights/badges, Untyped ancestry, memory budgets and failure policy.
2. **Separate supervisor image:** freestanding ELF with explicit RX/R/NX/RW/NX segments, no libc/TLS/dynamic relocations; verify with the existing ELF checker.
3. **Supervisor construction:** distinct CNode, TCB, PML4/VSpace and ASID; map code/data/stack/IPC; configure fault endpoint and scheduling parameters.
4. **Authority handoff:** delegate exact caps, validate the supervisor CSpace at entry, then remove bootstrap copies not required for guardian recovery.
5. **Service manager:** move service create, selective revoke and independent restart into the supervisor; retain disjoint per-service pools.
6. **Resident event loop:** use the shared Endpoint for service events/faults; separate guardian endpoint for supervisor failure.
7. **Recovery tests:** service-only fault preserves peers; supervisor fault causes whole-generation revoke and bounded recreation or controlled halt.
8. **Qualification:** ten cold QEMU boots per gate; artifact hashes; negative tests for malformed badge, stale generation, wrong fault address, exhausted pool, stale cap and failed cleanup.

## 9. Non-goals and assurance limits

- No physical disk, EFI variable, firmware or Secure Boot modification.
- No driver, IRQ, DMA or IOMMU authority.
- No SMP, MCS, scheduling policy or real-time guarantee.
- No final userspace ABI or service registry approval by this document.
- HIOS NX/Execute patch is not covered by upstream seL4 proof claims. Existing X64 proof scope does not automatically cover the patch, supervisor, linked kernel ELF, boot chain or Target 001 hardware.
- QEMU evidence applies only to the pinned configuration and assertions.

## 10. Acceptance criteria

- Separate supervisor TCB and CSpace/VSpace with reviewed authority map.
- Supervisor starts two isolated services and handles requests/events without root-task intervention.
- Service fault/restart affects only the failed service; peer remains responsive.
- Guardian catches supervisor fault; old generation is revoked and cannot execute.
- Persistent loop remains alive after the finite scenario and reaches an explicit test stop or is terminated by disposable QEMU.
- Cleanup and authority invariants pass in ten cold boots; no device/IRQ/DMA cap enters supervisor or service CSpaces.
