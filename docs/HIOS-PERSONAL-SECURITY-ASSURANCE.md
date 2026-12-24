# HIOS Personal Security Assurance (HPSA)

- **Program status:** ESTABLISHED — internal engineering baseline
- **Document version:** 1.0
- **Date:** 2026-12-24
- **Repository:** https://github.com/alexalxandrov/HIOS
- **Owner / intended user:** project owner; personal-use operating system
- **External certification:** NOT SOUGHT; no certification jurisdiction, scheme, ITSEF, certification body, PP, EAL or SAR package is selected or required by this program.

## 1. Purpose and scope

HIOS is being developed for the owner's personal use. The project is not currently pursuing national or international product certification. Common Criteria (CC / ISO/IEC 15408) is retained as a useful engineering reference for structuring security problems, requirements, architecture, evidence and assurance activities. It is not a certification target and must not be represented as one.

HPSA is the project's internal, evidence-driven security assurance program. It applies to the complete HIOS software product, not only the seL4 kernel. It covers source code, build and toolchain inputs, boot components, kernel configuration and patches, privileged bootstrap, services, drivers, security policy, installation, updates, recovery, and included user-facing components insofar as they affect the security boundary.

The first hardware qualification target remains **Target 001: HP EliteBook x360 1030 G4, x86_64, UEFI**. Findings on this platform do not automatically generalize to other machines or configurations. Hardware and firmware are operational-environment dependencies unless a later architecture decision explicitly brings a component into the HIOS boundary.

## 2. Governing principles

1. **Evidence before claims.** Every security statement must identify the exact source revision, configuration, build inputs, target, method and result that support it.
2. **Least authority and containment.** Components receive only the capabilities and device authority they require. A component compromise must not silently imply system-wide authority.
3. **Fail closed.** If an enforcement decision, validation, device isolation or trust check cannot be completed, the affected operation is denied or the system enters a documented safe state.
4. **Source transparency.** Every shipped component and build input must have identifiable origin, revision, license, patches and build procedure.
5. **Build integrity.** Prefer isolated, source-based and reproducible builds. Where reproducibility is not yet achieved, preserve complete inputs, logs and artifact hashes and document the gap.
6. **Debuggability by default.** Retain maximum practical debug information and hardening diagnostics. Any size-, ABI- or freestanding-driven reduction must be explicit, scoped and justified.
7. **No trust by brand or origin.** Donor code from any operating system or project may be considered, but must pass provenance, license, threat-surface, integration and security review. No donor receives a blanket exemption.
8. **No security by assertion.** seL4, capability architecture, a successful boot, passing tests or a clean static-analysis run do not establish that the whole HIOS product is secure.
9. **Explicit residual risk.** Unimplemented, untested, unreviewed and environment-dependent controls remain visible; they are not converted into assumed guarantees.
10. **Owner approval for architecture changes.** HPSA governs evidence and review. It does not authorize unapproved architectural redesign, hardware/firmware changes or repository policy changes.

## 3. Assurance claim vocabulary

Use these states precisely and attach them to a specific claim and evidence record:

| State | Meaning |
|---|---|
| NOT IMPLEMENTED | The required mechanism does not exist in the identified configuration. |
| IMPLEMENTED — UNVERIFIED | Code or configuration exists, but adequate verification evidence is absent. |
| TESTED | A named test was run against a pinned source/configuration/target and its result is recorded. This does not prove absence of defects. |
| FORMALLY VERIFIED | A stated property was proven within a documented formal model and proof assumptions. This does not automatically prove implementation correspondence or whole-system security. |
| INDEPENDENTLY REVIEWED | A reviewer other than the author examined the stated scope and recorded method, findings and disposition. |
| ACCEPTED FOR PERSONAL RELEASE | The owner accepted the release gate and documented residual risks for the exact release. This is not certification. |

Additional evidence qualifiers may include SIMULATED, OBSERVED ON TARGET 001, STATIC-ANALYSIS, FUZZED, REPRODUCIBLE-BUILD and THIRD-PARTY-VERIFIED. Qualifiers never replace the state definitions above.

Do not use PASS as a free-standing security claim. A test may PASS; the product is not thereby “secure”. Never use “certified”, “CC compliant”, “EAL equivalent” or equivalent wording for HPSA results.

## 4. HPSA assurance domains

Every release candidate is considered across these domains:

- **A. Security architecture:** trust boundaries, privilege domains, capability flow, IPC, memory isolation, service lifecycle, failure containment and non-bypassability.
- **B. Kernel and low-level platform:** exact seL4 revision/configuration, kernel patches, boot handoff, CPU features, address spaces, interrupts, timers and SMP assumptions.
- **C. Device security:** device ownership, MMIO, IRQ assignment, DMA, IOMMU and interrupt remapping, reset/quiescence, hotplug and fail-closed behaviour.
- **D. Source and supply chain:** complete component inventory, immutable upstream revisions, donor provenance, patch sets, licenses, dependencies, generated sources and source availability.
- **E. Build integrity:** compiler/toolchain provenance and bootstrap, isolated build environments, pinned dependencies, build logs, artifact hashes, reproducibility and debug profile.
- **F. Boot, update and recovery:** boot-chain integrity, signing keys, authenticated metadata, freshness/anti-rollback, atomic updates, power-loss behaviour, recovery and key lifecycle.
- **G. Runtime services and data:** parsers, file and network inputs, IPC protocols, authentication, cryptography, audit, storage, content quarantine and resource exhaustion.
- **H. Verification and operations:** tests, fuzzing, static/dynamic analysis, formal methods, independent review, secure installation/configuration, monitoring and recovery guidance.

A domain may be NOT IMPLEMENTED for an early prototype. The absence must be recorded honestly and the release decision must account for its impact.

## 5. Evidence record requirements

Each material security claim or review record must contain, as applicable:

- Unique claim/finding/evidence identifier.
- Exact repository, commit SHA, file path and blob SHA; line ranges for code review.
- Component, trust boundary, security property and relevant threat.
- Target hardware, firmware/UEFI state, kernel configuration and runtime configuration.
- Tool names, versions, command lines, environment and dependencies.
- Test inputs, expected result, actual result, logs and artifact hashes.
- Reviewer identity/role, date, scope and method.
- Findings, severity rationale, exploitability, reproducer and affected configurations.
- Fix commit and regression evidence, or explicit owner-approved residual-risk disposition.
- Limitations, assumptions, excluded paths and unreviewed code.

Evidence is invalidated or requires impact analysis when the relevant source blob, configuration, toolchain, generated input, target or test procedure changes. A result must not be carried forward solely because a filename is unchanged.

## 6. Minimum release gate

No HIOS build is an HPSA personal release until the owner has reviewed a release record showing:

1. Exact source commit and complete source/component inventory for the shipped configuration.
2. Provenance, revision and license status for all included and build-time components; all donor code and patches are traceable.
3. Identified toolchain and build inputs, recorded build logs and hashes; deviations from source-only, isolated or reproducible build goals are explicit.
4. Security-relevant code and configuration changes since the previous accepted release have review records; no unresolved critical/high finding is silently ignored.
5. Required unit, integration, negative, fault-injection and target-specific tests have recorded results. Emulator-only evidence is labelled as such.
6. Boot, update, rollback and recovery claims are limited to mechanisms actually implemented and tested.
7. Device, IRQ, DMA/IOMMU and firmware assumptions are explicitly stated; unsupported protections are not claimed.
8. Known gaps and residual risks are listed with impact and affected configurations.
9. The exact release artifact is hashed and its identity is unambiguous.
10. The owner explicitly accepts the release record and residual risks.

If a gate cannot be met, label the build as development/experimental and state the missing evidence. Do not silently waive a gate.

## 7. Verification strategy

Use layered methods appropriate to the property:

- Source review and threat-driven design review.
- Unit and integration tests, including negative and boundary cases.
- Protocol/parser fuzzing and fault injection.
- Static analysis and compiler diagnostics.
- Host sanitizers where code can be built and exercised on the host.
- QEMU/OVMF or other emulation for repeatable boot and integration tests, clearly marked SIMULATED.
- Physical Target 001 tests for hardware-dependent claims.
- Formal verification for bounded properties where a sound model and implementation correspondence can be established.
- Independent review for high-impact components and release-critical changes.

A method's limitations must accompany its result. Coverage percentages are not a substitute for reasoning about trust boundaries and attack paths.

## 8. Common Criteria relationship

The Common Criteria work products in `docs/cc/` are retained as historical research and reusable engineering material:

- PP applicability research may inform requirements analysis, but no PP is selected.
- The TOE component inventory is a preliminary repository snapshot, not a complete product BOM.
- The traceability matrix contains candidate threat/objective/requirement mappings, not approved SFRs or conformance evidence.
- The preliminary Security Target is superseded by the internal Security Specification in `docs/security/SECURITY-SPECIFICATION.md`.

No CC evaluation, certification, PP conformance or EAL/SAR claim is planned under the current personal-use scope. Reopening external certification requires a separate explicit owner decision and a fresh check of scheme rules and document editions.

## 9. Current baseline and known limitations

This HPSA program is established as a documentation and governance baseline; it does **not** mean HIOS has completed the assurance activities or passed the release gate.

Known product-level gaps at this stage include, at minimum:

- HIOS is an early bootstrap/isolation prototype, not yet a complete general-purpose desktop OS.
- Package management, complete source recipes, isolated source-build infrastructure and compiler bootstrap are not complete.
- Secure boot chain, authenticated update, key lifecycle and robust recovery are not established as a complete end-to-end product mechanism.
- IRQ/device isolation, DMA/IOMMU and interrupt-remapping behaviour are not fully qualified.
- Complete HIOS-wide audit, fuzzing and independent security review are not complete.
- Formal verification of the whole HIOS system is not established; any seL4 proof applies only to its documented kernel model/configuration and assumptions.
- Secure operation on Target 001 must not be generalized to other hardware.
- Existing audit ledger entries are historical review notes, not final sign-offs; baseline/hash changes require reconciliation.

These are recorded as product maturity limitations and release blockers where applicable. They are not a hidden certification work queue. Future implementation work is planned and prioritized through the normal HIOS development process, with HPSA used to evaluate evidence when that work occurs.

## 10. Stage closure

The **HPSA policy-establishment stage is complete** when this document and the companion Security Specification are committed, the former certification plan is marked superseded, and PR metadata accurately describes the internal personal-use scope.

Closure means the governance baseline is defined. It does not mean the OS is complete, all vulnerabilities are absent, all source files have been audited, or any release gate has been passed.

No external certification-selection task, laboratory task, PP-selection task, EAL-selection task or certification-submission task remains open under the current project objective. Such work is out of scope unless the owner explicitly changes the objective.

## 11. Change control

Changes to this assurance policy require an explicit owner decision. Changes to product architecture remain subject to the project's architecture-approval rules. Every release must reference the HPSA version and the exact evidence baseline used for its decision.
