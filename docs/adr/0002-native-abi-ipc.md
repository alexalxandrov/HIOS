# ADR-0002: Native ABI and IPC

- Status: **ACCEPTED — ARCHITECTURAL DIRECTION; DETAILED ABI/IPC DESIGN OPEN**
- Date: 2026-12-20
- Decision owner: HIOS project owner

## Context

HIOS may selectively port components from Linux, FreeBSD, NetBSD, OpenBSD, ReactOS, and other approved sources. These systems have different kernel APIs, object models, memory assumptions, driver frameworks, and security semantics.

HIOS must not become a collection of incompatible operating-system ABIs stitched together. It needs one native contract for communication between HIOS services and applications.

## Proposed principles

1. Define HIOS-owned interfaces before porting donor code.
2. Use explicit IPC messages or typed request/reply protocols for service boundaries.
3. Treat shared memory as an explicit capability with defined ownership, lifetime, bounds, and synchronization.
4. Use object capabilities or an equivalently explicit authority model for access to devices, files, processes, and services.
5. Separate naming/discovery from authority: knowing a service name must not grant access.
6. Define versioning, error codes, cancellation, timeout, and resource limits for every public interface.
7. Avoid exposing a complete Linux, BSD, QNX, or NT kernel ABI as the internal HIOS ABI.
8. Keep donor compatibility adapters narrow and outside the trusted core where possible.
9. Define a native application ABI separately from internal driver/service IPC.
10. Avoid allowing the desktop shell to hold authority to alter security policy.

## Candidate interfaces to specify

- Process and thread lifecycle.
- Memory objects, mappings, and shared memory.
- Capability/object transfer and revocation.
- Device discovery and ownership.
- Block and storage operations.
- VFS and file handles.
- Network device and socket interfaces.
- Display surfaces, input events, and audio streams.
- Logging, audit, and update operations.

## Decision

**ACCEPTED — OWNER DECISION (2026-12-30), architectural direction only.**

HIOS adopts a HIOS-owned native ABI and IPC architecture. Service and application interactions use explicit, bounded, typed interfaces. Authority is capability-mediated; shared memory is an explicit, bounded and revocable capability; discovery does not grant access; service identity and generation are checked at trust boundaries; and donor compatibility adapters remain outside the trusted core wherever practical.

This acceptance establishes the system-wide direction and required security properties. It does **not** freeze a public ABI, IPC wire format, syscall numbering, executable format, complete process/thread model, scheduler, timeout/cancellation implementation, timer/IRQ ownership, resource taxonomy, or system-construction framework. Those require narrower specifications, prototypes, threat analysis and separate acceptance where they affect public or security-critical contracts.

## Evaluation requirements

- Specify a minimal IPC message format and object-capability transfer semantics.
- Demonstrate backpressure, cancellation, timeout, and malformed-message handling.
- Define service restart and stale-handle behaviour.
- Fuzz parsers and message decoders.
- Measure context-switch and IPC costs on the target CPU.
- Demonstrate that a compromised client cannot forge another client's authority.

## Security consequences

IPC is part of the attack surface. Every message must be validated, size-bounded, and checked against the sender's granted authority. Shared memory reduces copying but creates lifetime, TOCTOU, and synchronization risks.

## Licensing consequences

The HIOS ABI specification should be original project documentation. Donor code must be adapted to the HIOS interfaces under its own license terms.

## Reversal / migration

Before public application ABI stability, interfaces may evolve through versioned specifications. After ABI stabilization, incompatible changes require a migration plan and compatibility policy.

## Additional research findings — component OS and service models

The initial service-architecture comparison is recorded in [REPORT-B-COMPONENT-OS.md](../research/reports/REPORT-B-COMPONENT-OS.md). It is a proposal input, not a final ABI choice.

Important constraints for any future HIOS ABI:
- A service name, path or device ID is a discovery/routing key, not access authority. A successful lookup must return a policy-approved, unforgeable capability with bounded rights.
- Support both bounded request/reply and asynchronous event/completion patterns. A timeout is not proof that a hardware operation was cancelled.
- Shared memory is an explicit capability with direction, bounds, lifetime, cache/ownership rules and revocation; do not pass raw addresses in IPC messages.
- Service restart creates a new generation; stale handles must fail closed. Device-driver restart additionally requires interrupt and DMA quiescence; it cannot be treated as an ordinary process restart.
- Keep file/path facades and any future POSIX compatibility layer above the capability layer. The desktop must not possess device-manager, IOMMU or package-signing authority.

Reference lessons: L4Re's local capability model and synchronous IPC, HelenOS's asynchronous DDF/device tree and class interfaces, QNX's resource-manager open/session pattern, and Redox's per-process namespaces. Do not import their ABI wholesale. See the report for caveats and sources.

No final interface, syscall numbering or kernel object inventory is selected. ADR-0002 remains PROPOSED.

## seL4-specific construction research — 2026-12-20

The selected-kernel follow-on study is recorded in [SEL4-SYSTEM-CONSTRUCTION.md](../research/SEL4-SYSTEM-CONSTRUCTION.md). It compares the direct seL4 API, capDL, Microkit 2.4.0 and CAmkES without choosing a framework. A HIOS-owned dynamic process/service manager with a small static bootstrap is the current hypothesis, not a decision.

The root/bootstrap plus isolated-service prototype is an implementation-evidence gate for detailed runtime mechanisms, not a prerequisite to accepting the high-level architectural direction. The plan defines a test matrix without fixing the public ABI. Microkit's fixed static composition model is not assumed to be the HIOS desktop runtime. The owner acceptance recorded at the end of this ADR approves the direction only; no ABI, manager, process model or framework is frozen by that approval.

## Microkit / MCS configuration caveat — 2026-12-20

The Microkit 2.4.0 manual states that Microkit always uses the seL4 MCS configuration. MCS is a distinct scheduling-context ABI/configuration; the accepted seL4 17.0.0 X64 classic verified configuration does not prove an x86-64 MCS kernel. The current verified-configuration list does not list x86-64 MCS as a proved configuration. Microkit's domain scheduler is also limited to non-SMP configurations.

Therefore ADR-0002 must not select Microkit merely as an easier system-builder while assuming the accepted X64 proof remains applicable. Any Microkit/MCS prototype is a separate unverified configuration unless exact matching proof artifacts establish otherwise. The active direct-seL4 prototype plan remains based on the single-core classic X64 baseline; it does not implicitly select classic scheduling for the final desktop.
Reference: https://docs.sel4.systems/projects/microkit/manual/2.4.0/


## Root-owned Guardian and resource-accounting runtime experiment — 2026-12-24

The separate prototype branch feature/guardian-resource-accounting-prototype extends the two-service seL4 experiment without selecting a public HIOS ABI:

- The private protocol-v4 Supervisor remains a bounded metadata ledger/event queue with endpoint-only authority.
- Root Bootstrap now mirrors each real service generation's STARTING/RUNNING/FAULTED/STOPPING/STOPPED lifecycle into the Supervisor over synchronous request/reply IPC.
- A real, expected child VMFault is validated by Bootstrap and mirrored into the queue. Bootstrap PEEKs the exact sequence/service/generation/type tuple; the root-compiled Guardian policy checks it against Bootstrap's observed FAULTED state; ACK occurs only after policy success. Rejection or ACK failure stops the recovery path before service teardown.
- Lifecycle execution remains entirely in Bootstrap. It suspends/deletes/revokes/retypes/configures/resumes service objects; no object-allocation capability is delegated to Supervisor.
- Resource counters now bracket actual service CNode/TCB/frame retype calls (including rollback on a failed retype), and are drained only after successful source-Untyped revoke. The Untyped counter records the owned pool footprint; CSpace counts reserved CNode capacity.

The exact-head prototype was validated on `09b6a185362daaf0010ea0a1467fec3cc4e86270`: host tests, ten cold native/QEMU runs and ten cold UEFI/OVMF runs passed. This demonstrates a narrow internal IPC/control-path prototype; it is not a decision to freeze protocol v4 or a public application ABI. It does not complete the remaining ADR evaluation requirements: general timeout/cancellation semantics, malformed-transport fuzzing, parser fuzzing, performance measurement on Target 001, public interface stability policy, and owner review of the object/authority taxonomy. Synchronous seL4 IPC in this experiment has no bounded timeout/cancel transaction; a blocked peer can still block the root. That limitation is explicit rather than silently interpreted as cancellation. Physical Target 001 qualification was not performed.

**Decision unchanged:** ADR-0002 remains **PROPOSED**. Only the HIOS project owner may accept a native IPC/ABI decision. The runtime results, once exact-head CI is green, are evidence for that decision—not the decision itself.


## Fixed deadline queue and x86 timer ownership research — 2026-12-24

A branch-local fixed-capacity deadline queue prototype is documented in [HIOS-DEADLINE-QUEUE-PROTOTYPE.md](../research/HIOS-DEADLINE-QUEUE-PROTOTYPE.md). It stores absolute monotonic deadlines with opaque tickets and exact service-generation ownership. It is allocation-free and bounded to 32 entries; it does not read a clock, program a timer, receive/acknowledge IRQs, or wake a thread. It is linked into the freestanding Bootstrap target for build validation, but is not yet called by a runtime service.

The separate [x86 timer and IRQ ownership study](../research/HIOS-X86-TIMER-IRQ-OWNERSHIP.md) records the distinction between seL4's kernel-owned local-APIC scheduling timer, upstream PC99 HPET/PIT logical timers, monotonic clock readings, IRQHandler authority and Notification delivery. No timer source, timer-service placement, IRQ route, or capability delegation policy is selected.

These prototypes are not evidence that ADR-0002's timeout/cancellation requirements are complete. In particular, IPC timeout and cancellation semantics, deadline wakeup integration, interrupt ownership, and target timing measurements remain open. ADR-0002 remains PROPOSED.


## Exact-head follow-up validation — 2026-12-24

The branch-local Guardian, Resource Accounting and fixed deadline-queue prototype were revalidated together on source SHA `d5a09ba7200a9b9fa281b50a6deed99f7acb2c61`:

- Host workflow: [#51590289557](https://github.com/alexalxandrov/HIOS/actions/runs/51590289557) — 99 Python tests, 224 Resource Accounting checks, 11 Guardian-policy checks, and 58,850 deadline-queue checks (including 10,000 deterministic model operations).
- Native QEMU: [#51590289302](https://github.com/alexalxandrov/HIOS/actions/runs/51590289302) — 10/10 cold runs.
- UEFI/OVMF: [#51590289374](https://github.com/alexalxandrov/HIOS/actions/runs/51590289374) — 10/10 cold boots, 1280x800 fallback plus 1920x1080x32 negotiated mode validation.

The deadline queue is only linked into Bootstrap and host-tested; it is not yet connected to a live clock, timer device, IRQ, Notification, service wakeup or cancellation protocol. The timer owner, hardware source, IRQ route and event-loop placement remain unselected. The hosted one-session formal-proof checkpoint was skipped by the public runner; no new formal-proof claim is made. Physical Target 001 remains unqualified.

**Decision unchanged:** ADR-0002 remains **PROPOSED**. These results are prototype evidence, not owner acceptance of a public ABI, timeout contract, timer architecture or IRQ ownership model.


## Five-dimensional service resource ledger — exact-head evidence 2026-12-24

A follow-up implementation increment added `HIOS_RESOURCE_PAGE_TABLES` as the fifth resource dimension. Server and client quotas each allow the four per-service VSpace objects (PML4, PDPT, Page Directory, Page Table); reservations bracket the actual retypes and are released only after successful source-Untyped revocation. The resident Supervisor's own control-plane VSpace is outside this two-user-service ledger.

Exact source SHA `8b2659b788e0c5667bf8d88d25ceea7ef114e070`:
- Host [#51591554724](https://github.com/alexalxandrov/HIOS/actions/runs/51591554724): 99 Python tests, Resource Accounting 289 checks, Guardian 11 checks, Deadline Queue 58,850 checks.
- Native QEMU [#51591554811](https://github.com/alexalxandrov/HIOS/actions/runs/51591554811): 10/10 cold runs; [artifact #17770561329](https://github.com/alexalxandrov/HIOS/actions/runs/51591554811/artifacts/17770561329).
- UEFI/OVMF [#51591554857](https://github.com/alexalxandrov/HIOS/actions/runs/51591554857): 10/10 cold boots; [artifact #17770840764](https://github.com/alexalxandrov/HIOS/actions/runs/51591554857/artifacts/17770840764).

This remains prototype evidence, not a complete seL4 object allocator or accepted resource ABI. Supervisor/control-plane objects, endpoints, notifications, shared-owner resources, per-slot CSpace occupancy and concurrency remain outside the current accounting contract. ADR-0002 remains **PROPOSED**.


## Three-service, six-dimension resource-ledger extension — 2026-12-24

The branch-local Resource Accounting prototype now includes the resident Supervisor as service ID 3 and adds Endpoint objects as its sixth resource dimension. In addition to TCB, CSpace capacity, Frames, owned Untyped bytes and four-level page tables, the Supervisor has a quota of two Endpoints from its own dedicated Untyped pool. Its complete dedicated pool is reserved before object creation; Bootstrap accounts the Endpoint, CNode, TCB, shared-owner Frame and VSpace object retypes.

Unlike the user services, the resident Supervisor is not revoked during the controlled client recovery cycle. The final runtime verifier requires its quotas to remain fully reserved and checks its root-owned Untyped, Endpoint, CNode, TCB, shared-owner Frame and VSpace caps. Server/client rows are drained only after their respective source-Untyped revokes succeed.

Exact tested code SHA: `b0221b257fa34165bb5e864a59fe2d8cd30fc151`. Host, QEMU 10/10 and UEFI/OVMF 10/10 passed; evidence and runtime scope are recorded in `docs/STATUS.md` and `docs/research/HIOS-RESOURCE-ACCOUNTING-PROTOTYPE.md`. The separate shared control-plane pool and Bootstrap/root-task objects remain outside the six-dimensional service ledger. This is still a fixed-quota prototype, not a global resource manager.

**Decision unchanged:** ADR-0002 remains **PROPOSED**. No public ABI, resource-management contract or timer/IRQ architecture is accepted by this experiment.


## Bounded resource-accounting experiment — current PR #39 branch increment

The current branch ledger distinguishes four owners: server, client, resident Supervisor, and a temporary shared control-plane pool. Seven resource kinds are tracked: TCB, CSpace capacity, Frames, owned Untyped bytes, page-table objects, Endpoints and Notifications. The temporary control pool owns three shared Endpoints, one Notification, one shared-owner Frame and a dedicated Untyped source. Bootstrap reserves before retype, deletes descendants, revokes the source, and only then releases the counters. The resident Supervisor's dedicated pool remains live and fully accounted.

This is a prototype accounting taxonomy, not a complete system-wide allocator or public ABI. Bootstrap/root-task objects, ASID-pool occupancy and individual CSpace slot occupancy remain outside the model. The new four-owner increment is awaiting exact-head host/QEMU/OVMF validation. This evidence does not select or accept a public ABI, and ADR-0002 remains PROPOSED.


## Four-owner Resource Accounting / Guardian runtime evidence — 2026-12-24

Implementation source SHA `901c4b2eb9eb9439d449f9d20ce216d14192b021` passed host tests, ten independent cold QEMU boots and ten independent cold UEFI/OVMF boots. The resource ledger tracks server, client, resident Supervisor and temporary shared control-pool owners across TCB, CSpace capacity, Frames, owned Untyped bytes, page tables, Endpoints and Notifications. The Supervisor's dedicated objects remain live and verified; user-service and control-pool usage is released only after successful source revoke. The actual client VMFault was checked against the Supervisor event tuple before Guardian authorization and ACK, then recovered by root-owned cleanup/restart.

This is prototype evidence only. The deadline queue is not yet connected to a live hardware timer/IRQ; timeout/cancellation, concurrent accounting, exhaustive resource taxonomy, performance on Target 001 and public ABI stability remain open. The hosted one-session formal proof was skipped. ADR-0002 remains PROPOSED.



## Status interpretation

The historical research addenda in this file contain statements that ADR-0002 remains PROPOSED. They describe the decision state at their respective dates and are superseded by the owner acceptance recorded below. The ACCEPTED status applies to the architectural principles and direction only; it does not mean that the detailed prototype, interface or security qualification gates have all passed.

## Owner acceptance scope — 2026-12-30

The project owner accepted the architectural direction above. The following are binding design constraints for future implementation:

- HIOS owns its native application and service interfaces; it does not adopt another operating system's complete kernel ABI as its internal foundation.
- IPC messages and shared-memory exchanges must be typed or otherwise explicitly specified, bounded, versioned where appropriate, validated, and tied to the sender's actual kernel-established identity.
- Names, paths and service identifiers are discovery/routing information, never authority. Access requires explicit, least-privilege, revocable capabilities or an equivalently explicit authority mechanism.
- Service restart, client revocation and resource teardown must invalidate stale generations and handles. Timeout must not be represented as cancellation unless the operation is actually stopped or its outcome is otherwise resolved.
- Application-facing APIs and donor compatibility layers remain above the trusted kernel/service boundary and cannot grant foreign applications ambient device or kernel authority.
- A compatibility implementation may use code or designs from any donor OS under the project-wide donor policy, but must preserve HIOS's native authority model.

Detailed contracts remain open and must be recorded separately. In particular, this ADR does not select a final seL4 scheduling configuration, Microkit/MCS, process manager implementation, IPC data layout, timer source, IRQ route, or public SDK ABI. ADR-0001's accepted standalone upstream seL4 kernel foundation remains unchanged.

## Owner-approved FS-09 Process Manager implementation direction — 2026-12-30

The owner separately approved the first staged application-launch implementation direction:
- Bootstrap/root task performs the trusted Process Manager role in the first prototype.
- A static trusted registry resolves app IDs to exact verified ELF images; requests cannot supply arbitrary executable paths or bytes.
- Every app receives its own TCB, CSpace and VSpace, plus only explicitly granted capabilities.
- Each app receives a unique kernel-badged VFS endpoint and a private IPC page; VFS session rights and mount scope are bound to that trusted badge.
- Stop/restart requires child quiescence, endpoint/session revocation, handle retirement and generation invalidation before resource reuse.

This is not a public ABI or final process-manager design decision. Exact control messages, wire layouts, executable ABI, scheduler, timer/IRQ ownership, timeout/cancellation semantics and future manager placement remain open. See [the FS-09 implementation plan](../research/HIOS-NATIVE-PROCESS-MANAGER-FS-09-PLAN-20261230.md) for staged acceptance.

Older addenda below that state ADR-0002 remains PROPOSED describe the project state at the time they were written; they are superseded by this owner decision for the architectural direction only.
