# Preliminary comparison — kernel and component OS candidates

Status: HISTORICAL RESEARCH INPUT. ADR-0001 accepted standalone seL4 as HIOS kernel foundation on 2026-12-20. This comparison remains useful for alternative context and fallback rationale; it is not a live equal-candidate ranking.

## 1. seL4

Official x86 platform support includes PC99-style 64-bit x86. The documented x64 proof configuration establishes C-level functional correctness without the fast path. The verified-configuration documentation explicitly says current verified configurations do not account for device address translation through an IOMMU. The seL4 caveats likewise state that IOMMU/SMMU support is not part of verified configurations.

The x86 configuration documentation exposes a KernelIOMMU option for VT-d, but that must not be confused with the verified X64 configuration. The documented x86 microarchitecture option list includes generic, Nehalem, Westmere, Sandy Bridge, Ivy Bridge, Haswell, Broadwell, and Skylake; Whiskey Lake is not named.

Target 001 has Linux-observed VT-d initialization and interrupt remapping, but no HIOS-level validation. This makes seL4 a serious candidate, while requiring an explicit proof-scope and IOMMU engineering decision.

Sources:
- https://docs.sel4.systems/Hardware/
- https://docs.sel4.systems/Hardware/X64.html
- https://docs.sel4.systems/projects/sel4/verified-configurations.html
- https://docs.sel4.systems/projects/sel4/configurations.html
- https://github.com/seL4/seL4/blob/master/CAVEATS.md

## 2. L4Re / Fiasco.OC

The upstream L4Re microkernel repository documents x86-64 support and a build workflow. The core Fiasco kernel is MIT-licensed, with third-party portions carrying their own licenses. The L4Re Io server discovers platform devices, including PCI and ACPI resources on x86, and grants clients access to I/O memory, I/O ports, and interrupts. This is directly relevant to HIOS's native device/resource broker design.

Important limitation: the kernel repository does not contain the complete L4Re user-level operating-system environment. Evaluate the kernel and user-space framework separately.

Sources:
- https://github.com/L4Re/fiasco
- https://www.l4re.org/doc/io.html
- https://l4re.org/bsp/

## 3. NOVA

NOVA describes itself as a capability-based microhypervisor with a small TCB, scheduling, communication, spatial/temporal separation, and user-mode multi-server services. Its README documents generic x86-64 ACPI builds, optional VT-d, and optional control-flow protection levels. Its stated primary design includes virtual-machine support; HIOS must evaluate whether the native multi-server environment is useful without adopting VM composition. The project describes itself as experimental and not feature-complete.

Sources:
- https://github.com/udosteinberg/NOVA
- https://hypervisor.org/

## 4. HelenOS

HelenOS describes itself as a portable microkernel-based multiserver OS implemented from scratch. Filesystems, networking, drivers, and GUI are decomposed into user-space components communicating by message passing. The project explicitly prioritizes a clean native design over compatibility with existing OS APIs.

This is a valuable architecture reference. Before considering code donation, confirm the exact x86-64 support, component maturity, active maintenance, and file-level licenses.

Source:
- https://github.com/HelenOS/helenos

## 5. Redox OS

Redox is a Rust-based microkernel OS with a broader userland, filesystem, display server, and application environment. Its documentation describes user-space drivers and service components communicating through schemes. The driver documentation warns that porting a monolithic-kernel driver is hard because it depends on internal kernel APIs and must be adapted/reworked. The project describes capability-based security as an ongoing migration in its scheme/namespace model, so HIOS must not assume a fully capability-enforced design everywhere.

This makes Redox valuable as a donor/research source for Rust components, user-space services, and desktop engineering, but it needs a per-component security and maturity review.

Sources:
- https://github.com/redox-os/redox
- https://github.com/redox-os/drivers
- https://github.com/redox-os/book

## 6. Initial comparison dimensions

No weighted score is assigned yet. Agents must gather evidence for:
- x86-64 PC compatibility and boot path;
- SMP, APIC, timer and ACPI support;
- memory management and capabilities;
- driver execution model;
- PCI/MMIO/IRQ/DMA/IOMMU enforcement;
- available native user-space services;
- filesystem/network/USB/graphics maturity;
- formal verification scope;
- code quality, maintenance and vulnerability process;
- licenses and donor integration effort;
- ability to build a usable desktop without VMs.

## 7. Key caution

A microkernel's size or formal proof is not a full-system security rating. HIOS's TCB includes boot chain, kernel configuration, memory/device managers, IOMMU setup, firmware interaction, services with authority, driver adapters, cryptography, update mechanisms, and hardware assumptions. Each candidate must be evaluated as a system-building foundation, not only by kernel LOC or headline proof claims.


## 8. Additional current findings: Microkit and QNX

### seL4 Microkit x86_64 IOMMU support

Microkit 2.3.0 release notes explicitly announce x86_64 IOMMU support and explain a breaking change: x86_64 systems now build with IOMMU enabled by default, so systems performing DMA must specify their IOMMU setup. This is meaningful implementation progress for an HIOS prototype.

However, this does not erase the formal-assurance caveat above. The seL4 verified-configurations page states that current verified configurations do not account for device address translation via IOMMU. HIOS must record separately:
- whether the code path exists in the selected seL4/Microkit release;
- whether the exact IOMMU setup works on Target 001;
- whether the exact setup is covered by seL4 proofs (currently documented as not covered);
- what HIOS services, boot code, firmware and drivers remain outside the proof.

Sources:
- https://docs.sel4.systems/releases/microkit/2.3.0
- https://docs.sel4.systems/projects/sel4/verified-configurations.html

### QNX Neutrino and BlackBerry-inspired design

QNX Neutrino's official documentation describes each driver as a separate process with its own virtual address space. Drivers and filesystems can be implemented as resource managers using the same user-level process model and message-passing interfaces. This is directly relevant to HIOS's desired fault containment and service restart model.

Current QNX product material also advertises an IOMMU/SMMU manager, secure boot using TPM/TrustZone, secure activity logging and high-availability restart management. These are product-level descriptions and must be verified against the exact QNX version and licensed components before treating them as available features.

QNX Everywhere offers free access to QNX SDP 8.0 for individual non-commercial use, but this is not an open-source license and does not grant HIOS rights to redistribute QNX source or binaries as part of a new OS. QNX remains a design reference and optional learning platform, not an approved donor.

Sources:
- https://qnx.com/developers/docs/7.1/com.qnx.doc.neutrino.user_guide/topic/os_intro_Unique.html
- https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_sys_arch/resource.html
- https://blackberry.qnx.com/content/dam/bbcomv4/qnx/software-solutions/embedded-software/qnx-neutrino-rtos/pdf/QNX-Neutrino-Product-Brief-v7.pdf
- https://qnx.software/en/developers/get-started/qnx-everywhere/licensing

## 9. Driver-framework comparison: useful patterns, not portable code

| Source | Useful concepts to study | Important limitation |
|---|---|---|
| Linux | Broadest Target 001 device support; DMA API; firmware loading; subsystem decomposition; DRM, mac80211/cfg80211, NVMe, xHCI | Drivers depend heavily on Linux internal APIs and often GPL licensing; porting requires a compatibility layer or substantial adaptation |
| FreeBSD | Newbus device tree; resource allocation; bus_space and busdma; USB layers; CAM storage abstraction | Drivers remain kernel components in the conventional FreeBSD model; handbook material may be older than current implementation |
| ReactOS | NT I/O manager; IRPs; PnP; bus/class/miniport/filter driver stacks; NT compatibility semantics | Not a capability microkernel; alpha quality; source licensing must be checked per file and dependency |
| QNX | User-process drivers/resource managers; message-passing service boundary; service restart and pathname-space mapping | Proprietary product; do not copy implementation code without explicit redistribution rights |
| L4Re | User-level device/resource management, ACPI/PCIe discovery, I/O memory and IRQ delegation, existing NVMe/AHCI/network services | Evaluate exact component maturity and licenses; do not assume the framework is a turnkey laptop desktop |
| Redox | User-space drivers and schemes; Rust service components; integrated general-purpose OS development | Driver porting from monolithic kernels requires rework; assess maturity, unsafe code and capability enforcement per component |

Primary references:
- Linux DMA API: https://docs.kernel.org/next/core-api/dma-api.html
- FreeBSD Architecture Handbook: https://docs.freebsd.org/en/books/arch-handbook/book/
- ReactOS architecture: https://reactos.org/architecture/
- QNX driver/resource-manager model: https://qnx.com/developers/docs/7.1/com.qnx.doc.neutrino.user_guide/topic/os_intro_Unique.html
- L4Re introduction: https://www.l4re.org/detailed_introduction/index.html
- Redox driver documentation: https://github.com/redox-os/book

## 10. seL4/Microkit release and security update — checked 2026-12-20

The previous notes described Microkit 2.3.0 as the current practical baseline. That is now outdated. The official release material identifies **seL4 17.0.0** and **Microkit 2.4.0** as the October 30, 2026 release pair. Microkit 2.4.0 updates its bundled seL4 from 16.0.0 to 17.0.0 and is a breaking release.

### Changes relevant to HIOS

- **x86_64 kernel-entry hardening:** seL4 17.0.0 fixes a kernel crash reachable by any thread without capabilities: user-controlled flags could remain set across kernel entry; `NT` could cause a triple fault on return, and `DF` was not cleared on syscall, interrupt, and exception entry. The release notes classify the issue as critical and say it affected x86_64 and ia32, including verified configurations. This is a concrete reminder that formal verification does not cover every assumption and code path.
- **VT-d/IOMMU stale-state fix:** the release fixes incorrect IOMMU cache invalidation on VT-d unmap operations. The changelog says the prior defect could leave DMA access to unmapped/reallocated memory. It explicitly classifies x86 `KernelIOMMU` as unverified. Exploitability required IOSpace or IO page-table authority and a DMA-capable device; the notes state standard Microkit and CAmkES systems do not expose those capabilities to user level.
- **Other x86 changes:** seL4 17.0.0 includes fixes to IOAPIC redirection-table initialization, ASID validation in the fastpath, and SMP alignment/state. The fastpath ASID fix is not part of the verified x64 configuration.
- **Microkit protection-domain authority:** Microkit 2.4.0 removes grant-reply permission from reply capabilities and stops child protection domains from inheriting their parent's fault-endpoint capability. The release notes describe the prior fault-endpoint behaviour as allowing a child to send fake faults to its parent (2.3.1) or receive/consume parent faults (2.3.0 and earlier).
- **IOMMU feature history:** Microkit 2.3.0 introduced x86_64 IOMMU support, enabled it by default for x86_64 builds, and added the `<io_address_space>` configuration plus an `x86_64_iommu_dma_test` example. Its notes say the IOMMU path supports only 4 KiB pages due to kernel limitations. Microkit 2.4.0's release notes do not announce a new IOMMU feature or a change in its proof status; do not treat the release bump as proof coverage.

### Assurance boundary — unchanged critical caveat

The current seL4 verified-configurations documentation still says that **none** of the verified configurations account for device address translation through an IOMMU/SMMU, debug/profiling/printing interfaces, or kernel startup at boot. The X64 verified configuration remains described as Intel x64, floating point enabled, no hypervisor/VT-x mode, and C-level functional correctness **without the fast path**; PC99 is the listed verified platform. This is not a claim that HIOS Target 001 is itself a verified platform.

The x86 configuration documentation currently lists `KernelIOMMU` as supported for VT-d and enabled by default, but lists microarchitecture options only through Skylake (plus generic and older families). Whiskey Lake is still not named. Do not silently equate Whiskey Lake with Skylake: test the generic configuration and document the CPU feature set explicitly.

### HIOS evaluation consequences

1. Track the release baseline as **seL4 17.0.0 + Microkit 2.4.0**, not 16.0.0 + 2.3.0.
2. Read and follow the 17.0.0 and 2.4.0 upgrade notes before any prototype work; both releases contain breaking changes.
3. Add regression tests for untrusted x86 RFLAGS on entry/return, IOMMU map/unmap and cache invalidation, IOAPIC routing, SMP startup, and device DMA isolation.
4. Keep three separate status fields in the decision record: (a) code/configuration support, (b) successful VT-d operation on Target 001, and (c) inclusion in the exact formal-proof scope. The current source documentation supports (a), but does not establish (b) or (c).
5. No kernel decision is made here. This update changes the research baseline, not an ADR status.

Sources (official primary sources; checked 2026-12-20):
- seL4 17.0.0 release notes: https://docs.sel4.systems/releases/sel4/17.0.0.html
- Microkit 2.4.0 release notes: https://docs.sel4.systems/releases/microkit/2.4.0.html
- Microkit 2.3.0 release notes (x86_64 IOMMU introduction): https://docs.sel4.systems/releases/microkit/2.3.0.html
- Verified configurations and explicit IOMMU/startup exclusions: https://docs.sel4.systems/projects/sel4/verified-configurations.html
- Current x86 configuration options: https://docs.sel4.systems/projects/sel4/configurations.html
- seL4 release announcements: https://sel4.discourse.group/t/october-2026-releases-of-sel4-microkit-camkes-capdl-and-rust-support/1089


## 11. Target 001 driver evidence — initial donor shortlist

A partial device survey is now recorded in [REPORT-C-DRIVERS.md](reports/REPORT-C-DRIVERS.md). It is a source-based synthesis, not an independent agent report, hardware validation, code-import approval, or implementation authorization.

The first practical sequence is:

1. **UEFI GOP framebuffer** for first visible output; defer i915/DRM and GPU acceleration.
2. **FreeBSD NVMe** as the leading initial storage code-donor candidate. The inspected PCI/controller/queue/namespace files carry BSD-2-Clause headers. Their FreeBSD device, DMA, interrupt, and memory dependencies still need replacement by HIOS interfaces.
3. **FreeBSD xHCI** as the leading USB controller code-donor candidate. The inspected xHCI PCI glue, controller core, and register header carry BSD-2-Clause headers; the wider USB stack remains a separate porting and license audit. Start with HID-only.
4. **FreeBSD native iwx** as a later AX200 candidate. It explicitly lists PCI 8086:2723, but its support is not full 802.11ax or hardware crypto-offload parity. Its source has mixed SPDX expressions and needs a file-by-file audit. The required `iwlwifi-cc-a0-77.ucode` firmware blob has separate licensing terms.

The target's observed Linux IOMMU topology puts NVMe and AX200 in their own groups, while the built-in xHCI controller shares a group with Intel shared SRAM. HIOS must reproduce and validate this topology before device assignment; Linux observations are not HIOS enforcement.

These findings change the initial **driver donor shortlist**, not the kernel choice. The kernel and all ADRs remain undecided/PROPOSED. No donor code has been imported.

Checked 2026-12-20. Exact source revisions, file paths, license samples, limitations, validation gates, and unknowns are in the report.


## 12. Kernel foundation comparison — L4Re vs standalone seL4 vs Microkit

The initial kernel survey is now recorded in [REPORT-A-KERNELS.md](reports/REPORT-A-KERNELS.md). This is a preliminary source-based synthesis, not an independent-agent deliverable or an accepted architecture decision.

### L4Re/Fiasco moves to the practical lead

The public L4Re framework has native x86-64 support, an ACPI-oriented generic PC platform, a documented x86-64 UEFI image path, a user-level Io/resource manager, DMA-space/IOMMU facilities, and additional native OS components including an NVMe server. Current L4Re packages controlled by Kernkonzept declare MIT at package level from the 2025 license transition; third-party components and their dependencies retain their own licenses. This is a more complete starting ecosystem than seL4 alone.

This does **not** mean the certified L4Re Secure Separation Kernel is equivalent to current public upstream Fiasco, or that the full framework is a ready-made laptop desktop.

### Certification boundary and Target 001 caveats

The specific L4Re Secure Separation Kernel CC 1.0.2 target received EUCC High / EAL4+ certification. Its Security Target lists Intel Broadwell through Meteor Lake with VT-x/EPT and Intel IOMMU. Target 001's i7-8665U is within the stated generation range and Linux inventory observes VT-x/EPT and VT-d, but this does not certify the HP platform or HIOS.

Two constraints materially affect HIOS:
- the evaluated model permits reassignment of PCI devices only after rebooting into another configuration;
- the strongest separation assumptions include CPU cores on different sockets without shared L1/L2 and related microarchitectural structures. Target 001 is a single-socket laptop, so do not claim the evaluated strong side-channel separation between workloads on this machine.

The certificate applies only to exact SSK 1.0.2 TOE/configurations and assumptions. It does not certify public upstream main, HIOS, device drivers, laptop firmware, bootloader, or the cryptographic strength of mechanisms. Security updates/advisories for the certified SSK are supplied through a purchased support option; access/terms must be evaluated separately.

### seL4 and Microkit must be evaluated separately

The documented seL4 X64 configuration is C-level functional correctness without the fast path and is scoped to PC99. Current verified configurations do not account for IOMMU device address translation or kernel startup. SMP and IOMMU code paths must not be represented as covered by the X64 proof.

Microkit 2.4.0 always uses the MCS seL4 configuration and targets static architectures with resources assigned at initialization. Its security and authority improvements are valuable, but MCS C implementation proof is not complete for x86. Microkit is a useful static-system SDK, not a ready general-purpose desktop OS nor a shortcut to transferring the X64 proof to an MCS/SMP/IOMMU laptop configuration.

### Preliminary research order, not a decision

1. L4Re/Fiasco public framework — practical prototype lead.
2. Standalone seL4 — formal-assurance / capability-model comparator.
3. Redox and HelenOS — complete native OS/service comparators.
4. NOVA/NRE — capability architecture comparator with larger maturity gaps.

Keep the kernel ADR PROPOSED. Compare the same UEFI boot, ACPI/APIC/SMP, PCI, restrictive DMA/IOMMU, framebuffer, NVMe and HID-service milestones before any selection.


## 13. Owner decision — standalone seL4 selected (2026-12-20)

The owner has accepted **standalone upstream seL4 as the HIOS kernel foundation** in [ADR-0001](../adr/0001-kernel-foundation.md). The L4Re-first ordering in earlier sections is historical and no longer represents the project's active direction.

The active next step is to qualify seL4 17.0.0 and its matching proof sources against Target 001. L4Re/Fiasco remains a conditional fallback/reference only if a mandatory requirement is shown to be unachievable with seL4 at acceptable residual risk. This is not an instruction to build both kernels in parallel.

The most consequential remaining evidence gaps are:
- the X64 verified config is single-core; x86 SMP is supported but explicitly unverified;
- seL4's x86 SMP caveats say the SMP configuration is not expected to satisfy strong intransitive non-interference for information flow;
- the X64 proof does not cover IOMMU translation, kernel startup or the full boot chain;
- unverified DMA-capable devices require trusted driver authority and strict capability allocation;
- the release-17.0.0 X64 configuration sets `KernelFastpath=ON`, while the release caveats and overview describe X64 proof as having no fast-path proof; this must be resolved from the matching source and proof artifacts before relying on it.

See [SEL4-QUALIFICATION-PLAN.md](SEL4-QUALIFICATION-PLAN.md). The selected kernel family is decided; exact configuration and hardware qualification are not.
