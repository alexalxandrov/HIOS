# ADR-0001: Kernel foundation

- Status: ACCEPTED
- Decision date: 2026-12-20
- Decision owner: HIOS project owner
- Scope: HIOS native x86_64 bare-metal kernel foundation; initial hardware target is Target 001

## Decision

**HIOS adopts the standalone upstream seL4 microkernel as its kernel foundation.**

This is the project's accepted primary kernel choice, not merely a prototype preference.

The decision is deliberately scoped:

1. HIOS will use the standalone seL4 kernel as the privileged kernel layer.
2. HIOS will own its initial task/system manager, native ABI, IPC contracts, capability-allocation policy, device/resource services, driver model, storage/network/graphics services, desktop, package system and security policy.
3. HIOS will not adopt L4Re/Fiasco as its kernel or system framework. L4Re/Fiasco remains a comparative reference and a possible fallback only if concrete qualification evidence exposes a blocking seL4 limitation.
4. Microkit, CAmkES and MCS are not implicitly selected by this decision. They may be evaluated as separate system-construction/runtime options, but they do not replace the standalone seL4 decision or inherit its proof claims.
5. The initial research/build baseline is the upstream seL4 17.0.0 release. Immutable commit IDs and both the sel4test and formal-proof manifests, including transitive source revisions, are recorded in [SEL4-17.0.0-SOURCE-LOCK.md](../research/SEL4-17.0.0-SOURCE-LOCK.md). Publisher-signature authentication, the local checkout, compiler/toolchain lock, exact generated configuration and build/proof reproduction remain pending. This is a baseline for qualification, not a production release approval.
6. No driver code, bootloader, user-space framework or other donor code is approved for import by this ADR.

The owner has approved the kernel-family choice before implementation. Remaining configuration and hardware questions are qualification work; they do not make L4Re an equal primary candidate.

## Context and rationale

HIOS is intended to be an independent, security-first, native desktop operating system. Virtual machines are not the normal composition mechanism. The kernel should enforce a small authority boundary while HIOS builds its own services and user experience.

The choice favours seL4 because its capability-oriented kernel model and narrowly scoped formal-verification work best match HIOS's priority: an explicit, reviewable authority model and the ability to keep the privileged kernel small. The project accepts the cost of developing more of the operating-system environment itself rather than making a larger framework the architectural base.

The decision is not based on the available tools in the owner's Kali installation. Build-tool availability affects sequencing and development setup only.

[Exact release-matched proof-source findings and the current generated-configuration gate are tracked in the HIOS X64 proof map](../research/SEL4-17.0.0-X64-PROOF-MAP.md) and [active qualification plan](../research/SEL4-QUALIFICATION-PLAN.md). The successful seL4Test 17.0.0 QEMU smoke run is separate from formal proof validation and does not alter the assurance limits below.

## Evidence and assurance limits

The official seL4 documentation describes PC99 x86-64 support and an X64 verified configuration. The documented X64 property is **C-level functional correctness** only. The release-specific caveats describe the x64 proof as excluding the fast path, VT-x and VT-d. X64 does not currently carry the high-level integrity, confidentiality or intransitive non-interference proofs listed for certain ARM/RISC-V configurations. This is a useful implementation-correctness result, not a complete security proof of HIOS or a laptop operating system.

The official verified-configurations documentation explicitly states that none of the current verified configurations account for:
- device address translation through an IOMMU/System MMU;
- kernel startup at boot;
- debug, profiling and printing interfaces.

The release-specific `CAVEATS.md` states that SMP is supported but is not formally verified, and that SMP is not expected to satisfy strong intransitive non-interference for information flow. The official FAQ describes the SMP implementation's big-lock approach. The exact release-17.0.0 `configs/X64_verified.cmake` sets `KernelMaxNumNodes=1`. HIOS must therefore treat SMP as a separate security decision, validate the exact SMP build and must not claim that Target 001's four-core/eight-thread operation is formally covered by the X64 proof.

The x86 configuration exposes `KernelIOMMU` for VT-d, but IOMMU address translation remains outside the current verified-configuration proof scope. seL4 17.0.0 fixes a previously incorrect VT-d invalidation path that could leave devices with DMA access to unmapped/reallocated memory; x86 `KernelIOMMU` remains unverified. The release-specific `CAVEATS.md` adds two hard limits: VT-d was tested only on Intel Q35 Express and Intel 5500, and this release does **not** implement IOMMU interrupt remapping for MSI/MSI-X. Other chipsets may disable IOMMU support, hang during bootstrapping or behave incorrectly. Target 001 has not been qualified against this limited matrix. Linux's observation of interrupt remapping is not evidence that seL4 17.0.0 can preserve it. Where IOMMU restrictions are unavailable or unverified, the release requires DMA-capable device drivers to be trusted to configure devices safely and the initial user-level task to grant device authority only to sufficiently trusted drivers. HIOS must treat those device-authority holders as part of its TCB. Until a complete DMA **and interrupt** isolation solution is independently demonstrated, DMA-capable devices must remain bus-master-disabled or be excluded from untrusted driver assignment; a trusted-driver exception requires an explicit owner-approved residual-risk decision.

### Target 001 VT-d and interrupt delivery

The sanitized Target 001 profile identifies the Intel Cannon Point-LP PCH family (including xHCI 8086:9ded, LPC 8086:9d84, HDA 8086:9dc8 and SMBus 8086:9da3 functions) behind an HP 8637 board, with a Coffee Lake host/DRAM bridge. This is not one of the two chipsets listed in the seL4 17.0.0 VT-d test matrix (Q35 Express and Intel 5500). Therefore this target is **not qualified** for the release's VT-d support; upstream explicitly warns that other chipsets may disable IOMMU, hang during bootstrapping or behave incorrectly.

The same release does not implement IOMMU interrupt remapping for MSI/MSI-X. Its CAVEATS explain that arbitrary MSI payloads prevent secure device passthrough to untrusted VMs. HIOS does not use VMs as its system-composition model, but it still requires a trustworthy device/driver boundary: seL4's device caveat separately says DMA-capable drivers must be trusted to configure devices safely. HIOS must not assume that an IOMMU domain alone isolates an untrusted driver or hostile device interrupt source. No MSI/MSI-X-capable device may be treated as isolated from the rest of the OS until an interrupt-remapping design is present and tested, or the device+driver is explicitly included in the trusted computing base under an owner-approved residual-risk decision. Do not silently substitute legacy INTx as a proven safe workaround; that path also needs source-specific validation.

Linux's observed "interrupt remapping enabled" state belongs to the running Linux configuration and does not prove that seL4 17.0.0 configures or preserves VT-d interrupt remapping. The target profile is evidence of hardware identity and Linux behaviour only.

The release-specific x86 information-flow caveat is also important for a dynamic desktop: **no x86 configuration in this seL4 release provides timing or other microarchitectural-channel guarantees**. Upstream notes that timing channels can let one user-level thread extract secrets from another and that existing mitigations are unlikely to be sufficient for dynamic systems. HIOS must therefore not treat protection domains as complete side-channel isolation. The threat model and process scheduler must explicitly address co-residency, SMT, shared caches, branch-predictor state, timing-sensitive services and cryptographic code; any mitigation remains a separately qualified system property, not a property inherited from seL4.

The official x86 microarchitecture option list names `generic` and generations through Skylake; it does not name Whiskey Lake. HIOS will begin with the generic x86_64 configuration and verify the exact CPU features and runtime behaviour. Do not silently equate Whiskey Lake with Skylake.

The release-17.0.0 source file `configs/X64_verified.cmake` sets `KernelMaxNumNodes=1`, so the proof-oriented X64 baseline is single-core. It also sets `KernelFastpath=ON`; however, release `CAVEATS.md`, verified-configurations documentation and 17.0.0 release notes explicitly state that the x64 fastpath is not verified. Treat the fastpath as outside the proof boundary unless exact source and matching `l4v` evidence proves otherwise. Before relying on any HIOS build, inspect generated `config.h`, preprocessed kernel, compile definitions and binary reachability; distinguish option value, code inclusion, runtime enablement and proof coverage.

The PC99 x86-64 documentation describes a Multiboot-compatible image and a GRUB2 route. A tested UEFI path, loader configuration and their trusted-computing-base implications remain required work. seL4 kernel support does not establish that the complete UEFI/ACPI/APIC/PCI laptop platform is qualified.

The seL4 17.0.0 release (2026-10-30) also fixes an x86 kernel-entry bug involving user-controlled flags that affected x86_64 including verified configurations. This reinforces the requirement to use a reviewed, pinned release and its matching proof sources rather than a floating branch.

## Consequences

### Positive

- HIOS gets a capability-based kernel authority model as its foundation.
- The privileged kernel can remain separate from the HIOS-owned service graph and desktop.
- The formal-verification work provides a concrete assurance baseline and explicit proof assumptions to track.
- HIOS avoids inheriting L4Re-specific framework ABI/service decisions as architectural dependencies.

### Costs and risks accepted

- HIOS must build most native operating-system services itself.
- Boot, startup, SMP, IOMMU, drivers and the complete service graph require independent engineering and qualification.
- The strongest currently documented X64 proof does not cover several features required for the target laptop.
- An x86_64-capable kernel is not automatically a usable laptop OS; display, input, storage, networking, suspend/power and firmware interfaces remain substantial work.

### Mandatory security constraints

- No physical DMA-capable device may be allowed to bus-master or be assigned to an untrusted driver until its complete isolation group is understood and a restrictive IOMMU domain, invalidation completion and a valid DMA + interrupt isolation policy are demonstrated. seL4 17.0.0's missing VT-d MSI/MSI-X remapping is an explicit blocker unless a separate safe design is demonstrated.
- Unknown or failed IOMMU/device-isolation state means the device remains disabled. No broad identity-mapped DMA fallback.
- Driver restart is a device lifecycle operation: mask/quiesce interrupts, stop DMA, reset or fence the device, invalidate and revoke mappings, confirm completion, and only then restart/reuse memory.
- x86 microarchitectural side channels have no upstream guarantees in the selected release. Do not claim confidentiality isolation across mutually untrusted concurrent workloads without a separate, evidence-backed policy and mitigation.
- Formal claims must name the exact seL4 release, config, proof artefacts and assumptions. Never describe HIOS, its drivers, boot chain, services or hardware as formally verified merely because seL4 is used.
- No physical boot, firmware/UEFI changes, disk writes, Secure Boot key operations or TPM provisioning are authorised by this ADR.

## Required qualification work

The boot chain has a separate TCB and qualification document: [SEL4-BOOT-CHAIN-PLAN.md](../research/SEL4-BOOT-CHAIN-PLAN.md). No loader is selected by ADR-0001.

1. Verify the release tags against a separately trusted upstream signing key; preserve the source lock and validate every synced project with `tools/verify-sel4-source-lock.sh`.
2. Build the documented x86_64 baseline in a separate disposable workspace with a recorded toolchain.
3. Reproduce upstream tests and record the exact generated configuration; confirm which proof artefacts correspond to it.
4. Validate boot and platform discovery in QEMU TCG: memory map, ACPI, MADT/APIC, timer, CPU topology, PCI and DMAR.
5. Validate HIOS-owned initial task plus two isolated user services, capability delegation/revocation, typed IPC and restart semantics.
6. Evaluate the x86 SMP configuration separately from the uniprocessor proof baseline; test startup, scheduling, TLB shootdowns, interrupts and fault handling across all target cores.
7. Evaluate VT-d/IOMMU as a distinct unverified security-critical subsystem. Explicitly account for the release's lack of IOMMU interrupt remapping and limited tested-chipset list. Do not grant bus mastering to untrusted drivers unless a safe interrupt/DMA isolation mechanism is independently demonstrated; default-deny domains, invalidation completion, fault handling and safe device lifecycle must be tested in emulation first.
8. Qualify the UEFI loader path and its trust/recovery design. Physical boot remains a separate owner-approved gate after a tested recovery path exists.
9. Reopen this ADR only if concrete evidence shows that seL4 cannot meet a mandatory HIOS requirement within acceptable residual risk. Any replacement requires a new owner-approved decision and explicit migration analysis.

## Licensing and provenance

This ADR selects the upstream kernel family, not a blanket code import. Before source incorporation, record the exact repository, immutable revision, applicable license and notices, source provenance, modifications, dependencies, build inputs, security history and update strategy under `docs/components/`. Review kernel, proof, libraries, bootloader and user-space components separately.

## Reversal

The decision may be superseded only by a later owner-approved ADR backed by reproducible technical evidence. L4Re/Fiasco remains the principal fallback/reference candidate; a new HIOS kernel remains a strategic alternative, not the default response to missing tools or short-term porting inconvenience.

## Primary references (checked 2026-12-20)

- seL4 PC99 x86-64 platform: https://docs.sel4.systems/Hardware/X64.html
- Supported platforms and verification-status definitions: https://docs.sel4.systems/Hardware/
- Verified configurations and explicit proof exclusions: https://docs.sel4.systems/projects/sel4/verified-configurations.html
- x86 configuration options, including `KernelIOMMU` and microarchitecture values: https://docs.sel4.systems/projects/sel4/configurations.html
- seL4 FAQ (SMP implementation and verification status): https://docs.sel4.systems/projects/sel4/frequently-asked-questions.html
- Release-specific seL4 17.0.0 caveats, including SMP and DMA trust assumptions: https://github.com/seL4/seL4/blob/17.0.0/CAVEATS.md
- Exact release-17.0.0 X64 verified build configuration: https://github.com/seL4/seL4/blob/17.0.0/configs/X64_verified.cmake
- seL4 17.0.0 release notes (2026-10-30): https://docs.sel4.systems/releases/sel4/17.0.0.html
- seL4 17.0.0 release-specific implementation caveats (SMP, DMA, VT-d chipset coverage and missing MSI remapping): https://github.com/seL4/seL4/blob/17.0.0/CAVEATS.md
- seL4 17.0.0 exact X64 verified configuration: https://github.com/seL4/seL4/blob/17.0.0/configs/X64_verified.cmake
- seL4 17.0.0 matching proof release: https://github.com/seL4/l4v/releases
- Exact versioned test and proof source identities: [SEL4-17.0.0-SOURCE-LOCK.md](../research/SEL4-17.0.0-SOURCE-LOCK.md)
