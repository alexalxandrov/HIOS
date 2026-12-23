# HIOS roadmap

Status: **KERNEL FOUNDATION ACCEPTED — QUALIFICATION IN PROGRESS**. Standalone seL4 is the selected kernel (ADR-0001). Bootstrap prototypes 0, 1 and 2 are merged to `main`; prototype 2 has nine successful native-build/disposable-QEMU runs. Its child CSpace is separate, but parent and child share a VSpace, so it is not memory isolation, a sandbox or a production service. No HIOS service manager, driver, desktop or physical boot has been completed.


## Immediate execution sequence — owner decision, 2026-12-23

This section records the agreed order from the current bootstrap prototypes to the first meaningful HIOS boot and, much later, a possible physical boot. It is an execution gate, not a claim that any future stage is implemented or qualified.

### Gate 0 — close the current isolation prototype

The current implementation work is on [PR #25](https://github.com/alexalxandrov/HIOS/pull/25), branch `feature/child-vspace-isolation-prototype`. As of this decision, PR #25 is still open and draft; its branch contains work beyond the old PR title/body, so its description and linked status documents must be reconciled with the actual source before review/merge.

Before treating this gate as complete:

- Review the child ELF, separate CSpace/VSpace/ASID mappings, explicit shared-frame boundary, two-service IPC checks, fault containment and teardown as one coherent prototype.
- Refresh PR #25's title/body and the branch's status/research documents so they describe what the source and CI actually test. Preserve the distinction between one-shot test services and persistent OS services.
- Recheck the current PR-head CI and retained evidence. The latest checked hosted run at the time of this decision was [run #51287555614](https://github.com/alexalxandrov/HIOS/actions/runs/51287555614), which passed its native build and disposable-QEMU job. Recheck live Actions before merge; this link is evidence for that exact run, not a standing guarantee.
- Keep the kernel-modification caveats explicit: the NX/Execute/W^X changes are an HIOS-modified, not upstream-verified kernel; the current W^X rule is per mapping, not a global physical-frame alias policy; the initial task mapping is still RWX; and matching l4v model/C-refinement work remains outstanding.
- Do not infer a public ABI, general allocator, scheduler, persistent service manager, driver model, SMP, DMA/IOMMU or hardware qualification from this prototype.

### Gate 1 — implement a persistent root supervisor and service manager

After Gate 0 is reviewed and merged, replace the disposable two-service experiment with a deliberately small persistent lifecycle manager. Its design and threat boundary must be reviewed before it becomes a general system contract.

Minimum engineering scope:

- Create/start a service in a fresh, least-authority CSpace and VSpace; define explicit service identity and generation.
- Delegate only the endpoints, notification rights and shared-memory frames required for that service.
- Define typed, versioned, bounded IPC, including message/descriptor size limits, queue/back-pressure policy, timeout/cancellation semantics and malformed-message rejection.
- Track service health and fault events; distinguish expected shutdown from crash, fault and protocol violation.
- On stop or fault, quiesce the service, revoke delegated authority, reclaim its address-space resources and invalidate stale generations before reuse.
- Implement controlled restart only after teardown is complete; add bounded memory/CPU/resource accounting and fail-closed behaviour when limits are reached.
- Test start/stop, valid and invalid IPC, stale-generation rejection, peer-private memory faults, service crash, cleanup, restart, stale-capability rejection and resource-limit failure.

This gate does not automatically accept ADR-0002 or approve a permanent public ABI. Any lasting architecture decision remains subject to its ADR and owner review.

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

### Gate 4 — possible physical boot, only after explicit authorization

**No physical boot is authorized by this plan.** It may be considered only after Gates 0–3 are complete, the recovery path has been tested, and the owner gives separate explicit approval for the specific operation.

The first physical experiment must use external USB or external SSD media and preserve the existing Kali/internal NVMe installation. No repartitioning, internal-disk writes, bootloader installation, EFI-variable changes, firmware changes, Secure Boot-key changes or package installation are permitted without separate explicit authorization.

Before enabling physical hardware, separately resolve the Target 001 qualification gaps: CPU/platform startup behaviour, memory map and interrupt handling, and especially DMA/IOMMU isolation and the seL4 17.0.0 MSI/MSI-X interrupt-remapping limitation. DMA-capable devices remain excluded or disabled until their isolation path is demonstrated. The HP target is not qualified merely because Linux currently boots on it.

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
- [ ] Complete the full HIOS bootstrap/root-task prototype and two genuinely isolated services before accepting ADR-0002; follow [the detailed bootstrap prototype plan](research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md). Prototypes 0 and 1 are merged by PRs #8 and #9. Prototype 2 is owner-approved and validated in PR #10, with nine successful QEMU runs; it proves CSpace separation and IPC under a shared VSpace only. A distinct VSpace/ASID, separate mappings, independent fault containment, service lifecycle, restart generations and bounded shared-memory tests remain outstanding.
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
