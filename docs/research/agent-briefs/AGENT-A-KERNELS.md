# Agent A — kernel foundation survey

Status: OPEN INDEPENDENT CHALLENGE TASK. ADR-0001 has accepted standalone seL4 as the HIOS kernel. Do not change the decision; test it rigorously and report disconfirming evidence.

## Objective

Independently assess whether the accepted standalone seL4 foundation can satisfy HIOS Target 001 requirements: HP EliteBook x360 1030 G4, Intel Core i7-8665U (Whiskey Lake), x86_64, UEFI, 4 cores/8 threads, 15 GiB OS-visible memory, Linux-observed VT-d/IOMMU and TPM 2.0. The goal is to find real blockers or confirm the decision with bounded evidence, not to run an equal-candidate popularity contest.

The target architecture is native and bare-metal. No VM-based OS composition is permitted. Emulator use for development tests is allowed.

## Candidates

Required subject:
- standalone seL4 17.0.0, matching proof sources and exact X64/SMP/IOMMU configurations.

Conditional fallback evidence:
- public L4Re/Fiasco.OC x86-64, only to test whether it resolves a specific mandatory requirement seL4 cannot meet;
- NOVA or a new HIOS kernel only if a concrete blocking gap justifies reopening ADR-0001.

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

Write a new independent report at `docs/research/reports/REPORT-A-SEL4-CHALLENGE.md`. Preserve the existing Report A as historical research; do not overwrite its pre-decision findings.

Include:
- a requirement-by-requirement assessment of the accepted seL4 decision;
- exact upstream repositories, tags/commits, and license files;
- build instructions for a minimal kernel-only configuration (do not run on the host; document only);
- boot protocol requirements;
- seL4 proof matrix and precise caveats;
- IOMMU/DMA matrix;
- target-specific gaps;
- a clear result: support the accepted decision, or identify a blocking requirement and the evidence that justifies reopening ADR-0001;
- explicit counterarguments and the lowest-cost mitigations.

Do not change ADR status or kernel selection in project docs. Only the owner may reopen ADR-0001. The task is to challenge, not silently replace, the accepted decision.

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


## Mandatory L4Re evaluation update — 2026-12-20

Do not evaluate L4Re as a kernel-only alternative. Compare the **Fiasco kernel**, the **public L4Re operating-system framework**, and the **L4Re Secure Separation Kernel CC 1.0.2 evaluated product** as three distinct subjects.

The report must address:
- the exact scope of EUCC High / EAL4+ certification for SSK 1.0.2; do not transfer the certificate to the public upstream framework, HIOS, hardware, boot chain or drivers;
- the Security Target's supported Intel Broadwell–Meteor Lake range, VT-x/EPT and Intel IOMMU requirements, and whether Target 001 satisfies the stated platform prerequisites;
- the requirement to reassign exclusive PCI devices only by rebooting into another configuration;
- the stated strong-separation / side-channel assumptions about separate CPU sockets and cache sharing, and the consequences for a single-socket laptop;
- PCI ACS / root-port topology requirements and how they relate to Target 001's observed Linux IOMMU groups;
- public L4Re UEFI image generation, ACPI/PCI/Io resource management, DMA-space/IOMMU mechanisms, service lifecycle, NVMe server and desktop-service maturity;
- exact package SPDX files, MIT license transition from 2025-09-15, excluded third-party dependencies, and current commercial security-support requirements for the certified SSK;
- L4Re NVMe server dependencies and whether its use of Virtio is only a component protocol or would force a VM-based HIOS architecture (it must not);
- L4Re USB coverage (currently documented OHCI/HID, not an assumed xHCI implementation) and Ixl NIC coverage (do not assume AX200 support).

Do not let the L4Re certificate automatically make L4Re the chosen kernel. The exact certified product has restrictions that may conflict with HIOS goals; test the public framework independently.

## Mandatory seL4 / Microkit distinction

Compare these separately:
1. standalone seL4 kernel with an HIOS-owned boot/runtime/service system;
2. Microkit 2.4.0 static MCS system-construction SDK.

Microkit always uses MCS configuration and a static resource assignment model. Record the current MCS proof status separately from the standalone X64 proof. Do not claim the standalone X64 proof covers MCS, SMP, IOMMU, kernel startup, bootloader or HIOS services.

Primary L4Re sources:
- https://github.com/L4Re/fiasco
- https://github.com/L4Re/l4re-core
- https://github.com/kernkonzept/nvme-driver
- https://github.com/l4re/usb
- https://github.com/l4re/ixl
- https://www.commoncriteriaportal.org/nfs/ccpfiles/files/epfiles/EUCC-3087-2026-04-0003.pdf
- https://www.commoncriteriaportal.org/nfs/ccpfiles/files/epfiles/EUCC-3087-2026-04-0003_ST.pdf
- https://www.kernkonzept.com/security/
