# HIOS roadmap

Status: PROPOSED. Work is gated by evidence and owner decisions. Research syntheses are not independent-agent deliverables unless explicitly stated; none of the ADRs below has been accepted.

## Phase 0 — repository and target inventory

- [x] Establish project charter and agent rules.
- [x] Establish donor/reference policy.
- [x] Collect target HP hardware inventory from Kali Linux (owner-provided read-only reports, 2026-12-20).
- [x] Review the report and create a sanitized engineering summary; raw reports remain local and are not committed.
- [x] Identify the reported HP model, CPU, OS-visible RAM, board/firmware identifiers, GPU, storage, network, Wi-Fi, USB controllers, audio, TPM, IOMMU observations, Secure Boot state, and boot mode; see PLATFORM_TARGET_001.md.
- [x] Add read-only development-environment inventory collector; output remains local and Git-ignored.
- [ ] Collect available compilers, build tools, emulator/UEFI firmware, CPU feature flags and free space with tools/collect-dev-environment.sh.
- [ ] Record remaining constraints: spare test disk/USB, firmware access and a tested physical recovery path. Current Kali storage free-space values are not a reserved build allocation.
- [ ] Confirm sufficient free space for pinned L4Re and seL4 worktrees/build directories before fetching or compiling either candidate.

## Phase 1 — architecture research and decision records

- [x] Establish initial source-based comparison notes for seL4, L4Re/Fiasco, NOVA, HelenOS and Redox.
- [x] Complete preliminary source-based synthesis for Tracks A (kernel), B (component OS/IPC), C (Target 001 drivers), D (ReactOS/NT), E (security/DMA/boot), and F (critical feasibility review). Reports A/B/C/D/E/F are same-session syntheses, not six independent agent outputs.
- [x] Study QNX resource-manager and restartability concepts as a reference.
- [x] Study ReactOS NT subsystem boundaries and a sample of per-file licensing/provenance.
- [x] Create an initial Linux/FreeBSD/other donor survey for Target 001. Full driver dependency closure and hardware validation remain open.
- [x] Draft initial HIOS-native ABI/IPC principles; final wire format, kernel objects and syscalls remain undecided.
- [x] Draft proposed ADRs for kernel, native ABI/IPC, driver model, DMA/IOMMU, and graphics/input. They remain PROPOSED, not owner-approved.
- [x] Add a matched native prototype comparison plan for public L4Re/Fiasco, standalone seL4 and optional Microkit evaluation.
- [ ] Study Genode as reference-only; record lessons without adopting its code or subsystems.
- [ ] Obtain genuinely independent blind reviews for research Tracks A–F; GitHub issues are work orders and do not start autonomous agents.
- [ ] Pin L4Re manifest and every resolved component SHA; pin seL4 sel4test manifest and all project revisions.
- [ ] Build and test both candidates in separate QEMU TCG workspaces using identical acceptance gates.
- [ ] Record the exact CPU flags required by Microkit x86_64 generic before attempting that optional comparison.
- [ ] Decide first boot path and minimum hardware target after matched evidence.
- [ ] Obtain owner decisions on ADRs before committing to major implementation choices.

## Phase 2 — development environment and bring-up

- [ ] Reproducible cross-toolchain and SDK.
- [ ] Emulator-based boot tests (emulation is a development tool, not a target VM architecture).
- [ ] UEFI boot path and recoverable image for each compared candidate.
- [ ] Serial/debug console and structured logging.
- [ ] Physical memory map, CPU topology, interrupt controller, timer and SMP discovery.
- [ ] ACPI table parsing and read-only PCI enumeration.
- [ ] DMAR/VT-d parsing and emulator IOMMU tests before physical device bus mastering.
- [ ] Minimal native service manager and capability/IPC prototype.
- [ ] Native HP boot only after a safe recovery path and separate owner approval.

## Phase 3 — essential native services

- [ ] Capability/authority management.
- [ ] Typed IPC, asynchronous notifications, cancellation and service lifecycle.
- [ ] Block-device interface and storage service.
- [ ] VFS and first read-only filesystem.
- [ ] USB host stack and safe device discovery.
- [ ] Basic network interface and network stack.
- [ ] Input broker and framebuffer/display service.
- [ ] Isolated driver framework and restart tests.

## Phase 4 — security foundation

- [ ] Secure/measured boot design.
- [ ] Key management and recovery.
- [ ] File quarantine and object identity.
- [ ] Content inspection services with parser isolation.
- [ ] Execution policy separate from scan verdicts.
- [ ] Integrity verification and signed updates.
- [ ] Tamper-evident audit.
- [ ] Fail-closed and recovery testing.

## Phase 5 — usable desktop

- [ ] Native display server/compositor using software rendering first.
- [ ] Window management and input routing.
- [ ] Terminal and file manager.
- [ ] Settings and security status interface.
- [ ] Audio.
- [ ] Basic native SDK and applications.
- [ ] GPU acceleration only after a stable framebuffer fallback and DMA model.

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
- [ ] Evaluate ReactOS/Wine user-mode Win32 compatibility as a separate subsystem; no WDM .sys compatibility in the initial architecture.
- [ ] Fuzzing, static analysis, code review and security testing.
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
