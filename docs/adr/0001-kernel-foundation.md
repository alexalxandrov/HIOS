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
