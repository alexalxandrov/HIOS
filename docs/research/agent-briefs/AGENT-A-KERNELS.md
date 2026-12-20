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

## Mandatory release baseline update — 2026-12-20

Evaluate the current official release pair, **seL4 17.0.0 + Microkit 2.4.0**, not only older 16.0.0/2.3.x material. Both 17.0.0 and Microkit 2.4.0 are breaking releases; document the exact tags/commits and migration implications.

The report must explicitly assess these release-note items against HIOS:
- x86_64 kernel-entry RFLAGS sanitisation fix (the old behaviour could crash the kernel; affected verified x86_64 configurations);
- VT-d IOMMU cache invalidation/unmap fix (the affected `KernelIOMMU` path is documented as unverified);
- Microkit 2.4.0 reply-capability and child fault-endpoint authority changes;
- the x86_64 IOMMU support first introduced in Microkit 2.3.0, including its 4 KiB IOMMU-page limitation.

Do not conflate implementation support with proof coverage. The current verified-configurations page states that no verified configuration accounts for IOMMU/SMMU device address translation or kernel startup at boot. The X64 verified configuration is C-level functional correctness without the fast path and lists PC99 as its platform. Record that Target 001 is not thereby a verified platform.

Use the current x86 configuration page to verify the supported `KernelX86MicroArch` values. Whiskey Lake is not explicitly listed in the currently documented set; do not assume equivalence to Skylake without an evidence-backed compatibility argument and a test plan.

Primary sources, checked 2026-12-20:
- https://docs.sel4.systems/releases/sel4/17.0.0.html
- https://docs.sel4.systems/releases/microkit/2.4.0.html
- https://docs.sel4.systems/releases/microkit/2.3.0.html
- https://docs.sel4.systems/projects/sel4/verified-configurations.html
- https://docs.sel4.systems/projects/sel4/configurations.html
