# HIOS project charter

Status: OWNER-APPROVED PROJECT BASELINE. Kernel foundation: standalone upstream seL4 (ADR-0001 ACCEPTED, 2026-12-20). Other ADRs remain individually subject to owner approval.

## Mission

Build an independent, security-first, general-purpose desktop operating system that runs natively on physical hardware. HIOS should combine a small trusted foundation, isolated native services, a carefully controlled driver ecosystem, a custom graphical environment, and a source-oriented software build system.

The project values verifiable boundaries and transparent provenance over compatibility at any cost.

## Intended properties

- Native bare-metal operation on x86_64 as the first target.
- A minimal trusted computing base (TCB), with drivers and complex services outside the kernel where feasible.
- Capability-oriented or equivalently strict authority management.
- Least-privilege services and applications.
- File-ingestion controls for USB, network downloads, removable media, archives, documents, and executable objects.
- Execution control independent of malware scanning.
- Immutable or cryptographically protected system components and verified updates.
- Auditable logs with tamper-evident integrity.
- Source-based package/build workflow with isolated builds and provenance.
- A custom GUI and desktop experience.
- A documented, selective reuse strategy for external code.
- A usable daily-driver target, developed incrementally rather than assumed at the start.

## Explicit non-goals

- A Linux distribution with a new theme or branding.
- A Qubes-style system whose normal application model depends on virtual machines.
- A Genode fork or Genode-based product.
- A collection of unrelated operating-system kernels stitched together.
- Blind binary compatibility with every Linux, BSD, or Windows application.
- A claim of absolute security or malware-free execution.
- A claim that every byte can be dynamically analysed with perfect detection.
- A requirement to rewrite every driver before the first boot.
- Commercial/QNX proprietary code reuse without explicit licensing rights.

## Initial target

The first development and validation target is Target 001: HP EliteBook x360 1030 G4, Intel Core i7-8665U (Whiskey Lake), x86_64, UEFI, 4 cores / 8 threads, and 15 GiB OS-visible RAM. The sanitized hardware profile is maintained in docs/PLATFORM_TARGET_001.md.

The profile records the observed chipset/platform, graphics, NVMe, Wi-Fi, USB, audio, input, camera, LTE, Thunderbolt, TPM, Secure Boot state and Linux IOMMU observations. These are inventory facts from the owner's Kali installation, not proof that HIOS supports them or that HIOS will reproduce the same IOMMU topology. Unknowns and unverified capabilities remain explicitly marked in the target profile and research reports. Raw host reports remain local and must not be published without privacy review.

Development-tool availability, spare test media and a tested physical recovery path remain open Phase 0 tasks. No firmware, EFI variables, bootloader, partition or host configuration may be changed without explicit owner approval.

## Engineering principles

1. Use standalone upstream seL4 as the accepted kernel foundation; HIOS owns the native service architecture and ABI around it (ADR-0001).
2. Define interfaces before integrating donor code.
2. Isolate imported components and constrain their authority.
3. Prefer simple, reviewable implementations in the trusted path.
4. Keep complex parsers and drivers out of the kernel where possible.
5. Preserve source provenance and license obligations.
6. Test failure paths, not only successful demos.
7. Make security policy explicit and observable.
8. Treat the hardware inventory as a source of facts, not assumptions.
9. Keep experimental and production-ready components clearly distinguished.
10. Use owner-approved ADRs for irreversible or high-impact decisions.
