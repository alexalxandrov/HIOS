# HIOS

**HIOS is an independent, native, bare-metal operating-system research and development project.**

**Physical milestone (2026-12-23):** the owner confirmed that an earlier main-branch image booted on physical Target 001, including the enlarged 2× GOP diagnostics panel and final idle-loop checkpoint. That result predates the latest Supervisor/resource-ledger and multi-page RX changes. The current image now passes 10/10 QEMU and 10/10 UEFI/OVMF cold boots and is ready for a new physical Target 001 retest; do not treat the older boot as qualification of the current image.

**Historical engineering snapshot (2026-12-26):** main includes PRs #96, #98, #106–#115. The Stage 1 Tahoe-inspired desktop shell remains intact. Stage 2 includes GF-1 antialias/A8 text, GF-2 bounded polygon/cubic-path rasterization and rounded Liquid Glass blur clipping, plus the host-tested Input Broker and USB HID boot-report decoders. PR #107 adds X64 executable-frame sealing and GOP device Execute denial; PR #112 adds debug-build readback of the effective GOP leaf PTE and live PAT UC entry. PR #115 adds a 1–8-page RX PT_LOAD contract for child and service images, per-frame staging/sealing/mapping, dynamic resource quotas and a switchable child Debug/Release build profile. Exact-head validation passed 112 Python tests, 18 C ELF checks, 10/10 independent QEMU cold boots and 10/10 independent UEFI/OVMF cold boots. OVMF verified GOP, Stage 1 desktop, PTE XD/UC audit, Display health and resource accounting on every cold boot. The reproducible 128 MiB raw GPT/FAT32 UEFI image is available from [workflow run #51991471724](https://github.com/alexalxandrov/HIOS/actions/runs/51991471724); its exact source is `d3dafd6c36220880038c635176dffe77b89fc3e0` and image SHA-256 is `97d6e0913aaf6fde561ac36ec7f5b83a21b9bb802c017ccebb9b370e19c38aae`. The image is unsigned and not Secure Boot qualified. The integrated Display control-plane TCB from PR #111 has its own CSpace/VSpace/ASID, private IPC page and response Notification, but has **zero GOP/framebuffer/device-memory capabilities**; Bootstrap remains the scanout writer. ADR-0011 authorizes carefully reviewed XNU/macOS/Darwin donor use and an XNU-inspired diagnostics direction; the GOP PTE marker is an initial structured event, not a complete KDEBUG-style logging subsystem. Formal proof execution was skipped, the root-task image remains an explicit RWX bootstrap exception, and physical Target 001 retest is the immediate next gate.

The goal is to design and build a security-first, general-purpose desktop OS by combining carefully selected ideas and ported implementations from established operating systems, while keeping one coherent native architecture, ABI, security model, and user experience.

This is **not** a Linux distribution, a Qubes-like VM workstation, or a Genode fork.

## Non-negotiable project direction

- **Native execution, no VM-based OS composition.** The target system runs its kernel, system services, drivers, graphics stack, and applications natively. Virtual machines are not the architecture or a required compatibility layer.
- **Own system design.** HIOS owns its architecture, system contracts, security policy, user experience, and integration decisions.
- **Accepted kernel foundation: standalone seL4.** ADR-0001 is ACCEPTED. HIOS owns the service graph, ABI, IPC policy, drivers, desktop and security services around the seL4 kernel. This does not imply that the target laptop, SMP, IOMMU, boot chain or complete HIOS system is verified.
- **Universal donor strategy.** Any OS — explicitly including Windows and macOS/Darwin as full participants — may contribute ideas, code fragments, large code sections or complete components. Direct copying and adaptation are allowed where exact licensing permits. No OS is excluded by name; all imports require provenance, dependency, license and security review.
- **No donor is categorically reference-only.** Genode, ReactOS, Windows, macOS/Darwin (including XNU), Linux, BSD and other systems may all be evaluated for code and component reuse. Donor eligibility does not imply automatic acceptance or license permission. XNU-inspired engineering and kernel diagnostics are explicitly approved under [ADR-0011](docs/adr/0011-xnu-donor-and-kernel-diagnostics.md); code imports still require exact-file provenance, license, dependency and security review.
- **Whole-repository security review.** Every existing and new source line and component is in scope; vulnerabilities must be fixed or explicitly dispositioned. Existing code is not grandfathered.
- **Security is architectural.** File scanning is not a substitute for isolation, least privilege, integrity enforcement, secure update, and fail-closed policy.
- **Compile everything during installation.** Every program and component, including system components, must be compiled from authenticated, pinned source during installation. Maximum practical debugging is the default, with symbols, diagnostics, assertions and applicable sanitizers retained.
- **Hardware-first validation.** The initial target is the owner's actual x86_64 HP machine. Hardware facts must be collected from the installed Kali Linux environment and stored as a reviewed inventory artifact.

## Current status

## Desktop fidelity requirement — macOS Tahoe 26 Dark

**This is a product acceptance criterion, not an aesthetic direction: the HIOS desktop must be visually and interactively indistinguishable from the corresponding macOS Tahoe 26 Dark experience**, within HIOS's native architecture, security and legal boundaries. "macOS-inspired", "Apple-like", "Liquid Glass aesthetic", "similar visual language", visual polish or subjective attractiveness are not substitutes for fidelity and must not be used as acceptance criteria.

The controlling specification and reference procedure is [the macOS Tahoe 26 fidelity requirement](docs/research/HIOS-APPLE-LIKE-DESKTOP-EXPERIENCE-TARGET.md). For every implemented surface and meaningful state:

- Compare HIOS with a real, matching macOS Tahoe 26 Dark reference at the same effective resolution, scaling and UI state. Record the reference build/device/settings.
- Measure and inspect geometry, spacing, typography, icons, colors, opacity, blur, shadows, materials, animation and interaction states. Preserve aligned captures, overlays/difference images and pixel/perceptual metrics such as SSIM where applicable.
- Verify behavior, not merely appearance: pointer/keyboard routing, hover/focus/pressed/disabled states, transitions, controls, dialogs, error/empty states and actual state changes must be exercised. A screenshot file existing is not proof that the expected UI state was reached.
- Mark missing reference data or uninspected results **NOT MEASURED** / **UNVERIFIED**. Host tests, mockups, generated screenshots or a successful boot do not alone establish visual fidelity.
- Use original or properly licensed assets and fonts. Do not copy proprietary Apple material or use private Apple APIs without verified rights. Never weaken HIOS security or impersonate Apple services to match the reference.

Keep HIOS dark-only unless the owner changes that decision. A component is not accepted because it looks attractive or broadly resembles macOS; acceptance depends on measured correspondence to the pinned reference.


**Historical snapshot (2026-12-24):** At that point, `main` was `3e503c5734432e321096a531df0c021cf70cb216`. Standalone seL4 was the accepted kernel foundation, and the repository contained a bootable bootstrap prototype, a resident Supervisor startup rollback prototype, a bounded software graphics/material layer, and two read-only filesystem paths.

**Graphics (historical 2026-12-26 snapshot):** the existing CPU software graphics core (PR #66) is extended by merged PR [#69](https://github.com/alexalxandrov/HIOS/pull/69) and [#71](https://github.com/alexalxandrov/HIOS/pull/71). The new material primitive provides bounded box blur, dark tint, rounded clipping, border and top reflection. The controlling product requirement is **visual and interaction fidelity indistinguishable from macOS Tahoe 26 in its dark appearance**; this is a measured replication target, not an aesthetic/inspiration reference. See [the macOS fidelity requirement](docs/research/HIOS-APPLE-LIKE-DESKTOP-EXPERIENCE-TARGET.md). HIOS remains dark-only. This is not a desktop shell, window manager, display/scanout service, GPU driver or physical display qualification.

**Storage/filesystems:** merged PR #67 provides the read-only block/GPT foundation, an optional ext2 parser and an experimental bounded ext2 VFS-style path layer. Merged PR [#70](https://github.com/alexalxandrov/HIOS/pull/70) adds patched FatFs R0.16 as a GPT-selected, FAT32 read-only backend. It is image-backed and tested using a synthetic GPT/FAT32 disk. It is not yet connected to a generic capability-gated VFS IPC service and is not a physical NVMe/AHCI/USB driver. ExFAT, long filenames and writes are disabled; the permanent writable root filesystem remains undecided.

**Validation on exact PR heads:** graphics host tests, shared Python tests and disposable QEMU passed for #69/#71; storage host tests, ASan/UBSan, CMake/CTest, shared Python tests and disposable QEMU passed for #70. These results validate host/emulator prototypes, not the complete OS or Target 001 hardware.

**Open work in the 2026-12-26 snapshot:** desktop shell/window manager, display and input services, capability-gated VFS IPC service, directory handles and concurrency, physical block devices, PCI/DMA/IRQ/IOMMU qualification, SMP, Secure Boot/measured boot, production Guardian execution, networking, signed updates and whole-system security review. The owner-reported 2026-12-23 physical bootstrap milestone remains limited to the earlier image; the current accumulated main image still requires a separately controlled physical retest.

This is an architectural and prototype status, not a claim that a production kernel configuration or complete operating system has already been built or validated.

- The upstream seL4 17.0.0 release is the initial qualification baseline. Test and proof manifest revisions, all transitive source commits and a read-only source-lock verifier are recorded in [SEL4-17.0.0-SOURCE-LOCK.md](docs/research/SEL4-17.0.0-SOURCE-LOCK.md) and [tools/verify-sel4-source-lock.sh](tools/verify-sel4-source-lock.sh). The pinned test manifest has been synced and built on a disposable GitHub-hosted runner; trusted-key signature verification and a final immutable toolchain lock remain open.
- HIOS will implement its own native system manager, ABI, IPC contracts, capability-allocation policy, driver services, storage/network/graphics stack and desktop.
- Application ecosystem direction is documented in [ADR-0006](docs/adr/0006-application-runtime-and-packages.md) (**ACCEPTED — DIRECTION; IMPLEMENTATION DETAILS OPEN**): native HIOS apps first, binary-first/source-capable HPM, constrained recipes, transactional updates, and optional isolated WASM/WASI, POSIX/Linux, Win32 and later Darwin compatibility. No compatibility ABI or package CLI is approved yet.
- L4Re/Fiasco is no longer the primary candidate. It remains a reference and conditional fallback only if qualification reveals a blocking seL4 limitation.
- Microkit/CAmkES/MCS are not implicitly selected; optional evaluation is separate from the standalone seL4 decision.
- Formal assurance remains narrow: X64 has C-level functional-correctness proof only, not the high-level integrity/confidentiality proofs available on some other architectures. The pinned l4v source audit confirms that X64 C refinement excludes `Fastpath_C`, while `X64_verified.cmake` sets `KernelFastpath=ON`. The successful [generated-build audit](https://github.com/alexalxandrov/HIOS/actions/runs/50647013866) confirmed `CONFIG_FASTPATH=1` and both syscall-entry fastpath call sites in the upstream preprocessed kernel; a separate `KernelFastpath=OFF` build removed the macro and both call sites. This is configuration/preprocessed-source evidence, not binary verification or proof of the fastpath. See [SEL4-17.0.0-X64-PROOF-MAP.md](docs/research/SEL4-17.0.0-X64-PROOF-MAP.md). seL4 17.0.0 also lacks VT-d IOMMU interrupt remapping for MSI/MSI-X, and lists only Intel Q35 Express and Intel 5500 as tested VT-d chipsets. IOMMU translation, startup, SMP, boot chain, drivers, HIOS services and Target 001 therefore require separate assessment. The same release offers no x86 timing or microarchitectural-channel guarantees; dynamic HIOS workloads need an explicit co-residency and SMT risk policy. The pinned l4v 17.0.0 tree also excludes `SimplExportAndRefine` and `AsmRefine` for X64 and has no X64 SydTV architecture exporter; there is no X64 formal binary-verification path in this release. A CRefine pass will not prove the linked `kernel.elf`.
- Diagnostic CRefine workflow changes were merged through [PR #7](https://github.com/alexalxandrov/HIOS/pull/7), commit [e3aa0fc](https://github.com/alexalxandrov/HIOS/commit/e3aa0fc2e05d33b5a68e00b4e6c7eb853a916ae6). Legacy [run #22](https://github.com/alexalxandrov/HIOS/actions/runs/50661948723) remains in its CRefine step without readable live logs. Diagnostic [run #23](https://github.com/alexalxandrov/HIOS/actions/runs/50670329015) entered the verbose regression/CRefine workflow step at 19:44:09 UTC; its active job-log endpoint still returns `BlobNotFound`, so the inner test and theorem result are unknown. Both runs were rechecked at 2026-12-20 21:18 UTC and remained `in_progress` in the exact X64 CRefine step; live job logs were unavailable, so the inner test and theorem result remain unknown. Neither has a theorem result. See [docs/STATUS.md](docs/STATUS.md).
- HIOS's proposed bootstrap, capability, dynamic-process, IPC and scheduling model is under study in [SEL4-SYSTEM-CONSTRUCTION.md](docs/research/SEL4-SYSTEM-CONSTRUCTION.md); ADR-0002 remains PROPOSED.
- The pinned x86 initial-task / BootInfo and mixed untyped-capability model is audited in [SEL4-17.0.0-BOOTINFO-AUDIT.md](docs/research/SEL4-17.0.0-BOOTINFO-AUDIT.md). [PR #8](https://github.com/alexalxandrov/HIOS/pull/8) merged prototype 0: a HIOS-owned root task that reads BootInfo and emits its readiness marker under disposable QEMU. The host-only metadata decoder in [tools/hios_bootinfo.py](tools/hios_bootinfo.py) has 53 synthetic unit/property tests. Prototype 1 was merged by [PR #9](https://github.com/alexalxandrov/HIOS/pull/9); its one-object Endpoint retype and negative tests remain historical evidence for the initial capability-allocation path. These prototypes were extended by the later cumulative bootstrap integrated through PR #32; do not apply the early "no child task/service/physical boot" limitation to the current main branch.

Prototype 2 is merged into `main` through [PR #10](https://github.com/alexalxandrov/HIOS/pull/10), squash commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`. Nine native-build/disposable-QEMU runs passed: first end-to-end [#50](https://github.com/alexalxandrov/HIOS/actions/runs/50683266072), hardened repeats [#56](https://github.com/alexalxandrov/HIOS/actions/runs/50683655953), [#57](https://github.com/alexalxandrov/HIOS/actions/runs/50683898633), [#58](https://github.com/alexalxandrov/HIOS/actions/runs/50684103223), [#59](https://github.com/alexalxandrov/HIOS/actions/runs/50684325368), [#60](https://github.com/alexalxandrov/HIOS/actions/runs/50684508786), [#61](https://github.com/alexalxandrov/HIOS/actions/runs/50684702572), final PR-head [#63](https://github.com/alexalxandrov/HIOS/actions/runs/50685154973), and repeat [#64](https://github.com/alexalxandrov/HIOS/actions/runs/50685378032). It creates one child TCB and a 16-slot CSpace, mints one Endpoint with `seL4_CanWrite`, verifies zero-word child-to-parent IPC, and checks cleanup/revocation. Parent and child share the initial VSpace and IPC-buffer mapping; this validates CSpace separation only, not memory isolation, a sandbox, or a production service. Post-merge main QEMU [run #66](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407), attempt 2, also passed on merge commit `62dcf5f431c75de27c3bfcf81f4c10c134728d89`; evidence artifact [17390671441](https://github.com/alexalxandrov/HIOS/actions/runs/50686654407/artifacts/17390671441). Exact evidence and limitations are in [CHILD-TCB-CSPACE-ISOLATION-PLAN.md](docs/research/CHILD-TCB-CSPACE-ISOLATION-PLAN.md).
- HIOS development uses a native, reproducible non-Docker toolchain; QEMU is allowed only for disposable development tests.

## Start here

Every human or AI contributor must read, in order:

1. [AGENTS.md](AGENTS.md) — mandatory rules for all agents.
2. [docs/STATUS.md](docs/STATUS.md) — dated active-state and next-task handoff.
3. [docs/PROJECT_CHARTER.md](docs/PROJECT_CHARTER.md) — scope and non-goals.
4. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — current architectural hypotheses and boundaries.
5. [docs/DONOR_POLICY.md](docs/DONOR_POLICY.md) — universal donor and code-reuse rules.
6. [docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md](docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md) — controlling security, provenance and compile-on-install policy.
7. [docs/security/AUDIT-COVERAGE.md](docs/security/AUDIT-COVERAGE.md) — repository-wide line-level security audit coverage and findings ledger.
8. [docs/THREAT_MODEL.md](docs/THREAT_MODEL.md) — security goals and assumptions.
9. [docs/ROADMAP.md](docs/ROADMAP.md) — staged work and decision gates.
10. [docs/PLATFORM_TARGET_001.md](docs/PLATFORM_TARGET_001.md) — sanitized HP target hardware profile.
11. [docs/adr/README.md](docs/adr/README.md) — proposed architecture decision records.
12. [docs/adr/0006-application-runtime-and-packages.md](docs/adr/0006-application-runtime-and-packages.md) — proposed application runtime and package architecture.
13. [docs/research/SEL4-17.0.0-UNTYPED-RETYPE-AUDIT.md](docs/research/SEL4-17.0.0-UNTYPED-RETYPE-AUDIT.md) — pinned untyped retype semantics and authority constraints.
14. [docs/research/ONE-OBJECT-RETYPE-EXPERIMENT.md](docs/research/ONE-OBJECT-RETYPE-EXPERIMENT.md) — validated prototype 1, evidence and limitations.
15. [docs/research/CHILD-TCB-CSPACE-ISOLATION-PLAN.md](docs/research/CHILD-TCB-CSPACE-ISOLATION-PLAN.md) — owner-approved, QEMU-validated Prototype 2; shared-VSpace boundary, test matrix and explicit limitations.
16. [docs/research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md](docs/research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md) — bootstrap acceptance gates and next service-isolation work.
17. [inventory/README.md](inventory/README.md) — hardware inventory instructions.
18. [docs/research/HIOS-STORAGE-AND-FILESYSTEM-IMPLEMENTATION-PLAN.md](docs/research/HIOS-STORAGE-AND-FILESYSTEM-IMPLEMENTATION-PLAN.md) — proposed storage, block-device, VFS and read-only filesystem implementation gates.
19. [docs/research/HIOS-APPLE-LIKE-DESKTOP-EXPERIENCE-TARGET.md](docs/research/HIOS-APPLE-LIKE-DESKTOP-EXPERIENCE-TARGET.md) — macOS Tahoe 26 primary UI reference and Apple-like desktop UX backlog.

Do not begin implementation based on assumptions that are not recorded in these documents. Update the relevant documentation when a decision is made.

Anyone changing the seL4 initial task, root CSpace, untyped allocator or service-authority handoff must also read [the pinned BootInfo audit](docs/research/SEL4-17.0.0-BOOTINFO-AUDIT.md) and [the bootstrap prototype plan](docs/research/HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md).

## Target platform status

Read-only hardware reports have been collected from Kali Linux on the owner's HP EliteBook x360 1030 G4. The sanitized engineering profile is maintained in [docs/PLATFORM_TARGET_001.md](docs/PLATFORM_TARGET_001.md).

The raw reports remain local and are ignored by Git. Do not publish them without explicit review. Hardware-specific implementation must use the platform profile and distinguish Linux-observed behaviour from HIOS validation.

See [inventory/README.md](inventory/README.md) for collector details and privacy guidance.


## Research program

The six parallel research tracks and agent instructions are indexed in [docs/research/README.md](docs/research/README.md). Each track has a ready-to-delegate GitHub issue. Research tasks do not authorize code imports or architecture decisions.

## Repository status labels

Use these labels in documentation and issues:
- **PROPOSED** — idea only; not approved.
- **RESEARCHING** — evidence is being collected.
- **DECIDED** — owner-approved architectural decision.
- **IMPLEMENTING** — code is actively being written.
- **VALIDATED** — tested on the documented hardware/configuration.
- **REJECTED** — explicitly not selected; record why.

No contributor or agent may silently turn a PROPOSED choice into a DECIDED one.


## Universal donor, security and source-build policy

The controlling owner-directed policy is [Universal donor, security-audit and source-build policy](docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md). HIOS may combine the best suitable code and techniques from any OS, including direct copying of complete components where legal. Security review covers the entire codebase, including already implemented code. Every installed program and component is intended to be compiled during installation in the maximum practical debug profile. These are requirements, not claims that the complete audit or installation pipeline already exists.
