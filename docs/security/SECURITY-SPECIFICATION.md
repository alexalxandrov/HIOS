# HIOS Internal Security Specification

- **Status:** INTERNAL ENGINEERING BASELINE — NOT A Common Criteria Security Target
- **Version:** 1.0
- **Date:** 2026-12-24
- **Applies to:** complete HIOS software product; initial hardware qualification target Target 001.
- **Governing assurance process:** `docs/HIOS-PERSONAL-SECURITY-ASSURANCE.md`

## 1. Purpose

This document states the security properties HIOS is intended to provide and the engineering evidence required to support them. It is an internal requirements baseline for a personal-use operating system. It is not submitted to, approved by, or evaluated under a certification scheme.

The requirements below describe intended properties, not current implementation status. The implementation status of each requirement must be recorded in the HPSA evidence ledger and must not be inferred from this document.

## 2. System boundary and assumptions

The intended product boundary is the complete HIOS software stack: boot components, selected seL4 kernel and configuration, HIOS bootstrap, privileged services, drivers, security policy, libraries/runtimes, storage/network/device services, installation, package/build/update/recovery mechanisms, and included applications that hold or influence security authority.

The first qualification target is HP EliteBook x360 1030 G4, x86_64, UEFI (Target 001). The exact hardware/firmware configuration must be captured for each target-specific result.

Firmware, CPU, chipset, embedded controller, memory, storage devices, peripherals, TPM and external network/build infrastructure are operational-environment dependencies unless a later approved architecture decision includes them in the product boundary. No trust property is assumed merely because a hardware feature is present.

## 3. Protected assets

- HIOS boot components, kernel, privileged services and executable code.
- Capability assignments, security policy, address-space and device-authority configuration.
- User data, credentials, cryptographic keys and trust anchors handled by HIOS.
- Integrity and provenance of source, toolchain, dependencies, build recipes and generated artifacts.
- Isolation between applications, services, drivers and other protection domains.
- Update state, recovery state and rollback metadata.
- Security event records and evidence needed to diagnose compromise or failure.
- Availability and recoverability within explicitly documented limits.

## 4. Threat actors and threat classes

Assume that ordinary applications and external inputs may be malicious. Consider compromised services, malformed IPC, malicious files and protocols, compromised donor code, hostile build inputs, substituted update artifacts, device misuse, DMA/interrupt abuse, resource exhaustion and partial failures.

Physical attackers, malicious firmware/hardware, compromised owner-held keys and attacks requiring capabilities outside the documented operational environment must be explicitly treated as assumptions, exclusions or residual risks for each release. Do not claim resistance where HIOS has no enforcement point.

## 5. Security requirements

### SEC-ARCH — authority and isolation

- SEC-ARCH-01: Every component shall have an explicit authority inventory covering capabilities, memory, IPC endpoints, devices, interrupts and privileged operations.
- SEC-ARCH-02: Components shall receive the minimum authority required for their documented function.
- SEC-ARCH-03: Authority derivation, transfer, revocation and delegation shall be explicit, auditable in design and constrained by policy.
- SEC-ARCH-04: Application/service address spaces and kernel objects shall be isolated according to the defined protection-domain model.
- SEC-ARCH-05: Shared memory and IPC shall have documented ownership, lifetime, validation and synchronization rules.
- SEC-ARCH-06: Failure or compromise of one domain shall not grant unrelated authority by default.

### SEC-IPC — communication and input validation

- SEC-IPC-01: All untrusted IPC and external input shall be validated for structure, bounds, state and authorization before use.
- SEC-IPC-02: Requests shall be bound to the intended peer and, where relevant, generation/session identity.
- SEC-IPC-03: Queues, message sizes, retries, timeouts and per-peer resource consumption shall be bounded.
- SEC-IPC-04: Malformed, stale, replayed or unauthorized messages shall be rejected without corrupting privileged state.
- SEC-IPC-05: Parser and protocol tests shall include negative, boundary, fuzz and resource-exhaustion cases.

### SEC-BOOT — boot integrity

- SEC-BOOT-01: Every HIOS-controlled boot stage and security-relevant configuration input shall have a documented provenance and integrity role.
- SEC-BOOT-02: The boot process shall reject invalid or inconsistent inputs according to a documented policy.
- SEC-BOOT-03: Any claim of cryptographic authentication, measured boot or Secure Boot enforcement shall be supported by end-to-end evidence for the exact platform and configuration.
- SEC-BOOT-04: If a boot integrity decision cannot be made, the system shall not silently claim a trusted boot state.

### SEC-DEVICE — devices, interrupts and DMA

- SEC-DEVICE-01: Device ownership and authority shall be explicitly assigned to a defined protection domain.
- SEC-DEVICE-02: MMIO, IRQ and DMA authority shall be granted only where required and documented.
- SEC-DEVICE-03: DMA isolation and interrupt remapping shall not be claimed until tested and qualified on the exact hardware configuration.
- SEC-DEVICE-04: Device reset, revocation, hotplug and failure behaviour shall not leave stale authority or uncontrolled bus mastering.
- SEC-DEVICE-05: Where safe isolation cannot be established, access to the affected device/function shall be denied or explicitly treated as a release-blocking limitation.

### SEC-SUPPLY — source and build provenance

- SEC-SUPPLY-01: Every included component shall have an identified source, immutable revision, license, patch set and responsible integration record.
- SEC-SUPPLY-02: Donor code from any OS or project shall undergo the same provenance, license, threat-surface and integration review as HIOS-authored code.
- SEC-SUPPLY-03: Build-time dependencies, compiler/toolchain, generated inputs and scripts shall be inventoried and pinned where practical.
- SEC-SUPPLY-04: Builds shall preserve command/configuration logs and cryptographic hashes of inputs and outputs.
- SEC-SUPPLY-05: Source-based, isolated and reproducible builds are required design goals; deviations shall be documented rather than represented as completed.
- SEC-SUPPLY-06: Debug information and diagnostics shall be retained by default where technically practical; exceptions require explicit component-level rationale.

### SEC-UPDATE — updates and recovery

- SEC-UPDATE-01: Update metadata and payload authenticity/integrity requirements shall be defined before a production update mechanism is considered complete.
- SEC-UPDATE-02: Update state transitions shall be atomic or recoverable under interruption, including power loss.
- SEC-UPDATE-03: Rollback policy shall prevent prohibited downgrade to vulnerable or unauthenticated states where the mechanism claims anti-rollback.
- SEC-UPDATE-04: Recovery shall have documented trust assumptions, authorization, data-integrity behaviour and tested failure cases.
- SEC-UPDATE-05: Signing keys and trust anchors shall have documented generation, storage, use, rotation, revocation and recovery procedures.

### SEC-DATA — user data, credentials and cryptography

- SEC-DATA-01: Access to user data and security-sensitive objects shall be mediated by explicit policy.
- SEC-DATA-02: Credential and key material shall not be exposed to components that do not require it.
- SEC-DATA-03: Cryptographic algorithms, random sources, key storage and lifecycle shall be documented and tested before security claims are made.
- SEC-DATA-04: Object reuse, deletion, crash dumps and diagnostic output shall be considered for residual data exposure.

### SEC-AUDIT — security events

- SEC-AUDIT-01: Security-relevant events and their required fields shall be defined.
- SEC-AUDIT-02: The integrity, access control, retention and failure behaviour of audit storage shall be specified.
- SEC-AUDIT-03: Audit failure, storage exhaustion and clock uncertainty shall have explicit behaviour.
- SEC-AUDIT-04: Audit records shall not be described as tamper-proof unless that property is implemented and tested against the stated threat model.

### SEC-RES — resource control and failure handling

- SEC-RES-01: Security-critical queues, memory allocations, handles and per-domain resources shall have defined bounds or exhaustion behaviour.
- SEC-RES-02: Privileged services shall define timeout, crash, restart and partial-failure behaviour.
- SEC-RES-03: Failure handling shall not silently broaden authority or bypass validation.
- SEC-RES-04: Availability claims shall state their limits and threat assumptions.

### SEC-OPS — installation and operation

- SEC-OPS-01: Installation and configuration instructions shall identify trusted inputs and security-sensitive choices.
- SEC-OPS-02: The system shall expose enough diagnostic information to investigate security failures without unnecessarily disclosing secrets.
- SEC-OPS-03: Recovery and administrative operations shall be documented and protected according to their authority.
- SEC-OPS-04: A release shall identify its exact source commit, configuration, build artifacts and known limitations.

## 6. Verification and traceability

Each requirement must be mapped to:
1. owning component and design element;
2. implementation path and exact source revision;
3. test, analysis or proof method;
4. evidence record and result;
5. known limitations and residual risk.

A requirement without implementation is NOT IMPLEMENTED. A requirement with code but no adequate evidence is IMPLEMENTED — UNVERIFIED. Formal proof must state its model, assumptions and correspondence limits. Test success must not be represented as proof of absence of vulnerabilities.

The Common Criteria traceability matrix in `docs/cc/TRACEABILITY-MATRIX.md` may be reused as an initial cross-reference, but its mappings are provisional and do not establish conformance.

## 7. Acceptance

Acceptance is governed by the release gate in `docs/HIOS-PERSONAL-SECURITY-ASSURANCE.md`. This specification alone is not evidence that any requirement is implemented, tested or satisfied.
