# HIOS Native Process Manager — FS-09 implementation direction

**Date:** 2026-12-30  
**Status:** OWNER-APPROVED IMPLEMENTATION DIRECTION  
**Scope:** first staged native application-launch/runtime prototype required by FS-09  
**Related:** ADR-0002, ADR-0006, FS-09 VFS RPC client checkpoint, isolated VFS service v1.

## 1. Owner decision

On 2026-12-30 the project owner approved the following implementation direction:

- Bootstrap/root task retains the trusted Process Manager role for the first prototype. This does not require a separate public process-manager service or freeze its future placement.
- The first application catalog is static and trusted. Only explicitly registered, verified HIOS ELF images may be launched. No arbitrary client-provided path, filename, app ID, or image bytes may select an executable.
- Each launched application receives its own TCB, CSpace and VSpace, with bounded resources accounted through the existing Supervisor/resource-accounting mechanisms.
- Each application receives only a distinct, badge-bound VFS Call/Reply endpoint capability and its own private shared IPC page, plus the minimum memory and runtime resources necessary to execute.
- The Process Manager validates launch requests against the trusted catalog and launch policy. A desktop launcher event is a request, not authority and not an instruction to execute an arbitrary image.
- Stop/exit performs quiescence, endpoint/session revocation, handle retirement, resource teardown and generation invalidation before reusable resources are returned.
- The implementation remains an internal prototype. It does not freeze the public Native ABI, IPC wire format, executable ABI, process/thread API, scheduler, timeout/cancellation contract, timer/IRQ ownership or final Process Manager service topology.

This decision is an implementation direction for FS-09, not a claim that these mechanisms already exist.

## 2. Trust and authority model

### Trusted control plane

Bootstrap is the root of trust for initial process creation. It is responsible for:
- validating the fixed application registry and exact image identity;
- validating that each launch request refers to an enabled registry entry;
- allocating and accounting bounded TCB, CSpace, VSpace, frame and endpoint resources;
- constructing the child's address space and execution context using the existing tested ELF loader primitives;
- creating a unique client endpoint capability with a kernel-established badge;
- mapping one private IPC page into exactly the intended client and VFS service;
- asking the VFS service to grant a session using the trusted badge and bounded rights;
- supervising startup, READY, fault, stop, quiescence, revoke and rollback.

The Process Manager must not trust a badge, session token, CSpace slot, virtual address or capability identifier supplied in the application request.

### Application isolation

For each application instance:
- use a distinct TCB, CSpace and VSpace;
- map only the image segments, stack, read-only runtime data and explicitly granted IPC page;
- grant no root CNode, Untyped, IRQControl, device/MMIO, raw block, Block Service or filesystem-writer authority;
- grant VFS rights and mount scope explicitly, with least privilege;
- use a distinct endpoint badge and session generation;
- do not share an IPC page with another application;
- do not map the private endpoint/page into unrelated applications.

An application path or registry label is never an authority token.

## 3. Trusted application registry

The first version is a fixed compile-time or build-generated registry. Each entry must carry, at minimum:
- stable nonzero application ID;
- human-readable label used only for display;
- exact linked ELF image reference and expected digest/provenance;
- enabled/disabled policy;
- bounded resource budget;
- requested VFS rights and mount scope;
- single-instance/multiple-instance policy;
- component and license/provenance reference.

The launcher must return only an application ID. Process Manager resolves the ID through the trusted registry, checks state and policy, and uses only the registry's image reference. Unknown, disabled, malformed, duplicate-disallowed, stale or over-budget requests fail closed.

Do not implement arbitrary dynamic package loading in this milestone. HPM/source-build-on-install is a later ADR-0006 deliverable.

## 4. Launch state machine

Use an explicit bounded state machine, with generation-tagged process records. The exact wire representation remains implementation-private until separately reviewed.

1. **REQUESTED** — receive app ID from trusted desktop input path.
2. **VALIDATED** — resolve a single enabled registry entry and validate instance/resource policy.
3. **RESERVED** — reserve all required resources transactionally in the resource ledger.
4. **CONSTRUCTED** — create child TCB/CSpace/VSpace, map exact ELF segments, stack and private IPC page; install only explicit capabilities.
5. **VFS_GRANTED** — create the app-specific endpoint and ask VFS to bind a session to the kernel-established badge.
6. **STARTED** — start the child TCB and await a bounded READY handshake.
7. **RUNNING** — permit application requests under its session and capability scope.
8. **STOPPING** — stop scheduling new application work and request termination.
9. **QUIESCED** — establish that the TCB is stopped and no IPC/backend operation can still use child-owned resources.
10. **REVOKED** — revoke endpoint descendants, close VFS-owned file/directory handles, retire session and invalidate the generation.
11. **RECLAIMED** — delete child objects and return resources to the ledger only after successful teardown.

Failure at any intermediate state enters a rollback path. Do not free or reuse frames, endpoint slots, TCB slots or Untyped sources if quiescence/revocation is uncertain. Fail closed and retain/account the resources rather than risking use-after-free or authority reuse.

A supervisor deadline is not cancellation. The control plane must stop/quiesce the child and resolve outstanding operations before teardown; never treat elapsed time alone as proof that work stopped.

## 5. VFS client join and session lifecycle

The existing host-tested RPC client and seL4 Call/Reply adapter are reusable libraries, not a complete launch path. Integrate them as follows:

- VFS remains a separate service TCB with its own CSpace/VSpace.
- Replace the current finite, two-client integration harness with a bounded persistent receive/dispatch loop.
- Add a trusted client-ready/join operation controlled by Bootstrap/Process Manager; client identity must come from the received kernel endpoint badge.
- The service maps each accepted badge to a server-owned session token, rights, mount scope and generation.
- Every client gets a distinct endpoint capability and private shared page; the service maps only that client's page at a fixed server address.
- Session revocation closes every server-owned file/directory handle and invalidates stale tokens/generations.
- On VFS restart, all old endpoint descendants, client sessions and handles become invalid; clients must be relaunched or explicitly rebound through a new trusted handshake.
- Keep request handling serialized and bounded in the initial implementation. Do not add concurrency without a separate backend/workspace audit.

The client must never provide its own authoritative badge or claim a session on behalf of another app.

## 6. File Manager integration

The first graphical File Manager is a native application registered through the trusted catalog. It must:
- start as a separate application TCB/CSpace/VSpace;
- use the VFS RPC client through its own badge-bound endpoint/private page;
- receive only the minimum VFS rights required for its mount scope;
- implement navigation/listing, metadata, read, create, rename, delete and save within the currently accepted bounded filesystem profile;
- call SYNC after mutations and represent ambiguous/lost replies safely;
- distinguish transport failure from ordinary filesystem errors;
- never receive raw block, NVMe, filesystem-server or device authority.

The existing 32-entry UI-independent file-manager model may be reused, but it is not a GUI and does not constitute a launched application.

## 7. Implementation stages and acceptance

### PM-0 — control-plane inventory and contract
Map the current ELF loader, child service construction, resource ledger, Supervisor rollback, VFS service and shell launch events. Record ownership of each capability and every failure/rollback edge. No public ABI is frozen.

### PM-1 — static registry and process records
Add a fixed trusted app registry, process instance table, generation/state validation and bounded resource policy. Host tests cover malformed IDs, disabled entries, duplicate policy, exhausted capacity and stale generations.

### PM-2 — launch one minimal child
Create a child TCB/CSpace/VSpace from a registry entry, map a known test ELF and stack, grant no filesystem access initially, and validate READY/fault/stop. Prove authority inventory and rollback in host/QEMU tests.

### PM-3 — VFS endpoint/page grant
Bind one launched child to a unique endpoint badge and private shared page. Add trusted VFS join/grant/revoke and server-owned handle cleanup. Prove another child cannot forge the badge, access the page or use the session.

### PM-4 — File Manager application
Port the UI-independent file-manager model behind a real app entry point, render a GUI surface through the existing display boundary, and connect it to the app's VFS session. Remove the hard-coded Files preview path only after the app launches and its VFS operations pass end-to-end tests.

### PM-5 — multi-client lifecycle and qualification
Test two or more application instances, restart, stale sessions, malformed RPCs, resource exhaustion, child crash, VFS crash, every relevant rollback operation and cleanup ordering. Require exact-head Storage Host Core, strict warnings, ASan/UBSan, fuzz, QEMU cold boots and UEFI/OVMF.

FS-09 is not complete until the native app is actually launched in isolation, the live VFS capability/session path works, the graphical File Manager performs bounded operations, and package/install/system-image acceptance gates are completed or explicitly moved to a separately approved phase.

## 8. Explicit non-goals and safety constraints

- No Docker.
- No physical disk, NVMe, USB media, EFI variable, firmware or Secure Boot modifications.
- QEMU/OVMF only; no emulator result is physical Target 001 qualification.
- No arbitrary untrusted ELF loading.
- No user-supplied path becoming executable authority.
- No public POSIX/Win32/Darwin ABI freeze.
- No multi-file package install claim until HPM staging/transaction semantics and recovery are implemented.
- No weakening of seL4 isolation, capability revocation or resource accounting to make the demo launch.

## 9. Owner acceptance record

The HIOS project owner approved this implementation direction on 2026-12-30 in conversation. The exact contracts, state encoding, ELF image format details, slot layout, IPC wire structures and public APIs remain subject to implementation review, security review and further owner acceptance where necessary.

## 10. Owner-approved asynchronous RPC lifecycle contract — 2026-12-31

The project owner approved the following contract for VFS/FS/Block request lifecycles:

1. Publish a request in the client's private shared page and wake the service through a non-blocking request Notification.
2. Use a separate reply Notification per client; the server publishes response status, generation, sequence and payload before signaling the matching client's reply object.
3. Every request carries service generation, monotonically increasing transport sequence and an absolute deadline in invariant-TSC ticks.
4. A timeout returns `HIOS_VFS_RPC_TIMEOUT`, but elapsed time is not cancellation. The shared page and its capability/session state are quarantined and cannot be reused until Supervisor-confirmed quiescence/teardown or confirmed completion.
5. Replies must match the expected reply badge, service generation and request sequence. Late, stale or mismatched responses fail closed.
6. An unrecoverable timeout/stale-response path faults the VFS service in the Supervisor state model, revokes endpoint descendants and sessions, retires server-owned handles, invalidates the generation, and only then allows a fresh grant.

The first implementation prototype is recorded in [the FS-09 asynchronous VFS client checkpoint](HIOS-FS-09-VFS-CLIENT-20261230.md) and uses a fixed two-client integration harness. It is not yet the persistent/joinable service described by PM-3. The current prototype validates host-side transport framing and quarantine; exact-head QEMU/OVMF is still required to verify the live seL4 capability wiring and boot-time integration.

**Important:** deadline expiration is a notification to the control plane, not proof that the child stopped executing or that the server did not consume the operation. No request page, endpoint cap, session token, file handle or memory backing is recycled solely because a timer elapsed. The first production-grade implementation must explicitly confirm the owning TCB is stopped, revoke child endpoint descendants, retire server-owned handles, invalidate the generation and clean its mapped aliases before reuse.
