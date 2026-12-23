# HIOS roadmap

Status: **KERNEL FOUNDATION ACCEPTED — QUALIFICATION IN PROGRESS**. Standalone seL4 is the selected kernel (ADR-0001). Bootstrap prototypes 0, 1 and 2 are merged to `main`; prototype 2 has nine successful native-build/disposable-QEMU runs. Its child CSpace is separate, but parent and child share a VSpace, so it is not memory isolation, a sandbox or a production service. No HIOS service manager, driver, desktop or physical boot has been completed.


## Immediate execution sequence — owner decision, 2026-12-23

This section records the agreed order from the current bootstrap prototypes to the first meaningful HIOS boot and, ultimately, the first controlled boot on Target 001. The final goal is a native HIOS boot on the owner's HP EliteBook, not merely a successful QEMU demo. Physical operations remain separately approval-gated.

The first PC-boot milestone is intentionally **not** a usable desktop: it is a verified UEFI-to-seL4 handoff, HIOS supervisor + log/health services, visible framebuffer banner, and a tested return to the existing Kali installation from external removable media. The acceptance checklist is maintained in [HIOS-FIRST-PC-BOOT-PLAN.md](research/HIOS-FIRST-PC-BOOT-PLAN.md).

### Gate 0 — close and review the isolation/service prototype stack

The current implementation is recorded in the stacked Draft PRs [#25](https://github.com/alexalxandrov/HIOS/pull/25) through [#29](https://github.com/alexalxandrov/HIOS/pull/29). These are still feature-branch prototypes and are **not merged to `main`**. Their latest evidence is:

- Prototype 7, [run #51332208662](https://github.com/alexalxandrov/HIOS/actions/runs/51332208662): separate server/client/control Untyped ownership and selective revocation, 10/10 cold QEMU boots.
- Prototype 8, [run #51334464535](https://github.com/alexalxandrov/HIOS/actions/runs/51334464535): client generation 1 fault/revoke, client generation 2 replacement while the original server generation 1 remains alive and serves a recovery PING, 10/10 cold boots.
- Prototype 9, [run #51336315466](https://github.com/alexalxandrov/HIOS/actions/runs/51336315466): a shared Endpoint for normal service events and TCB VMFault dispatch by MessageInfo label and badge, 10/10 cold boots.

Before treating Gate 0 as closed:

- Review the complete stacked diff from #25 through #29 as one coherent implementation. In particular, check CSpace/VSpace/ASID construction, private/shared mapping boundaries, exact capability rights/badges, separate Untyped physical ranges, independent restart, event dispatch, cleanup and negative tests.
- Refresh/reconcile #25's older description/status material with what later stacked PRs actually test. Keep every PR Draft until its parent dependency and complete diff are reviewed.
- Verify the current live Actions run and its exact commit/artifact before any merge decision; historical CI links are evidence only for those commits.
- Preserve the kernel caveats: HIOS NX/Execute/W^X is a modified kernel and not upstream-verified; the current W^X rule is per mapping, not a global physical-frame alias policy; the initial task mapping remains RWX; matching l4v model/C-refinement work remains outstanding.
- Do not infer a production service manager, stable ABI, general allocator, scheduler, device manager, SMP, DMA/IOMMU or hardware qualification from these bounded QEMU experiments.

### Gate 1 — build the persistent supervisor and guardian

The current architectural proposal is [PR #30](https://github.com/alexalxandrov/HIOS/pull/30), with the design in [HIOS-PERSISTENT-SUPERVISOR-DESIGN.md](research/HIOS-PERSISTENT-SUPERVISOR-DESIGN.md). It recommends a **dedicated supervisor TCB with its own CSpace/VSpace/ASID**, while the initial task becomes a constrained bootstrap/guardian. This is still a proposal: ADR-0002 remains PROPOSED, and the exact authority map and supervisor placement require owner approval before implementation.

After that decision, implementation must proceed in small gates:

1. Build and validate a separate freestanding supervisor ELF (RX code, read-only data, RW/NX data/stack; no libc, TLS or dynamic relocations).
2. Have the bootstrap construct a separate supervisor CNode, TCB, VSpace and ASID, then delegate only the exact event Endpoint receive cap, non-device service Untyped pools and service-control caps in a reviewed authority map.
3. Give the guardian a separate supervisor-fault endpoint and a bounded supervisor-generation Untyped source so that a faulted supervisor can be suspended and all descendants revoked. The first recovery policy may fail closed rather than recreate automatically.
4. Move service start/stop, health tracking, selective revoke and independent restart out of the initial task and into the supervisor.
5. Implement a resident event loop. The finite PR #29 dispatcher is only the starting point; production code must not terminate after a fixed number of test messages.
6. Add bounded resource accounting and explicit overload/failure states. Do not invent wall-clock timeouts until a hardware-independent timer contract is designed and tested.

Required tests include: service fault preserves peers; supervisor fault is delivered to the guardian; the supervisor-generation derivation tree is revoked; stale supervisor caps fail; restart uses a fresh generation; malformed badges/generations fail closed; no device/IRQ/DMA authority is delegated; all cleanup invariants hold over ten cold QEMU boots.

This gate does not by itself accept ADR-0002, freeze a public ABI or qualify hardware. PR #30 is a design proposal, not permission to merge implementation.

### Gate 2 — F1: first meaningful HIOS boot in disposable QEMU

Only after a persistent supervisor/service foundation exists, define F1 as a complete, repeatable boot of the HIOS-owned system—not merely seL4 entering the initial task.

F1 acceptance target:

- Validate the pinned seL4 BootInfo and the HIOS boot contract before creating services.
- Start the root supervisor and persistent service manager.
- Start at least a logging service and a system-control/health service in isolated address spaces.
- Demonstrate bounded health/status IPC and a controlled service-failure path.
- Emit a serial readiness marker such as `HIOS_SYSTEM_READY` only after all required services report healthy.
- Emit a distinct controlled-failure marker such as `HIOS_BOOT_FAILED` when a required invariant or service startup fails; do not emit readiness on partial startup.
- Exercise positive and negative paths over repeated cold disposable-QEMU boots and retain the exact binaries, configuration, serial logs and checksums.

A passing F1 QEMU boot is not a physical boot, a usable desktop, a hardware qualification or whole-system formal verification.

### Gate 3 — build and validate a bootable artifact and boot chain

After F1 is stable:

- Produce a reproducible bootable artifact containing the exact kernel and root task.
- Evaluate the GRUB2 UEFI + Multiboot route as a candidate, not as an already selected boot architecture.
- Validate the full launch path under disposable QEMU + OVMF first: image layout, kernel/root-task identity, signature verification, fail-closed rejection, lockdown policy, measured-boot/TPM claims where actually implemented, rollback handling and a tested recovery route.
- Retain reproducible boot logs and artifact hashes. Do not alter host EFI variables, Secure Boot keys or firmware during emulated qualification.
- Select a boot chain only after its security and recovery requirements pass review.

### Gate 4 — first physical boot on Target 001, only after explicit authorization

**No physical boot or external-media write is authorized by this plan.** This gate may begin only after Gates 0–3 pass, the recovery path is tested, the Target 001 inventory is refreshed read-only, and the owner explicitly approves writing the identified external medium and attempting that specific boot.

The concrete target is [HP EliteBook x360 1030 G4](PLATFORM_TARGET_001.md). The full acceptance procedure is [HIOS-FIRST-PC-BOOT-PLAN.md](research/HIOS-FIRST-PC-BOOT-PLAN.md).

The first physical boot is intentionally small: boot the HIOS kernel and root task from external UEFI media; validate real BootInfo and memory map; start the dedicated supervisor, logging and health services; show a visible `HIOS_PC_BOOTED` banner through a validated GOP/framebuffer handoff (and serial log where available); then shut down. This is not yet a desktop, filesystem, network or general hardware release.

Non-negotiable conditions:

- External USB or external SSD only. Internal SK hynix BC511/Kali partitions remain untouched and are not mounted or accessed by HIOS.
- Use the firmware's one-time boot menu; do not create an EFI NVRAM entry or change BootOrder.
- Do not repartition, install a bootloader internally, change firmware, Secure Boot state or keys, or install packages.
- The current Secure Boot observation in the 2026-12-20 inventory is historical; refresh it before the attempt. Never disable or weaken the current firmware policy to make the image boot.
- No NVMe, xHCI, Wi-Fi, audio, Thunderbolt or other device service in the first boot. No device Untyped, IRQ, I/O-port, MMIO or DMA capability may be delegated; no IOMMU enablement or isolation claim is made.
- Keep a separate, known-good recovery route. After the attempt, remove the external medium and verify that the existing Kali boot path still works.

For first-boot acceptance, require one successful run followed by three subsequent cold boots with the same build ID, healthy supervisor/services and visible readiness marker; retain the exact media image hash and serial/video evidence. Any unexpected internal-disk selection, firmware/EFI prompt, Secure Boot/key prompt, storage write request or unexplained hardware fault aborts the attempt.

The HP target is not hardware-qualified merely because Linux currently boots on it. SMP, DMA/IOMMU, MSI/MSI-X interrupt remapping and all device drivers remain separate qualification gates.

### Constraints that apply to every gate

- HIOS remains a native bare-metal OS; no VM-based OS composition and no Docker.
- QEMU is a disposable development/test emulator only; it is not part of the HIOS runtime architecture.
- Do not install packages or modify the owner's Kali environment as part of this plan.
- Do not touch physical disks, EFI state, firmware or Secure Boot configuration without the separate explicit approval described above.
- Report exactly what was built, tested, simulated, proved, reviewed and left untested. Do not transfer upstream seL4 proof claims to the modified kernel, HIOS services, boot chain or hardware.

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
- [ ] Obtain owner approval for a physical HP boot only after a tested recovery path exists. No physical boot is authorised yet.

## Phase 3 — HIOS native service foundation

- [x] Audit the pinned seL4 17.0.0 x86 initial-task entry, fixed initial CNode slots, BootInfo extras and mixed RAM/device untyped handoff. Record the source-level requirements and parser/authority test gates in [SEL4-17.0.0-BOOTINFO-AUDIT.md](research/SEL4-17.0.0-BOOTINFO-AUDIT.md). This source audit preceded prototype 0; it does not approve a public ABI or capability delegation.
- [x] Add a host-side metadata decoder for the pinned classic x86_64 BootInfo layout in `tools/hios_bootinfo.py`, including bounded x86 MBMMAP payload parsing, with 53 synthetic positive/negative/property tests in `tests/test_hios_bootinfo.py`; host CI [run #31](https://github.com/alexalxandrov/HIOS/actions/runs/50678650004) passed all tests. This does not parse a captured live BootInfo frame or validate actual CNode slot contents/rights.

- [x] Cross-check `tools/hios_bootinfo.py`'s default `max_untyped_caps=230` against generated X64 CMake and header configuration; QEMU build-profile [run #28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694) confirmed both are 230. The live BootInfo reports 95 descriptors.
- [x] Build and run bootstrap prototype 0 under disposable x86_64 PC99 QEMU; [runs #25](https://github.com/alexalxandrov/HIOS/actions/runs/50677422023), [#28](https://github.com/alexalxandrov/HIOS/actions/runs/50678294694) and post-merge main [#29](https://github.com/alexalxandrov/HIOS/actions/runs/50678974003) passed and captured the BootInfo summary plus readiness marker. PR #8 is merged. This validates only initial-task entry and bounded metadata checks.
- [x] Validate the isolated service/resource foundation in stacked Draft PRs #25–#27: child ELF, separate CSpace/VSpace/ASID, per-service Untyped ownership and selective revocation. Prototype 7 [run #51332208662](https://github.com/alexalxandrov/HIOS/actions/runs/51332208662) passed ten independent cold QEMU boots.
- [x] Validate independent client restart while the original server stays alive in Draft PR #28. Prototype 8 [run #51334464535](https://github.com/alexalxandrov/HIOS/actions/runs/51334464535) passed ten cold boots and a recovery PING through the original server.
- [x] Validate the shared service/fault event Endpoint and finite MessageInfo/badge dispatcher in Draft PR #29. Prototype 9 [run #51336315466](https://github.com/alexalxandrov/HIOS/actions/runs/51336315466) passed ten cold boots for both fault and no-fault sequences.
- [ ] Review/approve the dedicated persistent-supervisor TCB and bootstrap-guardian architecture proposal in Draft PR #30; ADR-0002 remains PROPOSED.
- [ ] Implement a resident supervisor task/event loop and logging/health services, then reach F1 in disposable QEMU.
- [ ] Build and qualify the UEFI/Multiboot external-media artifact under QEMU + OVMF; do not select GRUB2 until UEFI/lockdown/signature/rollback/recovery tests pass.
- [x] Add a host-only non-mutating untyped inventory and RAM-candidate ranking model; device untypeds are excluded and 53 host tests pass.
- [x] Validate one object-specific retype in disposable QEMU: one 16-byte Endpoint from a non-device untyped; negative checks cover undersized Untyped, insufficient memory, device source and occupied destination. [Run #40](https://github.com/alexalxandrov/HIOS/actions/runs/50680747218) passed, with repeat runs #43 and #44 and post-merge main run #45 also passing. Merged to `main` by [PR #9](https://github.com/alexalxandrov/HIOS/pull/9). This is not a general allocator and does not expose freeIndex or prove capability rights.
- [x] Implement and validate the owner-approved child CNode/TCB authority experiment: 16-slot CSpace, one Endpoint minted with `seL4_CanWrite`, shared VSpace, zero-word IPC and explicit cleanup/revocation. Nine successful feature-branch native-build/disposable-QEMU runs: [#50](https://github.com/alexalxandrov/HIOS/actions/runs/50683266072), [#56](https://github.com/alexalxandrov/HIOS/actions/runs/50683655953)–[#61](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572), [#63](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973) and [#64](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032). Merged through PR #10. Post-merge `main` QEMU [run #66](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407), attempt 2, passed on merge commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`; artifact [17390671441](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407/artifacts/17390671441). This is CSpace separation only, not memory isolation.
- [ ] Define typed IPC, asynchronous notifications, cancellation, queue limits and service lifecycle.
- [ ] Define the device/resource manager boundary and HIOS-native driver contracts.
- [ ] Define block-device IPC, NVMe service and storage ownership.
- [ ] Build VFS and first read-only filesystem.
- [ ] Build USB discovery and HID-only input path after xHCI/IOMMU qualification.
- [ ] Build the basic network service and network stack.
- [ ] Build UEFI GOP framebuffer, software display service and input broker.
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
