# HIOS Common Criteria Certification Plan

Status: PLANNING BASELINE — NOT A CERTIFICATION, NOT A SECURITY CONFORMANCE CLAIM.

Date: 2026-12-24

Repository: https://github.com/alexalxandrov/HIOS

## 1. Purpose and governing principle

This plan establishes an evidence-driven route toward an independent Common Criteria (CC) evaluation of HIOS under the ISO/IEC 15408 family and the applicable evaluation methodology (CEM / ISO/IEC 18045 or the methodology mandated by the selected certification scheme).

The plan does not claim that HIOS is certified, certifiable today, secure in every respect, or compliant with any particular Protection Profile. A certificate may be issued only by the competent certification scheme following evaluation by an appropriately licensed/accredited evaluation facility.

Before formal evaluation begins, the certification scheme, applicable CC edition, transition rules, accepted assurance packages, evaluation laboratory and certification body must be confirmed with the intended scheme. This plan deliberately does not assume that the newest published ISO edition is automatically accepted by every national or international scheme.

Security claims must be tied to identifiable TOE versions, source revisions, build inputs, configuration, evidence and residual assumptions. A passing test, successful boot, use of seL4, or a source-code audit by the project is not itself a CC evaluation result.

## 2. Owner-approved evaluation scope

### 2.1 Target of Evaluation (TOE)

The first planned TOE is the complete HIOS operating-system software stack in one defined configuration, installed and booted on:

- Platform Target 001: HP EliteBook x360 1030 G4.
- Architecture: x86_64.
- Boot environment: UEFI.
- Processor/platform identity and sanitized inventory: `docs/PLATFORM_TARGET_001.md`.

The TOE is HIOS as a coherent operating-system product, not merely the seL4 kernel. The evaluation boundary must include every HIOS software component and configuration item that implements, configures, or is necessary to enforce the claimed security functionality.

The target platform is the first evaluated operational environment. A result for Target 001 must not be represented as certification of all x86_64 computers or all hardware configurations.

### 2.2 Candidate TOE constituents

The following are in scope when implemented and included in the evaluated release:

1. HIOS EFI/UEFI boot components and HIOS-controlled boot policy.
2. Kernel image, exact seL4 source revision, configuration, patches, build configuration and integration.
3. Initial task/bootstrap and all privileged startup code.
4. System services, service managers, Guardian/Supervisor/recovery components and their policies.
5. Capability distribution, access-control decisions, IPC protocols and memory/address-space management.
6. Driver framework, included drivers, device-authority policy, DMA/IOMMU and interrupt handling components.
7. Filesystem, storage, removable-media and file-ingestion/security services.
8. Package installation, source acquisition, recipe processing, build isolation, artifact creation and provenance verification where these affect TOE integrity.
9. Update, rollback, recovery, signing-key and trust-anchor management implemented by HIOS.
10. Security event generation, audit storage, access controls and export mechanisms.
11. Security-relevant configuration, policy files, generated tables, scripts and build artifacts shipped as part of or required to construct the TOE.
12. Administrative interfaces and documentation required to securely install, configure, operate, update and recover the evaluated TOE.

A component may be excluded only through an explicit, technically justified TOE-boundary decision. It must not be excluded merely because it is unfinished, difficult to assess, or implemented outside the kernel.

### 2.3 Operational environment (not automatically part of TOE)

The following are external dependencies or assumptions unless the final architecture integrates them into the TOE:

- HP firmware/UEFI, embedded controller, CPU, chipset, memory, storage, display and peripheral hardware.
- TPM 2.0 hardware and firmware services.
- Hardware DMA-remapping and interrupt-remapping facilities.
- External network infrastructure, source hosting, mirrors, time services and certificate/status services.
- Physical access controls and owner-controlled offline key custody.
- External build/evaluation infrastructure not shipped as part of HIOS.

The Security Target (ST) must state the exact assumptions and required environmental controls. HIOS must not claim that external firmware, hardware, TPM measurements, IOMMU isolation or Secure Boot are trustworthy merely because the platform exposes those features.

If an external tool or service is required to establish, configure, or maintain TOE security, its role and trust dependency must be documented. The evaluation boundary must not omit a security-critical dependency without a corresponding assumption and justification.

## 3. Intended use and security problem definition

### 3.1 Intended use

The planned TOE is a native, general-purpose x86_64 operating system for an owner-controlled computer. It is intended to execute mutually distrustful applications and services while enforcing explicit authority boundaries, limiting the effects of component compromise, preserving integrity of system software and security policy, and supporting accountable installation, update and recovery.

The first evaluation configuration is limited to Target 001 and the exact hardware/software configuration eventually frozen in the ST and evaluated configuration guide.

### 3.2 Assets to protect

The ST development process must refine at least these assets:

- Integrity and authenticity of the boot chain and TOE executable code.
- Integrity of security policy, capability assignments and privileged service state.
- Confidentiality and integrity of user data and security-sensitive system data.
- Isolation between applications, services, drivers and privilege domains.
- Integrity of installed packages, source/build provenance and update artifacts.
- Integrity, availability and confidentiality of security audit data as applicable.
- Availability and recoverability of the TOE within explicitly stated limits.
- Integrity and confidentiality of credentials, signing keys and trust anchors handled by the TOE.

### 3.3 Threat catalogue to refine

The initial threat model in `docs/THREAT_MODEL.md` is the starting point, not a complete CC threat analysis. The ST author must convert relevant threats into precise threat statements with assets, threat agents, attack paths and rationale. Candidate threats include:

- Unauthorised access to data or services through excessive capability/authority.
- Compromise of one application, driver or service leading to unauthorised access to another domain.
- Malformed IPC, files, device input or protocol data exploiting a parser or privileged service.
- Malicious or compromised source, build recipe, dependency, mirror or update artifact subverting TOE integrity.
- Rollback, substitution or partial update of security-critical components.
- Unauthorised modification, deletion or falsification of audit records.
- DMA or interrupt abuse crossing intended isolation boundaries.
- Failure of a privileged service or enforcement mechanism causing fail-open behaviour.
- Denial of service against the TOE or security functions.
- Physical access, firmware compromise, malicious hardware or compromise of owner-held keys, to the extent included or explicitly excluded by the final threat model.

Do not claim resistance to threats that the TOE cannot technically mediate. Residual risks and excluded attack classes must be explicit.

### 3.4 Security objectives

Candidate TOE security objectives, subject to formal ST refinement:

- Enforce least-authority access to objects, services, memory and devices.
- Isolate execution and contain faults/compromise across protection domains.
- Validate and constrain all security-relevant external inputs.
- Preserve integrity of the booted TOE and security policy to the extent supported by the evaluated configuration.
- Authenticate and integrity-protect security-relevant updates and prevent prohibited rollback.
- Control device access and DMA mappings; fail closed where isolation cannot be established.
- Generate protected, attributable audit records for defined security events.
- Recover safely from defined service and update failures.
- Provide secure administrative configuration and guidance.

Environmental objectives must be separated from TOE objectives.

## 4. CC strategy and assurance selection

### 4.1 Applicable standards and scheme

Before writing the final ST, record:

- The exact ISO/IEC 15408 edition and parts accepted by the chosen scheme.
- The exact evaluation methodology and version accepted by that scheme.
- Applicable national scheme rules, transition policy and certificate-recognition arrangements.
- Whether a suitable Protection Profile (PP), collaborative PP, or approved assurance package applies to a general-purpose operating system with this architecture.
- Whether the scheme accepts an evaluation without a PP and what ST structure/content it requires.

The project must not silently mix requirements from different CC editions. Every SFR/SAR identifier and dependency must be checked against the selected normative edition.

### 4.2 Protection Profile decision

No applicable PP has yet been established. Perform a documented PP applicability search before choosing either a PP-based or non-PP-based route. If no suitable PP exists, prepare a rationale for a ST without a PP, subject to scheme acceptance.

Do not claim PP conformance based only on thematic similarity.

### 4.3 EAL / assurance package

No EAL or assurance package is selected by this plan. Selection requires:
- defined security problem and intended use;
- threat capability assumptions;
- product architecture and implementation maturity;
- scheme/laboratory advice;
- cost, schedule and evidence feasibility;
- any PP or scheme-mandated assurance requirements.

Do not equate a higher EAL number automatically with a more secure product. Do not claim an EAL before the certification body accepts the evaluation basis.

## 5. Candidate CC functional requirement areas

The ST author must select, tailor and justify SFRs from the applicable edition. The following are areas to investigate, not a pre-approved requirement set:

- Security audit: event selection, generation, review, storage protection and response.
- Cryptographic support: cryptographic operations, key management, random generation and integrity/authentication services where claimed.
- User data protection: access control, information flow, object reuse and isolation.
- Identification and authentication: administrative identities and authentication where provided by TOE.
- Security management: roles, management functions, policy changes and secure defaults.
- Privacy: only where the TOE makes relevant privacy claims.
- Protection of the TSF: integrity, domain separation, self-protection, secure state, trusted paths/channels and non-bypassability as applicable.
- Resource utilisation: quotas, limits, prioritisation and denial-of-service controls where claimed.
- TOE access: session, access-point and administrative controls where applicable.
- Trusted path/channels: communications between TOE components, administrators and external security services where applicable.

For each selected SFR, the ST must specify the subject/object, operation, security attributes, enforcement point, exceptions, dependencies, rationale and testable behaviour. Avoid generic claims such as “uses capabilities” or “uses a microkernel” in place of precise SFR definitions.

## 6. Candidate assurance evidence areas

The SAR selection must be made against the applicable CC edition, PP/package and scheme. Evidence planning must cover the relevant assurance activities, including as applicable:

- ST description, conformance claims, security problem definition and SFR rationale.
- Functional specification and TOE design/architecture descriptions.
- Security architecture and domain separation analysis.
- Implementation representation and correspondence to design, at the required depth.
- Complete configuration management and uniquely identified evaluated configuration.
- Secure delivery, build, installation, generation and update procedures.
- Developer testing, independent evaluator testing and test coverage.
- Vulnerability analysis, attack potential rationale and flaw remediation.
- Operational user, administrator, installation, update and recovery guidance.
- Independent evaluation and certification-body review.

Internal project review is useful evidence preparation but is not a substitute for evaluator work.

## 7. Evidence and configuration management

Every security claim must have a traceable chain:

`claim -> requirement -> design element -> implementation -> test/evidence -> result -> residual risk`

The evidence repository should contain, at minimum:

- Frozen source revision and submodule/dependency revisions.
- Exact build environment, toolchain identities, configuration and build logs.
- Hashes and provenance for source inputs and generated artifacts.
- Configuration management plan and change records.
- Component inventory, trust-boundary diagram and data/control-flow diagrams.
- SFR-to-design-to-code-to-test traceability matrix.
- Threat/risk analysis and residual-risk register.
- Test plans, reproducible logs, failures, reruns and coverage reports.
- Vulnerability assessment records and remediation evidence.
- Installation, secure configuration, update, rollback and recovery procedures.
- Evaluated configuration guide and release identification.
- Independent review and evaluator findings, kept distinct from developer self-assessment.

A test result is valid only for its recorded source revision, build inputs, configuration, test environment and execution result. PR-branch results do not prove that the same code is present in `main` or in a release.

## 8. Current readiness baseline and known blockers

This is a planning snapshot, not an exhaustive audit. The authoritative engineering status remains in `docs/STATUS.md` and `docs/security/AUDIT-COVERAGE.md`.

Known issues to resolve or explicitly disposition before a formal evaluation:

1. The complete HIOS source/build/configuration audit is unfinished; the audit ledger does not grant whole-repository security sign-off.
2. The HIOS architecture, system services, stable ABI and security policy are still evolving.
3. Source-built compiler bootstrap, source-oriented package management and isolated build/install pipeline are project requirements but are not yet a complete implemented system.
4. Secure boot, measured boot, key provisioning, authenticated updates and anti-rollback must be designed, implemented and demonstrated as a coherent chain.
5. DMA, IOMMU, device ownership, interrupt delivery/remapping and hardware fault containment are not fully qualified on Target 001.
6. Hardware support and physical qualification on Target 001 are incomplete. Linux inventory observations do not establish HIOS hardware behaviour.
7. Recovery, service lifecycle and failure handling require complete failure-path coverage, including independent review and fault injection.
8. Formal verification coverage is limited; skipped proof jobs are not PASS results, and seL4 proofs do not automatically prove HIOS integration or services.
9. Build provenance, reproducibility, signing and independent source/build integrity require a complete assurance story.
10. The evaluated release, configuration baseline, delivery process and operational guidance do not yet exist as a frozen certification package.
11. No independent CC evaluation or certification-body decision has been performed.

These are blockers to a credible whole-OS evaluation, not proof that each affected component is exploitable.

## 9. Work packages and exit criteria

### WP0 — Scheme and standards selection
Deliverables: scheme decision record; accepted CC/CEM editions; PP applicability report; lab/certification-body route; assurance-level/package rationale.
Exit: selected scheme confirms an acceptable evaluation route and normative baseline.

### WP1 — TOE definition and configuration baseline
Deliverables: TOE boundary diagram; component inventory; evaluated configuration definition; operational-environment assumptions; interface inventory.
Exit: every in-scope component and dependency is identified, versioned and justified.

### WP2 — Security problem definition and Security Target
Deliverables: threat analysis; organisational security policies (if any); security objectives; SFR selection/rationale; SAR basis; complete ST.
Exit: ST is internally reviewed and accepted as an evaluation basis by the chosen scheme/lab.

### WP3 — Architecture and implementation assurance
Deliverables: design/functional specification; security architecture; domain and information-flow analysis; source-to-design mapping; complete audit disposition.
Exit: all selected requirements trace to implemented, reviewable mechanisms; unresolved findings are dispositioned with evidence.

### WP4 — Secure development, build and delivery
Deliverables: configuration-management plan; source/dependency provenance; controlled build environment; reproducible build evidence where required; delivery and update procedures.
Exit: evaluated binaries can be unambiguously tied to reviewed source, build inputs and release configuration.

### WP5 — Functional and security testing
Deliverables: SFR-derived test specifications; developer tests; negative/fault-injection tests; coverage; independent test support; vulnerability analysis.
Exit: all required tests pass or deviations are formally resolved; no open blocking findings remain.

### WP6 — Target 001 platform qualification
Deliverables: read-only hardware inventory confirmation; boot-chain evidence; CPU and memory configuration; storage and device policy; DMA/IOMMU/interrupt evidence; recovery test evidence.
Exit: the exact target configuration meets all ST assumptions and security objectives, or unsupported devices/features are disabled and documented.

### WP7 — Operational documentation
Deliverables: secure installation/configuration guide; administrator/user guidance; update/recovery procedures; evaluated configuration guide.
Exit: an administrator can install, configure, operate, update and recover the evaluated TOE without undocumented security-critical steps.

### WP8 — Independent evaluation and certification
Deliverables: evaluation work products, evaluator findings, remediation evidence, certification submission and final decision.
Exit: only the competent certification body can declare the TOE certified and issue the certificate.

## 10. Governance and change control

- No PR is merged by virtue of this plan.
- No branch protection, repository settings, firmware, EFI variables, partitions or physical device state are changed by this plan.
- Architecture-changing decisions remain subject to owner approval and the project's ADR process.
- Any change to TOE source, build inputs, security configuration, dependencies or evaluated hardware after baseline freeze triggers impact analysis and may require regression testing or re-evaluation.
- Certification claims must name the product version, configuration, platform, certificate identifier, scheme and scope exactly as stated by the certification body.
- Marketing or project documentation must not generalise a scoped certificate beyond its evaluated configuration.

## 11. Immediate next actions

1. Confirm the intended certification scheme and laboratory route; do not assume CCRA recognition or national acceptance.
2. Complete a documented search for applicable OS PPs and assurance packages.
3. Reconcile repository status and audit evidence against the exact main commit used as this plan's baseline.
4. Build a complete TOE component inventory and boundary diagram from the actual repository and architecture.
5. Create a traceability matrix linking threat -> objective -> candidate SFR -> component -> test/evidence.
6. Resolve the highest-risk integration gaps before attempting to freeze the evaluated configuration.
7. Draft the Security Target only after steps 1–5 provide a defensible basis.

## 12. Current conclusion

HIOS has an agreed target platform and a preliminary whole-operating-system TOE boundary. It does not yet have a completed Security Target, selected PP, accepted EAL/assurance package, frozen evaluated configuration, complete assurance evidence set, independent evaluation or certificate.

Current status: **CC CERTIFICATION PLANNING — NOT CERTIFIED.**


## 13. Initial research and work products — 2026-12-24

The first planned follow-on work has been completed as preliminary documentation on this branch:

- [PP applicability report](cc/PP-APPLICABILITY.md): compares PP_OS v5.0 (project-hosted CC:2022 Rev.1 draft/release-linkable text), certified PP_OS v4.3 (US / CC v3.1 / EAL1), the older German OS PP and the separate general-purpose computing-platform profile. No PP is selected; scheme acceptance remains a gate.
- [TOE component inventory](cc/TOE-COMPONENT-INVENTORY.md): records the exact 129-blob main tree at `7d6edf11b903fc5a682065bba693afb9c9e9397c`, hashes/sizes, current audit-ledger reconciliation, intended whole-OS boundary, OE and missing product subsystems.
- [Traceability matrix](cc/TRACEABILITY-MATRIX.md): provisional threats, objectives, candidate SFR families, components, evidence and gaps.
- [Preliminary Security Target draft](cc/SECURITY-TARGET-DRAFT.md): structured working draft; no final SFR/SAR, PP or EAL claims and not suitable for submission.

### Findings that change the immediate sequence

1. PP_OS v5.0 is the best thematic match, but the project repository labels it as a draft version; it is not listed as a certified PP in the CC Portal catalogue at the time of research. It must not be claimed as certified or scheme-accepted.
2. PP_OS v4.3 is listed as a certified US PP under CC v3.1 and EAL1. Its US status is not automatically portable to another national scheme.
3. If EUCC is later selected, the consolidated EU rules permit a CC v3.1 transition path only through 31 December 2027. This creates a short transition window; do not choose it without written confirmation from the intended EUCC certification body/ITSEF. CC:2022 is the preferred provisional drafting basis, subject to scheme confirmation.
4. The current audit ledger records an earlier baseline (`8629ecf2180567fa6b29f3b68477a88057b7cf85`) and 122 files, while the inspected main baseline is `7d6edf11b903fc5a682065bba693afb9c9e9397c` with 129 blobs. Old line-range audit claims are not carried forward where blob hashes differ. No file has final audit sign-off.
5. The whole-OS TOE boundary necessarily includes future services, drivers, security functions, installer/update/recovery and relevant applications when they become part of the delivered product. Those missing subsystems are blockers, not silently excluded components.

### Remaining owner/scheme decision gate

The only major choice that cannot be responsibly made from repository evidence is the **national certification scheme / jurisdiction** (and therefore certification body and ITSEF). “Common Criteria” identifies the evaluation standard family, not the applicant's national scheme. Until that is chosen, the CC/CEM edition, PP acceptance, EAL/SAR package, recognition scope and submission route remain provisional. No external certification body has been contacted and no submission has been made.
