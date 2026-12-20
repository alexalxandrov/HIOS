# HIOS parallel research program

Status: RESEARCHING. These work orders are designed for independent AI coding/research agents. They are not implementation authorization.

## Why parallelize

The next decision is not simply "which kernel is best". HIOS needs evidence about kernel properties, native service architecture, donor-driver porting costs on Target 001, compatibility and licensing, and the end-to-end security boundary. Independent reports should expose disagreements instead of converging prematurely.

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
| A | [Kernel foundations](agent-briefs/AGENT-A-KERNELS.md) | seL4, L4Re/Fiasco, NOVA, other candidates | Kernel comparison and recommendation |
| B | [Native component architectures](agent-briefs/AGENT-B-COMPONENT-OS.md) | HelenOS, Redox, QNX principles, native services | Service architecture comparison |
| C | [Target hardware drivers](agent-briefs/AGENT-C-DRIVERS.md) | Exact HP PCI/USB/I2C/GPU/NVMe/Wi-Fi devices | Driver source and porting matrix |
| D | [ReactOS and Windows ecosystem](agent-briefs/AGENT-D-REACTOS.md) | WDM, KMDF, NT, Win32, licensing | Selective reuse and compatibility report |
| E | [Platform security](agent-briefs/AGENT-E-SECURITY.md) | IOMMU, TPM, UEFI, DMA, file trust, failure modes | Security architecture and gaps |
| F | [Independent critical review](agent-briefs/AGENT-F-RED-TEAM.md) | Challenge the whole proposal | Risks, contradictions, simpler alternatives |

GitHub issues are the execution tickets for these work orders. Each ticket links its corresponding brief.

## Agent rules

- These are research tasks. Do not write kernel, driver, bootloader, or security-critical implementation code in this phase.
- Do not change ADR status. Do not select a kernel on behalf of the owner.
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

The research index and preliminary comparison do not select a kernel or change ADR status. Issue #3 remains open for a deeper, independently checked driver/dependency analysis.


## Kernel foundation report

| Track | Status | Notes |
|---|---|---|
| [Kernel foundation survey](reports/REPORT-A-KERNELS.md) | INITIAL / PARTIAL | Source-based synthesis added 2026-12-20. Not an independent-agent report; no kernel decision or implementation authorization. |

The current research priority is to compare the public L4Re/Fiasco framework and standalone seL4 using the same boot, platform-discovery, DMA/IOMMU and native-service milestones. Microkit is tracked separately as a static MCS SDK. The L4Re SSK 1.0.2 certificate is relevant evidence for an exact evaluated product, not a certification of HIOS or the HP laptop. The single-socket side-channel assumptions and reboot-only PCI reassignment constraints must remain visible.

Issue #1 remains open for the independent kernel survey and review. ADR-0001 remains PROPOSED.


## Platform security report

| Track | Status | Notes |
|---|---|---|
| [Platform security, boot chain, DMA and file trust](reports/REPORT-E-SECURITY.md) | INITIAL / PARTIAL | Source-based synthesis added 2026-12-20. Not an independent-agent report or target hardware validation. |

The critical platform rule is now explicit: do not enable bus mastering for a device until its complete isolation group has a default-deny IOMMU domain and required invalidations/interrupt remapping are working. The current Linux observation of xHCI + shared SRAM in one group must be preserved as a single trust boundary until independently proven otherwise.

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

The review identifies DMA/ACS, proof-scope mismatch, boot/recovery, driver coverage, desktop scope, driver trust, ABI leakage, file-ingestion limitations and single-socket side channels as top risks. It recommends a reduced native prototype and explicitly does not accept a kernel choice.


## ReactOS / NT architecture report

| Track | Status | Notes |
|---|---|---|
| [ReactOS and NT driver compatibility survey](reports/REPORT-D-REACTOS.md) | INITIAL / PARTIAL | Source-based synthesis added 2026-12-20; no code imported and no NT compatibility subsystem selected. |

The conclusion is to use ReactOS as an NT architecture reference, not as a HIOS kernel or direct donor for native HIOS drivers. WDM/IRP/PnP/Object Manager code is tightly coupled to the NT Executive. A future Win32 compatibility effort should begin with a restricted user-mode layer/Wine research, not .sys driver compatibility. uACPI is a conditional separate MIT library candidate; FastFAT and Wine DDK files remain provenance/licensing holds. Issue #4 remains open for independent review.


## Matched prototype comparison plan

[PROTOTYPE-COMPARISON-PLAN.md](PROTOTYPE-COMPARISON-PLAN.md) defines the next gated step: first collect a read-only development-tool inventory, then compare public L4Re/Fiasco and standalone seL4 with separate pinned source trees, QEMU TCG boot, read-only ACPI/PCI discovery, two-service capability/IPC tests and an emulator IOMMU gate. Microkit 2.4.0 is kept as an optional, separate static MCS comparator. No physical boot or kernel selection is authorized by the plan.

A read-only local inventory collector is available at tools/collect-dev-environment.sh. Its output is Git-ignored and should be reviewed before sharing.


The read-only source lock recorder at tools/record-source-lock.sh records exact Git revisions after a multi-repository sync. Use it before building a candidate so the source state can be reproduced; review its local output before sharing.
