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

### PM-3 D1 — privileged generation-bound binding ledger — implementation increment (2026-12-31)

PR [#165](https://github.com/alexalxandrov/HIOS/pull/165) adds `hios_pm_vfs_binding.h/.c` as a privileged Bootstrap-side ledger, separate from the metadata-only `hios_pm_process_record_t`. The table associates one exact `instance_id + process_generation` with the trusted manifest-derived VFS rights and mount scope, Bootstrap-issued endpoint badge, endpoint capability slot, root-owned shared-page slot, VFS-side shared-page slot, and (after grant) server-issued session/mount ID.

The binding accepts only a PM instance already in `CONSTRUCTED`. It rejects missing VFS authority, duplicate instance IDs, badges and page slots, and mismatched/zero server grants. Its independent slot-generation handle prevents a stale binding handle from identifying a later process instance. Teardown is represented as explicit acknowledgements in this order: client quiesced → VFS session revoked → endpoint descendants revoked → private shared page unmapped → binding slot released. The session token is cleared when revocation is confirmed. The metadata-only PM process record remains free of capability pointers/slots and session tokens.

**Scope boundary:** this is a control-plane ledger and host-testable state machine, not the seL4 capability adapter. It does not mint/copy endpoint capabilities, map/unmap frames, send a dynamic join request to the VFS TCB, or replace the fixed two-client VFS harness. The ledger must be driven only after the corresponding kernel operation succeeds; an elapsed timeout is not evidence of quiescence. PM-3 remains OPEN until the dynamic Bootstrap/VFS service integration and live child-TCB join/revoke tests pass.

### PM-3 D2 — manifest path-prefix confinement in VFS RPC policy (2026-12-31)

The VFS RPC policy core now exposes `hios_vfs_rpc_grant_client_path_scoped()`. A trusted grant binds a session to both a namespace mount generation and a canonical path prefix (up to 64 bytes, matching the PM mount-scope bound). Existing `grant_client()` and `grant_client_scoped()` preserve their prior mount-wide semantics by delegating with prefix `/`.

At dispatch, every path-bearing operation is checked against the resolved mount and the stored path prefix. Prefix matching is component-boundary aware, so `/private/app` does not authorize `/private/application` or `/private/app2`; canonical-path validation rejects traversal such as `/private/app/../secret`. Both old and new paths are checked on RENAME. File and directory handles remain bound to the owning session generation after a path-authorized OPEN/OPENDIR.

The PM binding ledger activation gate now requires the VFS grant acknowledgement to echo the exact endpoint badge, mount ID, rights and path scope copied from the sealed manifest. A mismatched badge, rights set or path prefix cannot transition PREPARED to ACTIVE.

Regression coverage was added to `tests/c/hios_vfs_rpc_test.c` and `tests/c/hios_pm_vfs_binding_test.c`. This closes the policy-core mismatch between PM mount_scope and the prior mount-ID-only RPC grants; it does not yet implement the seL4 root→VFS join/revoke control message, per-instance shared-page mapping, or live dynamic client TCB. PM-3 remains OPEN until that integration and its QEMU/OVMF fault/restart tests pass.

### PM-3 D3 — live Bootstrap/VFS JOIN and ordered REVOKE for two fixed test clients (2026-12-31)

PR #165 now adds a live seL4 integration slice on top of D1 (privileged generation-bound binding ledger) and D2 (manifest-derived path-prefix policy):

- Bootstrap creates two fixed test manifest entries, constructs two isolated child TCB/CSpace/VSpace instances and reserves their Process Manager records before VFS authority is granted.
- Bootstrap creates distinct badged endpoint capabilities and maps one private shared page per client into the isolated VFS service VSpace. It prepares the privileged binding records only for the exact PM instance/generation in CONSTRUCTED state.
- The root-only VFS control endpoint accepts JOIN requests from Bootstrap's unbadged control capability. The service validates the configured client badge/page/rights tuple, creates the path-scoped VFS session, and returns session, mount, rights and the accepted scope bytes.
- The latest PR head changes the JOIN reply to echo the scope from the VFS server result through the IPC-buffer payload. Bootstrap validates the reply length, scope length and exact bytes against the requested trusted manifest scope before activating the PM binding. Invalid server-side JOIN results fail closed with an error reply. The host session-table test asserts the stored scope bytes.
- Teardown suspends the exact test TCBs, advances the PM/binding state to QUIESCED, asks VFS to revoke each exact badge/session, and advances the binding only after the server acknowledges revocation. VFS session revocation closes owned handles; the fixed test then unmounts its namespace. Kernel endpoint/page and service-VSpace cleanup remains in Bootstrap's tracked cleanup path.

**Acceptance boundary:** this is a live two-client seL4 integration prototype, not the completed general PM-3 contract. The VFS service still has exactly two compile-time clients, fixed badges and page slots; Bootstrap still creates only two VFS-client test manifests from the same service-test payload. The current test does not prove arbitrary registry-driven application count, repeated dynamic JOIN/REJOIN, the complete partial-JOIN rollback matrix, or a general application ABI. Do not infer those properties from the fixed harness. PM-3 remains OPEN pending general application-backed integration and exhaustive failure/restart tests. PM-4 and PM-5 remain separate open gates.

### PM-3 D4 — persistent VFS control loop and eight-slot page bank (2026-12-31)

The current PM-3 implementation branch extends the D3 two-client slice in the following bounded ways:

- The isolated VFS worker no longer has a two-entry expected-badge JOIN gate. It runs one persistent serialized receive loop and accepts root-only JOIN, REVOKE and STOP control messages. Application identity is always the badge returned by seL4; the client cannot choose its authoritative badge or select another client's session.
- The VFS worker's session/page table and address-space page bank are provisioned for all eight HIOS_VFS_RPC_MAX_CLIENTS slots. Each slot has a separate root-owned frame and a distinct VFS-side mapping. The two legacy client mappings remain separate from the dynamic bank so that the FS/Block service IPC addresses are not aliased.
- JOIN reserves one inactive page slot, grants a server-owned path-scoped session and returns the session, mount, rights and accepted scope. REVOKE requires Bootstrap's explicit quiescence assertion, closes server-owned handles through the RPC revoke path, scrubs request/response and session state from the page, invalidates the VFS session generation and frees the page slot. STOP is refused while any session remains active.
- The privileged PM↔VFS ledger now records the page-slot index in addition to the instance/process generation, badge, endpoint slot, page owner and VFS mapping. Endpoint badges are derived from the PM instance_id + process_generation pair; rights and path scope for JOIN are taken from the sealed PM manifest.
- Host regressions now exercise all eight distinct binding/page indices, generation-derived badge uniqueness, duplicate page-slot rejection, cross-client session-token replay, page scrubbing and a new session after a page is reused.

**Remaining closure boundary:** the Bootstrap live-boot scenario still constructs and attaches two test child TCB/CSpace/VSpace contexts. The other six page slots are pre-mapped and available to the service, but there is not yet a general Process Manager launch/teardown adapter that can create an arbitrary new application TCB, mint its badge-bound endpoint, map the selected owner frame into that child, issue JOIN and perform ordered rollback for every partial failure. The live QEMU/OVMF scenario also does not yet fill all eight slots, rejoin a slot with a replacement live child, or inject failures at each endpoint/page/JOIN boundary. The current increment therefore improves the service and binding capacity but does **not** close the PM-3 exit criteria. PM-3 remains **OPEN** until that generic live-child path and its exact-head fault/restart qualification pass.
### PM-3 D5 — generic PM-owned attachment and fail-closed runtime qualification — COMPLETE (2026-12-31)

PR [#176](https://github.com/alexalxandrov/HIOS/pull/176) completes the trusted dynamic VFS grant/revoke contract that was open at D4. Exact validated source head: `5991bac993077996c4d5d3bec33e774211dd29c1`.

- `bootstrap/child/hios_vfs_service.c` now runs a persistent serialized root-control/data loop. Only Bootstrap's unbadged root capability may JOIN, REVOKE or STOP; the client identity is always the kernel-delivered endpoint badge.
- The service and PM binding ledger support eight unique private page/session slots. Bootstrap provisions each page from a root-owned frame and maps a separate VFS-side copy at a dedicated address that does not alias FS/Block IPC. The PM binding allocator chooses the next free slot and makes it reusable only after ordered revoke/unmap/release.
- `hios_pm_vfs_attach_client()` is the single attach path for a CONSTRUCTED PM process and its trusted child context. It looks up the exact instance/generation, derives the endpoint badge from that pair, selects a free page slot, prepares the privileged binding, mints the badged child endpoint, copies/maps the private page, issues the root JOIN with sealed-manifest rights and mount scope, verifies the server echo, activates the PM binding and enters VFS_GRANTED. No application input can select its badge, page, rights or scope.
- Normal teardown transitions the PM record to STOPPING, suspends the exact child TCB, commits QUIESCED, sends REVOKE for that exact badge/session, waits for server acknowledgement, then stops/unmounts VFS, revokes/deletes endpoint/page capabilities and releases the process resource record. VFS revoke closes server-owned handles, scrubs shared request/response/session data and invalidates the session generation before the page can be reused.
- Host tests exercise all eight binding slots and free-slot allocation/reuse, distinct generation-derived badges, cross-client session-token replay, stale-token replay after page reuse, path-scope isolation, page scrubbing and ordered revoke. The live kernel boot scenario exercises two independently badged child TCB contexts on distinct pages; the evidence does **not** claim eight simultaneously live TCBs.
- A deterministic QEMU fault matrix injects failures at endpoint mint, private-page copy, private-page map, root JOIN and post-JOIN session activation. Every case must reach complete fail-closed cleanup; the post-JOIN case additionally requires the VFS server's acknowledgement revoking that exact quiesced session before Bootstrap cleanup proceeds.

**Exact-head acceptance evidence** for `5991bac993077996c4d5d3bec33e774211dd29c1`:
- QEMU [#53047831615](https://github.com/alexalxandrov/HIOS/actions/runs/53047831615): **PASS**, 10/10 independent cold boots, dynamic JOIN markers in every serial log, all five PM-3 attach fault scenarios and full cleanup.
- UEFI/GRUB2/OVMF [#53047831549](https://github.com/alexalxandrov/HIOS/actions/runs/53047831549): **PASS**, removable GPT/FAT32 media, OVMF firmware boot, GOP/ACPI/NX handoff and PS/2 Files Dock path to the live VFS-backed File Manager surface.
- Storage Host Core [#53047831562](https://github.com/alexalxandrov/HIOS/actions/runs/53047831562): **PASS**, strict host tests, ASan/UBSan, FatFs integration, CMake/CTest and fuzz smoke.
- Python [#53047831567](https://github.com/alexalxandrov/HIOS/actions/runs/53047831567): **PASS**.
- Process Manager strict host tests [#53047831610](https://github.com/alexalxandrov/HIOS/actions/runs/53047831610): **PASS**.
- Evidence artifacts: QEMU [#18362809237](https://github.com/alexalxandrov/HIOS/actions/runs/53047831615/artifacts/18362809237); OVMF [#18364725906](https://github.com/alexalxandrov/HIOS/actions/runs/53047831549/artifacts/18364725906).

**Status: COMPLETE for PM-3's trusted dynamic endpoint/page grant, manifest-scoped VFS JOIN, ordered REVOKE and attach rollback contract.** This is not an eight-live-process stress claim. Broader scaling/restart/rejoin/crash/resource-exhaustion qualification remains PM-5. The fully interactive File Manager remains PM-4. PM-3 completion does not close FS-09 as a whole, the FS-10 security review, Secure Boot or physical Target 001.

---

### PM-4 — File Manager application

**Current status: PARTIAL — first live isolated File Manager application increment accepted; full interactive File Manager remains OPEN.**

The first live application slice was merged in PR [#172](https://github.com/alexalxandrov/HIOS/pull/172), main commit `7863aa65d827c574f9d9b495eb426e927367eb13`, from exact tested head `1bc7d7db71008113e0365ad4a1487fd0004325c6`.

Implemented and exact-head qualified:

- An independently linked child ELF starts in its own TCB/CSpace/VSpace and creates its own seL4 badged VFS RPC client using a private shared page and its own badge-bound VFS session.
- The child calls real `OPENDIR/READDIR/CLOSEDIR` against the root directory. Directory entries are streamed into a bounded, versioned snapshot in the child's existing shared page; the child does not allocate a second full directory cache or a second RW/NX page.
- The launch descriptor binds app ID, PM instance ID and PM process generation. Bootstrap validates the descriptor, snapshot version, exact identity and bounds before passing the snapshot to the desktop renderer.
- Bootstrap retains sole GOP scanout authority. The child receives no framebuffer/GOP capability; the visible File Manager surface is root-mediated presentation from the validated snapshot.
- If the trusted manifest grants a writable block-backed VFS profile, the same client/session executes the bounded FS-06 mutation sequence (create, write, append, truncate, rename, sync/remount, readback, unlink, mkdir/rmdir, final sync). For a read-only manifest, CREATE must be denied.
- The VFS worker accepts bounded per-client RPC traffic until explicit CLIENT_DONE. The root suspends the exact client TCBs before server-acknowledged session revoke; session-owned handles are closed and the namespace is unmounted only after both sessions are revoked.
- The Stage 1 text renderer handles digits, case-folded filenames, path punctuation and bounded fallback glyphs without changing the sorted font contract used by window chrome. The UEFI boot workflow now asserts that a Files Dock click reaches `backend=live-vfs-file-manager`.

Exact-head validation:
- QEMU [#53032657939](https://github.com/alexalxandrov/HIOS/actions/runs/53032657939): **PASS 18/18**, including 10/10 independent cold boots, File Manager/VFS/snapshot checks, FS runtime remount, FS-06 mutation matrix and Supervisor timeout/rollback fault injection.
- Storage Host Core [#53032657930](https://github.com/alexalxandrov/HIOS/actions/runs/53032657930): **PASS 25/25**, including sanitizer and parser fuzz checks.
- UEFI/GRUB2/OVMF [#53032657944](https://github.com/alexalxandrov/HIOS/actions/runs/53032657944): **PASS 12/12**, including removable-media boot, GOP readback, Stage 1 desktop, i8042 initialization, PS/2 keyboard/mouse events and a Files Dock click to the live VFS backend.

**Remaining PM-4 acceptance work:**
- The displayed file list is a bounded validated snapshot, not a live interactive view.
- Keyboard/mouse selection, directory navigation and UI-driven create/read/write/rename/delete are not connected to an app-owned command channel.
- The UI-independent File Manager model remains in the VFS library; this constrained child image uses its own bounded VFS RPC path rather than linking that complete model.
- Retain root-owned GOP scanout unless a separate, reviewed display-authority design is accepted.

### PM-4 architecture gate — historical Display boundary inspection (2026-12-31)

Before PR #172, the UI-independent File Manager model was implemented in `services/vfs/src/hios_vfs_file_manager.c` and exposed through `services/vfs/include/hios_vfs_file_manager.h`, but it was not an application entry point and had no live per-process app session integration.

The existing freestanding Display child in `bootstrap/child/payload.c` remains a bounded PING/STOP control service and reports `gop_frames=0`. Bootstrap retains scanout authority and renders the validated File Manager snapshot through `hios_desktop_boot_render()` in the root task. PR #172 adds the bounded application/session/snapshot path above; it does not change that authority boundary or make the Display TCB the framebuffer owner.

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


### PM-5 D1 — VFS service-incarnation fence after crash/restart — HOST-TESTED (2027-01-01)

Commit `c7ce2ae47e0d8bb8d304f9f2a3aef94659f5a587` adds a deterministic service-session regression for an abrupt VFS service loss where no orderly REVOKE acknowledgement is available:

- A client joins VFS incarnation 41 and receives a session token bound to that incarnation.
- The test models loss of the VFS service state without a REVOKE acknowledgement, initializes a fresh VFS RPC server/session table at trusted incarnation 42, and rejoins using the same client badge and page slot.
- The replacement session token must differ; the new service JOIN scrubs the reused shared page before publishing SERVER_READY.
- Replaying the old request/session through the replacement service must be rejected as unauthorized; the new session remains bound to the client badge.
- The replacement session is then revoked through the normal quiesced path.

Exact-head Storage Host Core [#53202773401](https://github.com/alexalxandrov/HIOS/actions/runs/53202773401): **PASS**, strict host tests, ASan/UBSan, CMake/CTest and fuzz smoke. The run emitted `HIOS_VFS_CRASH_RESTART_SESSION_FENCE_PASS old_incarnation=41 new_incarnation=42 badge_reused=1 page_reused=1 stale_session_rejected=1`; VFS session suite passed with 125 checks.

**Acceptance boundary:** this is a host-level service-incarnation/session-fencing test. It does not yet kill and recreate the live seL4 VFS TCB in QEMU/OVMF, re-map all client pages, or prove end-to-end recovery of live PM child TCBs. It does not close PM-5. The existing QEMU child-only restart remains separate evidence; VFS crash recovery in the live kernel path remains open.


### PM-5 D2 — explicit service-death teardown gate — HOST-TESTED (2027-01-01)

The privileged PM↔VFS binding ledger now has a distinct confirm-service-dead transition for the crash path where a server-side REVOKE acknowledgement cannot exist. It is an alternative to, not a shortcut around, normal session revocation:

- The binding must already be QUIESCED; a fault report, timeout, ACTIVE binding or stale handle cannot retire it.
- Bootstrap may call the transition only after it has independently deleted the failed VFS TCB and retired every backend/session holder owned by that service incarnation. In particular, a still-live FS/backend session must be retired separately; loss of the VFS TCB alone is not sufficient.
- The transition clears the old VFS session and enters the same SESSION_REVOKED gate as an acknowledged REVOKE. Endpoint-descendant revocation and private-page unmapping remain mandatory, ordered, separately acknowledged steps before binding-slot reuse.
- Host tests exercise both the normal server-ACK path and the explicit service-death path, including rejection before quiescence and rejection of release before endpoint/page teardown.

**Acceptance boundary:** this is a host-tested state-machine contract, not proof that Bootstrap has yet established those kernel/backend teardown facts. Live VFS fault routing, service teardown, backend-session retirement, endpoint-descendant revocation and VFS recreation remain open PM-5 work.


### PM-5 D3 — live VFS TCB fault routing and fail-closed teardown — IMPLEMENTED / EXACT-HEAD CI PENDING (2027-01-01)

The live VFS TCB now receives a dedicated fault-endpoint capability in its child CSpace slot 4, badge-routed to Bootstrap's existing monitor endpoint. Slot 4 is included in the VFS rollback journal, so the capability is explicitly deleted before the VFS CNode is reclaimed. Bootstrap recognizes the VFS fault badge separately from application faults and enters terminal fail-closed cleanup rather than waiting indefinitely for a VFS REVOKE response.

A disposable QEMU fault-injection scenario sends a one-way root-control test request only after both PM clients are suspended while their VFS sessions remain active. The VFS child then faults on an intentionally unmapped address. The test requires Bootstrap to receive and validate the VM-fault IPC, then reclaim the VFS, FS, Block, client and server TCB/Cspace/Vspace resources and revoke the associated Untyped sources. The Block service context is passed into the fail-closed cleanup path so backend session state is not left live when the FS/VFS consumers are destroyed.

**Acceptance boundary:** this is live fault detection and terminal fail-closed reclamation, not automatic VFS restart. It deliberately does not reuse the PM bindings or rejoin clients. Fresh-incarnation service recreation, backend remount/rebind, client restart and end-to-end stale-capability rejection remain open PM-5 work. Exact-head QEMU/host/UEFI verification is pending for the implementation commit.


### PM-5 D4 — trusted VFS incarnation advance gate — HOST-TESTED / LIVE RESTART OPEN (2027-01-01)

The privileged PM↔VFS binding ledger now records the VFS service incarnation on every prepared binding. The table starts at incarnation 1. A new hios_pm_vfs_binding_advance_incarnation() operation permits a monotonic increment only when every binding slot is EMPTY or permanently RETIRED; a stale expected incarnation, active/prepared/quiesced binding, generation overflow, or output alias is rejected. Newly prepared bindings inherit the table's current incarnation.

The regression extends the service-death path: an advance is rejected while an old binding remains QUIESCED, succeeds only after service-death fencing, endpoint-descendant revocation, page unmapping, binding release and PM reclamation, rejects replay of the old incarnation, and proves a replacement binding is stamped with incarnation 2.

**Acceptance boundary:** this is a host-tested control-plane generation barrier. It does not create a replacement seL4 VFS TCB/CNode/VSpace, re-establish backend sessions, remap client pages, or resume live clients. The Bootstrap runtime must still connect this ledger transition to verified kernel-object destruction and a real service recreation transaction. PM-5 remains OPEN.


### PM-5 D4 — live VFS crash retirement and restart — IMPLEMENTED / EXACT-HEAD CI PENDING (2027-01-02)

The Bootstrap PM↔VFS ledger now persists for the lifetime of the resident root task rather than being reinitialized on every service construction. A successful normal teardown advances the ledger's VFS incarnation only after the old VFS TCB/VSpace, per-client endpoint descendants and private-page mappings have been retired, all two bindings are released, and PM resource records are reclaimed.

The disposable QEMU fault scenario now uses the existing root STOP command as a compile-time fault hook; it no longer adds a separate command handler or a 64-bit fault payload to the child ELF. It is exercised in the no-Block fixture so the service graph can be completely retired and recreated without reusing a destroyed external Block provider. After both clients are quiesced and still have active VFS sessions, the VFS TCB faults through its dedicated badge-routed endpoint. Bootstrap publishes the fault to the resident Supervisor/Guardian, transitions VFS to FAULTED, and enters fail-closed teardown for VFS and both clients. Only after successful TCB/Cspace/Vspace cleanup, endpoint/source revocation, private-page unmap and PM binding/resource release does Bootstrap call the service-death alternative and advance the incarnation.

Bootstrap then constructs a replacement VFS service with the next Supervisor generation and recursively runs the normal two-client attach path. The persistent ledger binds both new PM bindings to the new incarnation. The QEMU scenario requires the same two client badges and page slots to be reusable while both VFS session tokens rotate, proving that the replacement server was initialized with a fresh token-generation seed. The test also requires successful completion of the replacement service's normal lifecycle and teardown.

**Scope boundary:** this proves live VFS crash recovery for the no-Block fixture, including complete retirement and replacement JOIN for two clients. It does not yet prove restart of the Block-backed FS proxy/storage service graph after a VFS crash; that remains a separate PM-5 backend-recovery gate. Exact-head QEMU, OVMF and host CI are pending.


### PM-5 D4 QEMU harness fixes — 2027-01-02

The first QEMU run after adding the PM-4 timeout-order audit stopped before the VFS crash scenario: GNU grep treated the serial capture as binary because it contains NUL bytes, so `grep -n` did not return line numbers. The ordering audit now uses `grep -a -n -m1`, preserving the existing exact marker order while treating the serial log as text. The VFS crash `run_fault_case` completion condition now waits for the final `HIOS_VFS_LIVE_RESTART_PASS`, not the earlier `fail_closed_cleanup_complete` marker. The latter and the replacement VFS's normal incarnation advance `2→3` are separately required in the following acceptance list. No runtime success is claimed until the corrected exact-head QEMU run passes.


**One-shot fault-hook correction (2027-01-02):** the first QEMU run reached the replacement VFS generation 4, rejoined both clients with fresh session tokens, then faulted again when the replacement received its normal STOP. The test hook had applied to every VFS instance. It is now restricted to generation 3; replacement generation 4 runs the normal active-session guard, namespace unmount and STOP reply. The QEMU workflow requires exactly one crash-event marker and separately checks the replacement service's normal incarnation advance from 2 to 3. The corrected implementation is pending exact-head requalification.
