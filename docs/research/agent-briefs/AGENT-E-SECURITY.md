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
