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

### PM-0 — control-plane inventory and contract — COMPLETE (2026-12-31)

The inventory is recorded in [FS-09 PM-0 control-plane inventory](HIOS-FS-09-PM-0-INVENTORY-20261231.md). It maps the single embedded child ELF, `hios_service_context_t`, root-task TCB/CSpace/VSpace construction, the fixed two-client VFS badge/page setup, the service Supervisor/resource registries, rollback journal and desktop launch-request producer. It confirms there is no application registry or APP_LAUNCH_REQUESTED process-creation consumer yet. This closes only the PM-0 inventory deliverable; no application runtime or public ABI is implied.

### PM-1 — static registry and process records — COMPLETE (2026-12-31)

Merged PR [#143](https://github.com/alexalxandrov/HIOS/pull/143) as `b79d382154677981e5ee42853df8c84082500dd1`. Delivered the bounded static application catalog, process instance/generation table, validated lifecycle transitions and metadata resource policy. Exact-head host strict C11/ASan/UBSan, Python, QEMU and UEFI/OVMF checks passed. Security review limitations are recorded in the FS-10 AI-led PM-1 review note; PM-1 is not a kernel capability allocator or an independent security sign-off.

### PM-2 — launch one minimal child — COMPLETE for the bounded probe (2026-12-31)

Merged PR [#145](https://github.com/alexalxandrov/HIOS/pull/145) as `aefe55e02af3c8d934f13db2378dd793c2d4fa16` (exact validated head `2e4f0b9c2a80ca339382d660384d5ff6eb8fed48`). The trusted static registry selects only the fixed `VSpaceProbe` image; the root task loads that manifest image into a distinct child TCB/CSpace/VSpace, verifies the build-bound image identity and ELF profile, checks READY IPC, exercises the deliberate parent-memory isolation fault, then stops/quiesces/revokes/reclaims the child. The child receives no VFS capability or mount scope.

Exact-head Python, Process Manager strict host tests, QEMU and UEFI/GRUB2/OVMF workflows passed. Each of ten cold QEMU runs and ten cold OVMF runs contains all eleven required PM registration/lifecycle/reclaim markers and no PM cleanup failure marker. Artifacts: QEMU run [#52963323919](https://github.com/alexalxandrov/HIOS/actions/runs/52963323919), UEFI/OVMF run [#52963323929](https://github.com/alexalxandrov/HIOS/actions/runs/52963323929), artifact [#18328817684](https://github.com/alexalxandrov/HIOS/actions/runs/52963323929/artifacts/18328817684).

This is a first launch-path acceptance only. It is not a general application loader or File Manager launch. Resource quotas are tracked in a metadata ledger and are not yet a complete per-allocation kernel enforcement proof. The probe covers its intentional fault-to-cleanup path, not every possible partial construction/retype failure. PM-3 and PM-5 retain those requirements.

### PM-3 — VFS endpoint/page grant
Bind one launched child to a unique endpoint badge and private shared page. Add trusted VFS join/grant/revoke and server-owned handle cleanup. Prove another child cannot forge the badge, access the page or use the session.

### PM-3 — VFS endpoint/page grant — CURRENT EVIDENCE AND GAP (2026-12-31)

The VFS RPC library already exposes trusted-control-plane operations `hios_vfs_rpc_grant_client()`, `hios_vfs_rpc_grant_client_scoped()` and `hios_vfs_rpc_revoke_client()`. Server sessions are bound to a kernel-delivered caller badge rather than a caller-chosen token; revocation closes RPC-owned file/directory handles and retires the session generation.

However, the current boot integration remains a fixed harness, not PM-3:
- `bootstrap/child/hios_vfs_service.c` contains a fixed two-client configuration, fixed badges and fixed shared-page assignments; it does not accept a PM-issued dynamic join/revoke request.
- `bootstrap/src/main.c` provisions fixed client endpoint capabilities/shared pages and calls the harness; it does not map an arbitrary Process Manager instance/generation to a freshly minted VFS badge plus private page.
- The Supervisor RPC state machine tracks service registration, state transitions and bounded lifecycle events; it is not yet a privileged VFS join/grant/revoke control plane.
- No VFS session is granted to the PM-2 `VSpaceProbe` (by design, its accepted PM-2 manifest has zero VFS rights).

**Required PM-3 work:** establish a root/owner-controlled join protocol; authenticate the exact live process instance and generation; mint the endpoint badge and map a private shared frame to that instance; derive a narrow mount/rights scope from trusted policy rather than caller input; grant the scoped VFS session only after all capability and mapping setup succeeds; revoke the session and close all handles before child TCB/CNode teardown; invalidate the generation and scrub/unmap the page on every partial failure. Tests must cover badge forgery, peer-session replay, stale generation, cross-client isolation, resource exhaustion and every partial join/revoke failure.

**Status:** OPEN. Existing scoped grant/revoke primitives are reusable, but dynamic kernel-capability issuance and PM lifecycle integration are not implemented.

### PM-4T — terminal-first graphical system console — OPEN (owner-directed 2026-12-31)

The graphical terminal must be the first HIOS GUI. It replays buffered bootstrap/service logs, streams live console output and provides an interactive prompt before desktop shell, Dock, Launcher, File Manager or other ordinary graphical apps. It is a separate source-built native process, not a static text mock or desktop window.

**Required implementation:**
- Establish an isolated Display Service and bounded client-surface protocol. Current Display TCB is a control-plane prototype with zero GOP/framebuffer capabilities; Bootstrap remains scanout writer until exact GOP authority handoff and cache/W^X checks are implemented and qualified.
- Bring up keyboard input and normalize physical reports into logical keys and validated UTF-8 text; Cyrillic is required in the first text profile.
- Add a bounded console ring buffer. Replay retained boot logs when terminal becomes READY, then stream new events. Mirror all output to serial/headless diagnostics.
- Launch terminal only via trusted static registry and exact source-built image identity. Give it its own TCB/CSpace/VSpace and bounded memory. Grant display session, keyboard endpoint and console/log endpoint only; no VFS, block, device, root-CNode or arbitrary executable authority.
- Begin with fixed builtins `help`, `clear`, `version`, `status`, `logs`, `mem`, `ps`; no arbitrary path execution, dynamic ELF loading, package scripts, pipelines or redirection.
- Implement bounded UTF-8 decoder, cursor, wrapping, line editor, scrollback and SGR-only safe escape handling; reject or inert unknown control families and malformed input.

**Dependencies:** PM-2 trusted child launch, Display Service surface/session lifecycle and keyboard-input path. PM-4T does not depend on PM-3 VFS grant/revoke because the first terminal has no filesystem rights. PM-3 remains OPEN for later apps.

**Acceptance:** strict C11 tests, malformed UTF-8/escape and buffer exhaustion, ASan/UBSan, IPC/session isolation and stale-generation negatives, keyboard injection in QEMU, serial mirroring, boot-log replay/live output and exact-head QEMU/OVMF cold boots. Terminal READY must precede every desktop-shell/File Manager launch marker. A static desktop preview does not satisfy this gate.

See [ADR-0014](../adr/0014-source-built-system-and-terminal-first-boot.md) and [terminal-first plan](HIOS-TERMINAL-FIRST-BOOT-AND-SOURCE-BUILD-PLAN-20261231.md).

### PM-4 — File Manager application
Port the UI-independent file-manager model behind a real app entry point, render a GUI surface through the existing display boundary, and connect it to the app's VFS session. Remove the hard-coded Files preview path only after the app launches and its VFS operations pass end-to-end tests.

### PM-5 — multi-client lifecycle and qualification
Test two or more application instances, restart, stale sessions, malformed RPCs, resource exhaustion, child crash, VFS crash, every relevant rollback operation and cleanup ordering. Require exact-head Storage Host Core, strict warnings, ASan/UBSan, fuzz, QEMU cold boots and UEFI/OVMF.

FS-09 is not complete until the native app is actually launched in isolation, the live VFS capability/session path works, the graphical File Manager performs bounded operations, and PM-5 multi-client lifecycle/qualification gates pass. By explicit owner decision dated 2026-12-31, HPM/package format, source-build-on-install, build isolation, multi-file atomic package installation and complete installed-system-image acceptance are moved to planned FS-11; they are not FS-09 exit criteria. See [FS-11 plan](HIOS-FS-11-PACKAGING-AND-INSTALLATION-PLAN-20261231.md).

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


## 10. Owner-approved phase boundary update — 2026-12-31

The project owner explicitly moved HPM/package format, source-build-on-install, isolated package-build execution, multi-file atomic installation and complete installed-system-image acceptance out of FS-09 into planned FS-11. ADR-0006 remains accepted as the long-term architecture direction. This amendment changes phase ownership only; it does not claim that packaging or installation is implemented. FS-09 exit acceptance is determined by PM-0 through PM-5 and the functional criteria above.
## 2026-12-31 — PM-3 host policy regression checkpoint (not runtime completion)

The host VFS RPC policy tests now cover scoped clients against nested mount roots, cross-mount denial in both directions, duplicate badge rejection, revocation while a file handle is live, unmount after revoke, regrant with new session/mount generations, and stale-handle rejection. Exact Storage Host Core [#52986534998](https://github.com/alexalxandrov/HIOS/actions/runs/52986534998) passed on source `caede07d5be09044e05b37ec57f8672f60f9b88c`.

This satisfies additional PM-3 host-policy regression coverage only. It does not create the per-app endpoint/frame capabilities or connect dynamic Process Manager launches to VFS grant/revoke. The runtime child still has two fixed clients and a finite request budget. The synchronous VFS→FS Call remains a separate IPC-001 liveness blocker. Do not mark PM-3 complete based on these host tests.

