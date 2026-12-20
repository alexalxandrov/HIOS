# HIOS threat model

Status: PROPOSED baseline; must be refined before security-critical implementation.

## Security objectives

1. Preserve integrity of the boot chain, kernel, trusted services, update mechanism, and security policy.
2. Prevent ordinary applications from obtaining authority they were not explicitly granted.
3. Keep failures and compromise of one driver/service from automatically compromising unrelated components.
4. Control untrusted files entering through USB, removable storage, network downloads, archives, documents, and local IPC.
5. Prevent untrusted or unknown content from executing merely because it was successfully scanned.
6. Preserve audit evidence for security-relevant events.
7. Recover to a known, verifiable system state.
8. Make trust decisions and their provenance inspectable by the owner.

## Adversaries and failure sources

Consider:
- malicious files and archives;
- malicious or malformed USB devices;
- compromised or malicious applications;
- browser and document-parser exploitation;
- vulnerable device drivers;
- malicious or compromised package recipes and build dependencies;
- compromised update mirrors or signing infrastructure;
- user-space service crashes and denial of service;
- local unprivileged attackers;
- physical access to removable media and the machine;
- firmware/UEFI/option-ROM compromise;
- DMA-capable devices and IOMMU misconfiguration;
- supply-chain compromise of donor source repositories.

## Initial assumptions (must be tested)

- The owner controls the machine and can protect signing keys.
- The CPU and chipset implement the documented hardware security features correctly.
- Firmware may be imperfect and is not automatically trusted.
- Hardware inventory is incomplete until collected from the actual Kali installation.
- No malware scanner can prove arbitrary content safe.
- External donor code may contain vulnerabilities and may rely on undocumented kernel behaviour.
- A microkernel reduces some kernel attack surface but does not eliminate bugs in drivers, services, firmware, or hardware.

## Required controls to investigate

### Boot and platform
- Secure Boot or an equivalent owner-controlled chain of trust.
- Measured boot and TPM integration where supported.
- Firmware version and update provenance.
- CPU microcode status.
- IOMMU and DMA restrictions.
- Recovery and rollback protection.

### Components and permissions
- Capability/authority model.
- Per-service address spaces and least privilege.
- Narrow IPC contracts with input validation.
- Driver isolation and bounded device access.
- Safe restart/recovery after component failure.
- Explicit treatment of shared memory and DMA buffers.

### File trust
- Quarantine before parsing or execution.
- Safe archive extraction with limits on nesting, size, path traversal, and decompression ratios.
- Format-aware parsing in isolated services.
- Hashes and signatures for identity and provenance.
- Policy decisions bound to object identity, not filename.
- Recheck or integrity verification after mutation.
- Execution control independent of antivirus verdicts.
- Fail-closed behaviour when enforcement services are unavailable.

### Build and updates
- Authenticated source and recipe provenance.
- Isolated builds with restricted network access.
- Dependency pinning and content-addressed artifacts.
- Reproducibility checks where feasible.
- Signed packages and updates.
- Atomic update and rollback protection.
- Key rotation and offline recovery procedures.

### Logging
- Record source, hash, scan engines/versions, policy decision, signer, timestamps, and action.
- Protect logs against ordinary application modification.
- Use a tamper-evident chain or authenticated remote/offline export where appropriate.
- Avoid storing secrets or unnecessary personal information.

## Out of scope for early prototypes

Do not claim protection against:
- malicious firmware or compromised CPU/chipset;
- hardware backdoors;
- physical invasive attacks;
- all side-channel attacks;
- all unknown vulnerabilities;
- compromise of owner-held signing keys.

These may be addressed later, but must not be silently assumed solved.

## Security acceptance rule

A prototype is not "secure" merely because:
- it uses seL4;
- it uses Rust;
- a scanner reports clean;
- a file has a digital signature;
- it boots with Secure Boot;
- it runs drivers in user space.

For every security claim, document the enforcement mechanism, trust assumptions, bypasses considered, tests, and remaining limitations.
