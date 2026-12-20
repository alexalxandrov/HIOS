# Agent A — kernel foundation survey

Status: OPEN RESEARCH TASK. Do not implement or choose the kernel.

## Objective

Independently evaluate the kernel foundation for HIOS Target 001, an HP EliteBook x360 1030 G4 with Intel Core i7-8665U (Whiskey Lake), x86_64, UEFI, 4 cores/8 threads, 15 GiB OS-visible memory, Linux-observed VT-d/IOMMU, and TPM 2.0.

The target architecture is native and bare-metal. No VM-based OS composition is permitted. Emulator use for development tests is allowed.

## Candidates

At minimum:
- seL4 PC99 x86-64;
- L4Re/Fiasco.OC x86-64;
- NOVA x86-64, considering its non-VM native multi-server environment;
- one alternative or custom-kernel option if evidence justifies it.

Genode is reference-only; do not recommend adopting it as the base or importing its subsystems.

## Questions to answer

1. Can the kernel boot on generic x86-64 UEFI PC hardware like Target 001? What boot protocol and bootloader are used?
2. Does it support the relevant CPU features, APIC/x2APIC, timer, SMP, ACPI, PCI enumeration and fault handling?
3. How are capabilities/objects/authority represented and delegated?
4. How are MMIO, I/O ports, interrupts, DMA and IOMMU handled?
5. Which parts are formally verified, for which exact configuration and assumptions? What is excluded?
6. How mature are native user-space services, process manager, VFS, network, USB, graphics and storage?
7. What is the exact license of the kernel and the necessary userland components?
8. How hard would it be to build a daily-use desktop without VMs?
9. Which target-001 hardware can be supported early?
10. What are the maintenance, debugging, tooling and agent-development implications?

## Required output

Write `docs/research/reports/REPORT-A-KERNELS.md`.

Include:
- a comparison table;
- exact upstream repositories, tags/commits, and license files;
- build instructions for a minimal kernel-only configuration (do not run on the host; document only);
- boot protocol requirements;
- seL4 proof matrix and precise caveats;
- IOMMU/DMA matrix;
- target-specific gaps;
- a reasoned recommendation and confidence level;
- explicit counterarguments against your recommendation.

Do not mark an ADR accepted. Do not change kernel selection in project docs.

## Acceptance criteria

The report must cite primary sources, distinguish verified facts from inference, and explain why a kernel suitable for embedded certification may or may not be a practical foundation for a rich desktop OS.
