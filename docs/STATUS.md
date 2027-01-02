## 2027-01-02 — PM-5 D4 live VFS crash restart — IMPLEMENTED / CI PENDING

The root Bootstrap now preserves its VFS binding ledger across service constructions and advances the service incarnation after every completed normal teardown. The live QEMU fault path faults VFS through its dedicated endpoint after both PM clients are quiesced, publishes the fault to Supervisor/Guardian, reclaims VFS and client service contexts, retires both bindings through the service-death gate, and advances the incarnation only after kernel cleanup and PM resource release. Bootstrap then constructs a fresh VFS service with a new Supervisor generation and rejoins both clients.

The fault hook replaces the existing STOP handler in the test build to preserve the fixed 27-page child RX limit. QEMU acceptance requires same badge/page reuse with rotated session tokens and successful replacement-service lifecycle. This is limited to the no-Block VFS fixture; Block-backed FS/storage restart remains open. Exact-head CI pending.

## 2027-01-01 — PM-5 D4 VFS incarnation advance gate — HOST-TESTED / LIVE RESTART OPEN

The PM↔VFS binding ledger now stamps every prepared binding with its owning VFS service incarnation. The service incarnation can advance monotonically only after all bindings have passed ordered teardown and are EMPTY or permanently RETIRED. The host regression rejects advancement while an old binding remains QUIESCED, accepts it only after service-death fencing plus endpoint/page cleanup and PM reclamation, rejects replay of the old incarnation, rejects output aliasing and generation overflow, and verifies that the replacement binding carries incarnation 2. Live records must match the current incarnation exactly.

- Implementation commits: a901ace (ledger/API), ed215e6 (incarnation validation and advance gate), bc21337 (service-death restart test), be03071 (exact-incarnation validation), ec2c859 (alias and overflow regressions).
- Exact-head Process Manager run [#53208791842](https://github.com/alexalxandrov/HIOS/actions/runs/53208791842) **PASS**, strict warnings and ASan/UBSan. The binding suite emitted `incarnation_advance_gated=1 stale_incarnation_rejected=1` and passed 1390 checks.
- The Storage/Graphics/refinement runs on the immediately preceding code head be03071 were still being qualified; exact-head QEMU/OVMF for ec2c859 has not yet passed.

This is a control-plane generation barrier only. It does not recreate the live seL4 VFS TCB/CNode/VSpace, rebind FS/Block backend sessions, remap child pages or resume clients. D4's host contract is in place; live service recreation remains open under PM-5.

## 2027-01-01 — PM-5 D3 live VFS fault routing — IMPLEMENTED / CI PENDING

The VFS TCB now has a dedicated badge-routed fault endpoint in child CSpace slot 4. Bootstrap recognizes VFS VM-fault events and enters fail-closed teardown. A disposable QEMU scenario injects a live VFS fault after both PM clients are suspended, while sessions remain active, and requires reclamation of VFS, FS, Block, client and server service contexts. The cleanup journal explicitly deletes the new fault endpoint capability and the Block service context is included so backend session state is not left live.

This increment proves fault routing and terminal cleanup only; it does not restart VFS or rejoin clients. Fresh-incarnation restart and live session rebinding remain open PM-5 work. Exact-head CI is pending.

## 2027-01-01 — PM-5 D2 service-death teardown gate — HOST-TESTED

The privileged PM↔VFS binding ledger now supports an explicit service-death path when a crashed VFS cannot acknowledge REVOKE. It is legal only after client quiescence and a trusted Bootstrap proof that the failed VFS TCB and all incarnation-owned backend/session holders have been retired. Endpoint descendants must still be revoked and private pages unmapped before the binding slot can be reused. Host tests cover the alternative transition and its ordering constraints. This does not yet establish the kernel/backend proof or implement live VFS restart; PM-5 remains OPEN.

## 2027-01-01 — PM-5 VFS crash/restart session fence — HOST-TESTED

- Feature branch `rebase/fs09-pm4-live-file-manager-main-20270101`, current work includes commit [`c7ce2ae`](https://github.com/alexalxandrov/HIOS/commit/c7ce2ae47e0d8bb8d304f9f2a3aef94659f5a587): the VFS service-session test now models abrupt service loss, starts a fresh trusted incarnation (41 → 42), reuses the same badge/page slot, verifies page scrubbing, and rejects the old session token.
- Exact-head Storage Host Core [#53202773401](https://github.com/alexalxandrov/HIOS/actions/runs/53202773401) **PASS**: strict host tests, ASan/UBSan, CMake/CTest and fuzz smoke. Marker: `HIOS_VFS_CRASH_RESTART_SESSION_FENCE_PASS old_incarnation=41 new_incarnation=42 badge_reused=1 page_reused=1 stale_session_rejected=1`; VFS session tests: 125 checks.
- Process Manager strict host tests [#53202773320](https://github.com/alexalxandrov/HIOS/actions/runs/53202773320) **PASS** on the same code head, including eight-worker concurrent resource accounting and eight-client × three-cycle PM/VFS binding restart/rejoin host tests.
- **Boundary:** the VFS restart case is host-level. It does not prove a live seL4 VFS TCB crash/recreation, remapping of client pages, or reattachment of live PM child TCBs. PM-5 remains OPEN. QEMU and UEFI/OVMF exact-head qualification for this latest commit were still running at the time of this entry; no completion is claimed here.
- PR [#180](https://github.com/alexalxandrov/HIOS/pull/180) remains open; `main` is untouched. PM-4 acceptance remains based on its previously recorded evidence; the current branch continues exact-head qualification.

---

## 2026-12-31 — FS-09 PM-3 trusted dynamic VFS attachment — COMPLETE

- PM-3 implementation was completed in [PR #176](https://github.com/alexalxandrov/HIOS/pull/176), exact validated source head `5991bac993077996c4d5d3bec33e774211dd29c1`. PM-3 closes the trusted per-process VFS endpoint/page grant, manifest-scoped JOIN, ordered REVOKE, session invalidation and fail-closed attach rollback contract. This does **not** close FS-09 as a whole.
- The VFS worker now has a persistent root-controlled JOIN/REVOKE/STOP loop and eight separately backed/mapped private client-page slots. Bootstrap uses one PM-owned attach adapter: it looks up the exact CONSTRUCTED process generation, selects a free page slot, derives its endpoint badge from `instance_id + process_generation`, mints the child endpoint, maps a private page, and issues JOIN using rights and mount scope from the sealed manifest. The VFS grant reply is checked against that manifest before PM activation.
- REVOKE occurs only after the exact child TCB is suspended/quiesced. VFS acknowledges revocation, closes session-owned handles, clears page request/response/session state, invalidates the session generation and returns the page slot. Bootstrap then revokes endpoint descendants, unmaps/deletes page caps and releases process resources.
- Capacity and security regressions cover all eight binding/page slots, distinct generations/badges, allocation and reuse, peer-session replay, stale-token replay after page reuse, path-scope confinement and page scrubbing. The live kernel integration exercises two distinct PM child TCB contexts on distinct pages; it does **not** claim eight simultaneously live child TCBs.
- Exact-head qualification for `5991bac993077996c4d5d3bec33e774211dd29c1`: QEMU [#53047831615](https://github.com/alexalxandrov/HIOS/actions/runs/53047831615) **PASS** (10/10 independent cold boots and all five PM-3 attach fault-injection cases, including post-JOIN exact-session REVOKE acknowledgement and complete fail-closed cleanup); Storage Host Core [#53047831562](https://github.com/alexalxandrov/HIOS/actions/runs/53047831562) **PASS** (strict VFS/FS tests, ASan/UBSan, FatFs, CMake/CTest and fuzz smoke); Python [#53047831567](https://github.com/alexalxandrov/HIOS/actions/runs/53047831567) **PASS**; Process Manager strict host tests [#53047831610](https://github.com/alexalxandrov/HIOS/actions/runs/53047831610) **PASS**; UEFI/GRUB2/OVMF [#53047831549](https://github.com/alexalxandrov/HIOS/actions/runs/53047831549) **PASS** (removable GPT/FAT32 image, OVMF boot, GOP and PS/2/Files-surface checks). Evidence artifacts: QEMU [#18362809237](https://github.com/alexalxandrov/HIOS/actions/runs/53047831615/artifacts/18362809237), OVMF [#18364725906](https://github.com/alexalxandrov/HIOS/actions/runs/53047831549/artifacts/18364725906).
- **Remaining boundaries:** the eight-client capacity is host-tested, while the live seL4 boot acceptance attaches two test children. PM-5 retains broader restart/rejoin/crash/resource-exhaustion and multi-instance lifecycle qualification. PM-4 retains the full interactive File Manager command/UI path. FS-10 security review, complete allocation-site quota enforcement, Secure Boot and physical Target 001 qualification remain separate open gates. The OVMF image is an unsigned developer image.

---

## 2026-12-31 — owner-approved FS-09 / FS-10 scope decisions

**Decision baseline:** `main` commit `b79d382154677981e5ee42853df8c84082500dd1` (tree `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`). These decisions were supplied by the project owner on 2026-12-31.

### FS-09 scope boundary

- FS-09 is the native application-runtime and application-facing filesystem integration phase. PM-0 through PM-3 are COMPLETE for their documented bounded acceptance profiles. Its remaining exit gates are PM-4 and PM-5: a fully interactive graphical File Manager app using its own VFS session, plus broader multi-instance, restart, stale-session, crash, resource-exhaustion and lifecycle qualification.
- HPM/package format, source-build-on-install, isolated package build environment, multi-file atomic package installation, complete installed system image, and package/update transaction machinery are **explicitly moved out of FS-09** into planned **FS-11 — Packaging and System Installation**. This is an owner-approved scope change, not a waiver or completion claim for those capabilities.
- ADR-0006 remains accepted as the long-term direction. Moving its implementation work to FS-11 does not reject or weaken that direction.

### FS-10 reviewer assignment

- The project owner assigned ChatGPT (GPT-6) to conduct the available AI-led technical security review because no other reviewer is available.
- This is an **AI-assisted self-review under owner direction**, not an independent third-party audit or external certification. Reports must state that limitation plainly.
- The full security-review scope is unchanged: exact-baseline inventory, complete line coverage, threat analysis, findings, remediation evidence, regression tests and residual-risk disposition are still required. Passing CI, static scans or successful emulator boots alone do not close the audit.
- The immutable starting baseline for this review is `b79d382154677981e5ee42853df8c84082500dd1`; the audit branch is `audit/fs10-ai-led-20261231`. The existing 2026-12-30 inventory is historical and must be refreshed against this baseline before any coverage is claimed.

## 2026-12-31 — FS-09 PM-2 bounded registered-app launch ACCEPTED

- PM-2 implementation PR [#145](https://github.com/alexalxandrov/HIOS/pull/145) merged to `main` as `aefe55e02af3c8d934f13db2378dd793c2d4fa16`; exact PR head: `2e4f0b9c2a80ca339382d660384d5ff6eb8fed48`.
- The trusted static registry launches one fixed `VSpaceProbe` child ELF in a separate TCB, CSpace and VSpace. Its build-bound image identity is generated from the exact immutable ELF snapshot consumed by the loader. The probe receives **no VFS endpoint, no VFS rights and no mount scope**.
- The tested path confirms registration, child READY over the isolated IPC endpoint, the intentional memory-isolation fault, then STOPPING → QUIESCED → REVOKED → RECLAIMED. The metadata resource ledger rejects quota overflow and reclaim while reservations remain.
- Exact PR-head validation: Python [#52963323921](https://github.com/alexalxandrov/HIOS/actions/runs/52963323921) PASS; strict Process Manager host tests [#52963323924](https://github.com/alexalxandrov/HIOS/actions/runs/52963323924) PASS; QEMU [#52963323919](https://github.com/alexalxandrov/HIOS/actions/runs/52963323919) PASS with all required lifecycle/reclaim markers in 10/10 cold serial logs; UEFI/GRUB2/OVMF [#52963323929](https://github.com/alexalxandrov/HIOS/actions/runs/52963323929) PASS with all required markers in 10/10 cold serial logs. OVMF evidence artifact: [#18328817684](https://github.com/alexalxandrov/HIOS/actions/runs/52963323929/artifacts/18328817684).
- **Acceptance boundary:** this closes the first registered-app launch prototype only. The probe is not the graphical File Manager; it does not establish dynamic per-app VFS join/grant/revoke; quota reservation is a metadata ledger rather than complete allocation-site enforcement; and the test does not prove every partial-creation failure path. These remain PM-3/PM-4/PM-5 and FS-10 concerns. The OVMF image is unsigned; Secure Boot and physical Target 001 are not qualified.

---

### Live phase state at this checkpoint

- FS-00 through FS-08: COMPLETE for their documented bounded acceptance profiles.
- FS-09: PARTIAL. PM-0 through PM-3 are complete for their documented bounded scopes. PM-4 now has an interactive, generation-bound File Manager command-channel implementation in draft PR #180 (`34485925ede87084432c265238b9eaba33a86eb0`): independent child TCB/CSpace/VSpace, own VFS session, root-mediated rendering, UI actions for navigation and file operations, read-only CREATE denial, and block-backed RW round-trip. Exact-head QEMU/OVMF acceptance is running; do not credit older pre-rebase workflow results. PM-5 remains OPEN for broader multi-instance restart/rejoin, stale/malformed RPC, resource exhaustion, child/VFS crash, and rollback/cleanup qualification. HPM/package/install remains in FS-11.
- FS-10: IN PROGRESS. Immutable-baseline review covers 56 complete files / 14,887 lines plus 6 partial files / 7,834 inspected lines (62/273 distinct candidates); 211 candidates remain without baseline review. Eight post-fix source/test files / 1,844 lines and one separate 118-line source-lock document were also reviewed; PM-002 and PM-003 remediations are recorded as targeted post-baseline deltas, not additional complete-file baseline reads. PM-002 is REMEDIATED / RETESTED for the fixed embedded child-image launch path by PR #178. PR #179 is now merged as `fbbc912e7b4b63a74cc68ef22a66433445b59589`, adding allocation-coupled per-instance accounting for the fixed PM-2 VSpaceProbe path; PM-003 remains OPEN for PM-3/PM-4 service/app resources. IPC-001 and SOURCE-001 remain OPEN. PM-001, PM-004, PM-005, SUP-001 and DOC-002 are remediated/retested for their bounded scopes. PR #164 adds tracked/untracked/ignored-input rejection to the pinned seL4 source-lock validator; publisher-signature authenticity and full toolchain provenance remain open. This is AI-led self-review, not independent assurance; no full audit sign-off.
- FS-11: PLANNED, not started.
- Physical Target 001, Secure Boot/measured boot, DMA/IOMMU and device qualification remain separate hardware/platform gates. No physical-device operation is authorized by these scope decisions.

See [FS-10 AI-led review protocol](security/FS10-AI-LED-REVIEW-PROTOCOL-20261231.md) and [FS-11 packaging and installation plan](research/HIOS-FS-11-PACKAGING-AND-INSTALLATION-PLAN-20261231.md).

---

## 2026-12-31 — FS-09 PM-0 inventory complete; PM-1…PM-5 remain open

- Completed the PM-0 control-plane inventory at main baseline `3871fadfe7346077885625f33bf86251e9d2f2ed`: [PM-0 inventory](research/HIOS-FS-09-PM-0-INVENTORY-20261231.md).
- The inventory confirms the current runtime is a fixed service test harness: one embedded child ELF with service-role dispatch, fixed VFS client badges/pages and a finite request loop. The desktop shell emits `APP_LAUNCH_REQUESTED`; no process-creation consumer was found.
- PM-1 static app registry/process table, PM-2 isolated app launch, PM-3 trusted dynamic VFS join/grant/revoke, PM-4 graphical File Manager app, and PM-5 multi-client lifecycle/qualification remain OPEN.
- FS-09 remains PARTIAL / NOT COMPLETE. This PM-0 checkpoint is documentation/inventory only; it adds no launch code.

---

## 2026-12-30 — owner architecture decisions: ADR-0002 and ADR-0006 ACCEPTED at direction level

- The project owner accepted [ADR-0002](adr/0002-native-abi-ipc.md) as the HIOS-owned Native ABI / typed IPC / capability-authority architectural direction. Public ABI details, IPC wire formats, process/runtime contracts, timer/IRQ ownership and other detailed mechanisms remain open specifications.
- The project owner accepted [ADR-0006](adr/0006-application-runtime-and-packages.md) as the Native-first application, HPM, source-first compile-on-install, isolated build and transactional-install direction.
- Long-term compatibility with other operating-system ecosystems is a required HIOS capability, including selected Windows and macOS/Darwin application targets plus other selected ecosystems. It is staged for later specification and implementation; it is not optional, and no universal compatibility guarantee is made.
- Direct code reuse from Windows, macOS/Darwin and any other OS is permitted as an engineering method when exact file-level rights allow it. Each import still requires pinned provenance, license/notice review, dependency and architecture analysis, security review, tests and a docs/components/ record. Proprietary/restricted source without explicit rights remains excluded.
- These approvals establish direction, not completed implementation. They do not close FS-09 or FS-10 and do not approve a concrete HPM format/CLI, build sandbox, transaction engine, executable ABI or compatibility runtime.

---
## 2026-12-30 — FS-08 bounded metadata cache: COMPLETE

Implementation branch: `feature/fs08-inline-cache-20261230`.
Validated runtime source SHA: `addbcfd7dd840c91fcce02e59e833fc1df2318f9`.
Scope: declared bounded HIOS ext4/JBD2 profile; single serialized worker; one 512-byte runtime metadata-cache line. This does not claim full ext4 compatibility, general POSIX semantics, concurrent I/O, or physical-disk qualification.

### Delivered

- Added a caller-owned fixed-capacity read-through LRU block-cache API (maximum 1,024 entries), plus a compact single-entry variant. Both use no heap allocation, do not add device rights, validate bounds/aliasing, reject stale/failed provider data, support invalidation, and remain externally serialized.
- The isolated FS TCB uses a minimal inline one-line cache in the existing authorized Block Service read callback, rather than linking the larger LRU library into the fixed-size child ELF. A hit bypasses Block Service request construction and therefore does not consume a transport sequence number; a miss uses the existing READ session.
- Cache state is invalidated on writes to its LBA and on FLUSH. Ambiguous write/flush failure clears the line and disables the cache; clean remount reads raw while remounting and only re-enables after the new writable backend is ready.
- A runtime smoke probe executes after initial writable mount and clean remount: it reads LBA 2 twice via the production FS block callback, asserts byte identity and a cache hit, and emits `HIOS_FS_BLOCK_CACHE_SMOKE_PASS` / `HIOS_FS_BLOCK_CACHE_HIT`. Failure prevents backend readiness.
- Expanded the bounded child image to 25 RX pages and synchronized the ELF validator, linker layout and CSpace slots. Final root layout: 36 server slots, 36 client slots, 38 VFS service slots, 44 FS service slots; FS writer workspace follows the private IO frame and the owner-copy cap remains inside the 176-slot reservation.

### Exact evidence

- Storage Host Core [#52788356242](https://github.com/alexalxandrov/HIOS/actions/runs/52788356242), source SHA `1b685d03e214260493adffc1b58bf47253fd7f68`: **PASS**. General cache test 47 checks; compact cache test 27 checks; strict warnings and ASan/UBSan passed; CMake/CTest **26/26**. The storage cache source blobs were unchanged in the subsequent runtime-only commits.
- QEMU [#52790170597](https://github.com/alexalxandrov/HIOS/actions/runs/52790170597), exact runtime SHA `addbcfd7dd840c91fcce02e59e833fc1df2318f9`: **PASS**. Ten independent cold boots; each serial log contains the cache-hit and byte-identity smoke markers, the FS-06 write/flush/remount mutation matrix, NX/W^X and Supervisor/rollback acceptance. QEMU evidence artifact ID `18256454221`.
- UEFI/GRUB2/OVMF [#52790170487](https://github.com/alexalxandrov/HIOS/actions/runs/52790170487), same exact runtime SHA: **PASS**. Disposable 128 MiB GPT/FAT32 image with a source-bound manifest; 10/10 cold OVMF boots passed. OVMF evidence artifact ID `18258036140`.
- UEFI image SHA-256: `6fdb3410a6234bc06c8601bd29ba9ce7fb8289d817e7bafee9a768e045303969`. Manifest marks it an unsigned developer image; Secure Boot is not qualified.

**FS-08 exit gate: COMPLETE** for this bounded cache/runtime scope. No concurrency/read-ahead, full ext4/POSIX compatibility, physical storage, Secure Boot or production-readiness claim is made.

---

## 2026-12-30 — owner-approved FS-09 Process Manager implementation direction

- The owner approved Bootstrap/root task as trusted Process Manager for the first native app-launch prototype; use a static trusted application catalog, per-app TCB/CSpace/VSpace, and per-app badge-bound VFS endpoint/private IPC page.
- Process Manager validates app ID against the registry, resolves only the registered verified ELF, accounts resources, supervises READY/stop/quiescence, and performs endpoint/session revocation and generation invalidation before resource reuse.
- This direction is recorded in [HIOS Native Process Manager FS-09 plan](research/HIOS-NATIVE-PROCESS-MANAGER-FS-09-PLAN-20261230.md). Public Native ABI, IPC wire format, executable ABI, scheduler, timeout/cancellation, timer/IRQ and final manager topology remain open.
- This is an approved design direction, not implementation evidence. FS-09 remains PARTIAL until the live path and application acceptance gates pass.

---
## 2026-12-30 — FS-09 application-facing filesystem integration: PARTIAL

- Owner-approved layout: one primary ext4 volume plus FAT32 EFI System Partition; there is no second internal writable data volume. See [FS-09 mount and authority contract](research/HIOS-SYSTEM-MOUNT-LAYOUT-FS-09-20261230.md).
- Added a fixed-memory VFS RPC client, seL4 Call/Reply adapter and UI-independent bounded file-manager model; merged PR [#125](https://github.com/alexalxandrov/HIOS/pull/125) to `main` as `a6e79478188f77082dfc7ba34dd7c7af9399b315`.
- Rebased exact functional source commit `115215635fa77717a0430d123d447337b4ddc72c`: Storage Host Core [#52799125995](https://github.com/alexalxandrov/HIOS/actions/runs/52799125995) **PASS** — RPC client 64 checks, seL4 host transport shim 34 checks, file-manager model 138 checks, strict warnings, ASan/UBSan, parser fuzz smoke and CTest **29/29**. Python tests [#52799126010](https://github.com/alexalxandrov/HIOS/actions/runs/52799126010) **PASS**. QEMU [#52799117909](https://github.com/alexalxandrov/HIOS/actions/runs/52799117909) **PASS** — 10/10 independent cold boots plus bounded Supervisor timeout/rollback fault injection.
- The file-manager layer is a 32-entry, UI-independent model for navigation/list/create/read/replace/rename/delete/sync; it is **not a graphical application**. The seL4 adapter test uses a host ABI shim and the real badge-bound VFS dispatcher; it is not an executed kernel IPC qualification. The live VFS server remains a finite integration harness; no per-app endpoint grant/join service, process lifecycle, File Manager GUI, package installer or full installed ext4 system image is delivered. PR [#129](https://github.com/alexalxandrov/HIOS/pull/129) has since merged bounded nested-directory create/remove support into main. PR [#130](https://github.com/alexalxandrov/HIOS/pull/130) merged bounded nested-file CRUD through VFS on 2026-12-30. This remains a finite VFS prototype and does not close dynamic per-app authority, graphical File Manager, packaging or installed-system gates. Same-inode COW overwrite through JBD2 plus explicit SYNC is implemented for the bounded regular-file profile; main tests two recovery cuts (old-before-commit/new-after-commit). PR #127's full COW write/FLUSH boundary matrix passed exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271): 15 writes (9 old/6 new), 7 FLUSHes (4 old/3 new), ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke. Multi-file package staging/atomic install semantics remain incomplete. ADR-0006/HPM is now ACCEPTED at the direction level; the installer, transaction engine and package format are not implemented.

**FS-09 is NOT COMPLETE.** See [FS-09 client implementation checkpoint](research/HIOS-FS-09-VFS-CLIENT-20261230.md).

---

## 2026-12-30 — FS-10 whole-project audit and release qualification: NOT COMPLETE

- Updated candidate source inventories are recorded in [AUDIT-COVERAGE.md](security/AUDIT-COVERAGE.md).
- Independent audit task is prepared in [FS10-INDEPENDENT-SECURITY-AUDIT-PROMPT.md](security/FS10-INDEPENDENT-SECURITY-AUDIT-PROMPT.md). The prompt is ready for the designated independent agent; its audit has not yet been executed or signed off. They are inventories, not security sign-offs.
- The repository-wide security audit remains OPEN; changed executable/build/test files in FS-08 and FS-09 are still NOT REVIEWED for final approval. No file is labelled AUDIT COMPLETE.
- No complete source-build installer/package format, installed ext4 system image, signed update flow, physical Target 001 qualification, DMA/IOMMU or interrupt-remapping qualification exists yet. The developer boot image is unsigned and not Secure Boot qualified.

**FS-10 exit gate: NOT MET.** No release or production-readiness claim is made. See [FS-10 release qualification checkpoint](research/HIOS-FS-10-RELEASE-QUALIFICATION-20261230.md).

---

## 2026-12-30 — FS-07 durability, recovery and consistency tooling: COMPLETE

Implementation branch: `feature/fs07-recovery-fuzz-20261230`.  
Validated exact source SHA: `b7c65ee1d166e6cc7299e331f861a34d1214f194`.  
Integration PR: [#121](https://github.com/alexalxandrov/HIOS/pull/121).  
Detailed evidence and explicit limitations: [FS-07 consistency close-out](research/HIOS-FS-07-CONSISTENCY-AUDIT-20261230.md).

### Delivered and validated

- Re-validated the 19-write-boundary and 7-FLUSH-barrier power-loss/recovery matrices on the exact source. These tests are inherited from FS-05 and are not misrepresented as newly added.
- Added a read-only offline ext4 namespace checker for the bounded HIOS profile: unique names, directory references, inode types/link counts, block counts and reachable physical data-block alias detection.
- Added CTest coverage for directory-created, directory-removed and directory-rename images.
- Added a read-only parser fuzz harness for GPT, FAT32, ext2, ext4 and internal JBD2 recovery-snapshot paths, using immutable valid fixtures plus raw malformed inputs.
- Exact-head Storage Host Core push [#52752500037](https://github.com/alexalxandrov/HIOS/actions/runs/52752500037) and PR [#52752507202](https://github.com/alexalxandrov/HIOS/actions/runs/52752507202): **PASS**. Sanitizer, integration, CMake/CTest and the full 5,000-iteration libFuzzer smoke all passed.

**FS-07 exit gate: COMPLETE** for the declared bounded HIOS ext4/JBD2 writer profile. This does not claim full ext4 support, physical-storage qualification, an exhaustive fuzz campaign, production readiness or formal verification. Next phase: **FS-08 — cache, performance and controlled concurrency**.

---

## 2026-12-30 — FS-06 capability-safe writable VFS: COMPLETE

Implementation branch: `feature/fs01-isolated-vfs-20261227`.  
Validated exact source SHA: `2989fe90dba6cd7b18aa1433a580e854b33a6a56`.  
Merged PR: [#120](https://github.com/alexalxandrov/HIOS/pull/120), merge commit `31ddfb68d53aa6cc9637c1ec8ca9729b339f4a60` on `main`.

### Delivered and runtime-verified

- VFS, FS and Block execute in isolated service TCBs with dedicated CSpace/VSpace and bounded IPC pages. The FS TCB receives a separate Block READ+WRITE+FLUSH capability; recovery access is sealed/revoked before the resident writer session is enabled.
- VFS sessions are badge-bound and generation-bound. Read-only mutation is denied; peer-session handles are rejected; replay/stale requests are rejected; revocation closes handles and the namespace is unmounted during teardown.
- The FS TCB keeps filesystem parsing and ext4/JBD2 writer state out of the VFS TCB. Writable operations are routed through the private FS RPC page and dedicated Block endpoint.
- The live mutation matrix passes: CREATE, WRITE, APPEND, TRUNCATE, RENAME, UNLINK, MKDIR, RMDIR, two SYNC barriers, clean unmount/remount and readback. The runtime serial includes `HIOS_FS06_RUNTIME_CREATE_WRITE_READ_SYNC_REMOUNT_PASS` and `HIOS_FS06_RUNTIME_MUTATION_MATRIX_PASS create=1 write=1 append=1 truncate=1 rename=1 unlink=1 mkdir=1 rmdir=1 sync=2`.
- The same serial evidence confirms `HIOS_FS_SERVICE_READY recovery_replayed=1 backend_mounted=1`, `HIOS_FS_WRITABLE_EXT4_BACKEND_READY`, VFS isolated/multi-client/replay/revocation markers and `HIOS_BLOCK_SERVICE_TCB_PASS ... cleanup=1 resources_zero=1`.

### Exact-head evidence — all runs used source SHA `2989fe90dba6cd7b18aa1433a580e854b33a6a56`

- QEMU [#52743924381](https://github.com/alexalxandrov/HIOS/actions/runs/52743924381): **PASS** — ten independent cold boots; FS-06 mutation matrix in all ten cold-boot serial logs; Supervisor timeout/rollback fault-injection stage passed.
- UEFI/GRUB2/OVMF [#52743924285](https://github.com/alexalxandrov/HIOS/actions/runs/52743924285): **PASS** — exact-source GPT/FAT32 image provenance; ten independent OVMF cold boots; FS-06 mutation matrix in all ten cold-boot serial logs; GOP framebuffer and PS/2 input acceptance passed.
- Storage Host Core [#52743924328](https://github.com/alexalxandrov/HIOS/actions/runs/52743924328): **PASS**, including sanitizer and CMake/CTest stages.
- Python host tests [#52743924361](https://github.com/alexalxandrov/HIOS/actions/runs/52743924361): **PASS**.
- Resource Accounting [#52743924332](https://github.com/alexalxandrov/HIOS/actions/runs/52743924332): **PASS**.
- seL4 17.0.0 hosted refinement workflow [#52743924269](https://github.com/alexalxandrov/HIOS/actions/runs/52743924269): **PASS**. Its X64 formal-proof checkpoint was skipped; no formal-verification claim is made.

### Scope and limitations

The runtime test volume is a bounded disposable 96KiB RAM-backed ext4 image with a separate RAM durable snapshot. This proves the bounded RPC/Block/FS integration and FLUSH/remount behavior in the emulator; it does not establish persistence after destruction of the RAM backing, general-purpose ext4 compatibility, physical-disk/NVMe support, power-loss qualification or production readiness. The bounded FS-05 format and unsupported-feature limits remain in force. No physical disk, DMA/IRQ/MMIO/PCI, EFI partition or firmware operation was performed.

**FS-06 exit gate: COMPLETE** for the declared bounded HIOS runtime profile. Next phase: **FS-07 — durability, recovery and consistency tooling**. PR #120 is merged into `main` at `31ddfb68d53aa6cc9637c1ec8ca9729b339f4a60`.

---

## 2026-12-29 — FS-06 implementation checkpoint (historical; superseded by the 2026-12-30 COMPLETE record)

Implementation branch: `feature/fs01-isolated-vfs-20261227`.  
Latest source head reviewed: `2620f42a9fe018aa348d77ae20cc94a29cb7be27`.  
Draft PR: [#120](https://github.com/alexalxandrov/HIOS/pull/120) (open; not merged; title still reflects FS-01–FS-05).

### Implemented in the runtime path

- The Block TCB now maps a bounded disposable 96KiB volatile RAM volume and a separate 96KiB durable image. Its provider accepts arbitrary in-range 512-byte sector reads/writes; FLUSH copies the complete volatile image to the durable image. Physical disks and device MMIO are not involved.
- The Block TCB issues a dedicated VFS writer session with READ+WRITE+FLUSH+INFO rights, separate from the read-only VFS session and the temporary recovery session. It is reached through a distinct endpoint and badge `0xf40`.
- FS CSpace owns distinct slots for read (7), recovery (8) and writer (9). Recovery is sealed/revoked before the writer transport is initialized. The FS service uses the post-recovery read session for reads and the dedicated writer session for writes/FLUSH.
- The child payload links `hios_ext4_write.c`. The isolated FS TCB initializes `hios_vfs_ext4_backend_init_rw()` with private writer workspace (16KiB), two independent bounded JBD2 plan arrays and a replacement buffer (4KiB), each mapped only in the FS VSpace.
- FS RPC SYNC now clears its path fields, runs the ext4/JBD2 sync barrier, unmounts, reopens the journal reader, performs a clean remount and reinitializes the writable backend.
- QEMU client test code now exercises CREATE → OPEN_WRITE → WRITE → CLOSE → SYNC/remount → OPEN_READ/READ-back. A separate read-only VFS client attempts CREATE and must receive `PERMISSION_DENIED`. Replay and peer-session denial tests remain in the same bounded endpoint run.

### Exact-head CI and remaining exit gate

- At `2620f42a9fe018aa348d77ae20cc94a29cb7be27`, Python/Host Tests [#52589290200](https://github.com/alexalxandrov/HIOS/actions/runs/52589290200), Resource Accounting [#52589289926](https://github.com/alexalxandrov/HIOS/actions/runs/52589289926), and seL4 refinement workflow [#52589289923](https://github.com/alexalxandrov/HIOS/actions/runs/52589289923) report **PASS**. The X64 formal-proof checkpoint is not claimed.
- Exact-head Storage Host Core [#52589289927](https://github.com/alexalxandrov/HIOS/actions/runs/52589289927), QEMU [#52589289952](https://github.com/alexalxandrov/HIOS/actions/runs/52589289952), and UEFI/OVMF [#52589289957](https://github.com/alexalxandrov/HIOS/actions/runs/52589289957) were still running when this entry was refreshed.
- The QEMU workflow now requires the writer-session, writable-backend, remount, create/write/readback and read-only-denial markers. A green boot marker alone is insufficient; the exact runtime markers and ten cold boots must pass.
- The implementation remains deliberately bounded to the seeded 96-block, one-group ext4 RAM image and the FS-05 writer profile (root-level files; up to four 1KiB data blocks per file). This does not claim general-purpose ext4 compatibility, hardware storage support, power-loss persistence across destruction of the Block TCB's RAM backing, or formal verification.
- The Block/FS integration runs from the normal boot's resident-Supervisor lifecycle through the Block Service experiment, which launches the VFS and FS TCBs with the delegated Block grant. The earlier fixture-only Supervisor cycles still run without a Block grant; the FS runtime acceptance is the subsequent supervised Block-backed cycle.

**FS-06 status: IN PROGRESS — not closed yet.** Close only after the exact-head Storage Host Core, QEMU and UEFI workflows pass and the required runtime markers prove the writable VFS path, durable FLUSH, clean remount/readback, read-only client denial, replay rejection, revocation and teardown. Scope remains disposable QEMU/RAM only; no physical disk, NVMe, DMA/IRQ/MMIO/PCI, EFI or firmware operation is part of this phase.

---

## 2026-12-29 — FS-05 bounded ext4/JBD2 backend: COMPLETE

Implementation branch: `feature/fs01-isolated-vfs-20261227`.  
Exact tested branch HEAD: `6c4db702987cb43c569cd57926981867ebf7db75`.  
Draft PR: [#120](https://github.com/alexalxandrov/HIOS/pull/120) (not merged).

- **FS-05: COMPLETE (100% phase gate for the declared bounded profile).** The selected HIOS-owned ext4/JBD2 formatter, multi-group allocation, bounded file/directory mutation, durable sync, clean unmount/remount, offline `check|recover`, and runtime VFS recovery-before-mount are implemented.
- **Format:** 1KiB ext4 blocks; internal 1,024-block (1MiB) JBD2 v2 journal; supported ext4 masks compat HAS_JOURNAL (0x0004), incompat FILETYPE|EXTENTS (0x0042), ro-compat SPARSE_SUPER (0x0001); unsupported features fail closed.
- **Geometry:** source ceiling 4,096 groups × 8,192 blocks (approximately 32GiB, 32-bit block addressing). Hosted geometry validation exercises 65 groups / 545,260,544 bytes using sparse/counting callbacks; it is not a full 545MiB or 32GiB stress format/check.
- **Mutation boundary:** root-level regular files, one contiguous extent of up to four 1KiB blocks (4KiB per file), create/COW overwrite/append/shrink truncate/unlink/rename; root child-directory create/empty remove. Nested trees, multi-extents, sparse files, hard/symlinks, permission/ownership changes and concurrent writers remain unsupported.
- **Durability/recovery:** ordered data, JBD2 commit/checkpoint and explicit Block Service FLUSH barriers; fault-injected write/FLUSH recovery tests; runtime VFS captures/revalidates/replays committed journal records through a dedicated recovery capability before clean mount. Recovery state is private to VFS (4KiB frame, 3,960 bytes / 192 entries).
- **Offline tools:** `hios-ext4-offline check IMAGE` is read-only; `hios-ext4-offline recover IMAGE` replays a recovery-required regular-file image and verifies the clean result.
- **Exact-head Storage Host Core [#52501019840](https://github.com/alexalxandrov/HIOS/actions/runs/52501019840): PASS** — ASan/UBSan, CMake/CTest **19/19**, including ext4 format/write, offline check/recover and VFS recovery-store targets; `e2fsck -fn` 1.47.2 passed the exported disposable images without repair.
- **Exact-head QEMU [#52501019906](https://github.com/alexalxandrov/HIOS/actions/runs/52501019906): PASS.** **UEFI/GRUB2/OVMF [#52501019831](https://github.com/alexalxandrov/HIOS/actions/runs/52501019831): PASS.**
- **Python [#52501019836](https://github.com/alexalxandrov/HIOS/actions/runs/52501019836) and Resource Accounting [#52501019837](https://github.com/alexalxandrov/HIOS/actions/runs/52501019837): PASS.** Hosted refinement/lint [#52501019881](https://github.com/alexalxandrov/HIOS/actions/runs/52501019881): PASS; its X64 proof checkpoint was **SKIPPED**, so no formal-proof claim is made.
- **FS roadmap overall: 54.55% (6 of 11 phases complete).** This is phase-deliverable progress, not production readiness, physical hardware qualification, full-ext4 compatibility or formal verification.
- **Deferred by design:** client-visible writable VFS RPC/handle rights/session quotas are FS-06; broader namespace/filesystem support, adversarial fuzzing and performance qualification are later work. No physical disk, NVMe, PCI/MMIO, IRQ, DMA/IOMMU, EFI partition, firmware or owner-machine configuration was accessed or changed.

**FS-05 exit gate: COMPLETE for the documented bounded HIOS profile.** The feature remains in draft PR #120 and has not been merged into `main`.


---

## 2026-12-28 — historical FS-05 checkpoint (superseded by the 2026-12-29 close-out)

Implementation branch: `feature/fs01-isolated-vfs-20261227`.  
Latest executable source head with multi-group write tests passing: `a105ead719c5e544b9cba2e720b2377ccec07f80`.  
Draft PR: [#120](https://github.com/alexalxandrov/HIOS/pull/120) (open; not merged).

- **ADR-0012: ACCEPTED by the project owner (2026-12-27).** One primary ext4 volume for HIOS root/system/state/apps/package/user data; separate EFI System Partition remains FAT32; HIOS FAT32 access remains read-only; littlefs rejected; donor code reviewed case by case.
- **FS-00–FS-04: COMPLETE** at their documented audit, service-prototype, VFS-contract and owner-decision gates.
- **FS-05: IN PROGRESS (70% engineering estimate; exit gate not yet met).** The HIOS-owned formatter supports up to 64 groups (512MiB at 1KiB blocks). The JBD2 writer now supports root-level create/unlink where the inode and one data block are allocated within the same selected group; each file remains limited to one 1KiB block. A two-group fixture forces allocation into group 1, then verifies create, remount/readback and unlink. Storage Host Core #52375019494 passed ASan/UBSan and CMake/CTest, including 523 writer checks, 7 FLUSH fault boundaries and 19 write fault boundaries. Runtime VFS still does not retain/replay a sealed journal snapshot before mounting a real journaled volume; its Block Service grant remains READ+INFO only. Broader file/directory mutation and standalone offline recovery tooling remain open.
- **Exact-head QEMU #52276735719: PASS** on `564f3d754d0c5aada37819fd97a64c6bc754c823`. Child ELF linked inside the fixed eight-page RX window; **10/10 independent cold starts** passed; Supervisor timeout/rollback fault injection passed. Runtime markers prove the VFS TCB used badge `0xd20`, READ-only session rights, two Block Service reads, and the ext4 probe accepted the expected 1-KiB block size, two-block geometry, one group and feature masks.
- **Exact-head UEFI/GRUB2/OVMF #52276735695: PASS** on the same source SHA. Exact-source removable GPT/FAT32 image and provenance passed; **10/10 independent OVMF cold boots** passed; GOP banner write/readback verified all 588 pixels.
- **Exact-head Storage Host Core #52276735654: PASS.** ASan/UBSan passed; CMake/CTest **14/14 PASS**. Test evidence includes Block Service client adapter 20 checks, ext4 read-only 1250 checks, JBD2 superblock 185 checks, VFS ext4 backend 25 checks and recovery store 23 checks/3916 bytes/192-entry capacity.
- **Exact-head Resource Accounting #52276735610, Python #52276735878 and hosted refinement workflow #52276735625: PASS.** The X64 proof checkpoint in the hosted refinement workflow was skipped; this is not formal-verification evidence.
- **VFS Block Service authority:** the VFS child CSpace slot 7 contains a separately minted endpoint capability carrying badge `0xd20`; the corresponding Block Service session grants READ only. The Block TCB keeps this session distinct from root's full-rights `0xb10` session and root's READ-only `0xc10` session. Bootstrap reserves rollback actions only for the actual VFS child slots 1 and 7; the dependency graph includes both.
- **Runtime ext4 probe scope:** the QEMU RAM provider exposes a four-sector disposable fixture. Its sector at LBA 2 contains a minimal ext4 superblock; VFS reads two sectors via the isolated Block Service and invokes the real HIOS `hios_ext4_probe()`. This fixture is deliberately **not a mountable filesystem image**. It proves the in-domain parser/transport path, not a mounted volume.
- **Still outstanding:** the VFS namespace still mounts its deterministic fixture backend. The runtime ext4 volume is not yet mounted through `hios_vfs_ext4_backend`, and normal VFS STAT/OPEN/READ/READDIR do not yet traverse ext4. The live VFS probe does not read a JBD2 journal or populate the recovery store from a mounted volume. Committed bitmap-update interpretation, cross-transaction recovery authorization, replay/idempotence, allocation/free mutation, WRITE/FLUSH ordering, crash consistency, formatter, offline checker and recovery tools remain outstanding.
- **VFS-private recovery store:** `hios_vfs_recovery_store` fits in 3916 bytes of a 4096-byte frame, bounded to 192 entries. It copies summary/entries in, exposes copy-out accessors, scrubs on clear and advances generation. The VFS TCB gets its own RW/NX page at `0x00611000`; clients receive neither the frame capability nor a PTE at that address. QEMU confirms the expected client access fault.
- The normal ext4 read-only mount profile still rejects journaled/recovery-required volumes. No journal replay, on-disk mutation, writable VFS, formatter, offline checker or recovery engine exists.
- The internal journal UUID binding remains: JBD2 `s_uuid` must match ext4 filesystem `s_uuid`; ext4 `s_journal_uuid` is external-journal-only. External journals remain unsupported.
- No Linux/e2fsprogs source was imported. HIOS code remains independently authored MIT-licensed code based on published on-disk format documentation.
- No physical disk, NVMe controller, EFI partition, firmware, partition table, DMA, PCI, MMIO or IRQ was accessed or modified. Filesystem evidence uses synthetic disposable images and hosted CI fixtures.
- **Overall FS roadmap: approximately 53.55% (5.89 of 11 phase-equivalents by equal phase weighting).** This is a phase-deliverable estimate, not source-code completeness, production readiness, hardware qualification or formal verification.

**Remaining FS-05 gate:** implement practical multi-group writable geometry/allocation and broader file/directory mutation; wire persistent recovery snapshot capture/replay into the runtime VFS volume mount path and prove recovery-before-mount on a restartable disposable image; complete offline check/recovery tooling and rerun exact-head interoperability/fault tests. Keep public writable RPC exposure in FS-06.

---
---

## 2026-12-27 — FS-01 isolated VFS service: implementation and emulator acceptance complete

Implementation branch: `feature/fs01-isolated-vfs-20261227`.
Validated source checkpoint: `c5df69ff6e29e75fd8f29f175698854fe4cfd6f2`.

Final documentation close-out includes ADR-0009 and the FS roadmap update; these commits change documentation only. The QEMU and OVMF workflows are being rerun against this final branch head before moving to FS-02.

- Dedicated VFS service TCB has a separate CSpace/VSpace, receive-only server endpoint, separately badged client Call/Reply capabilities, two private client shared pages, read-only fixture RPC dispatch outside Bootstrap, bounded Supervisor lifecycle and generation-based restart invalidation.
- Two-client integration passed: distinct kernel badges and shared pages, peer-session denial, replay rejection, per-session handle cleanup, session revocation and unmount. Evidence markers: `HIOS_VFS_MULTI_CLIENT_PASS clients=2 distinct_badges=1 distinct_pages=1 peer_session_denied=1 replay_rejected=1 session_revoked=1 unmounted=1` and `HIOS_VFS_SERVER_ALL_REQUESTS_PASS`.
- Exact-source QEMU run [#52129346319](https://github.com/alexalxandrov/HIOS/actions/runs/52129346319): **PASS**. Ten independent cold boots passed; all six Supervisor/Display timeout and rollback fault-injection scenarios passed.
- Exact-source UEFI/GRUB2/OVMF run [#52129346429](https://github.com/alexalxandrov/HIOS/actions/runs/52129346429): **PASS**. Removable GPT/FAT32 image provenance passed; OVMF boot, GOP banner write/readback, 10/10 UEFI cold boots and PS/2 keyboard/mouse input-to-desktop event path passed.
- Storage Host Core run [#52128776680](https://github.com/alexalxandrov/HIOS/actions/runs/52128776680): **PASS** on `9d0d905`. The three commits from that source checkpoint to `c5df69f` changed documentation only (`docs/STATUS.md`, ADR-0009); no executable source or test inputs changed. Host VFS/storage/FatFs, sanitizer and CMake/CTest gates therefore cover the same executable tree.
- No physical disk, DMA, IRQ, MMIO, PCI, NVMe, filesystem writes or Docker were used.

**FS-01: IMPLEMENTATION COMPLETE (100%).** The v1 isolated-service prototype meets the approved ADR-0009 emulator/host acceptance scope. This is not a claim of production filesystem readiness, physical storage qualification, formal verification or whole-system security certification. Next: FS-02, internal VFS contract.

A documentation-only acceptance close-out is being committed now; the QEMU and OVMF workflows will also re-run against that resulting branch head.


---


## 2026-12-27 — FS-00 storage/VFS baseline complete

Baseline main before this work: `25dea2c9ae8b75365f239b14b3a5e258eda41456`.

- Corrected `.github/workflows/hios-storage-host.yml`: added manual dispatch, main and active feature/fix/security/test push branches, and main-targeted PR coverage including FatFs source/test paths.
- Added [storage/VFS baseline audit](research/HIOS-STORAGE-VFS-BASELINE-AUDIT-20261227.md), mapping current block/GPT, ext2, FAT32/FatFs, VFS namespace/RPC, tests and trust boundaries.
- Storage Host Core push run [#52109452756](https://github.com/alexalxandrov/HIOS/actions/runs/52109452756): **PASS** on `b9c67d3e886807a340de8a58ead4cf8fefb15ca0`.
- Storage Host Core pull-request run [#52109500775](https://github.com/alexalxandrov/HIOS/actions/runs/52109500775): **PASS** on `c6c2bdd89045152ce29fa14f5a8d0477d034fa16`. Block/GPT, ext2, GPT-to-ext2 mount, VFS path, badge-bound VFS RPC, GPT/ext2/VFS sanitizers, FatFs FAT32 integration, FatFs ASan/UBSan and CMake/CTest all passed.
- This is host/image-fixture evidence for the current read-only stack. It does not qualify a production filesystem, physical disk, write/flush behavior, crash recovery or isolated VFS service.

**FS-00: COMPLETE. Next: FS-01, dedicated VFS service TCB under accepted ADR-0009.**

---

## 2026-12-26 — current main integration checkpoint (PRs #96, #98, #106–#115)

The accepted Stage 1 desktop and the initial Stage 2 graphics/input/display foundations are integrated into main.

- PR [#96](https://github.com/alexalxandrov/HIOS/pull/96) merged: Tahoe-inspired Stage 1 boot desktop shell, Dock, Menu Bar, Control Center, Launcher, window-scene composition and boot graphics.
- PR [#98](https://github.com/alexalxandrov/HIOS/pull/98) merged: GF-1 bounded 4x4 antialiased rounded-rectangle coverage, A8 glyph rendering, sorted A8 font tables and bounded text layout.
- PR [#106](https://github.com/alexalxandrov/HIOS/pull/106) merged: portable bounded Input Broker, atomic event publication, USB HID boot-protocol keyboard/mouse decoders, Stage 2 execution ledger and font-donor review.
- PR [#107](https://github.com/alexalxandrov/HIOS/pull/107) merged: X64 executable-frame sealing, child/service RX sealing and GOP device Execute denial, with Stage 1 desktop/framebuffer preservation. Exact-head QEMU passed 10 cold boots and the Supervisor timeout/rollback matrix; UEFI/GRUB2/OVMF passed 10 cold boots with 588 GOP banner pixels read back. Host Python and hosted refinement workflows passed; the formal-proof job was skipped. The root-task image remains an explicit RWX bootstrap exception.
- PR [#108](https://github.com/alexalxandrov/HIOS/pull/108) merged: ADR-0011 owner-approved XNU/macOS/Darwin donor policy and an XNU-inspired diagnostics direction. The full diagnostic subsystem is not yet implemented.
- PR [#109](https://github.com/alexalxandrov/HIOS/pull/109) merged: GF-2 bounded even-odd polygon fill, single-contour MOVE/LINE/CUBIC/CLOSE paths, fixed 16-segment cubic flattening and generic A8 coverage-mask rendering. Exact-head graphics CI passed 127 assertions and 17/17 CTest.
- PR [#111](https://github.com/alexalxandrov/HIOS/pull/111) merged: generation-tagged resident Display TCB with separate CSpace/VSpace/ASID, private IPC page, attenuated response Notification, resource quotas and rollback journal. It has zero GOP/framebuffer/device-memory capabilities; Bootstrap remains scanout writer. Exact-head QEMU passed 10 cold boots and Display/Supervisor fault matrices; UEFI/OVMF passed 10 cold boots at 1920x1080 with GOP banner readback.
- PR [#112](https://github.com/alexalxandrov/HIOS/pull/112) merged: debug-build effective GOP leaf-PTE audit. It verifies exact frame identity, XD/RW/Present, no Execute authority, PAT index 3 and live IA32_PAT_MSR UC encoding. Exact-head OVMF validated this on 10 cold boots.
- PR [#113](https://github.com/alexalxandrov/HIOS/pull/113) merged: backdrop blur is clipped by the same antialiased rounded coverage as tint, reflection and border. Graphics CI passed 132 assertions in normal and ASan/UBSan builds plus 17/17 CTest.
- PR [#115](https://github.com/alexalxandrov/HIOS/pull/115) merged: bounded 1–8-page RX ELF contract for child and service images; per-page staging, staging unmap, executable-frame sealing and RX-only mapping; expanded CSpace slots/resource quotas; server private page moved beyond the image; switchable Debug (-Og/-g3/frame pointers) and Release (-Oz/NDEBUG) child profiles. Exact-head tests: 112 Python tests, 18 C ELF checks, 10/10 QEMU cold boots and 10/10 UEFI/OVMF cold boots. The OVMF image is 128 MiB GPT/FAT32 and its exact-source SHA-256 is `97d6e0913aaf6fde561ac36ec7f5b83a21b9bb802c017ccebb9b370e19c38aae`; [evidence and image workflow](https://github.com/alexalxandrov/HIOS/actions/runs/51991471724). It is unsigned and not Secure Boot qualified.

### Current boundaries

- The X64 frame-sealing work is not a whole-system W^X proof. X86-32 compatibility, formal proof coverage, complete arbitrary physical-frame alias exclusion and physical PTE readback on Target 001 remain qualification gates.
- The Display control-plane TCB is resident and isolated, but has no GOP/framebuffer/device-memory capabilities. Scanout ownership has **not** transferred; Bootstrap remains the writer.
- The GOP PTE audit is an effective leaf-PTE check for the mapped device frame, not a general reverse map for arbitrary physical aliases and not a formal proof.
- The root-task image remains an explicit RWX bootstrap exception; no whole-system W^X claim is made.
- The GOP marker is a stable structured debug event, not a complete XNU/KDEBUG-style logging/trace subsystem. ADR-0011 records the donor policy and future diagnostic direction.
- Remaining graphics work includes adaptive/multi-contour paths, affine transforms, strokes/joins/caps, gradients, full font shaping/rasterization, HiDPI/color pipeline, channel-mask validation and golden-image qualification.
- The Input Broker and boot-report decoders are host-tested models; xHCI/USB enumeration, interrupt/DMA path, physical keyboard/mouse and integrated desktop event routing are not qualified.
- Physical Target 001 retest of the current PR #115 image is the immediate next gate. Physical scanout ownership transfer, GPU acceleration, sensors and complete desktop-OS qualification remain outstanding.
- Stacked predecessor PRs #93–#105 and #97 were closed as superseded by the integrated PRs above; their accepted code was ported or replaced through the current main integration chain.

## 2026-12-26 — first owner-observed graphical output

The project owner reports that the current HIOS build now produces a visible graphical desktop/rendering output. This is a preliminary visual milestone beyond the earlier framebuffer/text-only presentation.

### Owner-observed state

- Graphics are now visible, but the output is still pixelated/coarse.
- No usable input interaction is available yet; mouse input is not working/available.
- The current appearance is not yet recognizably close to the selected macOS Tahoe 26 / dark Liquid Glass visual target.
- An unwanted extra cross/close glyph is visible on the right side and remains a known UI defect.

### Validation boundary

- Record this as **owner-observed preliminary graphical output**, not as a completed desktop shell, compositor/window manager, or input stack.
- A visible frame does not demonstrate working pointer movement, keyboard input, hit testing, focus, window movement, or control activation.
- The exact image/commit, execution environment, screenshot, and reproducible test evidence were not included with this observation. Therefore this entry does not claim a specific CI result or physical Target 001 qualification.
- The selected design direction and visual requirements remain documented in [HIOS desktop experience target](research/HIOS-APPLE-LIKE-DESKTOP-EXPERIENCE-TARGET.md) and [macOS Tahoe 26 desktop visual specification](research/MACOS-TAHOE-26-DESKTOP-VISUAL-SPEC.md).

### Next graphics tasks

1. Preserve the working first render and record the exact image/commit, execution environment, and a reference screenshot.
2. Find and remove the unintended right-side cross/close glyph.
3. Improve rendering sharpness and scaling; verify the active framebuffer mode, pixel format, stride, and coordinate scaling before changing drawing code.
4. Implement and validate the input path separately, beginning with pointer/mouse delivery and hit testing; then verify keyboard focus and control behavior.
5. Refine the Tahoe-like dark visual language against matched reference screenshots after the layout and input contract are stable.

---

## 2026-12-26 — follow-up owner-reported boot observations

The owner reports that the current HIOS test image starts and reaches the visible desktop, but the output is monochrome and visibly pixelated, with no usable keyboard or mouse input. This is recorded as an owner observation; the exact artifact SHA, source commit, negotiated GOP mode/stride, photo, and UART trace have not yet been captured.

- Monochrome output is expected: Stage 1 unconditionally applies `grayscale_surface()` because the current 22-byte seL4 framebuffer BootInfo record omits GOP channel masks. Do not enable color by guessing RGB/BGR order.
- Input is not yet physically integrated: the Input Broker and USB HID boot-report decoders are host-tested components; xHCI enumeration, controller DMA/interrupt path, physical device support, and desktop event routing remain unimplemented.
- Pixelation remains only partly explained by the 5×7 built-in boot font. Verify actual GOP width/height/pitch and panel scaling against a full-screen photograph before changing rasterization or scaling.
- Detailed observation and next gates: [Target 001 boot observation](target-001/PHYSICAL-BOOT-OBSERVATION-20261226.md).

This advances the project from a boot-image-only retest to an owner-reported visible boot result. It does not close physical color, input, scaling, or interactive-desktop qualification.

## 2026-12-26 — bounded keyboard and PS/2 AUX mouse bring-up

Branch feature/input-i8042-bringup-20261226 adds a Set-1 keyboard decoder, PS/2 mouse decoder, and bounded i8042 polling path to the Stage 1 desktop.

- Root bootstrap receives exact I/O-port capabilities for 0x60 and 0x64. It polls at most eight bytes per pass and routes normalized key/pointer events to the desktop bridge.
- The mouse path performs bounded AUX enable: 0xA8 controller command, 0xD4 auxiliary routing, 0xF4 mouse data enable, and required 0xFA ACK. Input-buffer and ACK waits are bounded. A single retry occurs only on explicit 0xFE RESEND. Missing ACK leaves keyboard polling active.
- seL4 I/O-port capability authorizes both input and output; HIOS limits writes to those three AUX bytes. No controller command-byte rewrite, keyboard reset/reconfiguration, DMA, PCI bus mastering or IRQ setup is performed. Port capabilities stay in the root bootstrap and are not delegated.
- Input Host Core [run #52008846860](https://github.com/alexalxandrov/HIOS/actions/runs/52008846860): **PASS** — strict warnings, ASan/UBSan and CMake/CTest.
- Host Python tests [run #52008846871](https://github.com/alexalxandrov/HIOS/actions/runs/52008846871): **PASS**. seL4 hosted refinement [run #52008846865](https://github.com/alexalxandrov/HIOS/actions/runs/52008846865): **PASS**.
- Bootstrap/QEMU [run #52008846867](https://github.com/alexalxandrov/HIOS/actions/runs/52008846867): **PASS**, including exact-head seL4 build, QEMU boot and Supervisor timeout/rollback fault-injection.
- UEFI/OVMF [run #52008846857](https://github.com/alexalxandrov/HIOS/actions/runs/52008846857): **PASS**. Main serial trace contains AUX ACK, keyboard/pointer device registration, A make/break, pointer motion and left-button down/up. Ten independent cold boots all contain AUX ACK, i8042 READY and final idle-loop markers. Image SHA-256: eb3e93de56afecc609224faf2cf9b74f37101ff277270ba77f21246b4db30359; unsigned developer image, not Secure Boot qualified.
- Exact implementation and physical qualification gates: [Target 001 input bring-up plan](target-001/INPUT-BRINGUP-PLAN.md).

**Not physically qualified:** Target 001 keyboard bytes, AUX mouse reports, pointer interaction, Synaptics I2C-HID touchpad or Wacom. USB xHCI, Russian keyboard layout, isolated Input Service TCB, and production focus/security policy remain open.

## 2026-12-26 — next input subsystem: Synaptics I2C-HID

Target 001's owner-provided inventory identifies a Synaptics I2C touchpad (SYNA30A0:00, reported identifier 06CB:CD74) and Intel Serial IO I2C controller functions 00:15.0/.1 (8086:9de8/9de9, Linux intel-lpss). The current report does not establish the touchpad's parent controller, bus number/address, ACPI resources or interrupt route.

- Linux source audit at snapshot a79543c10b2022bbe6bc557a4c2f945f3b959e9e shows the LPSS PCI IDs map to Cannon Lake I2C platform data; LPSS supplies clock/reset/private-register setup and can expose iDMA. Linux's normal PCI glue enables bus mastering; HIOS initial plan is PIO only with no bus mastering or iDMA.
- Standard I2C-HID ACPI discovery depends on the ACPI node and HID descriptor-address _DSM. HIOS currently has no ACPI AML namespace evaluator, PCI/LPSS controller driver, I2C PIO engine, or generic HID report-descriptor parser.
- Detailed implementation stages, exact read-only target inventory and security boundary: [Synaptics I2C-HID plan](target-001/I2C-HID-SYNA30A0-PLAN.md).

**Not implemented:** no I2C bus scan, device register access, controller writes, touchpad reset, DMA, or physical touchpad interaction has been performed by HIOS.

## 2026-12-26 — Synaptics I2C-HID host-side foundation

A new host-side HID-over-I2C parser has been added under services/input:
- Validates the fixed 30-byte device descriptor and BCD version 1.00.
- Parses bounded HID report-descriptor item structure, including Report ID, Input report bit lengths, explicit/ranged usages, collection context, logical bounds, bit offsets and bounded global/collection stacks.
- Extracts signed and unsigned little-endian bit-packed scalar values from validated reports, including Report ID prefix handling.
- Validates length-prefixed input packets, report IDs, reset-complete and spurious-interrupt states.
- Host tests [run #52008846860](https://github.com/alexalxandrov/HIOS/actions/runs/52008846860): **PASS**, including strict warnings, ASan/UBSan and CMake/CTest.

This is a host-tested descriptor, field-layout and scalar-extraction foundation, not a complete HID multitouch stack. There is no ACPI namespace evaluator, LPSS/DesignWare I2C driver, I2C bus access, generic HID usage-value parser or multitouch event normalizer yet. Target 001's parent I2C controller, bus address, ACPI resources, HID descriptor address and GPIO interrupt remain unknown. No physical touchpad access or reset has been performed. See [Synaptics I2C-HID plan](target-001/I2C-HID-SYNA30A0-PLAN.md).
## 2026-12-25 — GOP execute policy decision accepted (PR #92)

Current main: `29b5fedc982442e1298fb9c4a2fece83ba02519d`.

- PR [#92](https://github.com/alexalxandrov/HIOS/pull/92) records the project owner's explicit selection of Option B: retain stock seL4 17.0.0 and accept the residual executable mapping risk for the bounded GOP framebuffer.
- The pinned stock x86 `makeUserPTE` path sets XD=0; the mapping is **not NX** and does not satisfy W^X. This is an accepted residual risk, not a claim of memory-execution protection.
- The accepted risk is limited to the display service's exact validated framebuffer range. It does not grant arbitrary physical mapping, MMIO, PCI, IRQ, DMA, IOMMU, storage, EFI or bootloader authority.
- The dedicated display TCB, separate CSpace/VSpace, physical GOP mapping and Bootstrap writer handoff remain unimplemented. The decision removes only the execute-policy decision gate; validated range derivation, UC attribute verification, capability isolation, rollback and exact-head tests remain mandatory.
- PR #92 was documentation-only. No physical framebuffer mapping, disk, EFI variable, partition or bootloader operation was performed.

## 2026-12-25 — isolated VFS service v1: architecture and ledger prerequisite merged

Current main: `fcb2cf58d4d68d689b4852b88c3f149be8a41a87` (PRs #87 and #88). The project owner approved the limited v1 design recorded in [ADR-0009](adr/0009-isolated-vfs-service-v1.md). The full engineering sequence and acceptance gates are in [the isolated VFS service implementation plan](research/HIOS-ISOLATED-VFS-SERVICE-IMPLEMENTATION-PLAN.md).

- Approved target: one dedicated, single-threaded VFS service TCB with its own CSpace/VSpace; Bootstrap retains object creation, capability policy, resource accounting and supervised recovery.
- Each client gets a unique endpoint badge and its own 4 KiB shared page. The VFS TCB handles one request at a time; no parallel backend calls or software queue in v1.
- VFS receives no root CNode, Untyped, IRQ, PCI, MMIO, DMA or IOMMU authority.
- PR #88 adds a fifth, independent resource-ledger identity `HIOS_RESOURCE_VFS_ID`. It does not allocate quota or create a TCB yet.
- Exact PR-head validation for the ledger prerequisite passed: 1,078 host assertions, ASan/UBSan, Python host tests, native QEMU cold boot and Supervisor timeout/rollback fault injection, plus GRUB2/UEFI/OVMF removable-media boot.
- **Not implemented yet:** VFS receive/dispatch/reply still runs in Bootstrap. There is still no dedicated VFS TCB, separate VFS CSpace/VSpace, or VFS-owned client shared-page mapping.
- Next: add the dedicated VFS child role and service context, extend resource quotas and rollback for its actual objects, move fixture/namespace/RPC dispatch into that TCB, map one private page per client into VFS and client only, then test restart/revocation and exact-head QEMU/UEFI.

## 2026-12-25 — main after full-height framebuffer console (PR #86)

Current main: `51d3f6ccd6c6a92295407aadc046cb8a34031a53`.

### Framebuffer console — PR #86

PR [#86](https://github.com/alexalxandrov/HIOS/pull/86) expands the root-task GOP text console from a fixed 16-row surface to a display-height-derived console with bounded scrolling.

- The mapping plan now covers the visible console extent through the final complete text row, with a fixed maximum of 4,096 4 KiB pages and a 1 GiB reserved virtual span.
- Page-table construction supports the required number of 2 MiB page-table regions, rather than assuming a single PT.
- The retained text buffer scrolls by one row when its display-derived capacity is reached.
- Host geometry tests cover 1280×800, 1920×1080, 1600×900 and 2560×1440, plus the configured mapping ceiling.
- Exact PR-head Python, native QEMU and UEFI/GRUB2/OVMF workflows passed. This is emulator/host evidence only; physical Target 001 qualification remains outstanding.
- The change affects the bootstrap root-task diagnostic console only. It does not create the display service or desktop compositor/Window Manager.

## 2026-12-25 — main after VFS Call/Reply, directory RPC and window scene core (PRs #78, #83, #85)

Previous main: `86b998ecd61b3786b79af48ec5184b768835d105`.

### VFS transport — PR #78

PR [#78](https://github.com/alexalxandrov/HIOS/pull/78) replaces the earlier paired request/response endpoint experiment with an explicit-register `seL4_CallWithMRs` / kernel `seL4_Reply` transport on a dedicated, badge-bound endpoint.

- The endpoint capability is minted with `CanWrite | CanGrantReply` rights and a trusted badge. The badge is read from seL4 IPC receive metadata; it is never taken from the shared request packet.
- The one-shot reply capability is supplied through the kernel Call/Reply mechanism. The request/response structures remain in a shared page.
- Recovery clients are not required to possess the ordinary VFS endpoint capability.
- Exact-head QEMU passed ten cold boots and all Supervisor timeout/rollback fault-injection checks. Exact-head GRUB2/UEFI/OVMF also passed.
- Important boundary: VFS dispatch is still hosted by the bootstrap root task. This is not yet a dedicated isolated VFS service TCB. The root-side endpoint receive is blocking in this prototype; the outer boot/test supervisor supplies the fail-stop deadline.

### Directory iteration and directory RPC — PR #85

PR [#85](https://github.com/alexalxandrov/HIOS/pull/85) adds bounded directory iteration through ext2 and FatFs and carries it through the common VFS namespace and seL4 endpoint RPC.

- Ext2 directory records are iterated with bounded record-length, inode and name validation.
- The namespace now has stateful `opendir`, `readdir` and `closedir` backend operations and fixed-capacity, generation-tagged directory handles.
- ext2 and FatFs backends support directory iteration; FAT32 root stat and handle/unmount lifecycle are covered.
- RPC adds `OPENDIR`, `READDIR` and `CLOSEDIR`, with per-session ownership, rights checks, typed file/directory tokens, EOF handling, replay rejection and revocation cleanup.
- Exact-head Storage Host Core, Python, QEMU (including Supervisor rollback/fault injection) and UEFI/OVMF workflows passed before merge.
- FatFs remains read-only, FAT32-only, serialized and configured for short 8.3 names (`FF_USE_LFN=0`). No physical storage authority is added.

### Window scene and Liquid Glass titlebar primitive — PR #83

PR [#83](https://github.com/alexalxandrov/HIOS/pull/83) adds the bounded CPU-side window scene core on top of the compositor and damage tracker.

- Fixed-capacity scene model for up to 16 windows, generation-tagged window handles, visibility/focus state, z-order, move/hide/show/destroy lifecycle and z-aware hit testing.
- Damage-aware composition invalidates old/new window rectangles and composes only pending regions.
- Adds the dark-only Liquid Glass titlebar renderer with backdrop blur, tint, antialiased traffic-light controls, separator and optional glyph-array title.
- Exact-head Graphics Host Core, CMake/CTest and ASan/UBSan checks passed for PR #83.
- This is not a complete desktop shell, display service, input stack or physical scanout implementation.

### Current open integration

PR [#84](https://github.com/alexalxandrov/HIOS/pull/84) remains a draft for connecting stored scene window titles directly to the Liquid Glass titlebar renderer. Its first exact-head Graphics Host Core sanitizer job failed at link time with unresolved references to `hios_gfx_window_chrome_workspace_bytes` and `hios_gfx_draw_window_chrome`. The workflow was updated on the PR branch to compile the scene and chrome sources together in the same sanitizer invocation, avoiding the intermediate object-file link path. That change has not yet produced a fresh exact-head CI result; PR #84 remains unmerged and must not be merged until the complete graphics host, CMake/CTest and ASan/UBSan path passes. The direct renderer's borrowed-buffer aliasing assumptions also still need review before acceptance.

### Remaining architectural gates

- Move VFS RPC dispatch out of the bootstrap root task into a dedicated isolated service TCB with its own CSpace/VSpace, narrowly delegated endpoint and shared-page mapping, and supervised lifetime/timeout.
- Define the VFS concurrency/serialization contract before allowing multiple clients or concurrent service calls.
- Complete scene-to-chrome integration, then add title shaping/fallback fonts and connect actual input/control hit targets.
- Build the display service, compositor/window manager and complete desktop shell; current scene/compositor code remains host-testable CPU-side infrastructure.
- Implement and qualify physical block-device support only after PCI enumeration, DMA/IOMMU and IRQ ownership/isolation are designed and tested.
- Perform controlled physical requalification on Target 001 (HP EliteBook x360 1030 G4) using the accumulated current-main image. Emulator results do not constitute physical qualification.
- Secure Boot/measured boot, signed update/recovery, networking and a whole-system security review remain open.
- PR [#52](https://github.com/alexalxandrov/HIOS/pull/52) remains a draft and still requires careful porting over the current child ELF/Supervisor code.

## 2026-12-25 — main after seL4 VFS RPC endpoint transport (PR #75)

PR #75 implementation merge: `ec0b8d67fb0c97b1546861f689506da2012d3043`.

- PR [#75](https://github.com/alexalxandrov/HIOS/pull/75) connects the read-only VFS RPC policy core to a real seL4 endpoint transport. The isolated client TCB sends requests through its existing endpoint cap; the root task receives the sender badge from seL4 IPC metadata, dispatches the shared-page request, and returns a response through the paired response endpoint.
- Exact-head QEMU serial evidence shows five successful protocol outcomes per service cycle: STAT, OPEN, READ, CLOSE, and rejection of a replayed CLOSE. All received requests carried the kernel-provided badge `0xb22`; the replay outcome is `HIOS_VFS_RPC_REPLAY`.
- Exact-head PR #75 passed ten cold QEMU boots, the existing four Supervisor timeout/rollback fault-injection scenarios, and GRUB2 removable GPT/FAT32 UEFI boot through OVMF.
- The endpoint harness deliberately keeps the VFS RPC server in the bootstrap root task for this first transport proof. It does **not** yet place the VFS server in its own isolated service TCB or CSpace. The fixture backend is synthetic; no physical disk authority is exposed.
- The child remains freestanding and TLS-free for this path: requests use the existing paired endpoint send/receive operations and shared page. No change was made to the existing two-service Supervisor ping, notification, fault-recovery or rollback contract.
- Remaining work: move the VFS server into a dedicated isolated service TCB, provide a narrowly delegated endpoint and shared-page mapping, then add client/session isolation and revoke/cleanup tests across service restart. Concurrency, directory handles, writes, physical storage and production filesystem drivers remain out of scope.

## 2026-12-25 — main after badge-bound read-only VFS RPC policy core (PR #74)

PR #74 implementation merge: `b1f78d57cb7b89009e091da937ba30aa4eb38e3b`.

- PR [#74](https://github.com/alexalxandrov/HIOS/pull/74) adds a bounded fixed-width read-only RPC protocol for STAT, OPEN, READ and CLOSE over the common VFS namespace.
- Sessions are granted by trusted control-plane code and bind a nonzero transport-supplied badge to explicit operation rights. Requests carry a generation-tagged session token and strictly increasing sequence; replayed requests are rejected. RPC file tokens are generation-tagged and bound to the owning client slot/generation.
- Revocation closes RPC-owned namespace handles before retiring the session. Reads are capped at 256 bytes; request and response structures are compile-time constrained to fit a 4 KiB page.
- Exact-head PR #74 host/Python, storage-host, ASan/UBSan, CMake/CTest, disposable QEMU bootstrap and Supervisor timeout/rollback fault-injection workflows passed.
- The RPC implementation is a host-testable policy core, **not yet a seL4 endpoint or kernel capability implementation**. The caller badge must come from IPC receive metadata associated with the received capability, never from packet contents. Grant/revoke remain trusted control-plane calls; calls are serialized and require disjoint caller-owned packet/server/namespace storage.
- Endpoint/CSpace construction, transport integration, concurrency control and production client wrappers remain open. The namespace and RPC are read-only; directory handles, write operations and physical storage authority are not provided.

## 2026-12-25 — main after common read-only VFS namespace (PR #73)

PR #73 implementation merge: `fcb9befd2b694a2ff882bf78d8f15c9863d761f2`.

- PR [#73](https://github.com/alexalxandrov/HIOS/pull/73) adds a fixed-capacity, heap-free read-only VFS namespace with eight mount slots and sixteen generation-tagged file handles.
- Longest-prefix mount routing is boundary-aware; namespace paths must be canonical absolute paths and reject dot segments, repeated separators, backslashes, and trailing slashes. Stale mount/file IDs are rejected, and unmount returns BUSY while handles remain open.
- Both the existing ext2 path layer and FatFs FAT32 backend are adapted to the same stat/read contract. Tests exercise ext2 and FAT32 reads through the namespace, nested mount routing, EOF clipping, stale handles, and busy-unmount behavior.
- Exact-head PR #73 host-side Python, storage-host, ASan/UBSan, CMake/CTest and QEMU workflows passed. PR #73 changes do not touch the boot chain, so UEFI/OVMF was not required for this increment.
- The namespace is a serialized host-testable core, not yet a capability-gated VFS IPC service. It has no write API, directory handles, concurrency locks, or physical-disk authority. Filesystem backends remain read-only prototypes.

## 2026-12-25 — main after bounded Supervisor IPC and fault-injection integration

PR #64 implementation merge: `e978c46058b94d8f9d53552ede6738c1fde05b04`.

Merged PR [#64](https://github.com/alexalxandrov/HIOS/pull/64) from `security/supervisor-timed-ipc-fault-injection-20261224` at source head `d084fed9566a031b83f97738a614d364411f11e1`.

- Adds bounded shared-page Supervisor IPC with monotonic request sequence, generation and badge validation, invariant-TSC deadline and finite poll-budget checks.
- Adds disposable one-shot fault injection for READY-then-hang, TCB Suspend rollback, Notification polling and child Notification Mint.
- Keeps a bounded four-page child ELF image with two RX pages and separately retained RO/RW permission canaries. Empty or out-of-window PT_LOAD segments remain rejected; `.rodata` and `.data` canaries are retained even under `--gc-sections`.
- Host-side C/Python, ASan/UBSan and CMake/CTest checks passed. Native QEMU passed ten cold boots and all four injected failure scenarios. GRUB2 removable GPT/FAT32 media booted through UEFI/OVMF using the exact successful QEMU artifact for the same commit.
- These are emulator/host results. The timed IPC is not an MCS scheduling guarantee or production ABI; the formal X64 one-session proof checkpoint remains unclaimed. No physical disk, DMA, PCI, IRQ or firmware authority was exercised. Physical Target 001 requalification of the accumulated image remains open.

Open work:
- PR [#52](https://github.com/alexalxandrov/HIOS/pull/52) remains a draft: it carries the debug-first child profile and up-to-eight-page RX mapping. It is not merged because it overlaps the current child ELF loader and must be ported without losing PR #64's IPC and rollback changes.
- PR #73 now provides the common read-only mount/handle namespace for ext2 and FAT32. Remaining work is capability-gated VFS IPC, directory handles, a concurrency/locking model and service/client tests; FatFs itself remains single-volume and serialized.
- Desktop work still needs a display service/compositor, window manager, input stack and integrated shell. Liquid Glass primitives are not a compositor.
- Physical block-device drivers and DMA/IRQ/IOMMU isolation remain unimplemented and unqualified.

## 2026-12-24 — main after graphics materials and FatFs read-only integration

PR #69/#70/#71 integration snapshot: `3e503c5734432e321096a531df0c021cf70cb216`.

Merged implementation increments:
- PR [#63](https://github.com/alexalxandrov/HIOS/pull/63): resident Supervisor startup rollback journal. This is a prototype with host/QEMU/OVMF coverage; formal X64 one-session proof checkpoint was skipped, and it is not a production process manager.
- PR [#69](https://github.com/alexalxandrov/HIOS/pull/69): CPU software Liquid Glass material primitives over the graphics core; PR [#71](https://github.com/alexalxandrov/HIOS/pull/71): 4-byte workspace alignment hardening.
- PR [#70](https://github.com/alexalxandrov/HIOS/pull/70): patched FatFs R0.16 FAT32 read-only backend behind the read-only block/GPT layer. The test uses a synthetic in-memory GPT/FAT32 image; no physical disk is touched.

Exact-head evidence:
- Graphics #69/#71: graphics-host, Python host suite and native disposable QEMU passed.
- Storage #70: storage-host GPT/ext2/VFS/FAT32 tests, ASan/UBSan, CMake/CTest, Python host suite and native disposable QEMU passed.
- These are host/emulator validations. They are not Target 001 hardware qualification, formal proof, or whole-system security sign-off.

Remaining boundaries:
- The HIOS GUI is still not a desktop shell: no integrated window manager, display service, scanout/GPU driver, menu bar, Dock or input stack.
- PR #73 subsequently added ext2 and FatFs adapters to a common host-testable read-only VFS namespace. This is still not a capability-gated VFS/IPC service.
- No physical NVMe/AHCI/USB backend, PCI enumeration, DMA or IRQ routing was introduced. IOMMU/DMA/interrupt isolation remains a gate before any physical block-device delegation.
- FatFs is configured read-only, FAT32-only, short-name-only and single-volume/serialized. The permanent writable HIOS root format remains undecided.
- Current accumulated main image still needs a controlled physical Target 001 retest. The owner-reported 2026-12-23 physical boot concerns the earlier pre-ledger image; do not silently extrapolate it to this image.

The earlier status entries below are chronological research/implementation snapshots. Where they say a PR is pending or a subsystem is future work, interpret them in their original timestamped context; this top section records the current main state.

## Historical pre-merge snapshot — resident Supervisor startup rollback (PR #63)

- Branch `security/journal-supervisor-bootstrap-20261224` is stacked on PR #47's service VSpace rollback work; new Draft PR will keep that dependency explicit.
- Supervisor creation now starts the fixed-capacity rollback journal before any object retype. Root request/reply Endpoints, shared-owner Frame, CNode, TCB, derived child slots, VSpace caps and source Untyped revoke are tracked.
- Partial endpoint Mint is tracked per child CSpace slot. TCB Resume failures and invalid READY replies converge on fail-closed cleanup; the static Supervisor context keeps rollback callback pointers valid after successful startup.
- Added a host model test for suspend retry, child-cap deletion, VSpace teardown, root-cap ordering and final Untyped revoke. It tests the journal dependency graph, not injected seL4 syscall failures.
- Blocking READY receive and blocking Supervisor RPC operations are still not deadline-bounded; a hung child can prevent the rollback path from regaining control. Permanent cleanup failure also remains fail-closed/retry-forever. These are explicit open issues, not closed by this tranche.
- Exact-head host/sanitizer, QEMU and UEFI/OVMF evidence is pending. No physical Target 001 operation or security sign-off is claimed.

See [resident Supervisor startup rollback](research/HIOS-SUPERVISOR-STARTUP-ROLLBACK.md) for the action graph, validation scope and remaining limitations.

## 2026-12-24 — PR #45 merged; child VSpace rollback integration in progress

- PR [#45](https://github.com/alexalxandrov/HIOS/pull/45) merged as `67ceecc01646c566053a89b34487977b28134b5b`.
- PR #45 final-head checks: rollback host tests (118 assertions), ASan/UBSan, Python suite (103 tests), native x86_64/QEMU, UEFI/GRUB2/OVMF, and workflow lint PASS. Formal X64 one-session proof checkpoint SKIPPED.
- PR [#46](https://github.com/alexalxandrov/HIOS/pull/46) is being prepared: child VSpace creation/cleanup now uses the rollback journal, including TCB suspension and deletion before VSpace unmaps, dependency-ordered table teardown, source revoke last, and bounded retries.
- Added a host test for TCB-suspend failure: dependent frame/table unmaps, cap deletion and source revoke must remain blocked until suspension succeeds.
- PR #46 latest host CI PASS: 136 rollback assertions, ASan/UBSan, and 103 Python tests. Workflow lint PASS; QEMU latest-head PASS: 10 independent cold boots, child VSpace cleanup, service cycles, resident supervisor, W^X and NX-disabled fail-closed test. UEFI/GRUB2/OVMF is still running. Service VSpace rollback and service/resident-supervisor post-resume failure paths remain open. No security sign-off is claimed.


## 2026-12-24 — PR #43 merged; VSpace rollback audit pass 2 opened

- PR [#43](https://github.com/alexalxandrov/HIOS/pull/43) merged to `main` as `7c6f85ae45f346964a59198dc16e0ea73559fa3a`.
- Final-head CI: host C validator (15 checks) and Python suite (103 tests) PASS; native x86_64/QEMU PASS; UEFI/GRUB2/OVMF PASS; workflow lint PASS. X64 one-session proof checkpoint SKIPPED.
- Began manual review of child and service VSpace construction, error exits, TCB suspend ordering, and cleanup call sites.
- Confirmed four initial P2 lifecycle findings, HIOS-AUDIT-VSPACE-001/002 and HIOS-AUDIT-SERVICE-001/002. A later pass added HIOS-AUDIT-TCB-001 for post-resume failure exits that do not guarantee TCB suspension/teardown. The current cleanup paths are not rollback-safe after partial construction and are not retry-safe after partial teardown. Exact ranges and remediation design are in [AUDIT-COVERAGE.md](security/AUDIT-COVERAGE.md).
- No source changes or fault-injection tests were made in this pass. Do not call the findings exploit demonstrations. Next implementation tranche: add a per-resource rollback journal with host fault-injection tests, then rerun QEMU and UEFI/OVMF.


## 2026-12-24 — ELF validator hardening CI evidence

- PR #43 branch head cbe3c296100adaf428b7dbe1d3a9752d96093c8b passed all executed checks:
  - Host-side tests: PASS — new C ELF validator test reports 15 checks; Python unittest suite reports 103 tests, all OK.
  - Native x86_64 QEMU build/boot: PASS — CMake pre-embedding ELF validation accepted the actual 48,640-byte child image (SHA-256 71f43e8be0c53cfda04bbfd60b400e06b6a8320bb6b978112f690d1c4af41d90); new C validator compiled into root task; QEMU reached required prototype=10 completion marker.
  - UEFI/GRUB2/OVMF: PASS — removable GPT/FAT32 image and provenance manifest built; OVMF reached GOP boot marker and passed configured GRUB, NX, ACPI and Multiboot2 framebuffer assertions.
  - Workflow lint: PASS.
  - X64 one-session proof checkpoint: SKIPPED; no formal proof result is claimed.
- The first QEMU attempt failed because CI staged bootstrap without the sibling tools/ directory required by the new CMake verifier. Fixed by staging the exact verifier into the expected sibling path; the complete rerun passed.
- Detailed evidence and limitations are in AUDIT-COVERAGE.md. The audit remains open; these tests do not establish whole-system security.


## 2026-12-24 — ELF validator hardening submitted for review

- Opened implementation work on branch security/harden-child-elf-validation-20261224 (head 3705cb778eb386046dab7f1a828898b3d2c0e94b).
- Extracted the embedded child ELF validator into a host-testable C module and wired Bootstrap to use it.
- Aligned Python and C acceptance rules: exact RX/RO/RW segment layout, one 4 KiB page per segment, unique virtual pages, exact entry point, exactly one non-executable GNU_STACK, no relocations, bounded metadata and file ranges.
- Added C host regression tests and Python tests for duplicate PT_LOAD pages, duplicate/executable GNU_STACK, extra/multi-page segments, malformed table ranges and overlapping ELF metadata tables.
- Added the Python ELF verifier to the CMake pre-embedding build step, not just post-build CI.
- No local tests or target builds have been run. CI evidence is pending; do not treat this change as validated until workflow results are inspected.
- Detailed findings and per-file hashes are recorded in AUDIT-COVERAGE.md.

## 2026-12-24 — Bootstrap/ELF/VSpace audit pass 1

- PR [#41](https://github.com/alexalxandrov/HIOS/pull/41) merged as `1d1a058c36c66a848884bb6050f09cc5eaa795c0`; the repository-wide audit ledger is now in `main`.
- Began manual review of selected `bootstrap/src/main.c` ranges covering embedded ELF validation/loading, BootInfo/framebuffer metadata parsing, Untyped selection/retype, VSpace creation, service resource accounting, Guardian event publication, teardown and the root-task entry point. Exact ranges and observations are recorded in [AUDIT-COVERAGE.md](security/AUDIT-COVERAGE.md).
- The inspected ELF parser includes bounded header/program-header reads, segment-count/layout restrictions and W^X rejection. Follow-up hardening questions: explicit `e_phoff` alignment, pairwise PT_LOAD overlap validation and malformed-ELF fuzz cases. No exploitable vulnerability is confirmed by this partial pass.
- The inspected service teardown call paths suspend TCBs before unmapping/revoking service resources. This is a positive observed invariant; all error paths still require review.
- `bootstrap/child/CMakeLists.txt:13-20` remains an open maximum-debug policy gap (`NDEBUG`, `-Os`, disabled stack protector/frame pointer/unwind tables); no configuration fix has yet been applied.
- No source code changed and no tests/builds were run during this manual audit pass. Next: complete the ELF/BootInfo parser review, add malformed-input tests, and audit all allocation/cleanup failure paths before modifying privileged code.


## 2026-12-24 — universal donor/security/source-build policy merged; repository audit opened

- PR [#40](https://github.com/alexalxandrov/HIOS/pull/40) merged to `main` as `8629ecf2180567fa6b29f3b68477a88057b7cf85`. It establishes universal OS donor eligibility (including Windows and macOS/Darwin), direct source reuse where licensing permits, whole-repository security review, compile-everything-during-installation, maximum-practical-debug defaults, and source-built compiler bootstrap requirements.
- These are project requirements, not claims that compile-on-install, universal donor integrations or complete security coverage are already implemented.
- Security audit ledger: [docs/security/AUDIT-COVERAGE.md](security/AUDIT-COVERAGE.md). Baseline tree: 122 tracked files (140 tree entries including directories); 62 source/build/test/tool/CI/patch candidates inventoried. No file has final security sign-off. Thirteen small C/header files received only an initial manual read; independent review and tests remain.
- Initial audit items: child payload build flags conflict with maximum-debug policy (`NDEBUG`, `-Os`, no stack protector/frame pointer/unwind tables; OPEN policy gap); the 4,656-line root-task translation unit presents reviewability risk; compile-on-install and source-built toolchain remain unimplemented requirements.
- No runtime/source changes or tests were made in this audit kickoff. The next audit tranche is build configuration/provenance, ELF loader and VSpace/capability construction, then lifecycle cleanup and IPC.

## 2026-12-24 — PR #39 merged; Guardian recovery and Resource Accounting prototype

- PR [#39](https://github.com/alexalxandrov/HIOS/pull/39) merged to `main` after explicit owner authorization. The merge integrates the root-owned Guardian recovery path, four-owner/seven-dimension resource ledger, bounded deadline-queue module, strict Supervisor wire decoder, tests and research documentation.
- Merged source head: `27ae9367bacb9cfc4501d9d41a104cc0867812c6`. Exact-head CI: host tests PASS; native x86_64/QEMU PASS; UEFI/GRUB2/OVMF PASS; hosted workflow lint PASS. The separate X64 one-session formal-proof checkpoint was SKIPPED, not passed.
- Owner-reported Target 001 test: the owner confirms successful boot from the delivered USB image, successful Guardian Recovery, and stable operation without hangs/reboots during the reported test. This is owner-reported evidence; no raw UART log, physical GOP pixel-readback record, exact media read-back transcript, or repeatability count has been attached. Do not promote this to full hardware qualification.
- The delivered developer image is 128 MiB raw GPT/FAT32, SHA-256 `482ee7d0b89fcf1e3805d2bfcca9f71c61a8c664bfd5d19c49871794661d4196`, from UEFI/OVMF run [#51601611633](https://github.com/alexalxandrov/HIOS/actions/runs/51601611633), artifact [#17775355445](https://github.com/alexalxandrov/HIOS/actions/runs/51601611633/artifacts/17775355445). The physical device-to-image hash match is not independently evidenced in the repository. Image is unsigned and not Secure Boot qualified.
- Remaining limits: ADR-0002 remains PROPOSED; the deadline queue is not connected to a live clock/timer/IRQ; concurrent accounting, complete seL4 resource taxonomy, public ABI stability, target performance, Secure Boot/measured boot, SMP, IOMMU/DMA, device drivers, storage, input, networking and desktop are not qualified. No new formal-proof claim is made.

## 2026-12-24 — four-owner / seven-dimension Resource Ledger (PR #39 Draft)

- Implementation source SHA: `901c4b2eb9eb9439d449f9d20ce216d14192b021`. The ledger tracks server, client, resident Supervisor and a temporary shared control-plane pool across seven dimensions: TCBs, CSpace capacity, Frames, owned Untyped bytes, page-table objects, Endpoints and Notifications.
- Server/client counters are drained only after successful source-Untyped revoke. The Supervisor's dedicated TCB, CNode, VSpace, six Frames, two Endpoints and Untyped pool remain retained and are verified against live caps. The temporary control pool accounts for three Endpoints, one Notification, one shared-owner Frame and its source Untyped pool; its counters are released only after descendant deletion and successful source revoke.
- Host [run #51600547566](https://github.com/alexalxandrov/HIOS/actions/runs/51600547566): **PASS** — 882 Resource Accounting checks, 11 Guardian policy checks, 58,850 Deadline Queue checks (10,000 model steps), 169,235 Supervisor wire-decoder checks (50,000 mutated frames), and 99 Python tests.
- Native x86_64 QEMU [run #51600547634](https://github.com/alexalxandrov/HIOS/actions/runs/51600547634): **PASS**, 10/10 independent cold boots. The actual VMFault → Supervisor PEEK → Guardian validation → ACK → root-owned cleanup/restart path passed; the four-owner ledger marker and NX-disabled fail-closed test passed. Evidence artifact [#17773777080](https://github.com/alexalxandrov/HIOS/actions/runs/51600547634/artifacts/17773777080), archive SHA-256 `15868864bb11af03530c364407e8e185e0aa9f896358625bb4ce361c0c4770f2`.
- UEFI/GRUB2/OVMF [run #51600547571](https://github.com/alexalxandrov/HIOS/actions/runs/51600547571): **PASS**, 10/10 independent cold boots. GOP banner write/readback passed for all 588 pixels; OVMF validated the 1280×800×32 fallback and 1920×1080×32 mode with a bounded 495-page mapping. Evidence artifact [#17774685967](https://github.com/alexalxandrov/HIOS/actions/runs/51600547571/artifacts/17774685967), archive SHA-256 `6921bcb8d0d2b9741127d2f10a27215d89020bf7a16ca85d5e38455173e9f2a9`.
- The UEFI image is a 128-MiB raw GPT/FAT32 developer image. Image SHA-256: `1d564ff2893ce4f3d792287af752bb1f1ce94eca0945972a43d89899bd43daef`. It provides a five-second GRUB menu with standard COM1 and HP EliteBook KT UART `0x4060` profiles. It is **unsigned and not Secure Boot qualified**.
- Hosted seL4 workflow lint [run #51600547720](https://github.com/alexalxandrov/HIOS/actions/runs/51600547720): **PASS**. The separate X64 one-session formal-proof checkpoint was **SKIPPED**; no new formal-proof claim is made.
- Physical Target 001 qualification is still **NOT RUN**. No USB write, internal-storage operation, UEFI NVRAM/BootOrder change, Secure Boot change, firmware change, PCI configuration write or AMT provisioning was performed. Re-run the read-only PCI/tty inventory, identify the USB device freshly, and obtain explicit authorization before writing.
- ADR-0002 remains **PROPOSED**. PR #39 remains Draft/unmerged; `main` is unchanged at `ef25f6159625eb801edff2eb568d8bbc4401c5bc`.

## Historical intermediate snapshot — two-service page-table accounting (superseded by the four-owner ledger at the top of this file)

- Extended the per-service resource ledger from four to five dimensions by adding `HIOS_RESOURCE_PAGE_TABLES`.
- Server and client each receive a quota of **four page-table objects**, corresponding to the PML4, PDPT, Page Directory and Page Table created for their isolated VSpace.
- Each object is reserved before its actual `seL4_Untyped_Retype` call through the same fail-closed wrapper. Usage is released only after the service source Untyped is successfully revoked; the final runtime marker is emitted only after both user-service ledgers return to zero.
- At this intermediate SHA, the Supervisor's own control-plane VSpace was not included. This was superseded by the four-owner extension recorded at the top of this file; do not use this historical entry as the current resource scope.
- Exact-head source SHA `8b2659b788e0c5667bf8d88d25ceea7ef114e070`:
  - Host [#51591554724](https://github.com/alexalxandrov/HIOS/actions/runs/51591554724): **PASS** — 99 Python tests; Resource Accounting **289** checks; Guardian **11** checks; Deadline Queue **58,850** checks including 10,000 model operations.
  - Native QEMU [#51591554811](https://github.com/alexalxandrov/HIOS/actions/runs/51591554811): **PASS**, 10/10 independent cold runs. Evidence [artifact #17770561329](https://github.com/alexalxandrov/HIOS/actions/runs/51591554811/artifacts/17770561329), archive SHA-256 `8f91f0d14668fd99e03f3cd73c5cafcb1c6538668787c26f2a88b2757262fb21`.
  - UEFI/OVMF [#51591554857](https://github.com/alexalxandrov/HIOS/actions/runs/51591554857): **PASS**, 10/10 independent cold boots. Evidence [artifact #17770840764](https://github.com/alexalxandrov/HIOS/actions/runs/51591554857/artifacts/17770840764), archive SHA-256 `dac971f63b35b80b3cad0932bcda2ea3d2bb50e00cc9b8e0527e31280c65c12c`. The default firmware path exercised the 1280×800×32 fallback; the ten cold-mode runs negotiated 1920×1080×32 and verified pitch, bounded 495-page framebuffer mapping, debug-screen and banner readback.
- ADR-0002 remains **PROPOSED**; this is an implementation increment, not approval of a general resource ABI or control-plane resource taxonomy. PR #39 remains Draft and unmerged; `main` is unchanged.

## 2026-12-24 — fixed deadline queue and x86 timer/IRQ research (PR #39 draft)

- Added `bootstrap/include/hios_deadline_queue.h` and `bootstrap/child/hios_deadline_queue.c`: a 32-entry, allocation-free sorted deadline queue with FIFO ordering for equal deadlines, opaque monotonic tickets, exact owner/generation cancellation, and fail-closed ticket exhaustion. The module is linked into the freestanding Bootstrap executable but is not yet called by a runtime timer service.
- Added `tests/c/hios_deadline_queue_test.c` and a host CI step. On exact source SHA `d5a09ba7200a9b9fa281b50a6deed99f7acb2c61`, the host workflow passed: 99 Python tests, Resource Accounting (224 checks), Guardian policy (11 checks), and deadline queue (58,850 checks including 10,000 deterministic model-based mixed operations). [Host workflow #51590289557](https://github.com/alexalxandrov/HIOS/actions/runs/51590289557).
- Added [HIOS-DEADLINE-QUEUE-PROTOTYPE.md](research/HIOS-DEADLINE-QUEUE-PROTOTYPE.md) and [HIOS-X86-TIMER-IRQ-OWNERSHIP.md](research/HIOS-X86-TIMER-IRQ-OWNERSHIP.md). The queue is independent of clock, timer hardware and IRQ handling; no HPET/PIT/TSC source, IRQ route, timer-service authority or wakeup architecture is selected. The note distinguishes seL4's kernel-owned APIC scheduling timer from user-level platform timers.
- Added the experiment as non-decisional research to ADR-0002. **ADR-0002 remains PROPOSED.**
- Exact-head native x86_64 QEMU run [#51590289302](https://github.com/alexalxandrov/HIOS/actions/runs/51590289302) passed **10/10 independent cold runs** on `d5a09ba7200a9b9fa281b50a6deed99f7acb2c61`; the initial attempt was cancelled before the build-dependency step and attempt 2 passed. [Evidence artifact #17770425937](https://github.com/alexalxandrov/HIOS/actions/runs/51590289302/artifacts/17770425937), archive SHA-256 `c35c4cea1bf2e6fb67e29fcb457a8138f5e8cd2e1cdae793aea6b0a8d6bc2941`.
- Exact-head UEFI/GRUB2/OVMF run [#51590289374](https://github.com/alexalxandrov/HIOS/actions/runs/51590289374) passed **10/10 independent cold boots** on the same Bootstrap SHA. [Evidence artifact #17770885122](https://github.com/alexalxandrov/HIOS/actions/runs/51590289374/artifacts/17770885122), archive SHA-256 `954b7f655bcaff9fb9ee7400a5ef81f0d46fc3f56d5d7982ebc9c1fffe5b81bf`.
- The UEFI artifact contains a 128 MiB image (`8b305a4c2d1e3255fd75b9b8ce509f3a54d293f713e4651a22960dcdc44e19bd`) and provenance manifest (`a76555c1cbe81b33ef8b4ea31367aeb7a1c272c9fe42efc7b286ee10b7fb3704`). OVMF exercised the 1280x800x32 fallback, then ten 1920x1080x32 cold runs; all validated pitch, bounded 2 MiB mapping, debug-screen readback, and diagnostic framebuffer pixels.
- QEMU/OVMF prove that the linked deadline-queue object does not regress the existing Guardian/Resource Accounting boot path. The queue's own semantics are exercised by host C tests only; no live timer source, IRQ, service wakeup or callback is connected.
- PR [#39](https://github.com/alexalxandrov/HIOS/pull/39) remains Draft and unmerged. `main` remains unchanged at `ef25f6159625eb801edff2eb568d8bbc4401c5bc`. No physical USB or Target 001 timer/IRQ operation was performed.

## 2026-12-24 — protocol-v4 bounded Supervisor event queue merged

- [PR #38](https://github.com/alexalxandrov/HIOS/pull/38) merged as `b3da87685383efe330c3676acac667c9b7c3c46c`. Supervisor private protocol is now v4 with EVENT_PUSH / EVENT_PEEK / EVENT_ACK and a fixed four-entry ring.
- Post-merge CI on exact main commit passed: [host tests #51541008035](https://github.com/alexalxandrov/HIOS/actions/runs/51541008035), [QEMU #51541007932](https://github.com/alexalxandrov/HIOS/actions/runs/51541007932), and [UEFI/OVMF #51541007981](https://github.com/alexalxandrov/HIOS/actions/runs/51541007981).
- Event queue contracts passed over the resident Supervisor's live endpoint IPC: monotonic nonzero sequence, non-destructive peek, exact-head ACK, stale ACK preservation, four-entry saturation, QUEUE_FULL without sequence consumption, retry after ACK, ring wrap, replay rejection and invalid event rejection. A FAULTED event preserves the advisory ESCALATE_FAULT_TO_GUARDIAN result.
- Queue is single-writer in this prototype: bootstrap/Guardian sends events over the existing request Endpoint; no direct child-service-to-Supervisor async transport has been implemented. Timeout, cancellation, deadlines and persistent audit storage are also not implemented.
- Capability boundary unchanged: Supervisor still has only the existing request/reply Endpoint caps. No TCB, CNode, Untyped, Notification, device, IRQ or DMA capability is added; `guardian_executes=0`. Bootstrap remains the only lifecycle executor. ADR-0002 remains PROPOSED.
- Main OVMF run #51541007981: [evidence artifact 17749731695](https://github.com/alexalxandrov/HIOS/actions/runs/51541007981/artifacts/17749731695); bundle SHA-256 `b0e98169519ba6415de31cd98c33b9de05f9264d45620919e7c82a12d1a59f2a`. All 10 serial logs contain the queue PASS marker, Supervisor ledger PASS, 1920×1080×32 GOP readback and final idle loop.
- Current raw developer image: 128 MiB, SHA-256 `a55322d91a38505e625ee56a16d81b5b93e219f00d03a249f778345a4e617420`. Manifest source and bootstrap commit equal this main commit. SHA256SUMS and BUILD-MANIFEST.sha256 pass. Image is unsigned and not Secure Boot qualified.
- Physical status unchanged: Target 001 has not yet booted this event-queue image. OVMF results are emulator evidence only; do not claim physical Full HD or hardware qualification.

## 2026-12-24 — native 1080p GOP preference merged and qualified in OVMF

- [PR #37](https://github.com/alexalxandrov/HIOS/pull/37) merged to main as 0a535f74c92d9fff807d85d5e805dde08f548d93. GRUB now prefers 1920×1080×32, then 1280×800×32, then auto. HIOS validates the actual Multiboot2 framebuffer dimensions and pitch, never assumes that the requested mode was selected.
- PR-head CI passed: host tests #51535314752 (25 C geometry checks plus 99 Python tests), QEMU #51535314809, and UEFI/OVMF #51535314718. The exact main post-merge CI also passed: host #51536297201, QEMU #51536297228, UEFI/OVMF #51536297400.
- OVMF's default-mode run exercised the 1280×800 fallback. Ten independent cold runs with a 1920×1080 EDID preference each reported 1920×1080×32, pitch 7680, required diagnostic bytes 2,023,680, aligned mapping 2,027,520 bytes / 495 frames, framebuffer pixel readback, the Supervisor PASS marker and final idle loop.
- The shared geometry module is linked into the freestanding HIOS root task and compiled independently on the host with -Wall -Wextra -Werror. It accepts 1280×800, 1600×900 and 1920×1080 under the current one-2-MiB-span / 512-frame limit; it rejects invalid pitch/format, unaligned base, arithmetic overflow and 2560×1440 for this diagnostic surface.
- Main UEFI artifact run #51536297400: [evidence artifact 17748041124](https://github.com/alexalxandrov/HIOS/actions/runs/51536297400/artifacts/17748041124), bundle SHA-256 9596ad4bc473847ce3b02044cc02e0799832bbaa1972d77584e0e5962d1fc2e7. Raw 128 MiB image SHA-256: 6fbdf1d33ccca0976d17b31d05e8aa11e927e7be119a2909c66ff614dd6309a5. Manifest source and bootstrap commit both equal the main merge commit above. Internal SHA256SUMS and BUILD-MANIFEST.sha256 passed. Image remains unsigned and is not Secure Boot qualified.
- **Physical limit:** the OVMF EDID result proves the bootloader + HIOS handoff in the emulator only. The HP EliteBook's Linux inventory reports a 1920×1080 eDP panel, but its firmware GOP mode list and physical 1080p boot have not yet been confirmed. No physical USB was written and no internal disk, UEFI variable or firmware setting was touched.

## 2026-12-24 — Supervisor guardian intent merged; native GOP mode work in validation

- PR #36 merged to main as 382d7dc2d5b0071387b9ff95977895b876631067. The private Supervisor protocol is now v3: a successful RUNNING → FAULTED metadata transition returns ESCALATE_FAULT_TO_GUARDIAN; rejected/stale/ordinary requests return ACTION_NONE.
- Post-merge CI on that exact main commit passed: host tests #51530758827, QEMU #51530758735, and UEFI/OVMF #51530758791. OVMF passed ten independent cold boots and retained serial logs.
- Authority boundary unchanged: Supervisor still holds only the two existing Endpoint capabilities. It does not receive TCB, CNode, Untyped, device, IRQ or DMA authority. Bootstrap/guardian execution remains disabled for this advisory (guardian_executes=0). ADR-0002 remains PROPOSED; no public ABI was frozen.
- The corresponding 128 MiB unsigned developer UEFI image from run #51530758791 is bound to the exact main commit by its build manifest. Raw image SHA-256: 6e33a68d38a07df17bd9fae895dbec2eb5ab9c26d285854636e59545599b97d1. All bundled SHA256SUMS and BUILD-MANIFEST.sha256 checks passed. It is not Secure Boot qualified.
- OVMF's baseline GOP mode was observed as 1280×800×32, pitch 5120. The Target 001 read-only inventory reports an internal eDP panel with a native 1920×1080 mode and Intel UHD Graphics 620, but that Linux observation does not prove the HP UEFI GOP exposes the same mode.
- A separate display branch factors the bounded framebuffer-plan calculation into a freestanding C helper with host tests. Planned mode priority is 1920×1080×32, then 1280×800×32, then firmware auto; 1920×1080 requires 495 pages (2,027,520 bytes), within the existing 512-page / 2 MiB bound. The branch adds an OVMF EDID test path and retains an explicit 1280×800 fallback assertion. It is not merged or qualified until all three CI workflows pass.
- Physical boundary unchanged: the current main image still awaits a physical Target 001 retest. No USB was written, no firmware/UEFI setting was changed, and no Kali or internal NVMe operation was performed.
## 2026-12-23 — bounded Supervisor state ledger merged to main

- [PR #35](https://github.com/alexalxandrov/HIOS/pull/35) merged by squash as `bd9ec4d585512bd7b1286796c0d88052de210e07`.
- The resident Supervisor now has a fixed, allocation-free metadata ledger for the two existing test services. Its private v2 IPC uses four standard seL4 message registers per request/reply. It validates lifecycle transitions, monotonic generations, stale requests, queries and unregister-only-when-stopped.
- Authority did not expand: Supervisor retains the existing two Endpoint capabilities only. Bootstrap remains the only task able to perform actual service lifecycle actions. This is not a production service manager; ADR-0002 remains PROPOSED.
- Post-merge main CI: [host tests #51445201119](https://github.com/alexalxandrov/HIOS/actions/runs/51445201119), [QEMU #51445201200](https://github.com/alexalxandrov/HIOS/actions/runs/51445201200), and [UEFI/OVMF #51445201222](https://github.com/alexalxandrov/HIOS/actions/runs/51445201222) all passed. OVMF completed 10/10 cold boots. Each serial log contains the ledger PASS marker, 2× GOP readback and final idle loop.
- The 128 MiB developer image in the UEFI evidence bundle is bound by its manifest to this exact main commit. Raw image SHA-256: `a307c2020289a6640af1a5ad6e4a24964776c3bf6eb06902c83622d080a3708e`. The image is unsigned and not Secure Boot-qualified.
- Physical boundary: the owner-confirmed physical boot predates this ledger merge. The new ledger image still needs one physical Target 001 boot; do not treat OVMF as hardware qualification.

## 2026-12-23 — owner-confirmed physical boot of enlarged diagnostics panel

- The owner confirmed that the pre-ledger main-branch image (before PR #35) booted as expected on physical Target 001, including the enlarged 2× GOP diagnostics display and final idle-loop checkpoint. The new ledger image from merge commit `bd9ec4d585512bd7b1286796c0d88052de210e07` has passed QEMU and 10/10 UEFI/OVMF cold boots but has not yet been physically retested.
- Evidence classification: owner-confirmed physical test feedback. The exact physical-media image SHA-to-boot mapping, captured serial/debug log, fresh read-only firmware/ACPI/memory inventory, multiple subsequent cold boots, controlled physical failure injection and clean recovery to Kali are still not retained as repository artifacts. Do not infer Secure Boot, measured boot, SMP, IOMMU/DMA, driver, storage, network, input, desktop or whole-system formal-verification qualification.
- PR #35 merged the bounded resident-supervisor metadata-ledger prototype into `main` as `bd9ec4d585512bd7b1286796c0d88052de210e07`. It adds a fixed two-service metadata ledger over the existing two Endpoint capabilities only. Bootstrap remains the sole lifecycle executor; ADR-0002 remains PROPOSED. Design: research/HIOS-SUPERVISOR-STATE-LEDGER-DESIGN.md.

## 2026-12-23 — owner-reported physical HIOS bootstrap and merged 2x GOP diagnostics

- The owner reports that HIOS booted on physical Target 001 from external media and displayed HIOS_PC_BOOTED, Child ELF and Untyped Retype PASS checkpoints, supervisor transition/IPC/recovery checkpoints, PERSISTENT SUPERVISOR TCB READY, PERSISTENT SUPERVISOR LOOP READY, SUPERVISOR EXPERIMENT PASS, and FINAL IDLE LOOP.
- This is an **owner-reported first physical bootstrap success**, not full hardware qualification. The exact USB image SHA-256/build manifest, captured serial log, fresh firmware/ACPI/memory inventory, physical failure-injection evidence, and clean Kali recovery result are not yet attached to the repository. Do not infer Secure Boot, TPM measured boot, SMP, IOMMU/DMA, device-driver, desktop or whole-system formal-verification status from this run.
- PR #33 was merged into main on 2026-12-23 as commit 9a407b1bb6814aca4ee93a4c5942f22e1b65f47b. The 80×16 GOP panel now uses 12×16-pixel character cells (960×256 pixels total) via 2× scaling; the separate 84×7 HIOS_PC_BOOTED banner is unchanged. The framebuffer extent remains bounded to one 2-MiB x86 page-table span (at most 512 4-KiB pages). UEFI/OVMF CI requires exact pixel-by-pixel readback of the enlarged panel.
- PR-head QEMU and UEFI/OVMF checks passed on the exact tested head: [QEMU #51434038950](https://github.com/alexalxandrov/HIOS/actions/runs/51434038950) and [UEFI/OVMF #51434038782](https://github.com/alexalxandrov/HIOS/actions/runs/51434038782). The post-merge main QEMU run [#51436715104](https://github.com/alexalxandrov/HIOS/actions/runs/51436715104) also passed. The post-merge main UEFI/OVMF run [#51436715037](https://github.com/alexalxandrov/HIOS/actions/runs/51436715037) passed 10/10 independent cold boots with the 12×16-pixel cells and pixel readback (checksum `0x021069e112575983`, 330 mapped pages). Evidence artifact [17704854321](https://github.com/alexalxandrov/HIOS/actions/runs/51436715037/artifacts/17704854321) is retained; ZIP SHA-256 `45125e4da29649f4b82e2d359754a870165d15b1d3815c2f0ec2984e4b474bc3`.
- Next physical-evidence gate: preserve the exact rebuilt image and hash, obtain a fresh read-only Target 001 inventory, capture serial/debug output where possible, verify removal of external media and normal boot of the existing Kali installation, and perform repeat cold boots. The new 2× display has not yet been confirmed by the owner on physical hardware.

## 2026-12-23 — expanded GOP boot diagnostics panel

- `bootstrap/src/main.c` now maintains a buffered, rolling **80×16 GOP text panel** (5×7 glyphs, 6×8 cells), positioned eight pixels below the dedicated top status banner. It shows boot checkpoints and selected fatal-stage messages. Early root-task/BootInfo/GOP parsing records are retained before the display mapping is established and replayed on screen when mapping succeeds.
- The mapping extent is calculated from GOP pitch and panel dimensions. The earlier 6×8-cell implementation used a 256-page limit; that limit and font geometry are superseded by the owner-requested 2× readable-panel change recorded above, which allows at most 512 4-KiB frames while retaining the single 2-MiB page-table-span bound. The GOP region uses a dedicated high canonical user-VA window at `0x0000008000000000`, avoiding root-task code, stack, IPC, and BSS. Bootstrap retypes and maps a PDPT, PageDirectory, and PageTable from RAM Untyped; all three caps are included in the CSpace reservation. Missing RAM Untyped, contiguous slots, or hierarchy/frame mapping success remains fail-closed. The top 84×7 final status banner remains separate from the panel; both the diagnostic panel and the final banner have independent pixel readback acceptance markers.
- The UEFI/OVMF workflow requires `HIOS_DEBUG_SCREEN_READBACK_PASS cols=80 rows=16 top_pixels=8` and `HIOS_DEBUG_SCREEN_READY cols=80 rows=16 char_height=8 top_pixels=8` as CI gates. Exact-head checks passed on the integrated PR head `319dcee3d4137dc018b25c8d26c06e68acbc625e`: native QEMU PASS, host tests PASS, hosted seL4 refinement PASS, and UEFI/OVMF 10/10 cold boots PASS. This proves the emulated boot chain only; physical Target 001 remains unqualified.
- Target 001 read-only hardware findings: KT Redirection PCI `00:16.3 / 8086:9de3`, BAR0 I/O `0x4060–0x4067`, tty `/dev/ttyS0`, 16550A at 115200 baud, IRQ 19; MEI `/dev/mei0` active; Intel AMT present but `unprovisioned`. SOL reachability remains unconfirmed.
- Owner-authorized cumulative integration PR #32 was merged into `main` on 2026-12-23. Merge commit: `be82765837b208a8773427f4dc36745b953e13ea`. The integrated PR head `319dcee3d4137dc018b25c8d26c06e68acbc625e` passed exact-head QEMU/OVMF and host/refinement CI.


## 2026-12-23 — GRUB UART menu profiles

- The UEFI boot image now displays a five-second boot menu. Entry 1 routes seL4 console/debug output to COM1 (`0x3f8`) for OVMF/QEMU; entry 2 routes to the HP EliteBook x360 1030 G4 KT Redirection UART (`0x4060`) using the freshly verified PCI BAR.
- EFI console output remains active even if GRUB's COM1 serial initialization fails. The HP-specific route does not modify AMT, MEI, BIOS, UEFI variables or Secure Boot.
- UEFI CI's exact-commit bootstrap-artifact resolver now accepts a successful matching QEMU run triggered by either push or pull_request; exact SHA, branch, workflow and successful conclusion remain required.

## 2026-12-23 — second physical retest and serial diagnostics

- The owner used Parrot OS to write `HIOS-UEFI-20261223-offset-carve.img` to the freshly identified Transcend USB (`/dev/sdc`). The v5 writer reported exact byte comparison PASS, backup GPT relocation success, and `sgdisk -v` with no problems. The image's FAT32 ESP remains at its image-defined 126 MiB size.
- The owner performed another one-time UEFI boot on Target 001. The visible result was unchanged: the display remained at `HIOS_GRUB_BOOT_HANDOFF_BEGIN`. This is not sufficient evidence to determine whether the seL4 kernel entered, whether the HIOS initial task started, or whether display output alone failed.
- Commit `164e9af41b8d4f0d3bad5aa06b0020e50678d513` adds root-task serial checkpoints independent of GOP availability, separates BootInfo/framebuffer stage results, and emits explicit fatal-stage markers before the existing fail-stop loops. Automated QEMU validation is running separately; this source change is not yet physical evidence.
- Pinned seL4 17.0.0 source audit confirms that x86 Multiboot2 command-line arguments support `console_port=` and `debug_port=`; PC99 initialization configures the selected 16550 UART I/O base at 115200 8N1. The actual Target 001 I/O BAR for PCI function `00:16.3` has not yet been captured and must not be guessed.
- Target 001's existing sanitized hardware inventory identifies `00:16.3` as Intel Cannon Point-LP Keyboard and Text (KT) Redirection, `8086:9de3`, Linux driver `serial`. This is a candidate serial path, not proof that AMT/SOL is provisioned or externally reachable. A read-only Parrot inventory procedure is documented in [HIOS-PHYSICAL-DIAGNOSTICS.md](research/HIOS-PHYSICAL-DIAGNOSTICS.md).
- Do not reflash or boot the USB again until the exact serial-port resource/capture route is understood, automated gates pass, and a new physical write is explicitly approved. No internal storage, UEFI NVRAM, BootOrder, Secure Boot state/keys, firmware or AMT provisioning was changed.

## 2026-12-23 — physical retest, GOP offset carve, and corrected ESP geometry

- The owner wrote the then-current corrected image to the freshly identified Transcend 8GB USB (`/dev/sda`); byte comparison, backup GPT relocation, and `sgdisk -v` passed. The owner repeated the one-time UEFI boot on Target 001, but the display again remained at the last GRUB handoff marker. There is still no physical COM1 trace. This does **not** establish whether seL4 entered or the HIOS root task ran.
- The unchanged screen is ambiguous: the earlier exact-base-only GOP code could skip display setup non-fatally and continue to the final `seL4_Yield()` loop. The USB LED going dark after GRUB loads the kernel and module is not itself a failure signal.
- On `feature/persistent-supervisor-tcb-prototype`, `tools/hios_framebuffer.py` now plans a bounded, aligned power-of-two prefix carve through a covering device Untyped. `bootstrap/src/main.c` retains the generated child Untyped caps, then creates the banner Frame caps directly from the original source at the exact GOP address. Device authority remains in the initial task; no derived device/frame caps are delegated to services.
- A capability-only runtime self-test retypes a 4-KiB child Untyped, then a Frame from the parent at the next-page offset, checks cap presence/type, deletes both caps, and confirms empty slots. The temporary Frame is not mapped or accessed. Since seL4 exposes no direct physical-address query for that Frame cap, the expected offset follows from the audited pinned v17.0.0 free-index/alignment semantics.
- Host-side Python CI [run #51402041736](https://github.com/alexalxandrov/HIOS/actions/runs/51402041736) passed **88 tests**, including planner coverage, GPT CRC validation and FAT32/GPT geometry negative tests.
- Native/QEMU bootstrap CI [run #51401891734](https://github.com/alexalxandrov/HIOS/actions/runs/51401891734) passed the native build and **10/10 independent cold QEMU runtime checks**.
- UEFI/OVMF CI [run #51401891719](https://github.com/alexalxandrov/HIOS/actions/runs/51401891719) passed **10/10 independent cold UEFI boots**. The runtime offset-retype self-test and cleanup passed; the GOP mapping/readback passed, including all 588 pixels with checksum `0xa274bbad52080b27`. OVMF uses framebuffer base `0x80000000), so the production mapping reported `prefix_steps=0`; the separate one-page offset self-test exercises a nonzero free-index offset. Host tests cover one- and multi-block prefix plans.
- The image builder previously formatted the FAT32 filesystem over the entire remaining image after the 1-MiB offset, rather than limiting it to the 126-MiB GPT ESP. Independent inspection found the old image BPB declared 260,096 sectors while the GPT partition held 258,048; that image is superseded and must not be used for another physical write.
- The builder now sets mformat's total sectors to exactly 258,048 and BPB hidden sectors to 2,048. New `tools/verify_uefi_image.py` checks protective MBR, both GPT header/array CRCs, reciprocal GPT metadata, ESP type/name, and requires FAT32 BPB total sectors and hidden sectors to match the GPT partition. The CI build emitted: `HIOS_UEFI_IMAGE_VALID bytes=134217728 disk_sectors=262144 esp=2048-260095 esp_sectors=258048 fat32_clusters=128007 sectors_per_cluster=2`.
- UEFI artifact [17691478072](https://github.com/alexalxandrov/HIOS/actions/runs/51401891719/artifacts/17691478072), archive SHA-256 `c4afe17d946f27280da54331f6071dbf6a1f5da799f412579aa27879cd32e78d`. The generated 128-MiB image SHA-256 is `d885742b3a8c2a49ed89c826c2bed5562881d17413edebea890ef2c4798eb1a0`; internal `SHA256SUMS), independent GPT CRC checks and exact FAT32/ESP boundary checks passed.
- **Physical Target 001 remains UNQUALIFIED.** The new validated image has not been written to USB or physically booted. A new destructive write requires a fresh device inventory/recovery review and explicit owner approval for this image. Do not touch the internal NVMe, Kali installation, UEFI NVRAM, BootOrder, Secure Boot settings, keys or firmware.


# HIOS engineering status and agent handoff

## 2026-12-23 — physical Target 001 handoff repeat and GOP Untyped safety correction

- The owner repeated the removable-USB boot on the HP EliteBook x360 1030 G4 using the image built from feature commit `5c8d78b751466a51b7638d8c7a5b6889491bc60a`. The visible display again remained at `HIOS_GRUB_BOOT_HANDOFF_BEGIN`; the Transcend activity LED went dark. No USB disconnect, reset or host-side unmount was reported. This is the last visible GRUB marker only: without a physical serial capture, it does **not** establish whether seL4 entered, whether the initial task ran, or whether the task reached its final yield loop without a usable GOP mapping.
- A source audit found a safety defect in the previous GOP backing selection. It accepted any device Untyped whose physical interval contained the framebuffer, then retyped frames from that Untyped and mapped them as though their physical base were the GOP framebuffer address. The pinned seL4 17.0.0 implementation allocates from the Untyped capability base plus its free index; `Untyped_Retype` has no arbitrary physical-offset argument. See upstream `src/object/untyped.c` at commit `62e345c240a15671484530b4e6e069ce266c28d7` (free-reference calculation and aligned retype base), and `src/kernel/boot.c` (the BootInfo descriptor physical base is also the Untyped cap base).
- This explains why hosted OVMF did not expose the defect: the QEMU GOP address `0x80000000` exactly matched the selected device-Untyped base `0x80000000`. That emulated layout did not test the containing-but-different-base case. A mismatch on Target 001 is a plausible explanation for the static display, but it is not yet confirmed because the physical BootInfo/serial data is unavailable.
- The exact-base-only guard on branch `fix/gop-untyped-base-alignment` was a temporary safety correction: it prevented mapping a wrong physical base while the more general aligned offset-carve design was investigated. The current feature-branch implementation supersedes the exact-base restriction with a bounded carve and exact-address Frame retype. The embedded child-ELF validation remains deferred until after the earliest root-task/GOP checkpoint.
- Added host-side tests for exact-base selection, mismatched containing ranges, non-device regions, undersized regions, unaligned framebuffer addresses and unsupported pixel layouts. The corrected source commit `f80ec155e34d93c3531a6742ab95f25d3c8d4712` passed native/QEMU workflow [#51392857445](https://github.com/alexalxandrov/HIOS/actions/runs/51392857445) (10/10 independent cold boots) and UEFI/OVMF workflow [#51392857667](https://github.com/alexalxandrov/HIOS/actions/runs/51392857667) (10/10 independent cold boots with early GOP and final pixel readback). The host-side Python workflow [#51393803940](https://github.com/alexalxandrov/HIOS/actions/runs/51393803940) passed 77 tests, including all six new framebuffer-Untyped tests.
- UEFI evidence artifact [17687607348](https://github.com/alexalxandrov/HIOS/actions/runs/51392857667/artifacts/17687607348), ZIP SHA-256 `2b42726482be2aa254cefcf66632d0252b9d4f588f3d0f803251959f81ded06b`. The generated 128 MiB USB image was independently extracted and checked: internal SHA256SUMS passed; primary/backup GPT header and partition-array CRCs passed; ESP FAT32 BPB was valid. Image SHA-256 `9dc666b80918edacffcf4bb80ec7deeb70c5a4aacda24e178ffde3959e748796`.
- The new corrected image is prepared but has **not** been written to physical USB. The previous Transcend image must not be booted again because it contains the old containing-range mapping logic. A new physical write requires a fresh owner approval after re-identifying the removable drive.
- **Physical status remains UNQUALIFIED.** No evidence currently distinguishes an early seL4 halt from a root task running without visible display output. Do not reflash or boot the existing image again: it contains the old framebuffer backing-selection logic. No internal NVMe, Kali, UEFI variables, firmware or Secure Boot settings were changed.

## 2026-12-23 — first UEFI/OVMF end-to-end HIOS boot path passed

- Draft [PR #31](https://github.com/alexalxandrov/HIOS/pull/31) adds a removable GPT/FAT32 UEFI image with `EFI/BOOT/BOOTX64.EFI`, GRUB2 x86_64-efi and a direct Multiboot2 handoff.
- Hosted QEMU/OVMF run [#51346770700](https://github.com/alexalxandrov/HIOS/actions/runs/51346770700) passed. It booted the pinned seL4 kernel and HIOS root task from an emulated removable USB device; the kernel validated NX, accepted ACPI RSDT/MADT, started both isolated services, exercised the client fault/revoke/restart path and reached `HIOS_BOOTSTRAP_READY prototype=9`.
- Assertion-enforced repeat [#51347288055](https://github.com/alexalxandrov/HIOS/actions/runs/51347288055) also passed on the current PR head. CI independently parsed the serial evidence and asserted `kernel=[0x100000,0xa13000)`, `module=[0x1992000,0x23a5000)`, `nonoverlap=1`, ACPI RSDT/MADT and final prototype-9 readiness.
- The observed physical ranges were kernel `[0x100000, 0xa13000)` and first boot module `[0x1992000, 0x23a5000)`; the module starts above the complete kernel-image reservation. The module ELF content/program headers were not modified: the packaging step adds zero padding after the ELF payload so GRUB cannot place it in a PT_LOAD gap inside seL4's contiguous kernel reservation.
- The boot chain used unsigned developer GRUB under OVMF with Secure Boot not enabled. It does **not** qualify Secure Boot/shim-lock, signed manifests, TPM measurements, anti-rollback, framebuffer display, Target 001 firmware or physical hardware.
- The HIOS supervisor in this result is still the finite prototype-9 root-task experiment; it is not the persistent supervisor proposed by PR #30. The kernel/boot artifact is not a desktop.
- No physical USB stick was written, no internal disk or Kali was touched, and no EFI NVRAM, Secure Boot, key database or firmware setting was changed. The physical Target 001 boot remains unauthorized and separately gated.

## 2026-12-23 — shared supervisor event endpoint validated

- [PR #29](https://github.com/alexalxandrov/HIOS/pull/29) remains Draft and is stacked on PR #28. No prototype branches are merged to `main`; current main HEAD remains `045412695a03a24a979a417ee6bf5da72d3ad5b0`.
- Prototype 9 CI [run #51336315466](https://github.com/alexalxandrov/HIOS/actions/runs/51336315466) passed native x86_64 build, child ELF/BootInfo evidence, ten independent cold QEMU boots and NX-disabled fail-closed validation. Evidence artifact [17663502882](https://github.com/alexalxandrov/HIOS/actions/runs/51336315466/artifacts/17663502882).
- The service status Endpoint and TCB fault endpoint now share one kernel Endpoint object. Ordinary status caps retain `CanWrite`; fault endpoint caps use `CanWrite + CanGrantReply` and carry role badges. A bounded dispatcher routes by MessageInfo label and checks the badge and the expected fault address/IP.
- The QEMU gate required two service events plus one client VMFault for the faulting generation, and two service events with no fault for the clean generation. Ten independent cold boots passed. The existing independent-client-restart scenario also remained green.
- **Important limit:** this is a finite test dispatcher (two service events plus zero or one fault), not a resident supervisor loop. It has no persistent task lifecycle, event queue, timeout/cancellation, policy-driven restart/backoff, resource quotas, stable ABI or final service registry. ADR-0002 remains PROPOSED.
- Builds and QEMU remained on disposable GitHub-hosted runners. No local Kali changes, physical boot, disk, EFI, firmware, hardware device, DMA or IOMMU operation was performed.

## 2026-12-23 — independent client restart prototype validated

- Current `main` remains `045412695a03a24a979a417ee6bf5da72d3ad5b0`. No prototype code from the stacked branches has been merged to `main`.
- Open Draft PR stack: [#25](https://github.com/alexalxandrov/HIOS/pull/25) (child ELF / separate VSpace and service isolation, base `main`), [#26](https://github.com/alexalxandrov/HIOS/pull/26) (execution gates / roadmap, base `main`), [#27](https://github.com/alexalxandrov/HIOS/pull/27) (supervisor lifecycle and three resource domains, stacked on #25), and [#28](https://github.com/alexalxandrov/HIOS/pull/28) (independent client restart while preserving the server, stacked on #27), and [#29](https://github.com/alexalxandrov/HIOS/pull/29) (shared supervisor event endpoint, stacked on #28). All remain Draft; no merge is authorised by this status entry.
- Prototype 7 CI [run #51332208662](https://github.com/alexalxandrov/HIOS/actions/runs/51332208662) passed 10/10 independent cold QEMU boots. It verified three physically non-overlapping non-device Untyped pools (server, client, control), selective client source revocation, server CNode/TCB/PML4 preservation, and separate final cleanup. Evidence artifact [17661194198](https://github.com/alexalxandrov/HIOS/actions/runs/51332208662/artifacts/17661194198).
- Prototype 8 CI [run #51334464535](https://github.com/alexalxandrov/HIOS/actions/runs/51334464535) passed native build, ELF/BootInfo evidence, 10/10 cold QEMU boots and NX-disabled fail-closed validation. During generation 1 the client faults, its own Untyped derivation tree is revoked, and its TCB/CNode/VSpace are removed while the generation-1 server remains RUNNING. A replacement client is created as generation 2 from the reclaimed client pool; its recovery PING is accepted by the original generation-1 server, which returns a validated reply and reports recovery status. The monitor path validates four initial service reports and two replacement/recovery reports. Final cleanup revokes the client pool again after both client generations have been torn down. Evidence artifact [17664210106](https://github.com/alexalxandrov/HIOS/actions/runs/51334464535/artifacts/17664210106).
- This is a bounded hosted-QEMU mechanism test, **not** a persistent supervisor. The original server accepts one controlled recovery request and then the experiment shuts down both services. A permanent event loop, queued asynchronous health events, timeout/cancellation semantics, restart policy/backoff, quotas, stable service registry and ABI remain unimplemented. ADR-0002 remains PROPOSED.
- The custom HIOS NX/Execute kernel patch is not covered by upstream seL4 proof claims. X64 formal assurance remains limited to the previously documented C-level slowpath scope; HIOS services, the linked kernel binary, boot chain and target hardware are not thereby formally verified or qualified.
- All builds and QEMU tests ran on disposable GitHub-hosted runners. No local Kali changes, physical boot, disk, EFI variables, firmware, devices, DMA or IOMMU operations were performed.

## 2026-12-22 — VSpace/ASID design gate and hosted proof result

- Hosted full X64 verification run [#51075056706](https://github.com/alexalxandrov/HIOS/actions/runs/51075056706) is **completed / failure**. ASpec, AInvs, CorresK, BaseRefine, Refine and AutoCorres passed. CBaseRefine was stopped by the workflow memory guard; CRefine and final upstream regression were skipped. No CBaseRefine heap/checkpoint was produced. This is a resource/runtime stop, not a theorem failure. Evidence artifact: [17593117440](https://github.com/alexalxandrov/HIOS/actions/runs/51075056706/artifacts/17593117440).
- The next HIOS service-isolation gate is distinct VSpace/ASID construction. Prototype 2 remains CSpace-only; parent and child share VSpace and IPC buffer.
- Proposed ADR-0007 and its detailed design are on branch `feature/vspace-asid-design`: [ADR-0007](adr/0007-vspace-asid-isolation.md), [HIOS-VSPACE-ASID-ISOLATION-DESIGN.md](research/HIOS-VSPACE-ASID-ISOLATION-DESIGN.md).
- Pinned seL4 implementation audit confirms: reuse of the initial ASID pool (slot 6) is preferred for one child; Assign selects the first free ASID; final PML4-cap deletion clears one ASID, while final ASID-pool-cap deletion invalidates the entire pool; new PML4 objects automatically copy kernel-global high-half mappings; and PageTable unmap can require revocation of derived caps. Non-MCS fault delivery resolves the fault CPtr in the child CSpace and requires an Endpoint with CanSend plus CanGrant or CanGrantReply.
- The QEMU evidence workflow now retains exact linked root-task ELF, kernel ELF, boot-module image, readelf output and hashes. [Run #69](https://github.com/alexalxandrov/HIOS/actions/runs/51169826114) passed native build, artifact capture and existing Prototype 2 QEMU checks. Artifact [17595156488](https://github.com/alexalxandrov/HIOS/actions/runs/51169826114/artifacts/17595156488), ZIP SHA-256 `2d074d2aa4b4e6ba9d10a2d3d16642da73c48db7404c9760eed642197617dbe2`. The exact root-task ELF has TLS, a large BSS and an RWE GNU_STACK declaration; it is unsuitable as a child image. The design now recommends a separate freestanding child ELF without libc/TLS/relocations and with explicit R-X/R--/R-W segments. Run #70 passed QEMU but its checksum manifest contained runner-absolute paths; independent extraction verification caught this. Run #71 then failed during checksum capture because of shell escaping, before the QEMU step. Run #73 reruns the explicit relative-file checksum list with in-run verification.
- **Implementation is deliberately gated:** ADR-0007 remains PROPOSED. Remaining design work is fixed user virtual layout, dedicated child payload build, explicit fault endpoint/reply policy and complete cap-safe teardown. Owner must explicitly accept ADR-0007 before VSpace code changes. No implementation or memory-isolation claim is made yet.
- No local machine, Docker, physical hardware, firmware or disk was used or changed.



Last checked: **2026-12-21 14:52 UTC**  
Repository: [alexalxandrov/HIOS](https://github.com/alexalxandrov/HIOS)  
Current `main` HEAD: `052b8c6f58ec221f175e684e07de8c3a344158c4`.  
Staged X64 CRefine checkpoint workflow merged by [PR #13](https://github.com/alexalxandrov/HIOS/pull/13).  
Prototype 2 merge commit from PR #10: `62dcf5f431c75de27c3bfcf81f4c10c134728d89`  
Prototype 1 merged by [PR #9](https://github.com/alexalxandrov/HIOS/pull/9), squash commit `26e86106cd8ce29946c4ec1eb6d82fe3c71422af`  
Prototype 2 merged by [PR #10](https://github.com/alexalxandrov/HIOS/pull/10) at **2026-12-20 22:09:49 UTC** (squash commit above).

This file is the short operational handoff for every new contributor or AI agent. It is a dated snapshot, not a live status page: re-check linked GitHub Actions runs before making workflow changes or claiming a result.

## 1. Project state

**Current stage: seL4 foundation qualification; bootstrap prototypes 0, 1 and 2 are merged. Prototype 2 has nine successful native-build/disposable-QEMU runs and demonstrates a child TCB, distinct CSpace, attenuated Endpoint IPC and cleanup/revocation. It does not establish memory isolation or a production service.**

- HIOS is a native bare-metal x86_64 security-first desktop OS.
- ADR-0001 — standalone upstream seL4 — is **ACCEPTED**.
- ADR-0002 — native ABI and IPC — remains **PROPOSED**. No final ABI, process manager, runtime framework or service registry is approved.
- The initial release qualification baseline is seL4 17.0.0, classic X64, single-core, proof-aligned CSpec with `KernelFastpath=OFF`, `KernelIOMMU=OFF`, `KernelMaxNumNodes=1`, and `KernelX86MicroArch=nehalem`.
- The CRefine scope is X64 slowpath C-level refinement only. It is not linked-kernel-ELF verification, fastpath proof, HIOS verification, boot-chain proof, IOMMU qualification or target-hardware qualification.
- The pinned upstream seL4Test QEMU smoke test previously passed 124 tests, with 59 disabled. It is upstream kernel test evidence, not a HIOS system test.
- A host-side seL4 BootInfo metadata decoder and synthetic tests now exist.
- The first HIOS-owned initial root-task prototype is merged to `main` by [PR #8](https://github.com/alexalxandrov/HIOS/pull/8), squash commit `f35c954d43f505de7411df8552913f30db7ca5d3`. `bootstrap/src/main.c` obtains BootInfo through the pinned seL4 runtime, validates a bounded metadata subset and emits a readiness marker. It deliberately creates no kernel objects, child tasks or delegated capabilities. [Run #25](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023) passed in disposable QEMU; serial output reported `node=0/1`, `cnode_bits=16`, `untyped_slots=95`, `extra_bytes=1292`, followed by the exact readiness marker. The process was stopped by the expected 30-second timeout after marker capture. Run [#28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694) independently confirmed the generated build profile: CMake cache and generated header both set the untyped-capacity maximum to 230; Fastpath and IOMMU are OFF, max nodes is 1. The live count 95 is below the maximum. Config artifact [17386887338](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694/artifacts/17386887338) SHA-256 `978e967ceac0d67a332e7e924a0ad1dcfe1de02bcad6e07eb3ac8d53bcba446b`.
- The disposable build/QEMU workflow has passed its first end-to-end initial-task smoke test in QEMU; the remaining work is service isolation, IPC, authority lifecycle and the rest of the prototype acceptance matrix. Runs #1–#8 failed during initial workflow/YAML setup. Runs #9–#11 and #18–#19 were cancelled/superseded by later branch commits. Run [#12](https://github.com/alexalxandrov/HIOS/actions/runs/50675214611) failed before source sync because the workflow redundantly checked out the manifest tip. Runs [#13](https://github.com/alexalxandrov/HIOS/actions/runs/50675346324)–[#16](https://github.com/alexalxandrov/HIOS/actions/runs/50675641737) failed at the manifest-revision assertion; run #17 also failed at that assertion. The latest workflow verifies the exact upstream `default.xml` Git blob `cd48ebb9026cb44e528be5f20f8e22c4d3f51f86`. Early failures were resolved in sequence: the pinned page-size constant, explicit simulator generation, argparse's dash-prefixed argument handling, and simulator working directory. [Run #25](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023) passed the full native build, ELF checks and QEMU readiness-marker test. The QEMU output and evidence bundle are recorded in [the bootstrap prototype plan](research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md).
- A host-only untyped inventory/candidate-ranking model exists in `tools/hios_untyped_inventory.py`; it excludes device untypeds and performs no kernel operation. Host CI [run #31](https://github.com/alexalxandrov/HIOS/actions/runs/50678650004) passed all 53 tests.
- Post-merge main CI [run #29](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003) passed the native build, generated-config evidence step and QEMU readiness-marker smoke test on the merge commit. It again reported 95 untyped slots against a generated maximum of 230. Artifact [17387890547](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003/artifacts/17387890547), SHA-256 `93956b9b137cdd269adbf7b63c48cbd634d7203d5953ba99dfc9e24033bf1011`.
- Prototype 1 is implemented on `feature/untyped-retype-one-object`. QEMU [run #40](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218) passed native build, generated config, one Endpoint retype, cap-tag checks and four negative retype cases. Live BootInfo reported 94 untyped descriptors; the selected RAM source was slot 399 / descriptor 83 / sizeBits 11; the selected device source was slot 316 / sizeBits 20. Exactly one 16-byte Endpoint was created in slot 410. Evidence artifact [17388177650](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218/artifacts/17388177650), SHA-256 `6824439d02ee61cba94c1af8fde9880be29a693bc19f838ce51d521844323683`. The QEMU process ended at the expected 30-second timeout after both readiness markers. Repeat [run #44](https://github.com/alexalxandrov/HIOS/actions/runs/50681582429) also passed the same one-object test on the updated branch tree; artifact [17388402058](https://github.com/alexalxandrov/HIOS/actions/runs/50681582429/artifacts/17388402058), SHA-256 `53e13dd384fdf56a56413b7b3c952bd36110b52da58bb1c09c4a33c2d95118e5`.
- The test verifies null/untyped/endpoint cap tags (0/2/4), undersized Untyped rejection, insufficient-memory rejection, device-untyped rejection and occupied-slot rejection. It does not inspect the internal freeIndex, object physical address, or endpoint rights.
- No HIOS service, process manager, device driver, bootloader or desktop exists yet.

## 2. X64 CRefine workflow results

**No X64 CRefine proof has passed.** The latest diagnostic attempt, run #24, was cancelled by the GitHub-hosted job wall-time limit while the upstream `CBaseRefine` Isabelle session was still running. This is an orchestration timeout, not evidence of a failed seL4 theorem.

### Run #24 — timeout at the five-hour job limit

[Run #24](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157) ran on commit `0aa18dc8c93972b52af3285d0c18bbc4b80808e6`, started at **2026-12-21 07:05:37 UTC**, and reached the five-hour GitHub Actions job limit at approximately **12:05:47 UTC**. The check annotation explicitly says: `The job has exceeded the maximum execution time of 5h0m0s`. The workflow had `timeout-minutes: 300`.

The diagnostic evidence establishes:

- The setup, source-lock validation, Isabelle 2025-2 initialization, parser generation and proof-aligned X64 CSpec input build completed.
- The regression chain reached the Isabelle session `CBaseRefine`, displayed in logs as `Proofs/CBaseRefine` because `Proofs` is the chapter label. The verbose output contains **323 completed theory progress markers**; at cancellation, Isabelle was still executing proof commands in `Refine.Ipc_R` and `Refine.ArchArch_R`.
- `CBaseRefine` did **not** finish. No complete CBaseRefine session heap/checkpoint exists from this run. `CRefine` was not reached.
- Runner capacity at start was 16,367,500 KiB total RAM, 15,448,120 KiB available RAM and 88,943,060 KiB free disk (about 84.8 GiB). These initial figures do not prove that resource use remained healthy throughout, but the captured failure is the explicit five-hour wall-time cap, not an OOM report.
- The independent diagnostic collector completed successfully and preserved job annotations, job metadata and a 392,506-byte diagnostic artifact. The proof evidence artifact is 217,820 bytes.

Artifacts:
- [CRefine evidence — artifact 17435509652](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157/artifacts/17435509652), SHA-256 `abec9d6c81705836f92a794587feea152eb03f089f082e04202d70576e295249`.
- [Independent diagnostics — artifact 17434719243](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157/artifacts/17434719243), SHA-256 `f9bcece763985b499963d6d7fc34e9ac88c23315299e16b5a2a437224fc0d218`.
- [Pre-proof checkpoint — artifact 17415088615](https://github.com/alexalxandrov/HIOS/actions/runs/50748270157/artifacts/17415088615), SHA-256 `5d99e567940e80dc8ebb0a2685b3025c50550879d313c7bac44e3cac5b2d4346`.

The earlier [run #22](https://github.com/alexalxandrov/HIOS/actions/runs/50661948723) and [run #23](https://github.com/alexalxandrov/HIOS/actions/runs/50670329015) remain historical failures with unavailable logs; their underlying cause must not be inferred retrospectively.

### Staged session-boundary checkpoint proposal

The pinned upstream `proof/tests.xml` gives separate CPU limits: **CBaseRefine 28,800 seconds (8 hours)** and **CRefine 36,000 seconds (10 hours)**. The regression runner accepts individual test names, and the pinned `proof/ROOT` declares `CRefine` as a child session of `CBaseRefine`. Thus the safe resumable boundary is a **fully completed Isabelle session**, not an individual in-progress theory.

[PR #13](https://github.com/alexalxandrov/HIOS/pull/13) was merged into `main` on 2026-12-21 as commit [`9aa9d1e`](https://github.com/alexalxandrov/HIOS/commit/9aa9d1e5bc5dfd4ab0844df31dfa397ce8f0a727). PR lint run [#26](https://github.com/alexalxandrov/HIOS/actions/runs/50807847646) passed actionlint; the proof and collector jobs were skipped on the pull request as intended.

1. **Stage `cbase`:** restore the previously populated pinned Isabelle/HOL baseline cache (`...-v1`) and run the normal dependency chain through `CBaseRefine`. To avoid duplicating the entire HOL cache under two immutable cache keys, do not write a separate intermediate HOL cache from this workflow. Only after `CBaseRefine` returns success, record the exact `CBaseRefine` session heap file (the `Proofs` label in Isabelle's log is its chapter, not a directory prefix) and SHA-256. Resolve `ISABELLE_HOME_USER`, `ISABELLE_HEAPS`, `ISABELLE_BROWSER_INFO` and `ISABELLE_COMPONENTS_BASE` from the pinned Isabelle executable with `isabelle getenv`; install the l4v settings into that exact user directory, then save the full resolved component, heap and browser-info directories once under a key bound to the exact verification manifest, l4v commit, kernel commit, Isabelle build and X64 configuration.
2. **Stage `crefine`:** manually dispatch the workflow with stage `crefine` only after a successful `cbase` checkpoint. The second stage requires an exact cache hit, validates the marker and heap SHA-256, then runs `CRefine` with regression dependencies disabled. Isabelle still validates and resolves the session's own parent dependencies from the pinned session database.
3. A cache miss, missing marker, mismatched configuration or heap hash fails closed; the workflow must not silently start a full dependency rebuild and call it a resumed proof.

The merged workflow has a short `workflow-lint` job on pull requests. It runs actionlint only; both the multi-hour proof job and the diagnostic collector are explicitly skipped on pull requests.

### Run #27 — staged CBaseRefine attempt: runner lost

[Run #27](https://github.com/alexalxandrov/HIOS/actions/runs/50808085847) started on merge commit `9aa9d1e5bc5dfd4ab0844df31dfa397ce8f0a727` at **2026-12-21 13:11:15 UTC**. The push event selected the default `cbase` stage.

Infrastructure and pre-proof stages passed:
- Runner capacity gate, host dependencies, pinned Python dependencies and exact manifest sync.
- Isabelle path resolution and restore of pinned Isabelle/HOL baseline cache.
- Isabelle 2025-2 initialization, C parser generation and proof-aligned X64 CSpec build/assertions.
- Pre-proof evidence artifact uploaded: `sel4-17.0.0-x64-crefine-preproof` (178,036 bytes).
- Exact CBaseRefine checkpoint restore/verification was skipped, as expected for the initial `cbase` run.

**Proof progress supplied from live runner telemetry at 2026-12-21 13:52:53 UTC:**
- Runner reported `23:40 elapsed time, 0:39:02 cpu time, factor 1.65`.
- `CKernel` completed successfully: 23:43 real, 40:13 CPU, `14.64GB`.
- `CSpec` was actively executing. `CSpec.Substitute` reached 100% (36.797s cumulated time), and `shared_types_defs`, `structures_defs`, and `shared_types_proofs` had begun.
- Repeated `local_setup` command durations around 28–32 seconds were followed by theory progress; the supplied snapshot shows work, not a deadlock.

**Final result at 2026-12-21 14:38:36 UTC: job failed because the GitHub-hosted runner lost communication with the server.** The check-run annotation states: “The hosted runner lost communication with the server.” It lists process termination, CPU/memory starvation and blocked network access as possible causes; it does not identify which one occurred. The proof-step logs and workflow log archive returned HTTP 404 after the runner loss, so no final Isabelle error, OOM-killer record or last-theory line is available.

**Memory finding:** `14.64GB` is not a heap-file size. In the pinned l4v regression runner, test memory is read from `memusage.process_poller` and formatted as bytes divided by `1024^3`; the pinned `memusage.py` samples proportional-set-size (PSS) for the test process and its children. Thus the `CKernel` test reached about **14.64 GiB peak process-tree PSS**. The pre-proof capacity snapshot shows 16,367,496 KiB total RAM and 15,465,492 KiB available (about 15.61 GiB total / 14.75 GiB available), with 88,943,100 KiB free filesystem space. This places the measured CKernel peak close to the runner's available-RAM budget and makes memory pressure the leading explanation for the later runner communication loss, but the unavailable final telemetry means an actual OOM kill is **not proven**.

No successful `CBaseRefine` session completion, no `.hios-cbase-refine-checkpoint` marker or heap checkpoint, and no `CRefine` run resulted. This is an infrastructure/runner failure, not evidence that a seL4 theorem failed. Do not retry this workload on the same 16-GiB hosted runner. The next attempt needs a runner with substantially more RAM (32 GiB is a practical minimum to test; 64 GiB provides safer headroom) and telemetry retained outside the proof runner if possible. A complete `CBaseRefine` session is still required before moving to `CRefine`.

### Next attempt — dedicated 64-GiB-class self-hosted runner

The self-hosted proof-runner change was merged by [PR #14](https://github.com/alexalxandrov/HIOS/pull/14) at commit `052b8c6f58ec221f175e684e07de8c3a344158c4`.

Validation:
- [PR lint run #50826565774](https://github.com/alexalxandrov/HIOS/actions/runs/50826565774): actionlint passed. The proof runner and diagnostic collector were skipped on the PR as intended.
- [PR host-side Python tests #50826566221](https://github.com/alexalxandrov/HIOS/actions/runs/50826566221): passed.
- `bash -n tools/provision-sel4-proof-host.sh`: passed locally.
- Post-merge host-side Python tests [run #50826742277](https://github.com/alexalxandrov/HIOS/actions/runs/50826742277): passed.

Merged workflow contract:
- Proof execution is manual-only and restricted to `workflow_dispatch` on `refs/heads/main`; workflow edits and pushes do not automatically queue a proof job.
- The proof job targets `[self-hosted, linux, x64, hios-proof-64gb]`.
- Job timeout is **1080 minutes (18 hours)**. GitHub's documented self-hosted job execution ceiling is five days; the selected timeout stays below the 24-hour `GITHUB_TOKEN` lifetime caveat.
- Capacity gate requires at least 58 GiB total RAM, 54 GiB initially available, 16 logical CPU threads and 80 GiB free workspace disk.
- Host dependencies are provisioned once via `tools/provision-sel4-proof-host.sh`; the workflow verifies them rather than running privileged package installation during proof execution.
- Per-minute telemetry records memory/CPU/I/O PSI, cgroup memory and CPU counters, RAM, disk, uptime and top processes.
- `.github/actionlint.yaml` declares the custom `hios-proof-64gb` runner label for workflow linting.

Security constraint: HIOS is a public repository. The proof job never runs for pull requests; PRs use only the standard hosted lint job. The runbook requires an ephemeral, disposable VM dedicated to HIOS, without personal credentials or private-network access. Do not use a persistent personal workstation as a public-repository runner.

Runbook: [`docs/SEL4-PROOF-RUNNER.md`](SEL4-PROOF-RUNNER.md). **The next proof has not been launched:** GitHub needs an online self-hosted runner registered with the exact custom label. Once registered, manually dispatch `cbase` on `main`; after a successful checkpoint, register another ephemeral runner and dispatch `crefine`.


## 5. Proof timeout policy — merged via PR #15

[PR #15](https://github.com/alexalxandrov/HIOS/pull/15) was merged on **2026-12-21** as commit [`841aacd`](https://github.com/alexalxandrov/HIOS/commit/841aacd2212c4d78dfeb0a583e6b4c0b6a5a7e3f). This fixes two independent timeout layers:

- GitHub Actions proof job wall timeout: **21 hours** (`timeout-minutes: 1260`).
- Pinned l4v regression invocation uses `--scale-timeouts 2.0`: the upstream `CBaseRefine` budget rises from 8 to **16 CPU-hours**, and `CRefine` from 10 to **20 CPU-hours**. The original pinned l4v source and theorem scope are unchanged.
- The 21-hour job limit remains below the 24-hour GitHub token lifetime caveat for post-job cache/artifact operations.
- The workflow remains manual-only on `main`; proof execution requires the dedicated 64-GiB-class ephemeral runner and will not fall back to a GitHub-hosted runner.

Validation: [PR workflow run #50827879958](https://github.com/alexalxandrov/HIOS/actions/runs/50827879958) passed actionlint; the updated proof invocation shell block passed `bash -n`.

**No proof was launched by this merge.** The remaining infrastructure step is to provision and register an ephemeral Ubuntu 24.04 x86_64 runner with labels `self-hosted, linux, x64, hios-proof-64gb`. Only then manually dispatch `cbase` on `main`.


## 6. Free GitHub-hosted X64 proof calibration — PR #16 merged

[PR #16](https://github.com/alexalxandrov/HIOS/pull/16) was merged on **2026-12-21** as commit [`345729a`](https://github.com/alexalxandrov/HIOS/commit/345729a75c969e1c5862e6ded0dc3d7bde014c79). It adds `.github/workflows/sel4-17.0.0-x64-hosted-calibration.yml` without changing the primary self-hosted proof workflow.

Purpose: test whether the standard public-repository GitHub-hosted runner can safely build pinned prerequisite sessions using reduced Isabelle parallelism. Public repositories can use standard GitHub-hosted runners without Actions compute charges; each hosted job is still capped at six hours. The calibration uses:
- `ubuntu-24.04`, `timeout-minutes: 360`.
- `ISABELLE_BUILD_OPTS="-j1 -o threads=2"`, including the initial HOL bootstrap command.
- Manual-only stages `ckernel` then `cspec`, each stopping at a completed Isabelle heap boundary.
- Exact seL4 17.0.0 manifest, l4v, kernel and Isabelle commits; X64, Fastpath OFF, IOMMU OFF, one node and nehalem remain unchanged.
- Per-minute memory, cgroup, PSI, CPU and disk telemetry.
- SHA-256 marker validation before restoring the CKernel heap for the CSpec stage.

Validation: PR check [run #50831307107](https://github.com/alexalxandrov/HIOS/actions/runs/50831307107) passed actionlint. The PR did not start a proof. Both manual calibration stages were subsequently completed: CKernel in Run #4 and CSpec in Run #5 (details in Section 7).

Important storage constraint: the default Actions cache allowance is 10 GB per repository and unused entries are removed after seven days. The current calibration saves complete Isabelle component/heap directories at each completed stage; it records their directory sizes, but cache upload/eviction is still a possible blocker. Do not increase cache storage beyond the included 10 GB; no paid storage is authorized.

The workflow remains available under **Actions → seL4 17.0.0 X64 hosted-runner calibration**. The prescribed `ckernel` → `cspec` sequence completed successfully in Runs #4 and #5. This is prerequisite-session evidence, not completion of the refinement proof.

**Safe split points:** complete Isabelle sessions only. In the pinned graph, `CBaseRefine` depends on `CSpec`, `Refine` and `AutoCorres`; splitting a theory mid-run is not a valid resume mechanism. The follow-on workflow in Section 7 stages these parent sessions separately and preserves their exact heaps/configuration.

## 7. Hosted X64 CRefine continuation — 2026-12-21

The free public-repository calibration has now completed both prerequisite stages on the exact pinned source/configuration:

- [Hosted calibration Run #4](https://github.com/alexalxandrov/HIOS/actions/runs/50832770034): the `CKernel` Isabelle session completed, its heap checkpoint was SHA-256 recorded, and the cache save succeeded.
- [Hosted calibration Run #5](https://github.com/alexalxandrov/HIOS/actions/runs/50849988793): the workflow restored and verified the exact `CKernel` parent heap, completed `CSpec`, and saved its heap/cache. The regression test reported 16:07 real, 31:06 CPU and 11.73 GiB peak process-tree memory.

These results establish that the split `CKernel` → `CSpec` checkpoint workflow works. **They do not establish completion of `CBaseRefine` or `CRefine`.** The original 16-GiB hosted-runner monolithic attempt remains unsuitable: Run #24 hit its five-hour wall limit while still working through the `Refine` dependency graph.

### Follow-on path — per-session hosted checkpoints

The separate manual-only workflow `.github/workflows/sel4-17.0.0-x64-hosted-refinement.yml` was added by [PR #18](https://github.com/alexalxandrov/HIOS/pull/18), merged on 2026-12-21 as commit [`49064a1`](https://github.com/alexalxandrov/HIOS/commit/49064a11874f669876e8c16032dd687304b5f863):

`CSpec → ASpec → AInvs → CorresK → BaseRefine → Refine → AutoCorres → CBaseRefine → CRefine`

Each dispatch requests one complete Isabelle session, saves its heap plus an exact source/configuration marker and SHA-256, and the next dispatch refuses to continue unless the parent cache and heap hash verify. `ASpec` keeps the upstream regression prerequisites for generated specification inputs; `CorresK` and `AutoCorres` are built as individual Isabelle sessions; `CBaseRefine` retains the upstream C parser/Haskell translator prerequisite chain. All previously completed parent sessions are expected to be restored from the rolling cache rather than rebuilt.

The merged workflow uses the standard `ubuntu-24.04` public hosted runner with the six-hour Actions job cap, the same pinned Isabelle 2025-2/l4v/kernel/manifest commits and X64 slowpath proof-aligned configuration, and `ISABELLE_BUILD_OPTS="-j1 -o threads=2"`. A memory guard stops the isolated proof process group if `MemAvailable` stays below 768 MiB for three consecutive one-minute samples. Such a stop is an infrastructure/resource stop, not a theorem failure; it saves no checkpoint.

Cache constraints remain strict: GitHub Actions cache is limited to 10 GB per repository and unused entries expire after seven days. The staged chain may fail closed if GitHub evicts the parent checkpoint or the heap set grows beyond the free quota. Do not enable paid storage or use a personal workstation as a public-repository runner.

The workflow is available under **Actions → seL4 17.0.0 X64 hosted refinement stages** and is manual-only on `main`; PR checks validate workflow syntax only and do not start a proof. No `ASpec`, `AInvs`, `CorresK`, `BaseRefine`, `Refine`, `AutoCorres`, `CBaseRefine` or `CRefine` result is claimed until an individual run finishes successfully and its checkpoint is verified. No local machine or running local AI process is part of this execution path.


### CorresK hosted stage — Run #6 diagnosis and CI correction

[Run #6](https://github.com/alexalxandrov/HIOS/actions/runs/50872486061) was manually dispatched for `corresk` on 2026-12-21 at 18:44:22 UTC. The exact AInvs parent cache was restored successfully and its marker/source/configuration/heap SHA-256 checks passed. Isabelle then failed while loading generated prerequisite theories, before the CorresK proof theories could be checked: `spec/design/API_H.thy`, `spec/design/X64/ArchIntermediate_H.thy`, `spec/machine/X64/MachineTypes.thy`, `spec/machine/X64/Kernel_Config.thy` and ASpec document inputs were absent from the fresh job workspace. The rolling Actions cache contains Isabelle components and heaps, not these generated working-tree files. The cgroup reported `oom_kill=0`; the memory guard did not trigger. This is a hosted-workflow preparation failure, **not a theorem failure**; no CorresK checkpoint was created.

The correction in [PR #19](https://github.com/alexalxandrov/HIOS/pull/19) adds a CorresK-only prerequisite step that runs the pinned upstream `make -C spec ASpec-files ExecSpec` target. `ExecSpec` depends on `design-spec`, which in turn regenerates `c-config`/Haskell-generated X64 design and machine inputs. The step asserts the formerly missing files and captures `corresk-prerequisites.log` as evidence. The CorresK target and exact AInvs parent checkpoint remain unchanged. The corrected workflow passed actionlint in [PR run #8](https://github.com/alexalxandrov/HIOS/actions/runs/50878300029); the proof job was skipped on the PR as intended. **CorresK has not yet been rerun with this correction.**


### Full X64 verification pipeline

A single end-to-end GitHub Actions workflow, `.github/workflows/sel4-17.0.0-x64-full-verification.yml`, now chains the per-stage runner as nine sequential jobs:

`ASpec → AInvs → CorresK → BaseRefine → Refine → AutoCorres → CBaseRefine → CRefine → upstream X64 regression suite`.

The CorresK job uses the upstream `make -C spec ASpec-files ExecSpec` preparation so generated Haskell/design/machine theories and the ExecSpec heap exist in the fresh job workspace. CRefine now saves a verified cache for the final regression job. The final job runs the upstream `L4V_ARCH=X64 ./run_tests` suite and uploads JUnit/log evidence. The upstream wrapper applies its X64 exclusions, so the report means all tests supported by that pinned X64 test configuration passed—not every proof session available on other architectures.

The full workflow is triggered manually or by a push to `main` that changes either of these workflow files. Each stage gets a separate standard `ubuntu-24.04` hosted job with a six-hour maximum, so the overall workflow can span multiple jobs and more than six hours. It does not use the local workstation, Docker, paid runners, or the local AI model. The cache remains subject to GitHub's free storage/eviction policy; a missing exact parent checkpoint fails closed.

A green end-to-end run will establish the selected seL4 17.0.0 X64 formal-proof and upstream regression scope only. It is not, by itself, a HIOS OS image build, hardware boot test, binary verification, or full-HIOS verification. Those remain distinct follow-on acceptance steps.


## ADR-0007 owner decision — 2026-12-22

The project owner explicitly accepted [ADR-0007](adr/0007-vspace-asid-isolation.md) on 2026-12-22. The accepted scope is the first isolated child process on the pinned seL4 17.0.0 X64 single-core classic non-MCS profile: distinct CSpace and VSpace/ASID, private code/data/stack/IPC-buffer frames, one explicitly shared test frame, constrained Endpoint delegation, fault-path tests, and capability-safe cleanup. No permanent ABI, allocator, service manager, SMP, DMA/IOMMU, driver, physical boot or hardware qualification is accepted by this decision.

The owner decision is reflected in the ADR status and ADR register on the VSpace design branch. The design PR's hosted validation run #73 passed, including native build, evidence capture, and disposable QEMU Prototype 2 regression: https://github.com/alexalxandrov/HIOS/actions/runs/51171272676. The regression still proves only the existing shared-VSpace/CSpace prototype, not the newly accepted memory-isolation experiment. Implementation starts after this design PR is merged.

## First isolated child VSpace implementation — 2026-12-22

Owner acceptance of ADR-0007 is recorded in main via PR #24 (squash commit `045412695a03a24a979a417ee6bf5da72d3ad5b0`). Implementation branch: `feature/child-vspace-isolation-prototype`; draft PR #25.

Completed in the implementation branch:
- A separate freestanding child payload source and linker script (`bootstrap/child/payload.c`, `bootstrap/child/child.ld`), not linked into the root task.
- A fail-closed ELF64/x86-64 host validator (`tools/verify_hios_child_elf.py`) and negative unit tests.
- Hosted QEMU workflow builds, validates, hashes and retains the child ELF, while retaining the existing Prototype 2 QEMU regression.
- No runtime VSpace mapping or memory-isolation claim yet.

Current hosted validation:
- First child ELF/QEMU build [#75](https://github.com/alexalxandrov/HIOS/actions/runs/51172849521) failed at compile because the freestanding target inherited `-nostdinc` and included `stdint.h`; the payload now uses only seL4 word types.
- Corrected native build and existing QEMU regression [#77](https://github.com/alexalxandrov/HIOS/actions/runs/51173334293) is running.
- Host-side Python tests [#29](https://github.com/alexalxandrov/HIOS/actions/runs/51173420107) passed on the latest branch commit, including valid ELF and negative TLS/W+X/relocation cases.

**Blocking source finding:** pinned seL4 17.0.0 X64 `makeUserPTE()` passes literal zero for the PTE XD bit, and the public Page Map API has no execute-disable permission. Thus ELF PF_* flags and GNU_STACK metadata do not enforce runtime W^X. See [SEL4-17.0.0-X64-EXECUTE-PERMISSIONS.md](research/SEL4-17.0.0-X64-EXECUTE-PERMISSIONS.md). ADR-0007 remains ACCEPTED, but its W^X requirement is not currently implementable with the unmodified pinned API. No runtime mapping code will be added until the owner chooses between a separately reviewed kernel/libsel4 NX extension and an explicit disposable-prototype-only exception with no W^X claim.


## W^X kernel-extension decision (2026-12-22)

The owner selected the strict path: preserve W^X and develop a seL4 X86-64 kernel/libsel4 API extension. A prototype-only RWX exception is not authorized. The decision is recorded in ADR-0007 and the design is tracked in `docs/research/SEL4-X86-64-WX-KERNEL-API-EXTENSION-DESIGN.md`.

Pinned-source audit now identifies the main enforcement path: X64 frame-cap storage has an unused bit available for execute authority; `Arch_maskCapRights()` is the frame-cap derivation/attenuation point; the X86 frame Map decoder and `makeUserPTE()` must enforce the requested execute right. The generic public `seL4_CapRights_t` is shared across architectures, so its API/ABI compatibility impact remains under design review. No kernel implementation or runtime VSpace mapping has been added.

The latest recorded QEMU workflow run (#77) failed during compilation of `hios-child-payload`: `sel4/config.h` could not find generated `autoconf.h`. The child target was updated to link `sel4_autoconf` directly so the generated configuration include path propagates. This fix has not yet been validated by a subsequent hosted run. The existing child ELF remains an unexecuted build artifact.


### Follow-up source audit — boot permissions and physical aliases

Additional pinned-source findings:
- X64 `create_mapped_it_frame_cap(..., executable)` currently declares `executable UNUSED`; initial-task ELF executable flags are not carried into frame-cap authority. `create_it_frame_cap()` creates initial-task frames with read/write VM rights. The initial IPC-buffer and BootInfo frame caps are created with `executable=false`, so the extension must preserve their non-executable status.
- Newly retyped small/large/huge frame-cap constructors also need an explicit execute-authority initialization.
- A per-PTE Write/Execute exclusion alone is insufficient for the stronger physical-frame W^X property: two different caps can potentially map the same frame with writable and executable permissions in separate address spaces. The design now records this alias-exclusion problem and the required transition/revocation analysis.
- Execute authority defaults for retyped RAM remain intentionally unresolved. Default-no-execute requires a safe trusted code-loading promotion path; default-execute requires a rigorous attenuation/delegation policy. No kernel code has been changed.

Hosted status on current implementation branch: host-side Python tests passed (run #38). The X64 hosted refinement workflow run #44 passed its workflow lint job; its proof checkpoint job was skipped. No new bootstrap/QEMU run has been returned for the latest branch head, so the `sel4_autoconf` CMake correction remains unvalidated. The draft implementation PR remains open and unmerged.

### Formal refinement impact — pinned l4v audit

The pinned l4v source (`12c300e75bb0ca0c82f76496fafacd7e614c0aba`) confirms this is a coordinated kernel + libsel4 + abstract-model + C-refinement change, not kernel C alone:
- `spec/haskell/src/SEL4/API/Types.lhs` decodes/encodes exactly four rights bits.
- `proof/crefine/X64/SR_lemmas_C.thy` models the four-bit rights word and proves its conversion to the abstract rights type.
- `proof/crefine/X64/CSpace_C.thy` contains the frame-cap rights mask and C correspondence lemmas.
- `proof/crefine/X64/Wellformed_C.thy` relates the C frame-cap fields to abstract `PageCap`.
- `proof/crefine/X64/VSpace_C.thy` currently proves `makeUserPTE` returns `xd=0`; that specification must be revised to depend on executable permission.
This widens the patch and proof gate substantially. The design now records the exact files and obligations. No seL4 or l4v source patch has been applied.

### Candidate W^X alias-control model — MDB revocation audit

Pinned X86 source confirms frame-cap copies are currently not marked revocable by `Arch_isCapRevocable()`; ordinary frame-cap derivation falls through to `Mode_deriveCap()`. Each frame cap stores its own mapping ASID/address, and Page Map only prevents remapping that particular cap at a different address. Therefore per-cap mapping state is not proof of physical-frame alias exclusion.

A candidate model is now documented in `docs/research/SEL4-X86-64-WX-KERNEL-API-EXTENSION-DESIGN.md`: make frame-cap descendants revocable, then permit a privileged one-way RW-to-RX seal only on the authoritative retype-result cap after it is unmapped and all derived caps are revoked. The model still requires proof that the MDB identifies one authoritative lineage per physical frame, including boot-created frames, and that no alternate retype path can create an alias. If that cannot be established, a kernel-tracked physical-frame alias registry is required. This is a research candidate, not implemented or proven.

No kernel/libsel4/l4v source patch has been made. The PR remains draft. Current host test run #41 passed; refinement workflow run #47 has its proof job skipped and lint status still pending at last poll.


Further MDB tracing: retype uses `createNewObjects()` -> `insertNewCap()`; the new frame-cap MDB node points back to its source untyped cap and is marked revocable. CNode Copy/Mint instead use `cteInsert()`, whose revocable flag comes from `isCapRevocable()`. X86 `Arch_isMDBParentOf()` returns true after the generic same-region check. This supports a candidate distinction between a retype-result frame-cap root and frame-cap descendants, if frame-cap-to-frame-cap derivations are marked revocable. Root identification via the immediate MDB predecessor (untyped vs frame cap) still requires validation against moves, rotates, deletion, boot-created frames and all creation paths. No implementation or proof claim yet.


Boot-path refinement: initial-task frame caps are not linked into the MDB under an untyped parent. `create_frames_of_region()` uses `provide_cap()` -> `write_slot()`, and `write_slot()` initializes a `nullMDBNode`. Therefore an immediate-MDB-predecessor root test is insufficient across boot and retype creation paths. The design now considers a dedicated X64 `capFSealRoot` marker set only by trusted kernel frame-cap creation and cleared on every CNode Copy/Mint derivation; Move/Rotate preserve it. Boot code frames should be RX directly from ELF metadata; the seal transition is for dynamically retyped frames. This remains a candidate, not implemented or proven.


### Initial-task boot W^X is a separate blocking path

Pinned X86 boot source confirms `ui_info_t` carries only the contiguous physical region, virtual/physical offset and entry point; it does not carry ELF PT_LOAD segment permissions. `load_boot_module()` parses the ELF only to get memory bounds and entry point, then calls `elf_load()`. Later, `create_frames_of_region()` maps every page in the contiguous image range with `executable=true`; X64 frame creation currently assigns RW rights and the boot PTE path clears XD. Therefore the initial HIOS root task is also RWX today.

The design now requires carrying a bounded, validated PT_LOAD permission table from `load_boot_module()` into the boot mapping loop, computing per-page permissions, rejecting page-level W+X segment overlap, and mapping code RX, rodata R--/XD, data+BSS RW/XD. BootInfo and IPC remain XD. This is necessary to honor the owner's no-RWX-exception decision from the first root-task instruction. No code patch has been made.


### ELF page-granularity W^X validation (implemented in HIOS host tooling)

Extended `tools/verify_hios_child_elf.py` to state and enforce the page-table granularity rule explicitly: distinct PT_LOAD byte ranges that share one 4 KiB page are rejected, because their combined hardware mapping permissions could become W+X even if neither segment individually has both PF_W and PF_X. Added `test_rejects_distinct_segments_sharing_one_page`.

Hosted validation: [host-side tests run #50](https://github.com/alexalxandrov/HIOS/actions/runs/51177495923) passed. Log confirms **60 tests**, including the new shared-page W^X negative test. This validates HIOS's ELF metadata gate only; it does not establish runtime seL4 XD enforcement or initial-task boot permissions.


### Hosted child ELF build and Prototype 2 QEMU regression — passed

[GitHub Actions run #93](https://github.com/alexalxandrov/HIOS/actions/runs/51180000439) passed end-to-end on the hosted Ubuntu runner. The run completed native build setup, pinned tutorial sync, root-task/kernel build, child ELF link, ELF validation, BootInfo evidence capture and disposable QEMU regression. Evidence artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51180000439/artifacts/17598836249).

The freestanding child link fix:
- isolates the child target in `bootstrap/child/CMakeLists.txt` with a directory-local link rule that omits root-task CRT startup objects while retaining architecture flags and libgcc;
- uses `seL4_SendWithMRs()` to avoid TLS IPC-buffer access;
- compiles the inline message-info constructor with `NDEBUG`;
- passes unused MR pointers as C null pointer constants, requiring no libc headers.

Validated child ELF:
- SHA-256 `3dc492695761b301a509fe8fcd902971c31e08f616d3c3ea6dc5fd9005aada8a`
- ELF64 ET_EXEC, entry `0x600000`
- three non-overlapping PT_LOAD segments: RX text, R-- rodata, RW data
- GNU_STACK RW/non-executable; no PT_TLS; no relocations
- validator marker: `HIOS_CHILD_ELF_VALID entry=0x600000 segments=3 stack_flags=6`

QEMU serial regression passed all Prototype 2 retype negative/positive cases, child CNode/TCB creation/configuration, endpoint mint and cleanup. Final marker: `HIOS_BOOTSTRAP_READY prototype=2 authority=child-cspace-send-only services=0`.

**Scope limitation remains explicit:** serial output says `shared_vspace=1 memory_isolation=0 services=0`. The child ELF is built and validated but not yet mapped or executed. No isolated VSpace, runtime XD enforcement, child service or production OS is claimed.

The same evidence captures current boot artifacts: root-task ELF has TLS and an RWE GNU_STACK; kernel ELF has RWE LOAD segments. The root-task image is not reused as the child payload. ADR-0007's W^X requirement for user child mappings remains blocked on the kernel/libsel4 extension and the separate boot PT_LOAD permission work described in the W^X design.


### Root-task non-executable stack metadata — run #98 passed

Added `-Wl,-z,noexecstack` to the root-task link and made the hosted evidence workflow reject an ELF whose `PT_GNU_STACK` header has Execute set. [Run #98](https://github.com/alexalxandrov/HIOS/actions/runs/51180771634) passed the new check, child ELF validation and Prototype 2 QEMU regression. Captured root-task ELF now reports `GNU_STACK RW` rather than `RWE`. Evidence artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51180771634/artifacts/17598993564).

This is ELF metadata hardening only. The pinned kernel's initial-task mapper still maps one contiguous image region and does not apply PT_LOAD page permissions; no runtime W^X claim is made.


### First seL4 kernel-source patch: X64 NX/NXE boot — validated

Added a pinned overlay patch at `patches/sel4-17.0.0/0001-x86-64-require-nx-and-enable-nxe.patch`, applied by the hosted workflow after verifying upstream kernel commit `62e345c240a15671484530b4e6e069ce266c28d7`.

The patch:
- checks CPUID extended leaf `0x80000001`, EDX bit 20, and halts if NX is absent;
- sets EFER.NXE (bit 11) together with LME before paging is enabled;
- reads EFER back and halts if NXE did not stick;
- emits `HIOS_CPU_NX_READY` only after the readback check.

[Hosted run #104](https://github.com/alexalxandrov/HIOS/actions/runs/51182150233) passed: patch applied, patched kernel compiled, root task/child ELF checks passed, NX-ready serial marker appeared, and the Prototype 2 QEMU regression completed. Evidence artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51182150233/artifacts/17600072491). Patch SHA-256: `f8ac15c05af2e251d1dd36325a9fd65a469446c635f3101ef796bde8115b1728`.

**Scope limitation:** this patch only enables and verifies the CPU NX mechanism. It does not yet set XD on user PTE/PDE leaves, add Execute authority to frame caps, implement the RW-to-RX sealing/alias exclusion transition, or create a child VSpace. QEMU still reports `shared_vspace=1 memory_isolation=0 services=0`.


### NX/NXE kernel boot patch — validated by hosted QEMU run #104

The first pinned seL4 X64 kernel-source patch is now applied by the hosted build workflow and has passed end-to-end validation: [run #104](https://github.com/alexalxandrov/HIOS/actions/runs/51182150233). The patch:
- checks CPUID extended feature leaf availability and NX support;
- sets EFER.NXE together with LME before paging;
- reads EFER back and halts if NXE did not remain set;
- emits `HIOS_CPU_NX_READY` only after the readback check.

The workflow successfully applied the patch to the exact pinned kernel checkout, built all ELF artifacts, validated the root-task non-executable stack and child ELF segment metadata, and passed disposable QEMU regression. QEMU serial output includes `HIOS_CPU_NX_READY`, retype positive/negative markers, and `HIOS_BOOTSTRAP_READY prototype=2 authority=child-cspace-send-only services=0`. Evidence artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51182150233/artifacts/17600072491).

**What this does not yet prove:** no user PTE has XD enforced by the kernel; no frame-cap Execute authority exists; child and root still share VSpace; child payload is not loaded/executed; no service is started. The patch enables hardware NXE and proves its readback only. The next kernel milestone is a reviewed X64-only Execute capability design propagated through frame-cap derivation and Page Map, followed by PTE XD enforcement and formal/build matrix checks.


### NX fail-closed negative QEMU test — run #111 passed

The hosted workflow now performs two boots:
1. Normal Nehalem CPU: kernel emits `HIOS_CPU_NX_READY`, passes Prototype 2 retype/child-Cspace regression and reaches `HIOS_BOOTSTRAP_READY`.
2. NX-disabled Nehalem CPU (`--extra-cpu-opts="-nx"`): kernel emits `HIOS_CPU_NX_REQUIRED`, enters the intentional halt loop (timeout exit 124), and never emits `HIOS_CPU_NX_READY` or `HIOS_BOOTSTRAP_READY`.

[QEMU run #111](https://github.com/alexalxandrov/HIOS/actions/runs/51184359780) passed end-to-end, including both boots and artifact upload. Evidence: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51184359780/artifacts/17601085717). Host tests [run #74](https://github.com/alexalxandrov/HIOS/actions/runs/51184359765) passed; refinement workflow lint [run #80](https://github.com/alexalxandrov/HIOS/actions/runs/51184359897) passed, while proof execution remains skipped on PRs.

This validates CPU feature detection and fail-closed NXE boot behavior only. It does not yet validate XD on user PTEs, Execute capability attenuation, alias exclusion, isolated VSpaces or a running child service.


### X64 Execute-capability / XD mapping patch added — validation pending

Added `patches/sel4-17.0.0/0002-x86-64-frame-execute-right.patch` and wired it into the hosted kernel overlay after the already-validated NX/NXE patch. The patch attempts the first end-to-end implementation of the selected X64-only rights strategy:
- adds `capFExecute` to the X64 frame-cap padding without changing the IA32 frame-cap layout;
- keeps the generic four-field `seL4_CapRights_t` constructor intact and adds X64-only `seL4_X86_CapRights_setExecute/getExecute` helpers using the next rights-word bit;
- preserves that fifth bit in X64 kernel `wordFromRights()`;
- attenuates `capFExecute` through X64 CNode Copy/Mint rights masking;
- computes effective Execute in Page Map, rejects per-mapping Write+Execute, and passes Execute to the 4 KiB PTE constructor so XD is set when Execute is absent;
- forces 2 MiB and 1 GiB user mappings NX for this first implementation and rejects Execute requests for those sizes;
- initializes device frame caps as non-executable and carries the boot helper's existing executable flag into boot-created frame caps.

This is an implementation attempt, **not yet a validated kernel change**. The hosted [QEMU run #115](https://github.com/alexalxandrov/HIOS/actions/runs/51185052122) is queued/running the patch-application, generated-header, compile and regression checks. Formal l4v model/proof updates are not included in this patch; no proof claim is made. Physical-frame alias exclusion also remains unresolved, so this patch's W^X check is per mapping only and is not a global physical-frame W^X guarantee.


### Execute overlay switched to guarded source transformation

The first unified-diff version of the Execute patch did not apply cleanly in hosted run #115: the \`git apply --recount --check\` step reported context mismatches in the X86 rights and mapping files, so no kernel source was changed and all later build/QEMU steps were skipped. This was a patch-context failure, not a C compiler failure.

Replaced the brittle diff with \`tools/apply_sel4_x64_execute_patch.py\`. It performs exact-string, expected-count-checked edits against the pinned kernel tree, validates every source match before writing any file, and then the workflow archives the actual resulting \`git diff\` plus SHA-256 hashes of both kernel overlays. The Execute transformation is now under hosted validation in [QEMU run #120](https://github.com/alexalxandrov/HIOS/actions/runs/51185612024). No Execute/XD enforcement success is claimed until this run passes the patch transformer, generated-header build, kernel compile and QEMU regression.


### First X64 Execute-right / XD kernel patch compiled and booted — run #122 passed

The exact-match transformer was corrected to use \`seL4_Word\` in the libsel4 helpers (the freestanding kernel include context does not expose \`seL4_Bool\`). Hosted [run #122](https://github.com/alexalxandrov/HIOS/actions/runs/51186005426) passed end-to-end:
- transformer applied the X64 Execute changes to 9 pinned seL4 source files;
- generated frame-cap headers and all kernel/root-task targets compiled;
- root/child ELF and BootInfo evidence checks passed;
- normal QEMU boot emitted \`HIOS_CPU_NX_READY\` and completed Prototype 2;
- NX-disabled QEMU boot emitted \`HIOS_CPU_NX_REQUIRED\` and halted before bootstrap;
- evidence artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51186005426/artifacts/17600707674).

The archived \`hios-kernel-patch.diff\` confirms the implemented code path:
- X64 frame-cap layout gains \`capFExecute\`; newly retyped non-device RAM frame caps carry maximum Execute authority and device frame caps do not.
- X64-only libsel4 \`seL4_X86_CapRights_setExecute/getExecute\` helpers use the next rights-word bit without changing the generic four-field \`seL4_CapRights_new\` constructor.
- X64 \`wordFromRights()\` preserves the additional bit; \`Arch_maskCapRights()\` attenuates frame-cap Execute authority during CNode Copy/Mint.
- X86 Page Map intersects the Execute request with frame-cap authority, rejects a single mapping with Write+Execute, and passes effective Execute to the 4 KiB PTE constructor.
- 2 MiB and 1 GiB user mappings are forced NX and executable requests for those sizes are rejected.
- boot-created frame caps now carry the existing executable flag; boot PTE XD follows that cap flag.

**Scope limitation:** the QEMU program still does not create a user Page Map with the new Execute bit, so runtime XD behavior and W+X rejection have not yet been exercised. The child payload is still not mapped or executed; parent/child still share the initial VSpace; no isolated service exists. Per-mapping W^X is not physical-frame alias exclusion. The initial task image still uses the pinned contiguous RWX boot mapping path. The modified kernel is an unverified HIOS fork until the corresponding l4v model and X64 refinement obligations are updated and proved.


### Runtime X64 Execute-capability and hardware XD test — run #135 passed

[Hosted QEMU run #135](https://github.com/alexalxandrov/HIOS/actions/runs/51188372072) passed end-to-end, including the new runtime Execute test and the NX-disabled fail-closed boot. Evidence artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51188372072/artifacts/17600864252).

The root task now performs the following test against a real retyped 4 KiB frame:
1. Maps the frame RW/NX at \`0x580000\`, writes \`UD2\`, and unmaps it.
2. Maps the same frame RX using \`seL4_X86_CapRights_setExecute(seL4_CanRead, 1)\`; this succeeds and is unmapped.
3. Requests RWX on one mapping; the kernel rejects it with \`seL4_IllegalOperation\` (numeric 3).
4. Mints a derived frame cap with \`seL4_CanRead\` only, removing Execute authority.
5. Requests RX using that derived cap; Page Map succeeds but effective Execute is false, so the PTE is NX.
6. Runs the child TCB at \`0x580000\`. Instruction fetch faults and the parent receives \`seL4_Fault_VMFault\`: \`label=5 ip=0x580000 addr=0x580000 prefetch=1\`.
7. Deletes both frame caps, unmaps the frame and revokes the source untyped; the child fault endpoint is cleaned up.

The first attempt correctly produced a code-page VM fault but could not deliver it because the child's fault endpoint lacked GrantReply. The test now keeps the normal endpoint send-only in child CSpace slot 1 and mints a dedicated fault endpoint with \`seL4_CapRights_new(1,0,0,1)\` in slot 2. Fault delivery and cleanup now pass.

Final serial markers:
- \`HIOS_EXEC_NEGATIVE case=write_execute expected=3 actual=3\`
- \`HIOS_EXEC_FAULT label=5 badge=0 ip=0x580000 addr=0x580000 prefetch=1\`
- \`HIOS_EXEC_PROTECTION_READY wx_rejected=1 execute_cap_attenuated=1 nx_instruction_fault=1\`
- \`HIOS_BOOTSTRAP_READY prototype=2 authority=child-cspace-send-only-fault-reply services=0\`

Host tests [run #90](https://github.com/alexalxandrov/HIOS/actions/runs/51188372034) passed. Refinement workflow lint [run #96](https://github.com/alexalxandrov/HIOS/actions/runs/51188372199) passed; formal proof execution was skipped by PR policy.

**Remaining limitations:** this is a shared-VSpace test, not separate address-space isolation; no child service is running. The runtime test demonstrates per-mapping W^X, CNode Mint Execute attenuation and hardware XD on X64 4 KiB mappings. It does not prevent writable/executable aliases of one physical frame. 2 MiB/1 GiB user mappings are NX-only in this implementation. The initial task's contiguous boot mapping remains RWX. The modified kernel has not been re-proved in l4v; upstream assurance claims do not transfer.


### Child ELF embedded in root task and parsed at boot — run #146 passed

The build now generates \`hios_child_payload_blob.S\` using \`bootstrap/embed_binary_asm.py\`, embedding the independently linked child ELF as read-only data in the root task. The helper lives under \`bootstrap/\` because the hosted workflow stages that directory as the root-task project; an initial attempt referenced \`../tools\` and failed because that path is not present in the staged workspace. The corrected staged helper is validated.

At startup, the root task parses the embedded ELF64 header and program headers fail-closed. It requires ET_EXEC / x86-64 / little-endian, three one-page PT_LOAD segments within the child address window, exact RX/R/RW permissions, an entry point in RX text, no W+X segment, no PT_TLS/PT_DYNAMIC/PT_INTERP, and a non-executable GNU_STACK. It emits:
\`HIOS_CHILD_ELF_EMBEDDED size=18880 entry=0x600000 load_segments=3\`.

[Hosted QEMU run #146](https://github.com/alexalxandrov/HIOS/actions/runs/51190278867) passed with this marker, the runtime Execute/XD protection test, and the NX-disabled fail-closed boot. Evidence artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51190278867/artifacts/17602941873). Host tests [run #96](https://github.com/alexalxandrov/HIOS/actions/runs/51190278832) passed; refinement workflow lint [run #102](https://github.com/alexalxandrov/HIOS/actions/runs/51190278895) passed with proof execution skipped.

**Remaining:** the embedded child ELF is parsed but not yet copied into frames, mapped into a separate PML4/ASID, or executed. The current child TCB still runs the bootstrap C function in the shared initial VSpace.


### Separate child PML4/ASID, embedded ELF execution and parent-memory isolation — run #157 passed

[Hosted QEMU run #157](https://github.com/alexalxandrov/HIOS/actions/runs/51192062515) passed end-to-end. Evidence artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51192062515/artifacts/17604736076). Host tests [run #102](https://github.com/alexalxandrov/HIOS/actions/runs/51192062502) passed. Refinement workflow lint [run #108](https://github.com/alexalxandrov/HIOS/actions/runs/51192062490) passed; formal proof execution was skipped by PR policy.

The root task now:
1. Allocates a distinct X64 PML4, PDPT, PageDirectory and PageTable from a 64 KiB-or-larger RAM untyped.
2. Assigns the PML4 a fresh ASID from \`seL4_CapInitThreadASIDPool\`.
3. Maps the PDPT, PD and private PT into the child PML4; maps a separate PT into the initial parent VSpace for the explicit shared page.
4. Loads the embedded child ELF's three one-page PT_LOAD segments into distinct frames at \`0x600000\` (RX), \`0x601000\` (R/NX), and \`0x602000\` (RW/NX). The child stack is at \`0x7f0000\`, IPC buffer at \`0x7e0000\`, and explicit shared page at \`0x720000\`.
5. Maps only the child-owned segments, stack, IPC buffer and shared page into the child VSpace. The shared frame is represented by two frame capabilities: parent mapping and a CNode-Copied child capability attenuated to Read/Write (no Execute).
6. Reconfigures the child TCB to use the new PML4/ASID and executes the embedded ELF at \`0x600000\`.
7. Receives child IPC and verifies the private data + rodata calculation through the shared page:
   \`label=0x48494f53 length=1 mr0=0xdbd3ddf1d3f5c423 shared=0xdbd3ddf1d3f5c423\`.
8. The child writes a marker to the shared page and attempts to read the parent's code at \`0x400000\`. The parent receives the expected data-access VMFault:
   \`label=5 ip=0x6000b1 addr=0x400000 prefetch=0 shared_marker=0x504152454e545f52\`.
9. The child is suspended and deleted. All child frames are unmapped, page tables are unmapped in reverse order, all caps are deleted, the PML4 finalisation releases its ASID, and the source untyped is revoked. The workflow requires the cleanup marker.

Final markers:
- \`HIOS_CHILD_VSPACE_READY separate_pml4=1 asid_assigned=1 private_segments=3 shared_frames=1 parent_memory_fault=1\`
- \`HIOS_CHILD_VSPACE_CLEANUP revoke_frames=0 unmap_page_tables=0 release_asid=1\`
- \`HIOS_BOOTSTRAP_READY prototype=3 authority=child-cspace-send-only-fault-reply vspace=separate-asid memory_isolation=1 services=0\`

This is the first end-to-end child ELF execution in a separate address space with an explicit shared-memory channel and a negative test proving the child cannot read the parent's user mapping.

**Remaining:** this is one disposable child payload that deliberately faults after its IPC test, not a persistent OS service. Ten cold QEMU runs required by ADR-0007 have not yet been completed. The system still lacks a service manager, general IPC protocol, restart lifecycle, device manager, drivers and storage/network stack. The current alias policy is explicit for this shared frame but is not a global physical-frame alias tracker. The initial task boot mapping remains RWX, large user pages are NX-only, and the modified kernel has not been formally re-proved in l4v.


### ADR-0007 ten cold QEMU runs — all passed

[Hosted QEMU run #162](https://github.com/alexalxandrov/HIOS/actions/runs/51192865480) completed ten independent cold boots. Each iteration starts a fresh QEMU process with fresh guest RAM and independently checks the complete bootstrap, NXE, W^X, child ELF, separate PML4/ASID, explicit shared frame, parent-memory fault and cleanup markers. All ten passed:
- Runs 1–10 each emitted exactly one \`HIOS_BOOTSTRAP_READY prototype=3\` marker.
- Each run emitted \`HIOS_CHILD_VSPACE_READY\` and \`HIOS_CHILD_VSPACE_CLEANUP\`.
- Per-run serial, QEMU and debugcon logs are retained in \`hios-cold-logs/run-01..10-*\` in the [evidence artifact](https://github.com/alexalxandrov/HIOS/actions/runs/51192865480/artifacts/17602644387).
- The separate NX-disabled fail-closed boot also passed.

Host tests [run #105](https://github.com/alexalxandrov/HIOS/actions/runs/51192865304) passed. Refinement workflow lint [run #111](https://github.com/alexalxandrov/HIOS/actions/runs/51192865303) passed; formal proof execution remains skipped by PR policy.

This satisfies ADR-0007's ten-cold-QEMU-run acceptance criterion. The explicit guard-page fault test remains to be added; the current stack layout leaves the page immediately below the child stack unmapped, but it is not yet exercised by a negative runtime test.


### Child stack guard-page fault — run #172 passed

The child prototype now deliberately probes the unmapped page immediately below its one-page stack after the parent-memory isolation fault. The guard probe is entered at the dedicated child payload section offset and writes to the guard page while the child remains in its separate PML4/ASID.

[Hosted QEMU run #172](https://github.com/alexalxandrov/HIOS/actions/runs/51194962055) passed. The serial log records:
`HIOS_CHILD_GUARD_FAULT label=5 ip=0x600818 addr=0x7ef000 prefetch=0`.

The same guard-fault marker also appears in every one of the ten cold-boot serial logs retained by the run #172 artifact; all ten boots passed the complete child runtime, W^X, parent-memory isolation, guard-page and cleanup checks. Artifact: [hios-bootstrap-qemu-evidence.zip](https://github.com/alexalxandrov/HIOS/actions/runs/51194962055/artifacts/17606450762).

Host tests [run #110](https://github.com/alexalxandrov/HIOS/actions/runs/51194961990) passed. Hosted refinement workflow lint [run #116](https://github.com/alexalxandrov/HIOS/actions/runs/51194961989) passed; the formal proof checkpoint remains skipped on PRs by policy.

This closes ADR-0007's explicit guard-page negative test. It does not make this disposable child a persistent service. ADR-0002's two-service protocol, transferred-capability revocation, stale-generation rejection, bounded shared-memory ownership and restart tests remain outstanding.


### UEFI GOP framebuffer metadata handoff — OVMF passed

The x86 Multiboot2 kernel header now requests one mandatory framebuffer mode (type 5, flags 0, size 20; zero width/height/depth lets GRUB choose). GRUB2 UEFI is built with `efi_gop` and `video_fb`; the kernel reports the incoming framebuffer tag, seL4 copies the 22-byte framebuffer record into BootInfo extra chunk ID 4, and the HIOS root task walks and validates the extra-chunk sequence.

- Bootstrap build/QEMU [run #51350298505](https://github.com/alexalxandrov/HIOS/actions/runs/51350298505) passed at `c0b18d07c5d172cec0f0d75e974f76082614b7fb`.
- UEFI/OVMF [run #51350785047](https://github.com/alexalxandrov/HIOS/actions/runs/51350785047) passed at `e5481a630e0e1f0b2995e1eac1c1ea2a797ffa33`.
- OVMF reported framebuffer physical address `0x80000000`, `1280x800`, `32 bpp`, type `1`, pitch `5120`, size `4096000` bytes.
- HIOS emitted `HIOS_FRAMEBUFFER_INFO_READY` and CI emitted `HIOS_UEFI_FRAMEBUFFER_HANDOFF_READY`.
- Kernel/module placement remained non-overlapping: kernel `[0x100000, 0xa13000)`, module `[0x1992000, 0x23a5000)`.

At the time of this initial handoff run, the result was metadata-only. The later OVMF run #51356117694 extended it to bounded RW/NX/UC mapping and a first banner write; see the following entry. No physical hardware, internal disk, EFI variables, firmware or Secure Boot state was touched. See [HIOS-FRAMEBUFFER-HANDOFF.md](research/HIOS-FRAMEBUFFER-HANDOFF.md) for the exact ABI and current limitations.


### First UEFI GOP framebuffer mapping and HIOS banner — OVMF passed

The initial task now uses the validated device-Untyped capability only after the UEFI framebuffer record and physical coverage are checked. It retypes eight 4-KiB device frames, maps them into the initial task's VSpace as RW/NX with the x86 UC memory attribute, and writes a 5×7-pixel `HIOS_PC_BOOTED` banner. The mapping is bounded to the banner region (32 KiB) and no framebuffer/device capability is copied into a service CSpace.

Evidence:
- [UEFI/OVMF run #51356117694](https://github.com/alexalxandrov/HIOS/actions/runs/51356117694) passed.
- Bootstrap artifact source: [run #51354268974](https://github.com/alexalxandrov/HIOS/actions/runs/51354268974), commit `50ac5f63a54f2ede6d9ebf7ea1f4ec4e9895ca3d`.
- seL4 reported framebuffer `0x80000000`, `1280x800`, `32 bpp`, pitch `5120`.
- Device-Untyped coverage: slot `366`, physical range `[0x80000000, 0xc0000000)`, size bits `30`.
- HIOS mapped `8` pages at virtual `0x580000`, with `RW`, `NX`, `UC`, and `device_caps_delegated=0`.
- Serial emitted `HIOS_PC_BOOTED display=gop` after the framebuffer stores.

This proves one successful OVMF banner-write path only. It does not prove the physical laptop display, a screenshot of the rendered output, ten cold OVMF repeats, a persistent supervisor, signed boot, or hardware qualification. The current source adds pixel-by-pixel framebuffer readback; CI evidence for that additional check is pending. No physical hardware, internal disk, EFI variables, firmware or Secure Boot state was modified.


### GOP banner pixel readback — OVMF passed

The root task now verifies the framebuffer contents after writing the banner. The UEFI/OVMF run [#51358132361](https://github.com/alexalxandrov/HIOS/actions/runs/51358132361) passed on bootstrap artifact commit `b7f895cb0d4ec88b505626beddf47e35e6f9b472`:
- `HIOS_FRAMEBUFFER_PIXELS_READY width=84 height=7 white_pixels=200 checksum=0xa274bbad52080b27`;
- `HIOS_PC_BOOTED ... readback=verified`;
- workflow independently parsed and validated the readback record.

The UEFI workflow has now been extended to require ten independent cold OVMF starts, with fresh OVMF variable stores and per-run GOP write/readback evidence. That ten-run result is pending. The earlier single-run proof remains valid; it is not being presented as ten-run qualification.


### Ten cold UEFI/OVMF boots — GOP write/readback passed 10/10

[UEFI workflow run #51360920186](https://github.com/alexalxandrov/HIOS/actions/runs/51360920186) passed all ten independent cold boots. Each run copied a fresh OVMF variable store, started a new QEMU process with fresh guest RAM, reached `HIOS_PC_BOOTED`, and independently verified the 84×7 banner pixels (200 white pixels; checksum `0xa274bbad52080b27`). The workflow commit was `65357ac808f8cea0b7f72cf783cf0f77787a1d17`.

This closes the ten-cold-OVMF display-mapping gate for the emulator. It does not qualify Target 001 firmware or its physical display, and it does not complete the persistent-supervisor, signed-loader, recovery or physical-media gates.

## 2026-12-23 — GOP mapping boundary and exact-SHA artifact correction

- UEFI/OVMF run [51415130131](https://github.com/alexalxandrov/HIOS/actions/runs/51415130131) logged `seL4_FailedLookup` at `0x600000` after 96 mapped pages. The run used an older bootstrap/QEMU artifact whose own `head_sha` was `7cedc0e45d34ca1284abfbbbaadf731eadbdd31d`; the PR metadata had since refreshed to a newer head, so the run did not test the intended source revision.
- The current GOP debug-buffer base is `0x00500000`; the full banner gap plus 80×16 panel extent is bounded below the existing `0x00600000` 2-MiB boundary. The bootstrap computes the actual mapped end and fails closed if the range would cross the active root PageTable window. It does not claim to provision a second PageTable.
- The UEFI artifact resolver now requires the selected successful bootstrap/QEMU workflow run's own `head_sha` to equal the expected source commit. PR metadata's mutable `pull_requests[].head.sha` field is not accepted as artifact identity.
- Generic `HIOS_FRAMEBUFFER_PAGE_TABLE_PLAN` and `HIOS_FRAMEBUFFER_PAGE_TABLE_READY` markers describe the active existing page-table window; READY is emitted only after the full framebuffer `Page_Map` loop succeeds.
- UEFI CI also requires the 80×16 debug-panel readback, final banner readback and `HIOS_DIAG_STAGE final_idle_loop`. Exact-head CI is pending; physical Target 001 remains UNQUALIFIED.

## 2026-12-23 — cumulative boot diagnostics integrated into main

- PR [#32](https://github.com/alexalxandrov/HIOS/pull/32) was merged by explicit owner authorization. Merge commit: `be82765837b208a8773427f4dc36745b953e13ea`. The PR integrated the cumulative implementation branch (300 commits), preserving the feature branch for audit.
- Exact PR-head validation at `319dcee3d4137dc018b25c8d26c06e68acbc625e`:
  - Native/QEMU bootstrap: push and PR workflows **PASS**.
  - Host-side Python tests: **PASS**.
  - Hosted seL4 refinement stages: **PASS**.
  - UEFI/OVMF: push and PR workflows **PASS**, **10/10** independent cold boots each.
  - Each OVMF run verifies the 80×16 GOP debug panel readback, 84×7 final banner readback, child VSpace isolation/cleanup, persistent supervisor loop, service restart/recovery, and final idle-loop marker.
- The final GRUB UEFI workflow polling change waits for both `HIOS_PC_BOOTED display=gop` and `HIOS_DIAG_STAGE final_idle_loop` before terminating each QEMU process; this prevents a serial-output timing race from truncating the final diagnostic marker.
- The UEFI/OVMF workflow's push trigger now also includes `main`, so the integrated source can receive its own post-merge image/build verification. The post-merge workflows are tracked separately and must match the current main SHA.
- Physical HIOS boot on Target 001 remains **UNQUALIFIED**. No new USB image has been written to physical media, and no AMT/BIOS/UEFI/Secure Boot setting was changed.


## 2026-12-24 — Guardian runtime and resource-accounting integration (PR #39 draft)

The separate branch feature/guardian-resource-accounting-prototype now links Resource Accounting and Guardian policy code into the freestanding Bootstrap target.

The implementation path on this branch:
- reserves TCB, CNode-capacity, frame and owned-Untyped-pool usage before the corresponding service retypes;
- rolls back a failed retype reservation only if the destination remains NULL; if post-retype state is uncertain, it retains the reservation and fails closed;
- releases counters only after successful source Untyped revoke and verifies each service ledger returns to zero;
- launches the resident endpoint-only Supervisor before the service cycles;
- mirrors real service state changes into protocol-v4 IPC/event queue;
- routes the controlled client VMFault through exact-sequence PEEK, service/generation validation, Guardian policy, then exact-head ACK;
- only after authorization does Bootstrap suspend, clean, revoke and create the next service generation.

PR #39 remains a draft and has not been merged. Exact-head validation passed on **2026-12-24** for branch commit `09b6a185362daaf0010ea0a1467fec3cc4e86270`:
- Host-side Python and C tests: **PASS** ([run](https://github.com/alexalxandrov/HIOS/actions/runs/51554213574)).
- Native x86_64 Bootstrap/QEMU: **PASS**, including ten independent cold starts and the live controlled VMFault → Guardian PEEK/policy/ACK → revoke/restart path ([run](https://github.com/alexalxandrov/HIOS/actions/runs/51554213567); [evidence artifact](https://github.com/alexalxandrov/HIOS/actions/runs/51554213567/artifacts/17754258434)).
- GRUB2/UEFI/OVMF: **PASS**, including ten independent cold boots, exact-SHA artifact resolution, GOP write/readback and the negotiated 1920×1080 / 1280×800 fallback validator ([run](https://github.com/alexalxandrov/HIOS/actions/runs/51554213584); [evidence artifact](https://github.com/alexalxandrov/HIOS/actions/runs/51554213584/artifacts/17755270932)).
- Hosted workflow lint: **PASS**. The separate one-session formal-proof checkpoint was **SKIPPED** by the public hosted runner; no new proof result is claimed ([run](https://github.com/alexalxandrov/HIOS/actions/runs/51554213629)).

The validated emulator results do not qualify physical hardware. ADR-0002 remains PROPOSED pending project-owner review. General timeout/cancellation semantics, malformed transport fuzzing, target performance measurements and final public ABI selection remain open. Physical Target 001 USB boot, UART capture, GOP display/readback and repeatability remain NOT RUN / UNQUALIFIED until performed on the device with a recorded exact image SHA-256 and hardware evidence. `main` remains unchanged at `ef25f6159625eb801edff2eb568d8bbc4401c5bc`.


## 2026-12-24 — audit session current snapshot

This entry supersedes earlier statements in this chronology that identify `main` as `ef25f6159625eb801edff2eb568d8bbc4401c5bc`. The current repository snapshot at the start of this audit session is:

- `main`: `7d6edf11b903fc5a682065bba693afb9c9e9397c`.
- Current tracked tree: 129 file blobs (148 tree entries including directories); the older audit inventory at baseline `8629ecf` is historical and is not a current file/hash inventory.
- Current-main native bootstrap/QEMU workflow: PASS ([run #51620997741](https://github.com/alexalxandrov/HIOS/actions/runs/51620997741)).
- Current-main host-side tests: PASS ([run #51620997762](https://github.com/alexalxandrov/HIOS/actions/runs/51620997762)).
- Current-main UEFI/GRUB2/OVMF workflow: PASS ([run #51620997900](https://github.com/alexalxandrov/HIOS/actions/runs/51620997900)).
- Physical Target 001 remains UNQUALIFIED. No Secure Boot, measured boot, physical IOMMU/DMA, SMP, production driver, storage/network, or whole-system proof qualification is inferred from these hosted tests.

### Service VSpace rollback — PR #47, not merged

PR [#47](https://github.com/alexalxandrov/HIOS/pull/47) integrates the fixed-capacity rollback journal into server/client service VSpace setup and teardown. Exact PR head after the compile fix: `8d7f23319e85b021b3b308b7d10996672c924e83`.

- Host-side Python/C tests: PASS ([run #51622388087](https://github.com/alexalxandrov/HIOS/actions/runs/51622388087)).
- Native x86_64/QEMU: PASS ([run #51622388065](https://github.com/alexalxandrov/HIOS/actions/runs/51622388065)).
- UEFI/GRUB2/OVMF: PASS ([run #51622388096](https://github.com/alexalxandrov/HIOS/actions/runs/51622388096)); the run completed ten independent cold OVMF boots and verified GOP banner write/readback on each.
- The first QEMU attempt failed at CMake compilation because `service_copy_cap()` had an unused `name` parameter under `-Werror`. The follow-up commit uses the parameter in the diagnostic and the corrected exact-head QEMU job passed.
- The host test models the dependency graph; it does not inject faults into actual seL4 syscalls. Supervisor startup/handshake containment and failures before service transaction initialization remain outside this journal. This PR is not a security sign-off and has not been merged.

### UEFI provenance symlink hardening — PR #48, draft

Draft PR [#48](https://github.com/alexalxandrov/HIOS/pull/48) addresses symlink handling in `tools/hios_build_manifest.py`:
- The manifest writer now writes temporary files and atomically replaces the output paths, rather than following pre-existing output symlinks.
- `SHA256SUMS` and `bootstrap-run-identity.json` symlink inputs are rejected.
- Regression tests cover output symlinks targeting `kernel.elf` and `grub.cfg`, plus symlinked provenance inputs.
- The bootstrap/QEMU workflow path filter now includes `tools/hios_build_manifest.py`, because the UEFI workflow requires a successful bootstrap artifact for the exact same commit.
- Exact-head host-side Python/C tests: PASS (106 Python tests, including all three symlink regression tests; [run #51623283342](https://github.com/alexalxandrov/HIOS/actions/runs/51623283342)).
- Exact-head native bootstrap/QEMU: PASS ([run #51623283331](https://github.com/alexalxandrov/HIOS/actions/runs/51623283331)).
- Exact-head UEFI/GRUB2/OVMF: PASS, including exact-SHA artifact resolution and ten independent cold OVMF GOP write/readback runs ([run #51623283355](https://github.com/alexalxandrov/HIOS/actions/runs/51623283355)).
- The PR remains draft and unmerged; the finding remains OPEN on main until reviewed and merged.

### Audit scope and current blockers

The audit remains OPEN. No file has final security sign-off. The requirements coverage matrix is in [REQUIREMENTS-COVERAGE.md](REQUIREMENTS-COVERAGE.md). Outstanding items include:
- full current-HEAD line-by-line inventory and review;
- service syscall-level fault injection and supervisor post-resume containment;
- maximum-practical-debug build profile and per-component exceptions;
- install-time source compilation, package manager and isolated build architecture;
- immutable GitHub Action pins and branch protection / required checks;
- Secure Boot, signed updates, physical recovery and Target 001 qualification;
- IOMMU/DMA, SMP, device drivers, storage/network and desktop implementation.

No PR was merged, no release was created, and no physical device, disk, firmware, EFI variable, Secure Boot key or host configuration was changed during this audit session.


### GitHub Actions immutable pinning — PR #50

Draft PR [#50](https://github.com/alexalxandrov/HIOS/pull/50) replaces all external major-tag action references with immutable full commit SHAs. The six upstream action commits were resolved from their major tags and GitHub reports valid signatures. Exact-head host tests, QEMU, UEFI/OVMF (ten independent cold boots), and the applicable workflow lint/actionlint jobs passed. The actual l4v proof execution jobs were skipped by their explicit PR policy. PR #50 remains draft and unmerged; main branch protection and required-check enforcement remain an owner decision.


### Untyped inventory bounds hardening — PR #51

Draft PR [#51](https://github.com/alexalxandrov/HIOS/pull/51) validates manually constructed `BootInfo` objects before mapping untyped descriptors to CNode slots. It rejects invalid root CNode size bits, untyped regions extending beyond CNode capacity, and non-empty regions overlapping fixed initial capability slots. Exact-head host Python tests, C tests and rollback ASan/UBSan passed. The helper remains metadata-only; the PR is draft and unmerged.


### Owner-approved multi-page child RX and debug profile — PR #52

Draft PR [#52](https://github.com/alexalxandrov/HIOS/pull/52) implements the approved expansion of the child payload RX mapping from one 4-KiB page to a maximum of eight pages.

- Child target build profile: `-Og -g3`; `NDEBUG` removed; frame pointers retained; sibling-call optimization disabled.
- Exact linked child ELF: RX `PT_LOAD` size `0x1b3e` (two 4-KiB pages), followed by single-page R/NX and RW/NX segments. `.debug_info` and `.debug_frame` are present and required by CI.
- Both host Python and in-bootstrap C ELF validators accept 1–8 RX pages, reject 9 pages, reject RO/RW multi-page segments, and reject page-level overlap.
- Root child VSpace and server/client/supervisor service VSpaces allocate distinct RX frames per page, retain RX-not-W rights, and clean up each mapped frame. Resource quotas are derived from the actual RX page count.
- The server-private page moved to `0x00610000`, outside the bounded child ELF image window.
- Fault-IP validation now checks membership in the actual RX `PT_LOAD` segment instead of assuming code fits in the first 4-KiB page.

Exact PR head: `b30d46fe5b1fe82a2443e98f712de3c36a2d14cf`.

Validation on that exact head:
- Host-side Python tests: PASS — 106 tests.
- C ELF validator: PASS — 18 checks.
- Child ELF validation and debug-section CI assertions: PASS.
- Native x86_64 QEMU: PASS — ten independent cold boots, including child isolation, service private-fault handling, Guardian/resource accounting, W^X and cleanup.
- UEFI/GRUB2/OVMF: PASS — ten independent cold boots; all 588 GOP banner pixels were read back successfully ([run #51628524907](https://github.com/alexalxandrov/HIOS/actions/runs/51628524907)).
- Exact-source build provenance manifest: PASS; manifest binds bootstrap commit `b30d46fe5b1fe82a2443e98f712de3c36a2d14cf` to the generated UEFI image.

Stack protection and runtime unwind tables remain explicit freestanding exceptions: HIOS does not yet have a trusted canary seed or a runtime unwinder. The debug ELF retains `.debug_frame` for debugger backtraces. PR #52 remains draft and unmerged; the security audit remains OPEN.


## 2026-12-25 — Tahoe 26 desktop reference and isolated display contract (PR #89)

PR [#89](https://github.com/alexalxandrov/HIOS/pull/89) records the macOS Tahoe 26 visual/interaction reference in [MACOS-TAHOE-26-DESKTOP-REFERENCE.md](research/MACOS-TAHOE-26-DESKTOP-REFERENCE.md) and accepts [ADR-0010](adr/0010-isolated-gop-display-service.md) for a dedicated display service with a narrowly bounded GOP framebuffer mapping.

- The reference distinguishes Tahoe's transparent menu bar, floating Dock and selected Liquid Glass surfaces from the generally more restrained treatment of menus and ordinary app chrome. It defines a golden-image workflow and a component-by-component fidelity matrix.
- A pure C display contract now validates dimensions, pixel layout, stride, exact framebuffer byte length, page-rounded mapping span, physical-range overflow and damage rectangles. It does not map or write physical memory.
- The exact PR-head graphics workflow passed on `23e829094a9aa218822e605c411ef16aaa7d1210`: six CMake/CTest targets passed, including the new display-contract target; the full graphics ASan/UBSan suite passed. Exact-head Python host tests also passed. No physical scanout claim is made here.
- The display service TCB, separate CSpace/VSpace, cache-attribute proof, actual GOP capability delegation and root-writer handoff are not implemented yet.
- No disk, EFI variable, partition or bootloader operation was performed.


## 2026-12-26 — W^X / GOP integration note

- Integrated the X64 executable-frame sealing path: unmapped RAM frames are sealed RO/X; duplicate-capability rejection, sealed alias write denial, NX instruction-fetch faults, child/service RX sealing, and GOP device Execute denial are covered by the branch's test markers.
- The initial root-task image remains an explicit RWX bootstrap exception. This is not a whole-system W^X proof. X86-32 compatibility, formal proof coverage, and physical PTE XD/PAT readback remain qualification gates.
- GOP scanout remains owned by Bootstrap. This integration does not transfer framebuffer authority to Display Service or claim physical hardware qualification.


## 2026-12-28 — FS-05 bounded writable ext4 profile complete

- Completed the bounded HIOS-owned ext4/JBD2 disposable-image implementation on exact branch commit 5dd8b408e42b4dabab7aebebaff587cdb801cdc7; evidence and strict profile limits: [HIOS bounded writable ext4 profile](research/HIOS-EXT4-WRITABLE-PROFILE-20261228.md).
- Storage Host Core [#52369978137](https://github.com/alexalxandrov/HIOS/actions/runs/52369978137): **PASS** on this exact head. ASan/UBSan passed; CMake/CTest **17/17 PASS**.
- The new transaction tests passed all **19 write boundaries** and **7 FLUSH boundaries**. Pre-commit states roll back to the previous durable image; committed states recover through the VFS-private recovery capture/replay path.
- Independent e2fsprogs e2fsck 1.47.2 -fn passed on clean, created-file, unlinked-file and three-group read-only disposable images, with no repair.
- Scope is deliberately limited: 1KiB blocks, internal 1,024-block JBD2 v2 journal, 32-bit addressing; writable mutations are single-group, root-level regular-file create/unlink, one extent, maximum one block payload. Formatter supports up to 64 groups; larger images are read-only only. Public VFS RPC remains read-only.
- FS-06 must add capability/session-safe writable VFS RPC before applications can use these mutators. No physical disk, NVMe, EFI/firmware, DMA/MMIO/IRQ, owner machine, or production storage qualification was touched or inferred.


## 2026-12-28 — correction to FS-05 completion status

The earlier entry titled "FS-05 bounded writable ext4 profile complete" overstated the phase status. It is superseded by this correction.

- The bounded host-side ext4/JBD2 writer prototype is real and tested: latest exact-head Storage Host Core [#52371178250](https://github.com/alexalxandrov/HIOS/actions/runs/52371178250) passed ASan/UBSan, CMake/CTest 17/17, 7 FLUSH fault points, 19 write fault points, and e2fsck 1.47.2 on four disposable images.
- This does **not** close overall FS-05. Writable geometry is one block group / 8MiB; operations are root-level single-extent regular-file create/unlink with at most 1KiB data. Multi-group writable allocation and a practical primary-volume mutation profile are absent.
- The runtime VFS recovery frame is only lifecycle-probed and reused as mount workspace; runtime does not retain a sealed JBD2 snapshot or perform recovery-before-mount on the selected volume. Runtime Block Service rights are READ+INFO only.
- Overall FS-05 status is therefore **IN PROGRESS**. The bounded writer record is prototype evidence, not first-release primary-volume acceptance. FS-06 remains responsible for client-visible writable RPC/session rights after the backend and runtime recovery foundation are complete.


## 2026-12-30 — PR #127 exact-head validation and COW acceptance

Exact PR-head `0ad2e6022123b8a12837c28f4ce564ca7fb2117d` validation:
- Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387): PASS; COW matrix `writes=15 old=9 new=6 flushes=7 old=4 new=3`, ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke.
- Graphics Host Core [#52807935373](https://github.com/alexalxandrov/HIOS/actions/runs/52807935373): PASS.
- Input Host Core [#52807935553](https://github.com/alexalxandrov/HIOS/actions/runs/52807935553): PASS.
- Resource Accounting [#52807935493](https://github.com/alexalxandrov/HIOS/actions/runs/52807935493): PASS.
- Python [#52807935367](https://github.com/alexalxandrov/HIOS/actions/runs/52807935367): PASS (29/29).
- seL4 X64 hosted refinement [#52807935292](https://github.com/alexalxandrov/HIOS/actions/runs/52807935292): hosted checks PASS; the separate proof job was SKIPPED by its explicit runner policy.
- Native bootstrap/QEMU [#52807935393](https://github.com/alexalxandrov/HIOS/actions/runs/52807935393): PASS, including boot marker and bounded Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52807935775](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775): PASS, 10/10 independent cold boots; 588 GOP banner pixels read back per run; PS/2 keyboard/mouse event path and Files preview checked. Evidence artifact [#18265486720](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775/artifacts/18265486720).

This closes the bounded same-inode COW recovery test and the exact-source emulator/host CI gates for the PR. It does not close live per-app IPC, app process lifecycle, the graphical File Manager, multi-file package transactions, whole-system ext4 installation, the repository-wide security audit, or physical Target 001 qualification. The OVMF image is a disposable unsigned developer image; Secure Boot and physical hardware remain unqualified.


## 2026-12-30 — PR #128 manifest security remediation

PR [#128](https://github.com/alexalxandrov/HIOS/pull/128) merged as `c7b2a8e017188b5aed3e86e32954755ac067712b`. The build-manifest tool now opens evidence inputs with `O_NOFOLLOW|O_NONBLOCK`, verifies opened objects with `fstat`, pins output operations to a directory FD and rejects FIFO/non-regular/symlink-swapped evidence. Exact-head checks on `4bd4778`: Python [#52814888805](https://github.com/alexalxandrov/HIOS/actions/runs/52814888805) PASS (29/29); QEMU [#52814888825](https://github.com/alexalxandrov/HIOS/actions/runs/52814888825) PASS (17/17); UEFI/OVMF [#52814888816](https://github.com/alexalxandrov/HIOS/actions/runs/52814888816) PASS (10/10 cold boots, 588 GOP pixels each). Storage Host Core [#52813515687](https://github.com/alexalxandrov/HIOS/actions/runs/52813515687) PASS (25/25, ASan/UBSan and parser fuzz) on the same C sources.

This closes the identified manifest symlink TOCTOU/FIFO implementation finding. It does not make the manifest a digital signature, provide Secure Boot, or complete the global audit.


## 2027-01-02 — PM-5 D4 QEMU acceptance retry

The exact-head QEMU run for `b867f40` passed the ordinary disposable boot but stopped during the PM-4 timeout-order audit: the serial capture contains NUL bytes, and the workflow used text-only `grep -n`, which omitted line numbers. The workflow now forces text mode for line-order checks. It also waits for the final VFS live-restart marker and separately asserts fail-closed cleanup plus the replacement service's normal incarnation advance `2→3`. The VFS restart runtime path remains **unqualified** until this corrected QEMU run and dependent UEFI/OVMF run pass.


## 2027-01-02 — PM-5 D4 one-shot crash hook

QEMU has already demonstrated the first VFS fault, Guardian authorization, full old-service teardown, incarnation advance 1→2, replacement VFS construction, and two client JOINs with reused badges/page slots and rotated session tokens. The next issue was isolated to the test hook: it also faulted the replacement VFS on its ordinary STOP. The hook now targets only VFS generation 3; generation 4 executes normal STOP/unmount. The workflow requires exactly one VFS crash event and waits for the replacement service's normal teardown and incarnation advance 2→3. Runtime crash recovery remains unqualified until corrected exact-head QEMU and OVMF runs pass.
