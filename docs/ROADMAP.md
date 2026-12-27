## 2026-12-27 — FS-03 Block Service complete (100% engineering gate); FS-04 next

The exact executable checkpoint is `dd1d81a72d63f295eca6fcafe8b59f57c10a374c` on `feature/fs01-isolated-vfs-20261227`.

- FS-00 through FS-03 have passed their current host/emulator engineering gates.
- Storage Host Core [#52155907693](https://github.com/alexalxandrov/HIOS/actions/runs/52155907693): **PASS** — disposable file-backed provider, WRITE/FLUSH/reopen and injected failure cases, strict host checks, ASan/UBSan and CTest 8/8.
- Resource Accounting [#52155907701](https://github.com/alexalxandrov/HIOS/actions/runs/52155907701) and Python [#52155907750](https://github.com/alexalxandrov/HIOS/actions/runs/52155907750): **PASS**.
- QEMU [#52155907702](https://github.com/alexalxandrov/HIOS/actions/runs/52155907702): **PASS** — 10/10 cold boots, INFO + READ/WRITE/FLUSH/boundary RPC sequence and all six rollback/fault-injection scenarios.
- UEFI/GRUB2/OVMF [#52155907802](https://github.com/alexalxandrov/HIOS/actions/runs/52155907802): **PASS** — exact-source GPT/FAT32 removable image, provenance manifest, 10/10 cold boots and GOP 588-pixel readback.
- seL4 hosted refinement [#52155907734](https://github.com/alexalxandrov/HIOS/actions/runs/52155907734): workflow validation passed; X64 proof checkpoint skipped, so no formal-proof claim is made.

The isolated Block Service TCB has its own CSpace/VSpace, receive-only endpoint, badge-bound session policy, resource accounting and Supervisor lifecycle. The host file-backed provider uses a temporary file and fdatasync; QEMU uses a private one-block RAM-only image fixture. Neither path accesses physical storage.

**FS-03: COMPLETE (100% engineering prototype gate). FS-04: NOT STARTED.** The internal contract remains a draft, not a public ABI. The permanent writable filesystem format remains undecided and requires a proposed comparison/ADR plus explicit owner acceptance before implementation. Physical NVMe remains blocked by separate DMA/IOMMU and interrupt-remapping qualification.

**Overall filesystem roadmap: approximately 36%** (four completed phases out of eleven, equal-phase estimate).
---

## 2026-12-27 — FS-00 through FS-02 complete; FS-03 in progress

The storage/VFS baseline audit and dedicated Storage Host Core CI gate are merged in `617258e75e6025c930a5b00c8ef3f5842f495130`. Storage Host Core passed on push run [#52109452756](https://github.com/alexalxandrov/HIOS/actions/runs/52109452756) and PR run [#52109500775](https://github.com/alexalxandrov/HIOS/actions/runs/52109500775), covering block/GPT, ext2, VFS path/RPC, FAT32/FatFs, ASan/UBSan and CMake/CTest.

FS-03 is in progress: define and implement the isolated block-service contract, including image-backed READ/WRITE/FLUSH semantics, device/volume identity, bounds, authorization, ordering, fault injection and durability reporting. Physical controller access remains outside scope. The permanent writable filesystem format remains unselected and requires owner acceptance before implementation.

---

## 2026-12-27 — end-to-end filesystem roadmap prepared

Baseline inspected: `main` at `25dea2c9ae8b75365f239b14b3a5e258eda41456`.
The detailed staged plan, exit gates and autonomy protocol are in [HIOS filesystem — end-to-end development roadmap](research/HIOS-FILESYSTEM-END-TO-END-ROADMAP.md).

Current implementation already includes bounded block reads, GPT validation, read-only ext2 and FAT32 backends, common VFS mount routing, file and directory handles, and badge-bound read-only VFS RPC. The key missing boundaries are the dedicated VFS service TCB, an isolated block/storage service, a writable filesystem/backend, durable transaction/recovery behavior, and a selected permanent writable filesystem format.

Immediate order: refresh the storage-host baseline (FS-00), isolate VFS according to accepted ADR-0009 (FS-01), consolidate the VFS contract (FS-02), then build an image-backed block service with write/flush/fault semantics (FS-03). The permanent filesystem format requires a proposed comparison/ADR and explicit owner acceptance before implementation. Physical NVMe remains outside this autonomous software plan until the DMA/IOMMU and interrupt-remapping gates are accepted and qualified.

---

## Latest integration — 2026-12-25 (isolated VFS service v1 architecture and resource ledger)

Current main: `bd16f63c327502982f755168e1dce286fa6658a7`.

- PR [#87](https://github.com/alexalxandrov/HIOS/pull/87) merged the owner-approved ADR-0009 and implementation plan.
- PR [#88](https://github.com/alexalxandrov/HIOS/pull/88) added a fifth, independent resource-ledger identity for the future VFS service. Its exact-head host assertions (1,078), ASan/UBSan, Python, QEMU cold boot, timeout/rollback fault injection and UEFI/OVMF boot all passed.
- The ledger identity is preparatory only: no VFS quota is allocated and no third TCB is created yet. Current VFS receive/dispatch/reply remains in Bootstrap.
- Next implementation: a third dedicated VFS service TCB (not the generic ping server), separate CSpace/VSpace, private state, one unique badge and private 4 KiB shared page per client, supervised lifecycle/restart and a deterministic read-only fixture.
- No physical device, DMA, IRQ, MMIO or write authority is included.

## Previous integration — 2026-12-25 (full-height framebuffer console, VFS RPC and window scene)

Current main: `51d3f6ccd6c6a92295407aadc046cb8a34031a53`.

- PR [#86](https://github.com/alexalxandrov/HIOS/pull/86) merged display-height-derived GOP text-console geometry, bounded row scrolling and multi-PT mapping. Exact-head Python, QEMU and UEFI/OVMF workflows passed. The root task still owns this diagnostic framebuffer path; this is not yet a display service or desktop compositor. Physical Target 001 qualification remains open.

Current main: `86b998ecd61b3786b79af48ec5184b768835d105`.

- PR [#78](https://github.com/alexalxandrov/HIOS/pull/78) merged a dedicated badge-bound seL4 VFS endpoint using explicit-register `CallWithMRs` and kernel `Reply`. Endpoint rights include `CanWrite | CanGrantReply`; the server reads the caller badge from kernel IPC metadata. Exact-head QEMU (ten cold boots plus Supervisor fault-injection) and GRUB2/UEFI/OVMF passed. The receiver still runs in the bootstrap root task; dedicated VFS service isolation is not done.
- PR [#85](https://github.com/alexalxandrov/HIOS/pull/85) merged ext2 directory iteration, stateful generation-tagged directory handles for ext2/FatFs, and `OPENDIR`/`READDIR`/`CLOSEDIR` RPC with per-session ownership, EOF, replay rejection and revocation cleanup. Storage Host Core, Python, QEMU rollback/fault-injection and UEFI/OVMF passed on the exact PR head. FatFs remains read-only FAT32 with short 8.3 names.
- PR [#83](https://github.com/alexalxandrov/HIOS/pull/83) merged a fixed-capacity 16-window scene model, generation-tagged handles, z-aware hit testing, damage-aware composition and a dark Liquid Glass titlebar renderer. Graphics host, CMake/CTest and ASan/UBSan passed. This remains CPU-side infrastructure, not a complete desktop shell or physical display stack.
- PR [#84](https://github.com/alexalxandrov/HIOS/pull/84) remains a draft. Its previous Graphics Host Core sanitizer job failed to link the chrome-renderer symbols. The workflow has since been simplified to compile the scene and chrome sources together in the sanitizer test; a new exact-head CI result is still required before merge.

### Next engineering priorities

1. Isolate VFS dispatch in a dedicated service TCB with a narrow capability set, shared-page mapping, supervised lifetime and explicit timeout/recovery.
2. Establish a concurrency contract for VFS service requests before enabling multiple simultaneous clients.
3. Finish and test scene-to-titlebar integration, then add input-driven window controls and font shaping/fallback.
4. Build the actual display service, compositor/window manager and shell layers.
5. Design PCI, DMA/IOMMU and IRQ ownership/isolation before adding physical NVMe/AHCI/USB storage.
6. Requalify the accumulated image on Target 001 (HP EliteBook x360 1030 G4); QEMU/OVMF success is not physical hardware evidence.

No Docker is used. Do not alter the owner's host partitions, EFI/bootloader or physical storage during development without explicit approval.

# HIOS roadmap

## Latest integration — 2026-12-25 (seL4 VFS RPC endpoint, badge-bound namespace, Supervisor IPC, graphics and filesystems)

PR #75 implementation merge: `ec0b8d67fb0c97b1546861f689506da2012d3043`.

- PR [#75](https://github.com/alexalxandrov/HIOS/pull/75) exercises the read-only VFS RPC policy core over a real seL4 endpoint. An isolated client TCB sends on its endpoint cap; the bootstrap root task receives the kernel badge from IPC metadata, dispatches the shared-page request, and replies over the paired response endpoint.
- Exact-head QEMU serial evidence confirms badge `0xb22` on five calls per service cycle: STAT, OPEN, READ, CLOSE, and a replayed CLOSE rejected as `HIOS_VFS_RPC_REPLAY`.
- PR #75 passed ten cold QEMU boots, all four existing Supervisor fault-injection scenarios, and removable GPT/FAT32 UEFI boot under OVMF.
- This is the first endpoint transport proof, not final service isolation: the bootstrap root task still hosts the VFS RPC policy core. Moving it into a dedicated service TCB with a narrowly delegated endpoint/shared-page mapping is the next architectural step. The backend remains synthetic and read-only; no physical storage driver is involved.


- PR [#69](https://github.com/alexalxandrov/HIOS/pull/69) merged dark Liquid Glass material primitives over the CPU software graphics core; PR [#71](https://github.com/alexalxandrov/HIOS/pull/71) added 4-byte blur-workspace alignment validation. Host graphics, ASan/UBSan, CMake/CTest, shared Python and disposable QEMU checks passed on their exact PR heads.
- PR [#70](https://github.com/alexalxandrov/HIOS/pull/70) merged a GPT-selected, read-only FatFs R0.16/FAT32 backend. It uses a pinned patched source snapshot, a bounded partition-relative block adapter and a synthetic in-memory GPT/FAT32 fixture. Storage host tests, ASan/UBSan, CMake/CTest, shared Python and disposable QEMU checks passed on its exact final PR head.
- The desktop design is **macOS Tahoe 26 Liquid Glass as a reference, HIOS dark-only**. The merged graphics increment is a material/rendering primitive, not a compositor/window manager or complete shell.
- Read-only ext2 and FatFs now share PR #73's fixed-capacity VFS namespace and stat/read contract. The namespace is a serialized host core; capability-gated VFS IPC, directory handles, concurrency control and writes remain unimplemented.
- No physical disk, NVMe, DMA, PCI, IRQ, firmware or EFI operation was part of these increments. Physical Target 001 requalification of the accumulated current main image remains open.
- PR [#64](https://github.com/alexalxandrov/HIOS/pull/64) merged bounded shared-page Supervisor IPC and one-shot operation fault injection. Host/Python tests, ten cold QEMU boots, READY-after-hang timeout, TCB Suspend rollback retry, Notification-poll failure, Notification Mint failure, and exact-SHA GRUB2/UEFI/OVMF checks passed. The IPC remains a prototype, not an MCS scheduling guarantee or production service-manager ABI.
- PR [#73](https://github.com/alexalxandrov/HIOS/pull/73) merged a fixed-capacity read-only VFS namespace with longest-prefix mount routing, ext2 and FatFs adapters, generation-tagged mount/file IDs, stale-handle rejection and busy-unmount protection. Exact-head storage-host, ASan/UBSan, Python, CMake/CTest and QEMU checks passed. The namespace is serialized, heap-free and intentionally has no write API or directory handles; capability-gated VFS IPC remains future work.
- PR [#52](https://github.com/alexalxandrov/HIOS/pull/52) remains an open draft for a debug-first child profile and up to eight RX pages. It is not merged; its changes need careful porting over the current Supervisor IPC/rollback code before adoption.

## Earlier integration note — PR #39 (2026-12-24)

PR [#39](https://github.com/alexalxandrov/HIOS/pull/39) has been merged into `main` from `feature/guardian-resource-accounting-prototype` at source head `27ae9367bacb9cfc4501d9d41a104cc0867812c6`.

- Host tests, native QEMU, UEFI/GRUB2/OVMF and hosted workflow lint passed on the exact PR head. The X64 one-session formal-proof checkpoint was skipped.
- The owner reports successful physical Target 001 boot from the delivered USB image, successful Guardian Recovery and stable operation during the test. This is owner-reported bring-up evidence; raw UART capture, physical GOP pixel readback, exact media-hash/read-back evidence and cold-cycle repeatability are not retained. Hardware is not fully qualified.
- The image is an unsigned developer image, not Secure Boot qualified. ADR-0002 remains PROPOSED.
- Follow-up work remains: timer/IRQ integration for deadlines, concurrency-safe accounting, complete resource taxonomy, stable ABI decisions, formal assurance, platform security, device/IOMMU qualification, storage, input, networking and desktop.

## Historical feature-branch snapshot — 2026-12-24 (before PR #39 merge)

PR [#39](https://github.com/alexalxandrov/HIOS/pull/39) remains a Draft on `feature/guardian-resource-accounting-prototype`; `main` is unchanged.

- Root-owned Guardian recovery and per-service resource accounting are implemented as an integrated prototype. The controlled client VMFault is checked against the decoded actual Supervisor event tuple before ACK and before Bootstrap performs cleanup/revoke/restart. The ledger has four owner rows (server, client, resident Supervisor, temporary shared control pool) and seven dimensions: TCB, CSpace capacity, Frames, owned Untyped bytes, page-table objects, Endpoints and Notifications. The server/client rows drain only after source-Untyped revoke; Supervisor usage remains retained and is checked against live caps; the temporary control pool accounts for three Endpoints, one Notification and one Frame, then drains only after descendant deletion and source revoke. Bootstrap/root-task objects remain outside this bounded taxonomy.
- A 32-entry, allocation-free deadline queue has been added and linked into Bootstrap. Host tests pass on the current branch code, including 58,850 checks and 10,000 deterministic mixed model operations. The queue accepts absolute monotonic deadlines but has no clock source, timer driver, IRQ or Notification binding.
- A source-based x86 timer/IRQ ownership study separates the kernel APIC scheduler timer from PC99 HPET/PIT and seL4 IRQHandler/Notification authority. No timer device, IRQ route, service ownership or wakeup architecture has been selected.
- Exact-head implementation source `901c4b2eb9eb9439d449f9d20ce216d14192b021` passed host tests (882 Resource Accounting, 11 Guardian, 58,850 Deadline Queue, 169,235 Supervisor wire decoder, 99 Python), 10/10 cold QEMU and 10/10 cold UEFI/OVMF runs. The one-session formal-proof checkpoint remains SKIPPED.
- ADR-0002 remains PROPOSED. The deadline queue is not connected to a hardware timer/IRQ. Physical Target 001 qualification and the public ABI/IPC decision are not part of this branch's emulator validation.

Status: seL4 FOUNDATION, RESIDENT SUPERVISOR LEDGER, ADVISORY FAULT ESCALATION, BOUNDED EVENT QUEUE AND 1920×1080 GOP BOOT PATH INTEGRATED. Main is `b3da87685383efe330c3676acac667c9b7c3c46c`. Post-merge host tests, QEMU and UEFI/OVMF passed. Ten cold OVMF boots verified protocol-v4 event queue semantics plus actual 1920×1080×32 handoff and the bounded 495-page diagnostic map. This is still a bootable prototype, not a desktop OS; physical Target 001 boot, general Guardian lifecycle executor, resource quotas, timer/IRQ model, PCI/device services, input, storage and VFS remain incomplete.

## 2026-12-24 — bounded Supervisor event queue passed in OVMF

- PR #38 merged as `b3da87685383efe330c3676acac667c9b7c3c46c`. Protocol v4 adds a four-entry fixed ring with EVENT_PUSH / EVENT_PEEK / EVENT_ACK.
- Queue guarantees: monotonic sequence; exact-head ACK; peek does not consume; mismatched ACK leaves the head intact; full queue returns QUEUE_FULL without consuming the sequence; retry works after draining; sequence replay is rejected; invalid state/event combinations are rejected.
- Ten independent OVMF cold starts all passed the queue marker and 1920×1080×32 GOP handoff. The early diagnostic mapping remains 2,027,520 bytes / 495 frames, inside the existing 2 MiB / 512-frame cap.
- Post-merge CI: host #51541008035, QEMU #51541007932, OVMF #51541007981. Raw image SHA-256 `a55322d91a38505e625ee56a16d81b5b93e219f00d03a249f778345a4e617420`.
- Prototype limit: bootstrap/Guardian is the sole event producer; direct async service event delivery, timeouts, cancellation, event deadlines and persistent audit storage are not yet implemented. Supervisor authority remains endpoint-only and guardian execution remains disabled.

## Next core-platform milestones before a usable desktop OS

- [ ] Convert bootstrap's current lifecycle ownership into a production Guardian executor path. It must validate service ID, generation and retained resource handles before suspend/stop/restart; never blindly execute a Supervisor advisory.
- [x] Implement the fixed-capacity resource-accounting prototype and rollback journal. [ ] Expand to the complete seL4 object/resource taxonomy, general admission enforcement and production Guardian lifecycle semantics.
- [x] Add the bounded deadline queue, TSC/clock-source prototypes and timed shared-page Supervisor IPC. [ ] Select and integrate a trusted monotonic timer wakeup source and IRQ/Notification ownership; define cancellation semantics. A timeout must not be treated as proof that a hardware operation stopped.
- [x] Record x86 APIC/HPET/PIT and seL4 IRQHandler/Notification ownership constraints. [ ] Select and implement a typed interrupt ownership model without granting the Supervisor device authority.
- [x] Add a CPU-only graphics/material foundation: software surfaces/composition and a bounded dark Liquid Glass material utility. [ ] Build a display service, window manager, menu bar/Dock, launcher, input routing, accessibility and the desktop shell; qualify scanout/GPU separately.
- [x] Add read-only block/GPT, ext2 and FatFs R0.16 FAT32 backends over synthetic image fixtures. [x] Integrate both through the fixed-capacity read-only VFS mount namespace and generation-safe file handles. [ ] Add capability-gated VFS IPC, directory handles, concurrency control and service/client tests.
- [ ] Define native PCI/device manager contracts; qualify the accepted seL4 configuration's IOMMU/MSI constraints before DMA or device capability delegation.
- [ ] Bring up keyboard/touchpad and physical block-storage device services under the device/resource model; only then qualify NVMe and other physical storage.
- [ ] Keep Secure Boot/measured boot, signed updates/recovery, network, whole-system security review and hardware qualification as separate unfinished milestones.

## First UEFI boot-chain result — 2026-12-23

- [Draft PR #31](https://github.com/alexalxandrov/HIOS/pull/31) packages a GPT/FAT32 removable-media image with `EFI/BOOT/BOOTX64.EFI`.
- [Hosted OVMF run #51346770700](https://github.com/alexalxandrov/HIOS/actions/runs/51346770700) passed: OVMF discovered the emulated USB disk, GRUB2 executed Multiboot2, seL4 enabled NX and parsed ACPI RSDT/MADT, and HIOS reached `HIOS_BOOTSTRAP_READY prototype=9`.
- [Assertion-enforced repeat #51347288055](https://github.com/alexalxandrov/HIOS/actions/runs/51347288055) passed on the latest PR head. CI parsed the physical addresses from serial output and required `kernel.end <= module.start`, in addition to ACPI and readiness checks.
- The first boot-module range was `[0x1992000, 0x23a5000)`, while seL4 reserved the kernel range `[0x100000, 0xa13000)`. The boot-module packaging pads the rootserver file beyond the kernel-image envelope (without changing the ELF payload/program headers), forcing GRUB to allocate it outside the reserved kernel range.
- The CI gate also checks that the module's physical start is at or above the kernel's physical end. It checks ACPI RSDT/MADT and the final HIOS readiness marker.
- At this initial UEFI bring-up stage, the result did not yet establish signed boot, Secure Boot/shim-lock, TPM measured boot, anti-rollback, a persistent dedicated supervisor, a software display service, or hardware compatibility. Later cumulative PR #32 added the bounded resident supervisor experiment; the later owner-reported physical boot is recorded separately below.



## First owner-reported physical boot — 2026-12-23

The owner reports that the HIOS external-media image booted on physical Target 001 (HP EliteBook x360 1030 G4). The visible GOP panel showed the HIOS banner, child ELF validation, Untyped Retype, supervisor transition policy, two-service IPC cycle and recovery, persistent supervisor TCB/loop readiness, supervisor experiment pass, and final idle loop. This is the first reported physical execution of the current HIOS bootstrap path.

Evidence classification and limits:
- **Observed by owner:** physical display output reached FINAL IDLE LOOP; the displayed checkpoints indicate the bootstrap path completed its current runtime experiment.
- **Not yet retained in Git:** exact USB image/build hash, a full serial/debug capture, a fresh read-only firmware/ACPI/physical-memory inventory, and a reproducible image-to-commit mapping.
- **Not yet qualified:** Secure Boot/shim-lock, TPM measured boot/anti-rollback, CPU SMP, VT-d/IOMMU and DMA isolation, PCI/device drivers, storage, input, networking, and recovery by removing the external medium and booting Kali.
- Do not describe this as a usable desktop or full-system verification. It is a first physical bootstrap milestone.

The next physical acceptance pass must use the current four-owner ledger image from PR #39's feature branch (implementation source SHA `901c4b2eb9eb9439d449f9d20ce216d14192b021`; raw image SHA-256 `1d564ff2893ce4f3d792287af752bb1f1ce94eca0945972a43d89899bd43daef`). The image remains unsigned and not Secure Boot qualified. PR #39 remains Draft/unmerged; do not merge or alter `main` without an explicit owner decision. Physical Target 001 USB write/boot and serial capture still await owner-operated acceptance.

## Phase 0 — repository, target and development-environment inventory

- [x] Establish project charter, agent rules and donor/reference policy.
- [x] Collect and review the read-only Target 001 hardware inventory; publish only the sanitized engineering profile.
- [x] Add a read-only development-environment collector; output remains local and Git-ignored.
- [x] Collect the development-environment report on 2026-12-20.
- [x] Confirm the HIOS checkout filesystem had 317.3 GiB free at collection; this is not reserved space.
- [x] Record target CPU flags relevant to x86_64/Microkit generic: PAT, XSAVE, FPU, SSE, PDPE1GB and FSGSBASE were all exposed by Linux.
- [x] Record tool availability: Git, GNU Make, GCC/G++, Clang and x86_64-linux-gnu binutils are present. CMake, Ninja, QEMU, repo, Ham, Rust toolchain, OVMF in checked standard locations, xorriso and several supporting tools are absent.
- [ ] Decide and prepare a reproducible, separate development toolchain/workspace. Do not install packages or change Kali without explicit owner approval.
- [ ] Record remaining constraints: spare test disk/USB, firmware access and a tested physical recovery path.

## Phase 1 — architecture decisions and source qualification

- [x] Complete initial source-based surveys for kernel, component OS/IPC, Target 001 drivers, ReactOS/NT, platform security and critical feasibility. Reports A–F are same-session syntheses, not six independent agent outputs.
- [x] Accept standalone upstream seL4 as the HIOS kernel foundation in ADR-0001 (2026-12-20).
- [x] Update README, ARCHITECTURE, ADR index and research guidance to make the decision unambiguous.
- [x] Set seL4 17.0.0 as the initial upstream qualification baseline.
- [x] Record immutable IDs for the sel4test 17.0.0 manifest (655b1f2a…), seL4 kernel 17.0.0 (62e345c…), and matching l4v proof release (12c300e…).
- [x] Record all sel4test manifest project commits and the separate verification manifest's pinned Isabelle/HOL4/PolyML/l4v inputs in `docs/research/SEL4-17.0.0-SOURCE-LOCK.md`.
- [x] Add a read-only local source-lock validator for synced test/proof workspaces; no checkout or build has been run.
- [x] Record X64 assurance limits and the fast-path configuration/proof discrepancy; x86 SMP and IOMMU remain outside the verified X64 configuration.
- [x] Record seL4 17.0.0 VT-d limitation: MSI/MSI-X interrupt remapping is not implemented; release CAVEATS list Intel Q35 Express and Intel 5500 as tested VT-d chipsets only.
- [ ] Authenticate release signatures against an independently trusted upstream key.
- [ ] Run the read-only validator after approved sync, and retain a reviewed local lock report. The validator does not inspect untracked/ignored files or authenticate signatures.
- [x] Capture exact X64 configuration and preprocessed-source evidence: upstream `X64_verified.cmake` generates `CONFIG_FASTPATH=1` and both fastpath syscall-entry calls; a distinct `KernelFastpath=OFF` build removes them. This establishes the configuration/code discrepancy against X64 CRefine's `fp=False` proof scope. Binary-level reachability and a fastpath proof remain open.
- [ ] Complete independent blind review of the selected seL4 decision, with explicit disconfirmation criteria. Track A issue #1 is now a challenge/review task, not an equal-candidate vote.
- [ ] Study Genode as reference-only; record lessons without adopting code or subsystems.
- [x] Add seL4 system-construction research: direct API, capDL, Microkit and CAmkES; ADR-0002 remains PROPOSED.
- [x] Define a measurable bootstrap/two-service prototype plan with isolation, IPC, capability-revocation, restart-generation and bounded-shared-memory tests; ADR-0002 remains PROPOSED.
- [ ] Keep ADRs 0002–0005 PROPOSED until their individual decisions are owner-approved.

## Phase 2 — seL4 bring-up and qualification

- [ ] Prepare a reproducible cross-toolchain and SDK in a separate workspace; owner approval is required before installing anything on Kali.
- [x] Add a manual GitHub Actions workflow for pinned seL4Test 17.0.0 single-core PC99/QEMU smoke testing; validate YAML/shell syntax and confirm Actions recognises it.
- [x] Dispatch the first manual CI run (#1); manifest sync/source-lock validation, configuration and `ninja` build all passed on the disposable GitHub-hosted runner. [Run #1](https://github.com/alexalxandrov/HIOS/actions/runs/50643727553).
- [x] Diagnose and fix the CI QEMU lifecycle: upstream `./simulate` is interactive and requires Ctrl-A/X to exit; added `tools/run-sel4test-qemu.py`, four regression tests (success, timeout/termination, early exit, non-zero exit), and workflow-level cancellation of stale runs. All four local tests pass; updated-workflow dispatches use a concurrency group to avoid overlapping reruns.
- [x] Dispatch updated CI workflow #2 and verify full result: pinned source lock, single-core PC99 configuration, Ninja build, and QEMU TCG simulation all passed. seL4Test reported 124 tests passed and 59 disabled; wrapper observed `All is well in the universe`, sent Ctrl-A/X, and confirmed clean QEMU exit. [Run #2](https://github.com/alexalxandrov/HIOS/actions/runs/50644610988), HIOS commit `2b9c56a37c29baaed03cd66a8e11798aa2363546`.
- [x] Audit exact pinned l4v X64 proof sources: X64 CRefine excludes `Fastpath_C`, assumes `fp = False`, and omits ARM-style Access/InfoFlow proof sessions. Record exact comparison against ARM and release documentation in `docs/research/SEL4-17.0.0-X64-PROOF-MAP.md`.
- [x] Confirm the pinned seL4 17.0.0 l4v release has no X64 SydTV/AsmRefine binary-verification path: `run_tests` excludes `SimplExportAndRefine` and `AsmRefine` for X64, and `proof/asmrefine/export` contains architecture exporters only for ARM/RISCV64. Record that X64 CRefine is C-level refinement, not linked-binary verification.
- [x] Trace the seL4 17.0.0 X64 configuration mismatch: upstream `X64_verified.cmake` sets `KernelFastpath=ON`, while the X64 proof and official assurance summary exclude fastpath. Confirm seL4Test smoke config uses `VERIFICATION=OFF`, so run #2 is not proof validation.
- [x] Add a manual X64 proof-scope audit workflow comparing upstream `X64_verified.cmake` with a separate `KernelFastpath=OFF` deviation, plus a read-only evidence capture for CMakeCache, generated headers, preprocessed kernel, kernel ELF, compile commands and hashes. Add four regression tests for both variants and fail-closed missing-evidence cases; all four passed locally.
- [x] Run X64 proof-scope configuration audit #2: exact upstream and `KernelFastpath=OFF` builds both succeeded; captured CMakeCache, generated macro, preprocessed syscall-entry, ELF and source hashes. Upstream build has active fastpath call sites; OFF variant removes them. [Run #2](https://github.com/alexalxandrov/HIOS/actions/runs/50647013866).
- [ ] Reconcile all generated options and code paths with the exact X64 CRefine assumptions; do not claim proof-alignment until reviewed.
- [x] Add a pinned Isabelle 2025-2 / l4v X64 CRefine workflow with exact proof manifest, source-lock validation, fastpath-disabled CMake override, memory/disk preflight and artifact capture.
- [x] Harden the pinned X64 CRefine workflow: use Ubuntu 24.04 MLton/Stack packages, rely on l4v's pinned `spec/haskell/stack.yaml` (`lts-20.25`, GHC 9.2.8) and its `.stack-work` Makefile bootstrap for `cabal-install`, repair workflow YAML, and add a pre-proof `make cspec` gate that asserts generated CMakeCache, `gen_config.h` and preprocessed C are fastpath-disabled.
- [x] Verify generated X64 proof configuration in CI run [50654456451](https://github.com/alexalxandrov/HIOS/actions/runs/50654456451): `KernelFastpath=OFF`, `KernelVerificationBuild=ON`, one node, IOMMU OFF, `nehalem`; generated header disables `CONFIG_FASTPATH`; preprocessed source contains no syscall-entry fastpath call sites (function definitions remain). CSpec then identified a missing upstream C parser grammar bootstrap before `UmmTypes`.
- [x] Add explicit pinned l4v `make -C tools/c-parser c-parser-deps` before CSpec, verify the three generated ML-Lex/ML-Yacc grammar files, and narrow the fastpath assertion to call sites rather than declarations/definitions.
- [x] Resolve the C parser bootstrap blocker: pinned l4v `make -C tools/c-parser c-parser-deps` successfully generated `StrictC.lex.sml`, `StrictC.grm.sig`, and `StrictC.grm.sml` in CI run [50656056490](https://github.com/alexalxandrov/HIOS/actions/runs/50656056490). The same run passed all 26 kernel C-preprocessing stages and failed only because the runner lacked `lualatex` during the Isabelle `Word_Lib` document dependency build; no CRefine theorem was run or failed.
- [x] Add the full TeX dependencies documented by pinned l4v, verify `lualatex` before CSpec, and save the Isabelle component/HOL cache immediately after a successful HOL build.
- [ ] Diagnose failed pinned `L4V_ARCH=X64` CRefine attempts [#22](https://github.com/alexalxandrov/HIOS/actions/runs/50661948723) and [#23](https://github.com/alexalxandrov/HIOS/actions/runs/50670329015). Both exact CRefine workflow steps ended with `failure` (completed 2026-12-20 22:20:29 and 23:25:44 UTC respectively); the job-log endpoints return `BlobNotFound`, and no evidence artifacts were uploaded. The available record does not distinguish a theorem/test failure from runner/resource/orchestration failure. Recover the failure output or harden failure-path artifact capture before another multi-hour attempt; no theorem result is recorded.
- [ ] Run further QEMU TCG boot tests for HIOS-owned boot-chain and bootstrap code; the upstream smoke test is not HIOS implementation, formal-proof validation, SMP/VT-d/MSI-remapping qualification, UEFI or Target 001 hardware qualification.
- [ ] Lock Ubuntu packages and transitive Python dependencies to immutable artifacts for a fully reproducible CI toolchain.
- [ ] Qualify the UEFI loader chain using `docs/research/SEL4-BOOT-CHAIN-PLAN.md`: GRUB2 UEFI + Multiboot candidate, kernel/rootserver signature enforcement, lockdown, TPM measurements, rollback and recovery. No bootloader is selected yet.
- [ ] Validate physical memory map, ACPI, MADT/APIC, timer, CPU topology and read-only PCI discovery.
- [ ] Validate the exact x86 SMP configuration separately from the X64 proof baseline: AP startup, scheduler, TLB shootdowns, interrupts and cross-core fault behaviour.
- [ ] Define an x86 timing/microarchitectural side-channel policy for dynamic workloads, including SMT, CPU/cache sharing, co-residency and sensitive services; do not claim protection inherited from seL4.
- [ ] Implement a minimal HIOS initial task and two isolated user services; test capability delegation/revocation and typed IPC against [the bootstrap prototype acceptance plan](research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md).
- [ ] Design and test VT-d/DMAR handling, default-deny domains, invalidation completion and fault behaviour in emulation.
- [ ] Resolve the seL4 17.0.0 MSI/MSI-X interrupt-remapping gap. Do not describe the task as ordinary support validation: this release does not provide VT-d IOMMU interrupt remapping.
- [ ] Confirm whether Target 001's chipset is compatible with any supported/tested VT-d path; it is not currently qualified and is not one of the two chipsets listed in release CAVEATS.
- [ ] Keep all physical bus mastering disabled, and do not assign DMA-capable devices to untrusted drivers, until a complete DMA + interrupt isolation design is independently demonstrated. A trusted-driver exception requires separate owner approval and explicit TCB/residual-risk documentation.
- [x] Record the owner's first reported physical Target 001 bootstrap run (2026-12-23): HIOS banner and diagnostic sequence reached FINAL IDLE LOOP. This is owner-reported bring-up evidence only; preserve the exact image hash, fresh inventory, serial capture and Kali recovery result before marking the platform qualified.

## Phase 3 — HIOS native service foundation

- [x] Audit the pinned seL4 17.0.0 x86 initial-task entry, fixed initial CNode slots, BootInfo extras and mixed RAM/device untyped handoff. Record the source-level requirements and parser/authority test gates in [SEL4-17.0.0-BOOTINFO-AUDIT.md](research/SEL4-17.0.0-BOOTINFO-AUDIT.md). This source audit preceded prototype 0; it does not approve a public ABI or capability delegation.
- [x] Add a host-side metadata decoder for the pinned classic x86_64 BootInfo layout in `tools/hios_bootinfo.py`, including bounded x86 MBMMAP payload parsing, with 53 synthetic positive/negative/property tests in `tests/test_hios_bootinfo.py`; host CI [run #31](https://github.com/alexalxandrov/HIOS/actions/runs/50678650004) passed all tests. This does not parse a captured live BootInfo frame or validate actual CNode slot contents/rights.

- [x] Cross-check `tools/hios_bootinfo.py`'s default `max_untyped_caps=230` against generated X64 CMake and header configuration; QEMU build-profile [run #28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694) confirmed both are 230. The live BootInfo reports 95 descriptors.
- [x] Build and run bootstrap prototype 0 under disposable x86_64 PC99 QEMU; [runs #25](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023), [#28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694) and post-merge main [#29](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003) passed and captured the BootInfo summary plus readiness marker. PR #8 is merged. This validates only initial-task entry and bounded metadata checks.
- [x] Validate the child ELF, separate CSpace/VSpace/ASID, private mappings, bounded shared-memory IPC and service isolation in Draft PR #25. The ten-cold-boot QEMU gate passed on the stacked prototype branch; this is branch evidence, not a merge to `main` or a final ABI.
- [x] Validate a bounded supervisor state model, asynchronous Notification delivery, separate non-device Untyped ownership for server/client/control, capability revocation and resource cleanup in Draft PR #27. QEMU [run #51332208662](https://github.com/alexalxandrov/HIOS/actions/runs/51332208662) passed 10/10 cold boots.
- [x] Validate independent client replacement while preserving the original server: client generation 1 faults and is revoked; client generation 2 is recreated from its own pool and successfully performs a recovery PING through the still-running generation-1 server. Draft PR #28; QEMU [run #51334464535](https://github.com/alexalxandrov/HIOS/actions/runs/51334464535) passed 10/10 cold boots, with six service-monitor reports per boot and NX-disabled fail-closed validation. This remains a bounded experiment; both services are shut down after the recovery exchange.
- [ ] Review and accept ADR-0002 only after the native service ABI, registry/discovery-versus-authority boundary, message validation, capability-transfer/revocation, queue limits and lifecycle semantics are specified. The current prototype wire format and integer slots are not a permanent ABI.
- [x] Add a host-only non-mutating untyped inventory and RAM-candidate ranking model; device untypeds are excluded and 53 host tests pass.
- [x] Validate one object-specific retype in disposable QEMU: one 16-byte Endpoint from a non-device untyped; negative checks cover undersized Untyped, insufficient memory, device source and occupied destination. [Run #40](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218) passed, with repeat runs #43 and #44 and post-merge main run #45 also passing. Merged to `main` by [PR #9](https://github.com/alexalxandrov/HIOS/pull/9). This is not a general allocator and does not expose freeIndex or prove capability rights.
- [x] Implement and validate the owner-approved child CNode/TCB authority experiment: 16-slot CSpace, one Endpoint minted with `seL4_CanWrite`, shared VSpace, zero-word IPC and explicit cleanup/revocation. Nine successful feature-branch native-build/disposable-QEMU runs: [#50](https://github.com/alexalxandrov/HIOS/actions/runs/50683266072), [#56](https://github.com/alexalxandrov/HIOS/actions/runs/50683655953)–[#61](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572), [#63](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973) and [#64](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032). Merged through PR #10. Post-merge `main` QEMU [run #66](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407), attempt 2, passed on merge commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`; artifact [17390671441](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407/artifacts/17390671441). This is CSpace separation only, not memory isolation.
- [x] Validate one bounded supervisor event dispatcher over a shared Endpoint: two typed service-status messages and an optional TCB VMFault routed by MessageInfo label and role badge. Draft PR #29; QEMU [run #51336315466](https://github.com/alexalxandrov/HIOS/actions/runs/51336315466) passed 10/10 cold boots for both fault and no-fault event sequences.
- [x] Validate an experimental resident supervisor task with its own TCB, CSpace, VSpace and ASID; two endpoint-only capabilities; no delegated Untyped/device authority; a persistent receive loop; and stale-generation rejection. The current PING-only prototype passed the integrated UEFI/OVMF test path; see [the 2026-12-23 OVMF run](https://github.com/alexalxandrov/HIOS/actions/runs/51426270020). This is not yet a service manager.
- [x] Implement the bounded resident-supervisor metadata ledger over the two existing Endpoint capabilities. Fixed server/client records, legal lifecycle transitions, monotonic generations, stale-generation rejection, query and unregister-only-when-stopped are covered by host tests, QEMU IPC and 10/10 UEFI/OVMF boots. Merged in [PR #35](https://github.com/alexalxandrov/HIOS/pull/35), main commit `bd9ec4d`. Bootstrap retains all actual lifecycle authority; this is not a production manager. See research/HIOS-SUPERVISOR-STATE-LEDGER-DESIGN.md.
- [ ] Extend the bounded metadata-ledger prototype into a real HIOS service manager: typed lifecycle/fault/health events, a bounded queue, timeout and cancellation semantics, resource quotas, an explicit stop/recovery path, and policy-driven restart/backoff. Keep device/IRQ/DMA authority out of the supervisor until a separate design and approval.
- [ ] Define the device/resource manager boundary and HIOS-native driver contracts.
- [ ] Define block-device IPC, NVMe service and storage ownership. Design package: [ADR-0008](adr/0008-storage-and-filesystem.md) and [storage/filesystem implementation plan](research/HIOS-STORAGE-AND-FILESYSTEM-IMPLEMENTATION-PLAN.md); both remain PROPOSED pending owner review and ADR-0002/0003/0004 dependencies.
- [ ] Build VFS and first read-only filesystem. Start with host image-backed parsing; no physical NVMe assignment until DMA/interrupt isolation and the explicit read-only hardware gate pass.
- [ ] Build USB discovery and HID-only input path after xHCI/IOMMU qualification.
- [ ] Build the basic network service and network stack.
- [x] Request and validate UEFI GOP framebuffer metadata through Multiboot2 → seL4 BootInfo in disposable OVMF. [Bootstrap run #51350298505](https://github.com/alexalxandrov/HIOS/actions/runs/51350298505), [UEFI/OVMF run #51350785047](https://github.com/alexalxandrov/HIOS/actions/runs/51350785047).
- [x] Audit device-Untyped coverage of the page-rounded GOP framebuffer range without retyping or mapping it. This found one covering device capability in OVMF.
- [x] Map eight 4-KiB device frames in the trusted first task only, RW/NX, x86 UC, then write the bounded `HIOS_PC_BOOTED` banner. [UEFI/OVMF run #51356117694](https://github.com/alexalxandrov/HIOS/actions/runs/51356117694). No device/framebuffer capability is delegated to service CSpaces.
- [x] Verify all 588 banner pixels by readback in OVMF. [Run #51358132361](https://github.com/alexalxandrov/HIOS/actions/runs/51358132361) recorded 200 white pixels and checksum `0xa274bbad52080b27`.
- [x] Repeat the complete UEFI boot across ten independent cold OVMF runs with fresh firmware variables. [Run #51360920186](https://github.com/alexalxandrov/HIOS/actions/runs/51360920186) passed 10/10; every run wrote and read back all 588 banner pixels.
- [ ] Build a software display service and input broker after the first-boot framebuffer contract is reviewed.
- [ ] Test fault containment, driver quiesce/reset/revocation and controlled restart.

## Phase 4 — platform and data security

- [ ] Secure/measured boot design, key ownership, recovery and rollback.
- [ ] TPM usage model and attestation scope; presence alone is not proof of provisioning or trust.
- [ ] File quarantine, immutable object identity and provenance.
- [ ] Content-inspection services with parser isolation and resource limits.
- [ ] Execution policy separate from scan verdicts.
- [ ] Integrity verification and signed updates.
- [ ] Tamper-evident audit, fail-closed handling and recovery testing.

## Phase 5 — usable native desktop

- [ ] Native display server/compositor using software rendering first.
- [ ] Window management and input routing.
- [ ] Terminal, file manager, settings and security status interface.
- [ ] Audio.
- [ ] Basic native SDK and applications.
- [ ] GPU acceleration only after stable framebuffer fallback and validated DMA isolation.

## Phase 6 — source-based software ecosystem

- [ ] Define and owner-accept the package/runtime architecture in [ADR-0006](adr/0006-application-runtime-and-packages.md); it is currently PROPOSED.
- [ ] Specify HPM package/repository metadata, dependency solver, transaction journal and rollback semantics.
- [ ] Implement binary-first package installation and removal with signed repository metadata and explicit permission requests.
- [ ] Implement constrained declarative recipes and isolated, resource-limited source builds.
- [ ] Record source provenance, licenses, toolchain identity and reproducibility evidence.
- [ ] Define application permission profiles and brokered service capabilities.
- [ ] Evaluate WASM/WASI as an early portable runtime after capability APIs exist.

## Phase 7 — compatibility and hardening

- [ ] Selective Linux/BSD driver coverage after file-level donor review.
- [ ] Evaluate a bounded POSIX/Linux user-space compatibility layer; Linux kernel modules remain out of scope.
- [ ] Evaluate ReactOS/Wine-inspired user-mode PE/Win32 compatibility as a separate subsystem; no WDM .sys compatibility and no universal .exe promise.
- [ ] Consider Darwin/Mach-O and selected framework compatibility only as a long-term optional research track; no proprietary Apple framework redistribution.
- [ ] Fuzzing, static analysis, code review and security testing.
- [ ] Independent review of the trusted computing base.
- [ ] Documented hardware qualification.

## Conditional fallback

L4Re/Fiasco is not the selected base and is not being built in parallel. Reopen it only if a documented, mandatory HIOS requirement cannot be met by seL4 within acceptable residual risk. Any switch requires an owner-approved superseding ADR and migration analysis.

## Definition of done for each phase

A phase is complete only when source/design decisions are documented, tests are reproducible, known limitations are explicit, no unreviewed donor code is present, security claims are scoped to evidence, and the owner has reviewed the result.


## 2026-12-25 — Tahoe 26 desktop fidelity and isolated display service (PR #89)

- Added [the macOS Tahoe 26 desktop reference and visual acceptance process](research/MACOS-TAHOE-26-DESKTOP-REFERENCE.md): visual hierarchy, contextual Liquid Glass, menu bar, Dock, windows, toolbars, sidebars, menus, Control Center, typography, licensing and pixel-diff acceptance.
- Accepted [ADR-0010](adr/0010-isolated-gop-display-service.md): only a dedicated display service may receive the exact validated GOP framebuffer mapping; ordinary apps and the window manager do not receive physical scanout authority.
- Added a host-side C validator and regression target for mode metadata, stride/format, page-rounded mapping span, physical overflow and rectangles. This is not yet a display TCB or physical scanout.
- Next: verify x86 page mapping/cache attributes against the pinned seL4 implementation and BootInfo device-memory model; then create the display TCB/CSpace/VSpace, narrow frame-cap delegation, rollback/recovery and deterministic memory-backed service test. Move all routine framebuffer writes out of Bootstrap only after service ownership is proven.
- Visual work then proceeds through menu bar, Dock, menus/Control Center, window manager, Finder-like file manager, font shaping and input, each with fixed-state reference captures and measurable image-diff evidence.
