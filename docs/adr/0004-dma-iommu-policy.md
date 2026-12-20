# ADR-0004: DMA and IOMMU security policy

- Status: PROPOSED
- Date: 2026-12-20
- Decision owner: HIOS project owner

## Context

The HP target runs Linux with Intel VT-d initialization messages, translated default DMA domains, queued invalidation, and interrupt remapping enabled. Linux reports 23 IOMMU groups.

The queried sysfs path did not expose the DMAR table, but kernel logs identify DMAR units and Intel VT-d. This is evidence that Linux initialized IOMMU on the collected boot, not a complete HIOS qualification.

The seL4 documentation currently states that its x64 verified configuration excludes VT-x and VT-d, and that current verified configurations do not account for IOMMU device address translation. An seL4 build with KernelIOMMU must therefore be treated as outside that documented verified configuration unless upstream verification status changes and is re-evaluated.

## Proposed policy

1. Enumerate ACPI DMAR structures and PCI device scopes before assigning DMA-capable devices.
2. Keep devices in their hardware isolation groups; do not assume functions in one IOMMU group can be independently isolated.
3. Require explicit device-to-domain assignment and bounded DMA apertures.
4. Do not expose IOMMU programming authority to ordinary drivers.
5. Use interrupt remapping where supported and configured.
6. Require DMA quiescence, device reset, and mapping invalidation before device reassignment or driver restart.
7. Keep Thunderbolt PCIe tunnelling and hotplug disabled until the authorization and DMA model is implemented and tested.
8. Make IOMMU initialization fail closed for devices that HIOS intends to trust but cannot constrain.
9. Record exceptions for firmware-reserved or platform-managed devices; do not invent blanket passthrough mappings.
10. Test malicious DMA, stale mappings, reset races, interrupt spoofing, and service crash scenarios.

## Target-specific observations

- Linux reported groups 0–22.
- PCI function 00:14.0 (xHCI) shares group 5 with 00:14.2 (shared SRAM).
- Group 12 contains 00:1f.0 (LPC), 00:1f.3 (audio), 00:1f.4 (SMBus), and 00:1f.5 (SPI).
- AX200 (6e:00.0), NVMe (6f:00.0), LTE (01:00.0), Thunderbolt NHI (05:00.0), and Thunderbolt USB controller (39:00.0) each appeared in separate groups in this Linux boot.

These observations must be revalidated by HIOS itself. Grouping may vary with firmware, kernel settings, device topology, or hardware configuration.

## Decision

IOMMU-aware device ownership is proposed as a required security property. No claim is made that the exact seL4 IOMMU implementation is formally verified or that HIOS currently enforces DMA isolation.

## Required validation

- Read and parse ACPI DMAR and relevant ACPI tables in HIOS.
- Compare HIOS device scopes against Linux's observed group topology.
- Confirm VT-d enablement and interrupt remapping on target hardware.
- Test each device with restrictive DMA mappings.
- Verify that unmapped DMA faults are contained and logged.
- Verify mapping invalidation before page reuse.
- Test device reset and driver restart with outstanding DMA.
- Review the exact kernel configuration and proof scope.

## Security consequences

IOMMU misconfiguration can expose arbitrary memory to a DMA-capable device. A microkernel does not prevent DMA on its own. The implementation of IOMMU tables, invalidation, interrupt remapping, and device lifecycle is security-critical.

## Licensing consequences

This ADR concerns architecture and behaviour. Any imported IOMMU implementation code requires separate provenance and license review.

## Reversal / migration

If the target firmware cannot provide adequate isolation, HIOS must document a reduced hardware support profile or disable high-risk devices. Security must not be weakened silently to make unsupported devices work.


## Additional implementation constraints — 2026-12-20

The security survey in [REPORT-E-SECURITY.md](../research/reports/REPORT-E-SECURITY.md) refines the proposed policy:

1. Treat the ACPI DMAR table as authoritative platform input only after strict bounds, length, checksum, device-scope and reserved-region validation.
2. Resolve each PCI requester ID to the correct DRHD/IOMMU unit and isolation group; include bridges, aliases, shared functions, root ports and ACS/P2P behaviour.
3. Keep default-deny mappings. Avoid broad identity mappings; explicitly document any firmware-reserved/RMRR mapping and its security consequences.
4. Do not enable PCI bus mastering until a device/group has a valid context and DMA domain and the required invalidations have completed.
5. Keep interrupt remapping enabled where supported; validate MSI/MSI-X source and destination handling.
6. Treat context-cache/IOTLB invalidation completion and memory-reuse ordering as correctness/security invariants.
7. On driver crash, first mask interrupts and quiesce/reset the device, then invalidate/revoke DMA mappings; never reuse buffers while a device may still reach them.
8. PCIe ACS and root-port topology must be evaluated rather than inferred from Linux IOMMU group numbers alone. An unsafe or ambiguous group stays together.
9. HIOS Secure Boot and measured boot are distinct. DMA policy does not become trusted merely because an EFI image was signed or a TPM exists.
10. TPM and firmware changes are out of scope until a physical recovery path is demonstrated and owner approval is obtained.

Intel VT-d implementation details and the Target 001 Linux observations are described in the linked report. No HIOS implementation or target hardware validation is claimed by this addendum.
