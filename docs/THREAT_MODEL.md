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


## Platform-specific refinement — 2026-12-20

The initial Target 001 research is recorded in [REPORT-E-SECURITY.md](research/reports/REPORT-E-SECURITY.md). This section captures proposed security boundaries, not completed controls.

### Boot integrity

- The inventory reported Secure Boot disabled at collection time and a TPM 2.0 device exposed. Do not represent either as proof that HIOS has a trusted boot chain.
- UEFI Secure Boot authenticates EFI images against firmware key databases; TPM measured boot records measurements in PCRs and an event log. These are distinct functions.
- HIOS must verify the firmware event log against PCR values and explicitly measure later HIOS stages (EFI loader, kernel, initial policy and critical services).
- Boot, package, update and recovery signing keys should be separated. Offline recovery and rollback procedures are required before firmware key changes.

### DMA and device ownership

- A DMA-capable PCI device must not be allowed to bus-master before HIOS has discovered its DMAR coverage and installed a restrictive domain.
- Treat PCI isolation groups and root-port / ACS constraints as hardware trust boundaries; do not infer per-function isolation from separate device addresses.
- Target 001's observed xHCI + shared-SRAM grouping remains one trust boundary unless HIOS demonstrates otherwise.
- IOMMU invalidation completion, interrupt remapping, device quiescence, reset and buffer revocation are part of the driver lifecycle, not optional optimizations.
- If a DMA device cannot be safely constrained or recovered, leave it disabled rather than identity-map arbitrary RAM.

### File trust

- Quarantine and object identity precede parsing.
- Parsing occurs in a low-authority, resource-limited sandbox.
- A scan verdict or valid signature is not an execution grant.
- Scanner/policy failure or timeout yields UNKNOWN, never implicit ALLOW.
- Revalidate after mutation and account for archives, links, alternate streams, memory maps, encrypted containers and TOCTOU.

The threat model remains incomplete and does not claim protection against compromised firmware/CPU/chipset, physical invasive attacks, all side channels, unknown vulnerabilities, or compromise of owner-held signing keys.


## seL4 17.0.0 x86-specific risks — 2026-12-20

The selected kernel and release add the following explicit constraints. These are not mitigated merely by placing a driver in user space or assigning an address space.

### DMA-capable drivers and interrupt delivery

- seL4 17.0.0 passes device-untyped capabilities to the initial user-level task. DMA-capable devices, including network and graphics devices and even some timers, can bypass ordinary kernel protection by writing memory, causing unrecoverable system errors or generating excessive interrupts.
- The release caveats state that such drivers must be trusted to configure devices safely, and the initial task must grant device authority only to sufficiently trusted driver components.
- The x86 IOMMU path is not part of the verified configurations. VT-d was tested only on Intel Q35 Express and Intel 5500; other chipsets may disable IOMMU, hang at bootstrap or behave incorrectly.
- seL4 17.0.0 does not implement VT-d interrupt remapping for MSI/MSI-X. The driver/device boundary cannot be treated as safely isolated on the strength of DMA remapping alone.
- Target 001's Linux report observed interrupt remapping and translated DMA domains, but that says nothing about whether seL4 17.0.0 can configure or preserve the same protections. Its Cannon Point-LP PCH is not among the two chipsets in seL4's listed test matrix.
- Until DMA mappings, invalidation completion, requester identity and interrupt-source containment are independently demonstrated, DMA-capable devices remain disabled or are treated as part of the TCB under a separate owner-approved residual-risk record.

### x86 microarchitectural information flow

- The release CAVEATS state that no x86 configuration provides timing or other microarchitectural-channel guarantees.
- Timing channels may allow one user-level thread to extract another thread's secrets; upstream notes existing mitigations may be insufficient for dynamic systems.
- HIOS must define co-residency, SMT, core/cache sharing, CPU affinity, timing-sensitive service and constant-time cryptographic policies before claiming confidentiality between concurrently executing untrusted workloads.
- Capability/address-space isolation must not be presented as a complete side-channel defense.

These risks are release- and architecture-specific. Recheck them whenever HIOS updates the seL4 source baseline; do not automatically carry this 17.0.0 assessment into a later release without reviewing its matching CAVEATS and source.


## Whole-repository code audit requirement — owner direction 2026-12-24

The security review scope includes **all existing and future HIOS code**, not only new donor imports. Every source line and component must be covered by an appropriate review process. This includes boot code, kernel-facing code, drivers, services, applications, generated code, build scripts, package recipes, test harnesses and third-party dependencies.

Use layered methods: manual line-level review, static analysis, compiler diagnostics, unit/property/state-machine tests, fuzzing, applicable sanitizers, dependency/provenance audits, reproducible-build checks and targeted dynamic/hardware testing. Track each finding with affected revision/lines, severity, exploitability, remediation or explicit disposition, regression test and re-review. Fix or patch vulnerabilities before accepting affected code at its intended trust level. Prior test passes and successful boots do not exempt existing code.

This is a continuous assurance requirement, not a claim that perfect analysis or zero vulnerabilities is achievable. Security reports must state coverage, methods, tool versions and residual risks.


## Donor code supply-chain risks

All operating systems are eligible donor ecosystems, including Windows and macOS/Darwin, as well as Linux, BSD and others. Direct code copying and substantial component reuse are permitted where licensing allows. This expands rather than relaxes the threat model: donor source, build scripts, transitive dependencies, generated files and firmware blobs must be treated as supply-chain inputs. Provenance, immutable revisions, license review, vulnerability history, patch tracking, dependency closure and HIOS privilege boundaries are mandatory.
