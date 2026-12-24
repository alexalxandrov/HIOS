# HIOS Security Target — preliminary working draft (not for submission)

- Document ID: HIOS-ST-DRAFT-0.1
- Date: 2026-12-24
- Status: **PRELIMINARY / INCOMPLETE / NOT SCHEME-APPROVED**
- TOE: whole HIOS operating-system product (owner-approved intended scope).
- Initial operational environment: HP EliteBook x360 1030 G4, x86_64, UEFI (Target 001).
- CC/CEM edition: **TBD by selected certification scheme**.
- PP claim: **none**. PP_OS v5.0 is a technical comparison candidate, not treated as certified/accepted.
- EAL / SAR package: **TBD**.
- Certification scheme, certification body and ITSEF: **TBD**.
- This draft is a structured working document for requirements engineering. It is not a completed Common Criteria Security Target and must not be submitted or represented as an evaluated ST.

## 1. ST and TOE identification

### 1.1 TOE name

HIOS — native, security-first, general-purpose operating system.

### 1.2 TOE type

Software operating system for native execution on x86_64 hardware, based on the standalone seL4 microkernel and HIOS-owned system services, drivers, interfaces, security policy and user environment.

### 1.3 TOE version

No certifiable release/version exists yet. The repository baseline used for this preliminary analysis is `main` commit `7d6edf11b903fc5a682065bba693afb9c9e9397c`. This is a source-analysis baseline, not a release identifier or frozen evaluated configuration.

### 1.4 TOE boundary

The intended TOE encompasses the complete HIOS software stack delivered as the evaluated operating-system product: HIOS boot software and configuration, selected seL4 kernel and patches/configuration, initial task/system manager, security policy, all included security-relevant services, drivers, libraries, runtimes, storage/network/graphics/input/power subsystems, identity/authentication, cryptographic/key management, audit/logging, quarantine/content controls, installer/package/update/recovery components, and security-relevant included applications.

A component cannot be omitted merely because it is a separate process or uses a donor codebase. Components covered by a more specific PP may require a PP-Configuration or a separate evaluation; this remains a scheme/lab decision.

The hardware platform, firmware/UEFI, TPM, external network, user, removable media and external repositories are preliminary OE elements, not part of the software TOE. If the eventual product boundary changes, this section must be revised.

### 1.5 TOE delivery and installation

Not yet defined. HIOS's project policy requires every installed program/component to be built from authenticated, pinned source during installation, using isolated builds and maximum-practical-debug defaults. This is a requirement, not an implemented installer or accepted delivery method. The evaluator must agree how this policy is represented in the evaluated configuration and what build tools are part of the installation process.

## 2. TOE overview

HIOS is intended to provide a native desktop operating system rather than a Linux distribution or VM-composed workstation. The accepted kernel foundation is standalone upstream seL4. HIOS owns the native service graph, capability allocation, IPC contracts, device/resource management, drivers, storage, networking, graphics/input, desktop, package management and security policy.

The current implementation is an early bootstrap and isolation prototype. It is not yet a complete general-purpose OS. A certifiable product cannot be inferred from the architecture plan or prototype boot evidence.

## 3. TOE environment

### 3.1 Intended operational environment

The first planned configuration is Target 001: HP EliteBook x360 1030 G4, Intel Core i7-8665U (Whiskey Lake), x86_64, UEFI, with the sanitized device inventory in `docs/PLATFORM_TARGET_001.md`.

The checked-in inventory was collected under Kali Linux and is observational. It does not prove that HIOS enumerates, configures or securely supports each device.

### 3.2 External platform assumptions

Candidate assumptions, subject to scheme/lab review:

- A.PLATFORM.1: CPU, chipset, RAM, storage and firmware behave according to their documented interfaces; malicious silicon/firmware is not within the initial TOE threat coverage.
- A.PHYSICAL.1: the owner controls physical access and protects the machine against invasive hardware attacks.
- A.USER.1: administrators follow the evaluated configuration and protect credentials/keys.
- A.NETWORK.1: external networks and update mirrors are untrusted; all received data is authenticated and validated before use.
- A.KEYS.1: root/release signing keys are generated, stored, backed up, rotated and revoked according to the eventual key-management policy.
- A.RECOVERY.1: the administrator retains trusted recovery media/material and can restore the TOE using the evaluated process.

These are assumptions, not established facts. The ST must not assume Secure Boot, measured boot, TPM protection, IOMMU isolation or interrupt remapping until tested on Target 001.

## 4. Security problem definition

### 4.1 Threats

- T.BOOT: attacker substitutes or modifies boot software, kernel, initial task or security policy.
- T.CAP: malicious/compromised component obtains excessive kernel capabilities, memory mappings, device authority or service privileges.
- T.IPC: hostile IPC messages exploit parsers/state machines or exhaust bounded resources.
- T.SVC: a compromised or failed service affects unrelated services or leaves resources/authority active.
- T.DMA: a device or driver uses DMA or interrupts to access memory or interfere with unrelated components.
- T.SUPPLY: malicious source, dependency, toolchain, build recipe, CI workflow or mirror compromises delivered binaries.
- T.UPDATE: attacker installs an unauthenticated, stale, partial or downgraded update.
- T.CONTENT: malicious files/archives exploit parsers or are executed due to an unsafe trust decision.
- T.AUDIT: security events are suppressed, altered, reordered or lost without detection.
- T.KEY: compromise or misuse of signing/cryptographic keys enables unauthorized trust decisions.
- T.SIDE: concurrent x86 workloads exploit timing, SMT or shared microarchitectural resources to infer protected information.
- T.RECOVERY: attacker or failure prevents restoration to a known-good system state.

### 4.2 Organisational security policies

- P.LEAST: all components receive only explicitly delegated authority required for their role.
- P.SOURCE: all delivered components have traceable source, revision, license, dependency and build provenance; installed components are built from source during installation according to the owner policy.
- P.DEBUG: maximum practical debugging information and diagnostics are retained by default, with every freestanding exception justified and tested.
- P.REVIEW: every source/configuration/build input is subject to continuous security review; findings are fixed or explicitly dispositioned.
- P.NO_DOCKER: Docker is not used for HIOS build or runtime architecture.
- P.NO_VM_OS: virtual machines are not the HIOS system-composition architecture; QEMU is permitted only as a development/test emulator.
- P.DONOR: any OS may be considered as a donor, but exact provenance, licensing, dependency and security gates apply.

### 4.3 Assumptions

See Section 3.2. Additional assumptions about the user, administrator, physical access, firmware and supply chain must be agreed with the certification scheme and must not be used to conceal threats that the TOE is intended to mitigate.

## 5. Security objectives

### 5.1 Objectives for the TOE

- O.BOOT: preserve authenticity and integrity of the complete HIOS-controlled boot chain and critical configuration.
- O.AUTHORITY: enforce least-authority capability allocation, attenuation, revocation and separation of duties.
- O.ISOLATION: isolate services and applications through protected address spaces, memory and resource accounting.
- O.IPC: validate and constrain all IPC and service interfaces; resist malformed input, replay and resource exhaustion.
- O.DEVICE: enforce safe device ownership, interrupt, DMA, IOMMU and reset policy; fail closed where isolation is not proven.
- O.CRYPTO: provide correctly implemented cryptographic operations, entropy and key lifecycle controls.
- O.IDENTITY: authenticate users and administrators and enforce role/session policy.
- O.AUDIT: record and protect security-relevant events, including audit subsystem failure.
- O.CONTENT: quarantine and isolate untrusted content; separate scan verdicts from execution authorization.
- O.SUPPLY: control source, dependency, toolchain, recipe and build provenance; isolate builds and verify outputs.
- O.UPDATE: authenticate updates, prevent downgrade/partial installation and support safe rollback.
- O.RECOVERY: restore a known-good system state through a documented and tested recovery process.
- O.SIDE: define and enforce the residual-risk policy for x86 side channels, SMT and concurrent workloads.
- O.GUIDANCE: provide evaluated installation, administration, update and recovery instructions.

### 5.2 Objectives for the operational environment

- OE.PLATFORM: provide the specified hardware/firmware environment and only enable platform features that HIOS has qualified.
- OE.PHYSICAL: protect the device and recovery material against physical attacks outside the ST scope.
- OE.ADMIN: operate the TOE according to the evaluated guidance and protect administrative credentials/keys.
- OE.NETWORK: treat external networks and repositories as hostile and provide no implicit trust.
- OE.RECOVERY: preserve the trusted recovery capability and key-management materials.

## 6. Security functional requirements (SFRs)

**Not selected.** Exact SFR components, operations, dependencies, assignments, selections, refinements and rationale must be derived from the selected CC/CEM edition and accepted PP or custom ST. The preliminary candidate families are listed in `docs/cc/TRACEABILITY-MATRIX.md` and include audit (FAU), cryptographic support (FCS), user data protection/access control (FDP), identification/authentication (FIA), security management (FMT), protection of TSF (FPT), resource utilisation (FRU), TOE access (FTA), trusted paths/channels (FTP) and lifecycle assurance (ALC). This list is not a conformance claim.

## 7. Security assurance requirements (SARs)

**Not selected.** No EAL or augmented assurance package is assigned. The eventual SAR package must be justified by the threat environment, scheme rules, accepted PP/PP-Configuration, intended deployment, developer lifecycle and evaluator capability. The project’s source-build and audit expectations may exceed the lifecycle activities of a baseline OS PP and require additional evidence or a tailored assurance approach.

## 8. TOE summary specification (TSS) — preliminary

Only the following mechanisms are evidenced as prototype-level elements in the current source tree; none is claimed to satisfy a final SFR:

- seL4-based bootstrap and capability-oriented service experiments.
- Child CSpace/VSpace construction and frame mapping experiments.
- ELF segment validation and constrained child image loading.
- Guardian policy, Supervisor wire/state prototypes, bounded event queue and resource accounting.
- UEFI/GRUB2/OVMF boot-image generation and verification scripts.
- Source-lock/build-manifest and hardware/development inventory tools.

Important limitations:
- No complete user authentication/session system, crypto/key service, persistent audit service, secure update/recovery chain, package manager, source-build installer, complete driver/device stack, full desktop, storage/network stack or quarantine subsystem is established.
- The current UEFI image is unsigned and not Secure Boot qualified.
- Target 001 hardware has not been fully qualified for HIOS; the inventory was observed under Linux.
- seL4 proof scope does not automatically cover HIOS services, boot chain, drivers, SMP, IOMMU or the laptop.
- The security audit is open; the ledger baseline differs from the current source baseline and requires reconciliation.
- Existing QEMU/OVMF results are simulated evidence, not physical Target 001 qualification or independent evaluation.

## 9. Evidence and evaluation status

| Evidence area | Current state |
|---|---|
| Product version / evaluated configuration | Not frozen |
| TOE component inventory | Preliminary 129-blob source-tree inventory; product BOM incomplete |
| Threat model | Proposed baseline; not scheme-approved |
| PP | None selected; PP_OS v5.0 is technical candidate only |
| CC/CEM edition | Pending scheme decision |
| SFR/SAR | Not selected |
| Architecture/design evidence | Partial and evolving |
| Source/build provenance | Some source locks/manifests; incomplete compiler/build-chain assurance |
| Security audit | Open; no file has final sign-off |
| Developer testing | Some host/QEMU/OVMF tests recorded; exact-head evidence must be reconciled |
| Physical target qualification | Incomplete |
| Independent evaluation | Not started |
| Certification | **NOT CERTIFIED** |

## 10. Rationale and conformance claims

No PP conformance claim is made. No EAL claim is made. No independent evaluation or certificate exists. The intended TOE boundary is whole HIOS, not merely seL4 or the bootstrap prototype. The evaluator and certification body must approve the final TOE boundary, platform assumptions, CC/CEM edition, PP route and assurance package.

## 11. Mandatory completion before submission

1. Select scheme, certification body and ITSEF.
2. Obtain written confirmation of CC/CEM edition and PP acceptance.
3. Freeze the full TOE boundary and product version.
4. Complete the component inventory, source BOM, licensing and dependency closure.
5. Complete the threat analysis and security problem definition.
6. Derive exact SFRs and SARs with dependencies and rationale.
7. Complete the design/functional specification and TOE summary specification.
8. Reconcile all security audit coverage to immutable source hashes; resolve blocking findings.
9. Complete Target 001 platform, boot, DMA/IOMMU, interrupt, SMP and recovery qualification.
10. Complete independent evaluation, vulnerability analysis, evaluator findings and certification-body decision.

**Current status: preliminary ST working draft — not suitable for submission.**
