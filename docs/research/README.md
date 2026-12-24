# HIOS parallel research program

Status: RESEARCHING for remaining architecture, security and donor questions. Standalone seL4 is ACCEPTED as the primary kernel in ADR-0001 (2026-12-20). These work orders do not authorize implementation or code imports.

## Why parallelize

The kernel-family decision is settled: standalone seL4 is HIOS's primary kernel. Remaining work qualifies the exact configuration/platform and develops evidence about native services, donor-driver costs on Target 001, compatibility, licensing and end-to-end security. Independent reports should expose risks without silently reopening ADR-0001.

## Mandatory reading

Every agent must read, in order:
1. `/AGENTS.md`
2. `/README.md`
3. `/docs/PROJECT_CHARTER.md`
4. `/docs/ARCHITECTURE.md`
5. `/docs/DONOR_POLICY.md`
6. `/docs/THREAT_MODEL.md`
7. `/docs/PLATFORM_TARGET_001.md`
8. `/docs/ROADMAP.md`
9. Relevant ADRs in `/docs/adr/`

If any instruction conflicts, follow AGENTS.md and report the conflict.

## Work orders

| Track | Work order | Topic | Required output |
|---|---|---|---|
| A | [Kernel foundations](agent-briefs/AGENT-A-KERNELS.md) | Independently challenge selected seL4 foundation; proof/configuration/SMP/IOMMU risks; alternatives only as fallback evidence | Assurance review and disconfirming evidence |
| B | [Native component architectures](agent-briefs/AGENT-B-COMPONENT-OS.md) | HelenOS, Redox, QNX principles, native services | Service architecture comparison |
| C | [Target hardware drivers](agent-briefs/AGENT-C-DRIVERS.md) | Exact HP PCI/USB/I2C/GPU/NVMe/Wi-Fi devices | Driver source and porting matrix |
| D | [ReactOS and Windows ecosystem](agent-briefs/AGENT-D-REACTOS.md) | WDM, KMDF, NT, Win32, licensing | Selective reuse and compatibility report |
| E | [Platform security](agent-briefs/AGENT-E-SECURITY.md) | IOMMU, TPM, UEFI, DMA, file trust, failure modes | Security architecture and gaps |
| F | [Independent critical review](agent-briefs/AGENT-F-RED-TEAM.md) | Challenge the whole proposal | Risks, contradictions, simpler alternatives |

GitHub issues are the execution tickets for these work orders. Each ticket links its corresponding brief.

## Agent rules

- These are research tasks. Do not write kernel, driver, bootloader, or security-critical implementation code in this phase.
- Do not change ADR status or reopen the accepted kernel-family choice absent concrete blocking evidence. Configuration/framework recommendations must be separately scoped.
- Do not add Genode code, dependencies, or wholesale Genode subsystems. Genode is reference-only.
- No VM-based system composition. QEMU or another emulator may be used for research/testing only.
- Do not import source code while researching. Identify exact candidate files and licenses; request a separate import review.
- Prefer primary sources: official project documentation, upstream repositories, specifications, release notes, and papers.
- For every important claim, provide a URL and the date checked. Distinguish source fact, inference, and recommendation.
- Never assume that a Linux driver can be moved unchanged to a microkernel. Map its kernel dependencies.
- Never claim that seL4's proof automatically covers HIOS, its drivers, boot chain, IOMMU, services, or hardware.
- Do not publish raw host inventory or sensitive host data.
- Do not run privileged commands, modify Kali, change UEFI settings, flash firmware, or alter disks.
- Keep conclusions specific to Target 001 when relevant; clearly mark anything untested.

## Required report structure

Each agent report must contain:
1. Executive conclusion (maximum 10 bullets).
2. Scope and method.
3. Findings, with primary-source URLs and checked dates.
4. Target 001 relevance.
5. Porting/integration cost, with assumptions.
6. Security boundary and failure modes.
7. License/provenance concerns.
8. Unknowns and experiments required.
9. Recommendation with confidence level.
10. A short list of proposed ADR amendments (do not apply them).

## Independence and review

Agents should not read other agents' conclusions until they have completed their own first draft. Afterward, the critical-review agent (Track F) reviews all reports and identifies disagreements.

The owner makes all final architecture decisions. Research completion does not authorize implementation.

## GitHub execution tickets

| Track | Issue |
|---|---|
| A — kernel foundations | [#1](https://github.com/alexalxandrov/HIOS/issues/1) |
| B — component OS architecture | [#2](https://github.com/alexalxandrov/HIOS/issues/2) |
| C — Target 001 drivers | [#3](https://github.com/alexalxandrov/HIOS/issues/3) |
| D — ReactOS / Windows | [#4](https://github.com/alexalxandrov/HIOS/issues/4) |
| E — security / IOMMU / trust | [#5](https://github.com/alexalxandrov/HIOS/issues/5) |
| F — independent critical review | [#6](https://github.com/alexalxandrov/HIOS/issues/6) |

These are ready-to-delegate work orders. Creating an issue does not itself start an autonomous agent; an agent must be launched or assigned by the project owner using the chosen coding-agent workflow.
## Current report status

| Report | Status | Notes |
|---|---|---|
| [Target 001 driver survey](reports/REPORT-C-DRIVERS.md) | INITIAL / PARTIAL | Source-based synthesis added 2026-12-20. Not an independent-agent report, hardware validation, code-import approval, or completion of Issue #3. |

The report currently recommends GOP for first display, FreeBSD NVMe and xHCI as the first driver donor candidates, and FreeBSD native iwx as a later AX200 candidate subject to firmware and file-level licensing review. The observed xHCI IOMMU group includes Intel shared SRAM; do not assume function-level separation.

The preliminary comparison is historical context; ADR-0001 selects standalone seL4. Issue #3 remains open for deeper, independently checked driver/dependency analysis.


## seL4 initial-task and bootstrap audit

| Artifact | Status | Notes |
|---|---|---|
| [Pinned seL4 17.0.0 BootInfo / initial-task audit](SEL4-17.0.0-BOOTINFO-AUDIT.md) | SOURCE AUDIT COMPLETE / HOST DECODER IMPLEMENTED | Exact kernel commit `62e345c…`: initial task receives root CNode/global caps; `BootInfo.untyped` mixes device and non-device caps; extra x86 chunks are variable-length. The host decoder parses bounded x86 MBMMAP records; 53 synthetic/property tests pass in host CI run #31. Prototype 0 now reads BootInfo under QEMU; no capability allocation or service integration yet. |
| [Bootstrap and two-service prototype plan](HIOS-BOOTSTRAP-PROTOTYPE-PLAN.md) | PROTOTYPES 0–2 MERGED TO MAIN | Prototype 0 is merged by PR #8; prototype 1's Endpoint retype is merged by PR #9; prototype 2 is owner-approved and has nine successful native-build/disposable-QEMU runs, merged by PR #10. It validates one child TCB, a distinct CSpace, one attenuated Endpoint capability, child-to-parent IPC and cleanup/revocation under a shared VSpace. Separate VSpace/memory isolation, service lifecycle, restart generations and bounded shared memory remain open. ADR-0002 remains PROPOSED. |
| [One-object untyped retype experiment](ONE-OBJECT-RETYPE-EXPERIMENT.md) | QEMU VALIDATED / MERGED | PR #9 merged prototype 1. QEMU runs #40, #43, #44 and post-merge main #45 validate one 16-byte Endpoint retype and selected negative paths. This experiment itself does not implement an allocator or service; child TCB/CSpace work is tracked separately under PR #10. |
| [Child TCB and CSpace isolation plan](CHILD-TCB-CSPACE-ISOLATION-PLAN.md) | OWNER APPROVED / NINE QEMU PASSES | Prototype 2 first passed in run #50: child TCB, 16-slot CSpace, one Endpoint minted with `seL4_CanWrite`, child-to-parent IPC and cleanup/revocation. Hardened repeats #56–#61, final PR-head #63, repeat #64 and post-merge main run #66 passed the implemented test matrix. Shared VSpace means no memory isolation; merge commit and evidence are recorded in `docs/STATUS.md`. |
| [Untyped inventory and candidate policy](UNTYPED-INVENTORY-POLICY.md) | PROPOSED / HOST-ONLY MODEL | Pairs BootInfo descriptors with initial CNode slots and excludes device untypeds from RAM candidates. It performs no retype, capability delegation or kernel mutation; the host inventory policy is covered by run #31. |
| [Pinned seL4 17.0.0 untyped retype audit](SEL4-17.0.0-UNTYPED-RETYPE-AUDIT.md) | SOURCE AUDIT COMPLETE / ONE-OBJECT TEST VALIDATED | Reviews object-size calculation, free-index/reset behaviour, destination CNode checks, device-untyped restrictions and revocation implications. Prototype 1 validates one Endpoint retype in QEMU; a persistent allocator remains unimplemented. |

## Resident Supervisor bounded IPC and fault injection

| Artifact | Status | Notes |
|---|---|---|
| [Timed Supervisor IPC and operation fault injection](HIOS-SUPERVISOR-TIMED-IPC-AND-FAULT-INJECTION.md) | IMPLEMENTATION SUBMITTED / EXACT-HEAD VALIDATION PENDING | Replaces blocking Supervisor RPC/READY with one response Notification plus a shared-page sequence protocol, invariant-TSC + poll-budget bounds, and one-shot Bootstrap syscall-boundary failpoints. Includes QEMU cases for hung Supervisor, Mint, Notification-poll and Suspend-retry failures. Does not inject faults inside the seL4 kernel; does not qualify Target 001 hardware. |

## Resident Supervisor bounded IPC and fault injection

| Artifact | Status | Notes |
|---|---|---|
| [Timed Supervisor IPC and operation fault injection](HIOS-SUPERVISOR-TIMED-IPC-AND-FAULT-INJECTION.md) | IMPLEMENTATION SUBMITTED / EMULATOR VALIDATION IN PROGRESS | Shared-page sequence transport plus one response Notification, bounded TSC/poll waits, two-page RX/W^X layout, one-shot Bootstrap syscall-boundary failpoints, and four disposable-QEMU failure scenarios. The Nehalem non-invariant TSC fallback is test-only and disabled by default. |

## seL4 17.0.0 X64 proof-scope audit

| Artifact | Status | Notes |
|---|---|---|
| [X64 formal-proof map](SEL4-17.0.0-X64-PROOF-MAP.md) | SOURCE AUDIT COMPLETE / BUILD RECONCILIATION OPEN | Exact pinned l4v source confirms X64 CRefine leaves the fastpath out, assumes `fp = False`, and omits the X64 Access/InfoFlow sessions. The upstream `X64_verified.cmake` nevertheless sets `KernelFastpath=ON`. |
| [Build-evidence capture](../../tools/capture-sel4-x64-build-evidence.sh) and [manual audit workflow](../../.github/workflows/sel4-17.0.0-x64-proof-scope.yml) | READY FOR DISPATCH | Compares the upstream configuration with a separate fastpath-disabled deviation and preserves cache, generated headers, preprocessed C, ELF and hashes. Four collector regression tests pass locally. No formal proof run or configuration-artifact review yet. |

The successful upstream QEMU smoke test (#2) is distinct from this formal-proof/configuration audit. Do not treat test-suite success or `KernelVerificationBuild=ON` as proof that the produced binary is covered by l4v.


## Kernel foundation report

| Track | Status | Notes |
|---|---|---|
| [Kernel foundation survey](reports/REPORT-A-KERNELS.md) | INITIAL / PARTIAL | Source-based synthesis added 2026-12-20. Not an independent-agent report; no kernel decision or implementation authorization. |

Track A now challenges the accepted seL4 decision against mandatory requirements; it is not an equal-candidate vote. Focus specifically on the X64 fast-path config/proof mismatch, single-core verified X64 versus unverified SMP, absent seL4 17.0.0 VT-d MSI/MSI-X interrupt remapping, and the release's limited VT-d tested-chipset list. L4Re/Fiasco may be used only as conditional fallback/reference evidence. The L4Re SSK 1.0.2 certificate applies only to its exact evaluated product, not HIOS or the HP laptop.

Issue #1 remains open for independent review and seL4 qualification counter-analysis; ADR-0001 is ACCEPTED. Track A must not treat L4Re/Fiasco as an equal primary candidate.


## Platform security report

| Track | Status | Notes |
|---|---|---|
| [Platform security, boot chain, DMA and file trust](reports/REPORT-E-SECURITY.md) | INITIAL / PARTIAL | Source-based synthesis added 2026-12-20. Not an independent-agent report or target hardware validation. |

The critical platform rule is stricter under the selected seL4 17.0.0 baseline: its release CAVEATS say VT-d interrupt remapping for MSI/MSI-X is not implemented, and list only Intel Q35 Express and Intel 5500 as tested VT-d chipsets. Target 001 is not yet qualified. Therefore, do not grant bus mastering or assign DMA-capable devices to untrusted drivers until a complete DMA and interrupt-isolation solution is independently demonstrated; Linux-observed interrupt remapping does not establish this for seL4. The current Linux observation of xHCI + shared SRAM in one group must remain a single trust boundary until independently proven otherwise.

Secure Boot and measured boot are separate controls. The target was reported with Secure Boot disabled and TPM 2.0 present; neither observation establishes that HIOS boot trust is configured or validated. HIOS file scanning must remain separate from execution authorization.

Issue #5 remains open for independent red-team review and deeper platform qualification. ADR-0004 remains PROPOSED.


## Component OS and native service architecture report

| Track | Status | Notes |
|---|---|---|
| [Native component OS and IPC survey](reports/REPORT-B-COMPONENT-OS.md) | INITIAL / PARTIAL | Source-based synthesis added 2026-12-20. Not an independent-agent report or final ABI specification. |

The main architectural constraint is separation of naming from authority: service names and paths are for discovery; access is granted by a capability checked against caller identity, rights and policy. The report proposes a native HIOS IPC contract with bounded typed messages, sync request/reply plus async notifications, explicit shared-memory capabilities and safe service restart semantics. ADR-0002 remains PROPOSED; no wire format or syscall ABI is selected.


## Critical feasibility review

| Track | Status | Notes |
|---|---|---|
| [Critical architecture and feasibility review](reports/REPORT-F-CRITICAL-REVIEW.md) | INITIAL / NOT INDEPENDENT | Same-session adversarial synthesis added 2026-12-20. Issue #6 remains open for a truly independent blind review. |

The review identifies DMA/ACS, proof-scope mismatch, boot/recovery, driver coverage, desktop scope, driver trust, ABI leakage, file-ingestion limitations and single-socket side channels as top risks. These remain qualification risks under accepted seL4; reopen ADR-0001 only if a mandatory requirement is blocked.


## ReactOS / NT architecture report

| Track | Status | Notes |
|---|---|---|
| [ReactOS and NT driver compatibility survey](reports/REPORT-D-REACTOS.md) | INITIAL / PARTIAL | Source-based synthesis added 2026-12-20; no code imported and no NT compatibility subsystem selected. |

The conclusion is to use ReactOS as an NT architecture reference, not as a HIOS kernel or direct donor for native HIOS drivers. WDM/IRP/PnP/Object Manager code is tightly coupled to the NT Executive. A future Win32 compatibility effort should begin with a restricted user-mode layer/Wine research, not .sys driver compatibility. uACPI is a conditional separate MIT library candidate; FastFAT and Wine DDK files remain provenance/licensing holds. Issue #4 remains open for independent review.


## Selected-kernel qualification and source locks

[SEL4-QUALIFICATION-PLAN.md](SEL4-QUALIFICATION-PLAN.md) is the active technical plan. The manual [seL4 17.0.0 QEMU smoke workflow](../../.github/workflows/sel4-17.0.0-smoke.yml) is active but has not been dispatched; it runs only on a disposable GitHub-hosted runner. [SEL4-17.0.0-SOURCE-LOCK.md](SEL4-17.0.0-SOURCE-LOCK.md) records the immutable sel4test and formal-proof manifests, transitive commits, release tag objects and signature-authentication status. `tools/verify-sel4-source-lock.sh` checks local workspace HEADs and manifest blobs without network access or writes. These source identities are reproducibility anchors, not independent signature authentication. CI has performed a pinned native build and disposable QEMU root-task smoke test; no formal theorem result or physical boot has been established. L4Re/Fiasco is conditional fallback/reference only. The old [PROTOTYPE-COMPARISON-PLAN.md](PROTOTYPE-COMPARISON-PLAN.md) is historical context, not an equal-candidate plan.

A read-only local inventory collector is available at tools/collect-dev-environment.sh. Its output is Git-ignored and should be reviewed before sharing.


The read-only source lock recorder at tools/record-source-lock.sh records exact Git revisions after a multi-repository sync. Use it before building a candidate so the source state can be reproduced; review its local output before sharing.


## Apple-like desktop experience target

| Artifact | Status | Notes |
|---|---|---|
| [Apple-like desktop experience target](HIOS-APPLE-LIKE-DESKTOP-EXPERIENCE-TARGET.md) | PROPOSED DESIGN DIRECTION | macOS Tahoe 26 Liquid Glass is the sole visual reference; HIOS is dark-only, with no light theme or appearance switch. Covers shell, Dock/menu bar, windows, system navigation, Finder-like VFS client, design tokens, accessibility and asset/license boundaries. |

## Storage and filesystem implementation readiness

| Artifact | Status | Notes |
|---|---|---|
| [Storage/filesystem ADR](../adr/0008-storage-and-filesystem.md) | PROPOSED | Separates device/NVMe, block sessions, partition parsing, filesystem servers, VFS namespaces and quarantine. No public ABI, permanent filesystem format, code import or physical storage operation is accepted. |
| [Storage/filesystem implementation plan](HIOS-STORAGE-AND-FILESYSTEM-IMPLEMENTATION-PLAN.md) | DESIGN PACKAGE READY FOR OWNER REVIEW | Defines Target 001 storage baseline, block/VFS capability boundaries, read-only GPT and filesystem gates, fuzz/test matrix, donor leads and strict NVMe DMA/interrupt gate. Owner-selected first ready-made filesystem integration is FatFs R0.16 / FAT32 read-only; ext2 remains an optional additional read-only parser/comparison, while the permanent writable format is undecided. |
| [Filesystem and desktop design direction](HIOS-FILESYSTEM-AND-DESKTOP-DESIGN-DIRECTION.md) | OWNER DIRECTION RECORDED | FatFs R0.16 / FAT32 read-only as the first ready-made filesystem integration; macOS Tahoe 26 Liquid Glass as the sole visual reference; dark-only appearance with no light theme or switch. This direction supersedes earlier provisional design notes. |

The repository still has no block/NVMe/VFS/filesystem implementation. The target BC511 is the owner's active Kali disk. Use image-backed host tests and disposable QEMU media first; do not read user data or write to the physical drive. The seL4 17.0.0 DMA and MSI/MSI-X interrupt-remapping limitations remain a blocker for untrusted physical NVMe driver assignment.

## Resident Supervisor startup rollback

[Resident Supervisor startup rollback](HIOS-SUPERVISOR-STARTUP-ROLLBACK.md) documents the current rollback transaction, test graph, blocking-IPC limitations and remaining validation gates. This is implementation submitted for review, not a security sign-off.

## seL4 system-construction research

[SEL4-SYSTEM-CONSTRUCTION.md](SEL4-SYSTEM-CONSTRUCTION.md) compares direct seL4 API + HIOS-owned dynamic manager, capDL, Microkit 2.4.0 and CAmkES. Its preliminary hypothesis is a HIOS-owned dynamic process/service manager with a small static boot graph; no framework or ABI is selected. ADR-0002 remains PROPOSED. The same note describes the minimum two-service capability/IPC prototype that should precede an ADR-0002 decision.



## seL4 boot-chain qualification

[SEL4-BOOT-CHAIN-PLAN.md](SEL4-BOOT-CHAIN-PLAN.md) treats UEFI → bootloader → Multiboot → seL4 → initial task as a separate TCB. GRUB2 UEFI + Multiboot is the first emulated candidate based on the upstream PC99 example, but is not selected. Signed ELF kernel/rootserver validation, GRUB lockdown, TPM measurement, rollback and recovery must be demonstrated before any physical boot.


## Owner-directed universal donor and security policy — 2026-12-24

The donor model is no longer restricted to selective reference use: all OS ecosystems, explicitly Windows and macOS/Darwin alongside Linux, BSD and others, are full code donors. Direct copying and adaptation of source fragments, large components or complete subsystems is in scope where the exact license permits. No OS is categorically reference-only. See [DONOR_POLICY.md](../DONOR_POLICY.md) and the [controlling universal donor/security/source-build policy](../UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md).

Security review covers the complete existing and future repository line-by-line and component-by-component. Findings must be fixed or explicitly dispositioned with regression evidence. The target install model compiles every program and component, including system components, from pinned source during installation with maximum practical debugging enabled. These are project requirements, not completed implementation claims.

Older research reports may contain earlier donor classifications (for example, "reference-only", "not a donor" or "do not copy"). Treat those statements as historical conclusions superseded by the owner direction above; retain their technical observations and file-level licensing cautions, but re-evaluate donor eligibility under the current policy. No report can waive licensing or security gates.


## Archived first-boot observations

[HIOS first-boot observations](HIOS-FIRST-BOOT-OBSERVATIONS.md) preserves the owner-reported 2026-12-23 physical GRUB/boot handoff attempts, hosted diagnostic corrections, and the evidence limits. It is historical observation material; the current execution/acceptance plan remains [HIOS-FIRST-PC-BOOT-PLAN.md](HIOS-FIRST-PC-BOOT-PLAN.md).
