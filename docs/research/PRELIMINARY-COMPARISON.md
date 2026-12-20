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
