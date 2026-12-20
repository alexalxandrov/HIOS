# Report F — critical architecture and feasibility review

Status: **HISTORICAL PRE-DECISION ADVERSARIAL SYNTHESIS — NOT INDEPENDENT**. Checked 2026-12-20. This review predates the owner-approved standalone seL4 decision in ADR-0001 and was prepared in the same research session as Reports A, B, C and E. It is not the independent review requested by Issue #6 and must not be presented as independent-agent consensus.

## 1. Bottom line

HIOS is technically plausible as a long-term native x86-64 OS project, but its real difficulty is not merely selecting a microkernel. It is integrating boot firmware, ACPI/PCI, DMA/IOMMU, device lifecycle, service IPC, filesystem identity, update keys and a complete desktop into one consistent security model.

The evidence does **not** support starting a new kernel now. It supports a narrow matched prototype using public L4Re/Fiasco and standalone seL4. L4Re currently has the more practical native service framework; seL4 has the stronger formal kernel-proof story. Neither proof nor certificate covers the complete HIOS laptop configuration.

The first credible milestone is not a daily-driver desktop. It is a bootable, recoverable, auditable native prototype that can start a tiny service graph, constrain one device group and expose a read-only file service.

## 2. Top ten risks

Severity and likelihood are qualitative early-stage assessments, not measured probabilities.

| Rank | Risk | Severity | Likelihood | Why it matters / required gate |
|---:|---|---|---|---|
| 1 | DMA/IOMMU/ACS cannot be enforced for the whole platform | Critical | Medium–high | A user-space driver still controls a DMA-capable device. xHCI shares an observed group with shared SRAM. Gate: HIOS DMAR discovery, topology/ACS map, restrictive domains, invalidation completion and fault containment before bus mastering. |
| 2 | Kernel assurance does not match the product configuration | Critical | High | seL4 proof excludes IOMMU translation and kernel startup; SMP and MCS proof status differ from X64 proof. L4Re SSK certification has exact TOE assumptions and single-socket side-channel constraints. Gate: exact proof/configuration matrix for the build and hardware. |
| 3 | Boot firmware and recovery path are outside the project's control | Critical | Medium | Secure Boot was disabled at collection; TPM 2.0 presence does not prove measured boot. Bad EFI/TPM/key updates can lock out the machine. Gate: recovery plan before firmware writes or key enrolment. |
| 4 | Missing target drivers prevent a usable laptop | High | High | L4Re USB documents OHCI/HID, not xHCI; Ixl does not list AX200. FreeBSD xHCI and iwx candidates need porting; graphics acceleration, SOF, LTE, Thunderbolt and fingerprint remain gaps. Gate: reduced supported hardware profile. |
| 5 | Desktop scope expands before the core is stable | High | High | A daily-driver requires storage, VFS, input, display, networking, audio, power, suspend, packages, updates, recovery and apps. Gate: defer GPU acceleration, audio, LTE, Thunderbolt and fingerprint. |
| 6 | Driver isolation is mistaken for driver trust | High | High | An isolated process can still control its device, corrupt its DMA aperture or feed malicious data to parsers. Gate: DMA bounds, separate class parsers, explicit buffer ownership and fuzzing. |
| 7 | Foreign kernel assumptions leak into the HIOS ABI | High | Medium–high | Linux/BSD/ReactOS drivers rely on their original memory, DMA, locking, device and threading APIs. Gate: one HIOS ABI, per-component dependency closure and provenance; no wholesale foreign subsystem transplant. |
| 8 | File inspection is mistaken for proof that content is safe | High | High | Encrypted archives, unknown formats, parsers, memory maps, generated files, TOCTOU and scanner failure make perfect pre-scan impossible. Gate: quarantine, immutable object identity, parser isolation and execution policy separate from scan results. |
| 9 | Single-socket side channels exceed the chosen isolation claim | Medium–high | High | One mobile CPU package shares cache/interconnect/microarchitectural resources; disabling SMT does not remove every shared-cache/timing channel. Gate: scope the attacker model and avoid side-channel-free claims. |
| 10 | No independent review or reproducible build environment yet | High | High | Issues exist but no agents have been launched; no reproducible SDK/toolchain or clean hardware recovery has been demonstrated. Gate: pinned tools, reproducible images, external review and recorded tests. |

## 3. Repository inconsistencies and unsupported assumptions

1. **Project Charter hardware statement is stale.** PROJECT_CHARTER.md says the exact HP model, CPU and hardware are not documented, but PLATFORM_TARGET_001.md and ROADMAP.md now document Target 001. The charter should reference that profile and list only the remaining unknowns.
2. **Research priority is not a kernel decision.** Report A puts L4Re/Fiasco first for practical prototype comparison; ADR-0001 remains PROPOSED. Do not turn a research order into an accepted ADR without matched builds and owner approval.
3. **The L4Re certificate is easy to overstate.** EUCC High / EAL4+ applies to the exact Secure Separation Kernel 1.0.2 TOE and evaluated configuration. It does not certify public Fiasco main, the full L4Re framework, HIOS, the HP hardware/firmware or the laptop's side-channel separation.
4. **The seL4 proof is easy to overstate.** A verified configuration is a specific kernel/configuration/property combination. The documented X64 proof excludes IOMMU device translation and kernel startup; it is not a blanket claim for a laptop OS with SMP and DMA drivers.
5. **Microkit is not a turnkey desktop.** Microkit is a static composition SDK using MCS and predeclared domains/channels. It must be compared separately from standalone seL4.
6. **A user-space driver is not harmless.** It has authority over its hardware and may control DMA, interrupts, reset and device-originated data. Out of kernel does not mean safe.
7. **A Linux IOMMU group is evidence, not the HIOS policy.** HIOS must parse DMAR, PCI bridges/requester IDs, ACS and peer-to-peer topology itself.
8. **Secure Boot and measured boot are not interchangeable.** Target Secure Boot was disabled; TPM was present. Neither observation proves an authenticated or measured HIOS boot chain.
9. **A clean scan does not authorize execution.** Signatures and scans are inputs to a separate execution policy.
10. **Issues are not agents.** GitHub Issues #1–#6 are work orders. They do not execute automatically. Reports A/B/C/E and this review are same-session syntheses, not independent outputs.
11. **L4Re NVMe is not a turnkey HIOS driver.** It depends on L4Re block-device, IO-vbus, standard library and driver framework components. Its service model is useful, but HIOS must adapt interfaces and verify DMA/reset semantics.
12. **L4Re is not a ready xHCI/AX200 solution.** Its documented USB package is OHCI/HID; Ixl does not list AX200.

## 4. Strong counterproposal

The strongest counterproposal to building a fully custom kernel immediately is:

**Use the public L4Re/Fiasco framework as the native foundation for an early HIOS prototype, while keeping HIOS's own service ABI, authority policy, desktop, file-trust pipeline, package system and user experience as independent HIOS components.**

Why this could be better:
- existing x86-64 boot, runtime, service IPC, memory management, ACPI/PCI/Io resource management and user-space NVMe reduce the privileged code HIOS must invent;
- Kernkonzept-controlled public packages currently declare MIT at package level, although third-party dependencies need their own audit;
- HIOS can retain a replaceable kernel/framework boundary instead of reimplementing all low-level mechanisms before reaching a useful prototype.

Why this may be wrong:
- public framework Fiasco is not the certified SSK; the evaluated SSK has PCI-reassignment and side-channel constraints;
- existing L4Re interfaces may create coupling and migration costs;
- xHCI, AX200, graphics acceleration and power management remain substantial gaps;
- certified SSK security updates are tied to purchased support;
- if an original HIOS kernel is a non-negotiable product requirement, this counterproposal violates that goal.

Test this counterproposal with a tiny service graph, not by migrating the whole project. Compare the same workload on standalone seL4. Do not import L4Re userland wholesale.

## 5. Minimum viable native prototype

The first prototype should deliberately exclude the daily-driver promise.

### Required
- Reproducible toolchain and pinned kernel/framework revisions.
- Emulator-only UEFI boot with serial logging and GOP/software framebuffer.
- One HIOS-owned initial authority manifest.
- Two isolated user-mode services with typed, bounded IPC.
- Capability delegation and revocation; guessing a service name must not grant access.
- ACPI and PCI discovery in read-only mode.
- Parse DMAR and report device/bridge/requester/IOMMU mapping without enabling bus mastering.
- Build an explicit device-group map for Target 001.
- Read-only storage service against a disposable image/virtual block device in an emulator.
- A quarantine object with hash/provenance and deny-by-default execution.
- Service crash/restart test proving stale capabilities are invalidated.

### Explicitly deferred
- UHD 620 acceleration / i915 / Mesa.
- AX200 Wi-Fi, Bluetooth and LTE.
- SOF audio, camera and fingerprint.
- Thunderbolt / PCIe tunnelling.
- Full POSIX compatibility, package ecosystem and browser.
- Suspend/resume, battery tuning and full tablet mode.
- Any claim of complete malware detection or side-channel freedom.

### Physical hardware gate
Only after a reliable recovery method exists:
1. boot an owner-approved image without writing to the internal disk;
2. observe ACPI/PCI/DMAR and CPU features;
3. keep bus mastering disabled;
4. compare target mapping with Linux observations;
5. stop if an unknown device or firmware reservation requires broad identity mapping.

Any later NVMe write test must use disposable media, never the active Kali system disk.

## 6. Relative engineering cost and uncertainty

These are order-of-magnitude categories, not delivery estimates. Coding agents can accelerate drafts and adapters but cannot replace hardware testing, kernel expertise, protocol review or security validation.

| Subsystem | Relative effort | Confidence | Main reason |
|---|---|---|---|
| Cross-toolchain and emulator boot | Medium | Medium | Kernel-specific build, boot image and debug integration |
| L4Re and seL4 comparison prototypes | Medium–high | Medium | Two build paths, configs, test harness and proof records |
| HIOS capability/IPC runtime | Very high | Low | Defines core ABI and restart semantics |
| PCI/ACPI/DMAR/VT-d + interrupt remapping | Very high | Low | Firmware tables, topology, invalidation, faults, ACS and race testing |
| NVMe read-only service | High | Medium | Existing references, but HIOS DMA/device API and recovery are needed |
| xHCI + USB HID | Very high | Low | Controller state machine, DMA rings, USB core, hotplug and hostile descriptors |
| AX200 Wi-Fi | Very high | Low | Firmware licensing, driver dependencies and network stack |
| VFS + quarantine/file trust | Very high | Low | Filesystem, identity, parsing, archive limits, policy and TOCTOU |
| Basic software-rendered desktop | High | Medium | Display server, window manager, input and event model |
| GPU acceleration/audio/power | Very high | Low | Device firmware and extensive hardware tests |
| Package/build/update system | Very high | Low | Supply chain, sandboxing, signing, rollback and reproducibility |
| Independent security assurance | Very high | Low | TCB review, proof scope, fuzzing, hardware tests and adversarial assessment |

A precise total effort estimate is not defensible until the toolchain, candidate kernel and staffing are known.

## 7. Stop / go criteria

### Go to a prototype
- Pinned, reproducible build inputs exist.
- An emulator boot and recovery path works without modifying host boot state.
- Kernel/framework configuration and proof status are recorded.
- Two isolated services exchange typed messages and capabilities.
- ACPI/PCI/DMAR discovery works without enabling DMA.
- Every imported file has provenance and license status.
- A reduced first-hardware profile is accepted.

### Stop and redesign
- A candidate requires unrestricted identity mapping of RAM for normal operation.
- DMA containment fails for a device's full isolation group.
- PCIe peer-to-peer topology invalidates proposed isolation and no safe alternative exists.
- The selected configuration's assurance claims do not match required features and no credible alternative assurance plan exists.
- Boot/recovery depends on unreviewed or irreversible UEFI/TPM actions.
- A driver port requires importing a broad foreign kernel subsystem that becomes the hidden HIOS ABI.
- The only way to boot the target is to permanently disable a required security control.
- Build/test progress cannot be reproduced from a clean checkout with pinned tools.

## 8. Recommended next actions

1. Obtain genuinely independent Track A and Track F reviews; these reports are not independent.
2. Correct the stale Project Charter hardware statement.
3. Freeze a reduced first-hardware profile: UEFI, CPU/platform discovery, GOP and serial; no WLAN, audio, GPU acceleration, LTE, Thunderbolt or fingerprint.
4. Complete development-tool inventory without installing packages or changing Kali.
5. Create a matched L4Re/Fiasco versus standalone seL4 emulator boot test.
6. Prototype the HIOS capability/IPC contract before importing a driver.
7. Keep device bus mastering disabled in early platform discovery.
8. Obtain external review of IOMMU/DMA and certification interpretations before making strong assurance claims.

## 9. Proposed ADR amendments (not decisions)

- ADR-0001: keep kernel unselected; add L4Re/Fiasco as practical prototype lead and standalone seL4 as formal-assurance comparator.
- ADR-0002: require capability authorization, generation-based stale-handle revocation, sync+async IPC and explicit shared-memory rules in the prototype.
- ADR-0003: distinguish process isolation from DMA isolation; add a reduced hardware profile and class-parser isolation.
- ADR-0004: no bus mastering before full-group IOMMU setup; no restart/reassignment before quiescence/invalidation; require ACS/P2P evidence.
- ADR-0005: GOP/software rendering first; defer GPU acceleration.
- Threat model: scope single-socket side-channel claims and distinguish Secure Boot, measured boot, scanning and execution authorization.

---

**Reviewer conclusion:** proceed as a research-gated native OS prototype. Do not start the daily-driver desktop before the boot, DMA and authority model is truthful and testable. L4Re/Fiasco is the strongest practical comparison candidate at present, not an approved foundation.

## 10. Post-decision review requirement — 2026-12-20

The owner has accepted standalone seL4 as the HIOS kernel foundation in ADR-0001. Statements in this report that recommend an equal L4Re-versus-seL4 comparison or identify L4Re as the practical lead are historical and are superseded.

A genuinely independent review must now challenge the accepted decision specifically:
- is the X64 proof scope sufficient as a foundation, given it is C-level functional correctness only and excludes IOMMU translation and kernel startup?
- can HIOS accept x86 SMP as an unverified configuration, especially given the upstream caveat about strong intransitive non-interference?
- can HIOS design a safe DMA authority model where seL4's unverified x86 IOMMU path and trusted-driver assumptions are explicit?
- what are the implications of the single-core X64 proof configuration for the 4-core/8-thread target?
- is the fastpath discrepancy between `configs/X64_verified.cmake` and release caveats resolved?
- what concrete failure would justify reopening ADR-0001, and is L4Re actually better for that specific requirement?

See [SEL4-QUALIFICATION-PLAN.md](../SEL4-QUALIFICATION-PLAN.md). The accepted decision remains in force unless the owner approves a superseding ADR.
