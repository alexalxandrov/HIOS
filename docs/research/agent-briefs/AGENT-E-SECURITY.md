# Agent E — platform security, IOMMU, boot chain and file trust

Status: OPEN RESEARCH TASK. Do not change firmware, keys, boot settings, disks, or host configuration.

## Objective

Develop an evidence-based security model for HIOS Target 001, with emphasis on hardware-enforced boundaries and the requested strict file-ingestion control.

## Target observations

The owner's Kali logs show:
- UEFI boot;
- TPM sysfs device reporting major version 2;
- Secure Boot disabled at collection time;
- Linux DMAR initialization messages;
- translated default DMA domain;
- queued invalidation and interrupt remapping enabled;
- 23 Linux IOMMU groups;
- xHCI shares group 5 with SRAM;
- group 12 contains LPC, audio, SMBus and SPI functions;
- AX200, NVMe, LTE, Thunderbolt NHI and Thunderbolt USB each appeared in separate groups in this boot.

These are Linux observations, not HIOS validation.

## Questions

1. Which ACPI tables and structures are needed for UEFI boot, PCI discovery, APIC, IOMMU, I2C and power management?
2. How should HIOS parse DMAR device scopes and initialize VT-d safely?
3. How should device ownership, DMA domains, interrupt remapping and reset/reassignment work?
4. What limitations exist in seL4's verified x64 configuration with respect to IOMMU and startup?
5. What are TPM 2.0 measured boot, sealing, attestation and recovery options for a self-built desktop?
6. What Secure Boot key ownership and update model should a personal OS use?
7. How can untrusted files be ingested, quarantined, parsed, scanned and executed under policy?
8. What can fanotify/IMA/fs-verity teach us, and what must be implemented differently in a non-Linux OS?
9. How do we prevent fail-open behaviour if the scanner or policy service crashes?
10. What should be excluded from the early threat model?

## Required output

Write `docs/research/reports/REPORT-E-SECURITY.md`.

Include:
- hardware security capability matrix;
- boot-chain diagram;
- IOMMU/device authority model;
- file trust lifecycle;
- service failure and recovery scenarios;
- seL4 proof-scope caveats;
- attack tree or abuse cases;
- security validation tests;
- source URLs, dates, and uncertainty labels.

Do not claim that signatures, antivirus, TPM presence, Secure Boot, or a microkernel alone make the system secure.


## Additional required findings — checked 2026-12-20

The report must explicitly distinguish:
- UEFI Secure Boot image authentication from TPM measured boot/PCR logging;
- TPM device presence from provisioning, active PCR banks, event-log validity and successful HIOS attestation;
- a TPM quote from a policy decision that interprets its PCR/event-log state;
- signed content from benign content, and malware-scan verdicts from execution authorization.

For Intel VT-d, map the full flow from ACPI DMAR parsing through requester-ID/device-scope resolution, default-deny DMA domains, context/IOTLB invalidation and completion, interrupt remapping, ACS/P2P isolation, bus-master enablement and driver teardown. Explain when a device must be disabled rather than mapped permissively.

Use Target 001's xHCI/shared-SRAM group as a concrete case study. Do not treat Linux IOMMU group numbers alone as proof of hardware isolation.

For file trust, explicitly cover immutable object identity, scan/parse TOCTOU, archives and decompression limits, path traversal/link handling, alternate streams/metadata, encrypted containers, mmap/execute paths, signature provenance, and scanner/policy fail-closed behaviour.

Primary references:
- https://cdrdv2-public.intel.com/831418/vt-directed-io-spec.pdf
- https://uefi.org/specs/UEFI/2.10/32_Secure_Boot_and_Driver_Signing.html
- https://uefi.org/specs/UEFI/2.10/03_Boot_Manager.html
- https://trustedcomputinggroup.org/resource/pc-client-firmware-integrity-measurement-specification/
- https://docs.sel4.systems/projects/sel4/verified-configurations.html


## Mandatory seL4 17.0.0 release-specific caveats — 2026-12-20

The owner has accepted standalone seL4 as the HIOS kernel (ADR-0001). The report must evaluate the exact baseline release 17.0.0, not generic seL4 assumptions.

The release CAVEATS.md says:
- DMA-capable user-level drivers must be trusted to configure devices safely unless the IOMMU is genuinely restricting DMA;
- IOMMU/SMMU is outside current verified configurations;
- Intel VT-d testing is listed only for Q35 Express and Intel 5500; other chipsets may disable IOMMU, hang during bootstrap or behave incorrectly;
- IOMMU interrupt remapping for MSI/MSI-X is not implemented in this release;
- no x86 configuration has timing or other microarchitectural-channel guarantees; timing channels may leak secrets between user-level threads, with existing mitigations unlikely to be sufficient for dynamic systems.

Target 001's inventory identifies Cannon Point-LP PCH functions and reports Linux interrupt remapping. Explicitly distinguish this Linux state from what seL4 17.0.0 actually configures. The target is outside the documented chipset test matrix.

Required output additions:
1. A per-device matrix for NVMe, AX200, xHCI, UHD 620, Thunderbolt and other DMA/interrupt sources: bus mastering, DMA, MSI/MSI-X/INTx, requester ID, isolation boundary, reset/fence behaviour and seL4 support evidence.
2. A decision tree for keeping a device disabled, treating its driver as TCB, or enabling it only after a demonstrable DMA plus interrupt isolation implementation.
3. A threat analysis for dynamic x86 side channels, SMT, co-residency, CPU/cache partitioning, constant-time cryptography and what HIOS cannot claim.
4. Conditions under which these gaps would justify reopening ADR-0001, with testable evidence rather than general preference.

Do not suggest changing BIOS/EFI settings or using the disable_iommu boot parameter on Target 001. The current owner inventory and active seL4 qualification plan remain read-only.
Reference: https://github.com/seL4/seL4/blob/17.0.0/CAVEATS.md
