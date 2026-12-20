# ADR-0001: Kernel foundation

- Status: PROPOSED
- Date: 2026-12-20
- Decision owner: HIOS project owner
- Scope: initial native x86_64 bare-metal target

## Context

HIOS is a native, component-oriented operating system. Its target architecture does not use virtual machines as the normal mechanism for composing operating-system subsystems.

The first hardware target is documented in PLATFORM_TARGET_001.md: HP EliteBook x360 1030 G4, Intel Core i7-8665U, x86_64, UEFI, 4 cores / 8 threads, 15 GiB OS-visible memory.

The project needs a small authority-enforcing kernel, native user-space services, isolated drivers, and a practical path to a general-purpose desktop.

## Options to evaluate

1. seL4 PC99 x86_64.
2. NOVA or another capability-oriented microkernel.
3. L4Re/Fiasco.OC family.
4. HelenOS or another complete microkernel OS as an architectural reference and possible code donor, subject to review.
5. A new HIOS kernel.
6. A hybrid design in which a donor kernel is modified extensively; this option must be compared carefully against a clean native architecture.

## seL4 evidence and caveats

Official seL4 documentation lists PC99-style 64-bit x86 support. It lists the x64 proof configuration separately from the general platform support.

The official verified-configurations page states that the x64 proof configuration excludes VT-x and VT-d. It also states that current verified configurations do not include device address translation through an IOMMU. Therefore:
- seL4 x86_64 support is a credible candidate for this machine;
- the presence of VT-x/VT-d in the HP does not mean those features are covered by the x64 proof;
- enabling the seL4 x86 KernelIOMMU option must be treated as an unverified configuration unless the project establishes otherwise;
- the proof for the kernel must not be represented as a proof of the bootloader, drivers, HIOS services, or hardware.

The current documented x86 microarchitecture selections include generic and several named generations up to Skylake. Whiskey Lake is not a named target in that list. The generic configuration should be evaluated first; do not silently claim Whiskey Lake equals Skylake.

References:
- https://docs.sel4.systems/Hardware/
- https://docs.sel4.systems/projects/sel4/verified-configurations.html
- https://docs.sel4.systems/projects/sel4/configurations.html
- https://docs.sel4.systems/projects/sel4/frequently-asked-questions.html

## Decision

No kernel is selected by this ADR. seL4 remains a leading candidate for prototype evaluation, not an approved final foundation.

## Required evaluation

- Build the documented x86_64 generic configuration with a pinned toolchain.
- Inspect the exact generated kernel configuration and proof applicability.
- Run upstream tests in an emulator for early iteration; emulator use is development-only.
- Boot on the physical HP only after a recovery path exists.
- Test memory map, APIC, timer, SMP, PCI enumeration, fault handling, and performance.
- Separately evaluate IOMMU support and record the proof status of the exact configuration.
- Compare the development effort and service ecosystem with at least one alternative microkernel.

## Security consequences

A smaller kernel can reduce the privileged code base, but does not eliminate vulnerabilities in drivers, startup code, services, or hardware. Any capability model must be paired with a clear authority-allocation policy.

## Licensing consequences

Review the exact upstream repository, version, license files, generated code, and dependencies before importing seL4 or any alternative kernel into HIOS. This ADR does not grant blanket code-import approval.

## Reversal / migration

Because no kernel is selected, no migration is required. When a kernel is accepted, record the kernel ABI, boot protocol, IPC assumptions, and migration cost in a new or amended ADR.


## Additional L4Re evidence — 2026-12-20

L4Re/Fiasco is now a serious practical alternative to seL4 alone because its public framework includes x86-64 support, a generic ACPI-oriented PC path, a UEFI image workflow, the Io resource manager, DMA-space/IOMMU mechanisms, and user-level services including NVMe. These are framework capabilities, not proof that the HP laptop or all its peripherals will work.

L4Re Secure Separation Kernel CC 1.0.2 separately received EUCC High / EAL4+ certification for its exact evaluated TOE/configuration. The certificate and Security Target must not be attributed to public upstream Fiasco `main`, all L4Re components, HIOS, the HP firmware, drivers, or a future HIOS image. Its published target hardware range (Intel Broadwell–Meteor Lake, VT-x/EPT and Intel IOMMU) makes Target 001 relevant, but does not certify the laptop.

The Security Target has material constraints:
- exclusive PCI-device reassignment is done by rebooting into another configuration;
- its strongest side-channel separation assumptions include CPU cores on different sockets with no shared L1/L2 and other microarchitectural structures; Target 001 is single-socket;
- device isolation depends on ACS / PCI topology constraints, which must be checked against the target's actual root-port and requester-ID topology.

The current public L4Re framework moved to MIT for Kernkonzept-controlled components from 2025-09-15, but third-party dependencies retain their own licenses. The certified SSK's security support/advisories are associated with a purchased support option. Treat public framework licensing, the certified commercial product, and support availability as separate questions.

The current research priority is therefore **L4Re/Fiasco public framework first for a practical prototype comparison, standalone seL4 second for a formal-assurance comparison**. Microkit 2.4.0 must be evaluated separately because it uses MCS and a static architecture model; the standalone X64 seL4 proof does not cover MCS, SMP, IOMMU, boot startup, or HIOS services.

No selection is made by this addendum. ADR-0001 remains PROPOSED until the owner explicitly approves a decision after matched prototype testing.
