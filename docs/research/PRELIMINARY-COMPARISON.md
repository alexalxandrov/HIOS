# Preliminary comparison — kernel and component OS candidates

Status: RESEARCHING. This document records initial source-based observations, not a ranking or a decision. Checked 2026-12-20.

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

