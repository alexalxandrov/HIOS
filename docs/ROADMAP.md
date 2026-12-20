# HIOS roadmap

Status: PROPOSED. Work is gated by evidence and owner decisions.

## Phase 0 — repository and target inventory

- [x] Establish project charter and agent rules.
- [x] Establish donor/reference policy.
- [x] Collect target HP hardware inventory from Kali Linux (owner-provided read-only reports, 2026-12-20).
- [x] Review the report and create a sanitized engineering summary; raw reports remain local and are not committed.
- [x] Identify the reported HP model, CPU, OS-visible RAM, board/firmware identifiers, GPU, storage, network, Wi-Fi, USB controllers, audio, TPM, IOMMU observations, Secure Boot state, and boot mode; see PLATFORM_TARGET_001.md.
- [ ] Identify available development tools without installing or changing the host.
- [ ] Record remaining constraints: spare disk/USB, firmware access, and a tested recovery path. Current Kali storage free-space figures are documented but are not a reserved build allocation.

## Phase 1 — architecture research and decision records

- [ ] Complete six independent research tracks (A–F) listed in docs/research/README.md and GitHub issues #1–#6.
- [x] Establish initial source-based comparison notes for seL4, L4Re/Fiasco, NOVA, HelenOS and Redox in docs/research/PRELIMINARY-COMPARISON.md.
- [ ] Compare seL4, NOVA, Fiasco.OC/L4Re, custom-kernel options, and other relevant microkernel approaches.
- [ ] Study Genode as reference-only; record lessons without adopting its code or subsystems.
- [ ] Study QNX service/resource-manager and restartability concepts.
- [ ] Study ReactOS subsystem boundaries and per-file license/provenance.
- [ ] Study Linux/FreeBSD/NetBSD/OpenBSD driver-porting options for the exact target hardware.
- [ ] Define native HIOS ABI and IPC principles.
- [ ] Decide first boot path and minimum hardware target.
- [x] Draft initial proposed ADRs for kernel, native ABI/IPC, driver model, DMA/IOMMU, and graphics/input. (They remain PROPOSED, not owner-approved.)
- [ ] Obtain owner decisions on ADRs before committing to major implementation choices.

## Phase 2 — development environment and bring-up

- [ ] Reproducible cross-toolchain and SDK.
- [ ] Emulator-based tests for early bring-up (emulation is a development tool, not a target VM architecture).
- [ ] Native boot on target hardware when a safe recovery method exists.
- [ ] Serial/debug console and structured logging.
- [ ] Physical memory map, CPU topology, interrupt controller, timer, SMP discovery.
- [ ] PCI enumeration and safe device inventory.
- [ ] Minimal native service manager.

## Phase 3 — essential native services

- [ ] Capability/authority management.
- [ ] IPC and service lifecycle.
- [ ] Block-device interface and storage service.
- [ ] VFS and first read-only filesystem.
- [ ] USB host stack and safe device discovery.
- [ ] Basic network interface and network stack.
- [ ] Input and framebuffer.
- [ ] Isolated driver framework and restart tests.

## Phase 4 — security foundation

- [ ] Secure/measured boot design.
- [ ] Key management and recovery.
- [ ] File quarantine and object identity.
- [ ] Content inspection services with parser isolation.
- [ ] Execution policy and application sandbox.
- [ ] Integrity verification and signed updates.
- [ ] Tamper-evident audit.
- [ ] Fail-closed and recovery testing.

## Phase 5 — usable desktop

- [ ] Native display server/compositor.
- [ ] Window management and input routing.
- [ ] Terminal and file manager.
- [ ] Settings and security status interface.
- [ ] Audio.
- [ ] Basic native SDK and applications.
- [ ] GPU acceleration after a stable fallback path.

## Phase 6 — source-based software ecosystem

- [ ] Package recipe format.
- [ ] Dependency solver.
- [ ] Isolated source builds.
- [ ] Provenance and license registry.
- [ ] Reproducible build verification.
- [ ] Signed package repository and rollback controls.
- [ ] Application permission profiles.

## Phase 7 — compatibility and hardening

- [ ] Selective Linux/BSD driver coverage.
- [ ] Optional POSIX compatibility layer.
- [ ] Evaluate ReactOS-derived Win32/NT user-mode compatibility as a separate subsystem.
- [ ] Fuzzing, static analysis, code review, security testing.
- [ ] Independent review of the trusted computing base.
- [ ] Documented hardware qualification.

## Definition of done for each phase

A phase is complete only when:
- source and design decisions are documented;
- tests are reproducible;
- known limitations are explicit;
- no unreviewed donor code is present;
- no unsupported security claims are made;
- the owner has reviewed the result.

## Phase 0 — repository and target inventory

- [x] Add read-only development-environment inventory collector; output remains local and Git-ignored.
- [ ] Collect available compilers, build tools, emulator/UEFI firmware, CPU feature flags and free space with tools/collect-dev-environment.sh.
- [ ] Confirm there is sufficient free space for pinned L4Re and seL4 worktrees/build directories before fetching or compiling either candidate.

## Phase 1 — architecture research and decision records

- [x] Add a matched native prototype comparison plan for public L4Re/Fiasco, standalone seL4 and optional Microkit evaluation: docs/research/PROTOTYPE-COMPARISON-PLAN.md.
- [ ] Pin L4Re manifest and every resolved component SHA; pin seL4 sel4test manifest and all project revisions.
- [ ] Build and test both candidates in separate QEMU TCG workspaces using identical acceptance gates.
- [ ] Record the exact CPU flags required by Microkit x86_64 generic before attempting that optional comparison.
