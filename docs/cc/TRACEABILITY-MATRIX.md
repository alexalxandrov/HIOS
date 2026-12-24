# HIOS Common Criteria — preliminary security traceability matrix

- Status: **PROVISIONAL — candidate objectives and requirement families only**
- Source baseline: `7d6edf11b903fc5a682065bba693afb9c9e9397c`
- TOE: whole HIOS OS; first OE: Target 001.
- CC edition, PP, scheme, EAL/SAR package and final SFRs remain unselected.
- This matrix is a planning artefact, not a claim of requirement conformance.

## 1. Security problem definition seeds

| ID | Threat / assumption / policy | Description | Candidate security objective |
|---|---|---|---|
| T.BOOT | Malicious or modified boot input | A substituted loader, kernel, bootstrap or configuration can undermine all later controls | O.BOOT: authenticate/measure and validate the complete boot chain; fail closed |
| T.CAP | Capability/authority escalation | A service or application may obtain CSpace, TCB, Untyped, frame, IRQ, MMIO or device authority beyond its role | O.AUTHORITY: enforce least authority, controlled derivation/revocation and separation |
| T.IPC | Malformed or hostile IPC | Untrusted peers can exploit parsers, state transitions, replay or resource exhaustion | O.IPC: validate all messages, bind requests to identity/generation, bound resources and fail closed |
| T.SVC | Service compromise/failure | A compromised or crashed service may affect unrelated services or retain resources | O.ISOLATION: isolate address spaces, capabilities and resources; constrain fault handling |
| T.DMA | DMA / interrupt abuse | Devices may access memory or inject interrupts outside intended service authority | O.DEVICE: default-deny bus mastering; qualify IOMMU, interrupt remapping, quiescence and reset |
| T.SUPPLY | Compromised source/build dependency | Malicious source, toolchain, recipe, workflow or mirror can insert backdoors | O.SUPPLY: authenticate/pin sources, review provenance/licenses, isolate builds, bind outputs to inputs |
| T.UPDATE | Malicious/rollback update | An attacker may replace, downgrade or partially install system software | O.UPDATE: authenticate updates, enforce freshness/anti-rollback and transactional recovery |
| T.FILE | Malicious files / parsers | Crafted files, archives or documents can exploit privileged parsers or be executed based on scan result | O.CONTENT: quarantine, object identity, bounded isolated parsing and independent execution policy |
| T.AUDIT | Audit suppression/tampering | Security events may be lost, reordered or altered | O.AUDIT: record and protect security-relevant events; specify full/failed-storage behaviour |
| T.PLATFORM | Compromised/incorrect OE | Firmware, CPU, chipset or physical access may invalidate TOE assumptions | A.PLATFORM: define trusted platform/user assumptions and qualify exact target; no blanket trust |
| T.KEY | Signing-key compromise | Compromise of owner/release keys may enable malicious updates | A.KEYS / O.KEYS: protect, separate, rotate and revoke trust anchors; define recovery |
| T.SIDE | Timing/microarchitectural leakage | Concurrent x86 workloads may leak secrets through shared microarchitecture | O.SIDE: define concurrency/SMT policy and residual-risk limits; do not claim seL4 proof covers this |

## 2. Candidate Security Objectives for the TOE

- O.BOOT — integrity and authenticity of loader, kernel, initial task, policy and critical service chain.
- O.AUTHORITY — explicit capability allocation, least privilege, attenuation, revocation and separation of duties.
- O.ISOLATION — per-service address-space and resource isolation with defined shared-memory policy.
- O.IPC — typed, bounded, authenticated-by-capability IPC; robust state machines and denial-of-service limits.
- O.DEVICE — controlled device ownership, IRQ/MMIO/DMA/IOMMU policy, reset and safe resource reclamation.
- O.CRYPTO — approved cryptographic mechanisms, entropy, key custody, signature verification and key lifecycle.
- O.IDENTITY — authenticated administrative and user sessions, credential lifecycle and recovery.
- O.AUDIT — tamper-evident security event capture, retention, export and explicit storage-failure policy.
- O.CONTENT — quarantine, parser isolation, archive limits, provenance and execution control independent of scanner verdict.
- O.SUPPLY — source/dependency pinning, provenance, license compliance, isolated source builds and build-output traceability.
- O.UPDATE — signed, fresh, atomic updates, anti-rollback and recovery.
- O.RECOVERY — deterministic return to a known state after service/system failure.
- O.SIDE — explicit treatment of x86 timing channels, SMT and shared hardware resources.
- O.GUIDANCE — documented evaluated configuration, secure install, administration, update, backup and recovery.

These are candidate objectives. Several corresponding HIOS mechanisms do not exist yet.

## 3. Candidate SFR family mapping (not a final SFR selection)

| Objective | Candidate CC functional areas / families to assess | HIOS component(s) | Current evidence | Gap / evaluation activity needed |
|---|---|---|---|---|
| O.BOOT | FPT_TST, FPT_TUD, FDP_IFC/other integrity controls as applicable; secure boot/update packages | UEFI loader, GRUB chain, kernel, bootstrap, build manifest | UEFI/OVMF tests and provenance manifest; image currently unsigned | Signature/measurement chain, key lifecycle, rollback, recovery, negative tamper tests; clarify whether loader is TOE |
| O.AUTHORITY | FDP_ACC/FDP_ACF, FMT_MSA, FMT_SMF, FMT_SMR (exact components TBD) | seL4 CSpace, Bootstrap, service manager, Guardian | Prototype CSpace/VSpace isolation and capability attenuation | Complete policy, role model, authority map, negative tests, revocation/fault cases |
| O.ISOLATION | FDP_ACC/FDP_ACF, FPT_SEP / relevant separation and domain controls | Kernel, VSpace/ASID, service processes | Isolated child VSpace experiment; exact-head tests recorded separately | Multi-service isolation, aliasing/shared-memory analysis, SMP/TLB, proof/config correspondence |
| O.IPC | FDP_ITC / FIA_UID as applicable; FPT_FLS for failure semantics | Endpoints, Supervisor wire protocol, Guardian event queue | Typed protocol/state tests, bounded queue | Fuzzing, malformed input, peer identity/generation binding, replay, denial-of-service and timeout tests |
| O.DEVICE | FDP_ACC/FDP_ACF, FPT_PHP, FPT_FLS, resource controls as applicable | Device manager, IRQ/DMA/IOMMU and drivers | Target inventory and ADR-0004 research; no qualified DMA isolation | Hardware-specific IOMMU/interrupt-remap proof, safe reset/revoke, device tests; major blocker |
| O.CRYPTO | FCS_CKM, FCS_COP, FCS_RBG, FCS_COP.1 families (exact PP edition components TBD) | Crypto/key service, boot/update verifier | No complete HIOS crypto/key service established | Algorithms, entropy, key storage, self-tests, validation claims, lifecycle and tests |
| O.IDENTITY | FIA_UID, FIA_UAU, FIA_USB / FIA_AFL as applicable | Login/session/credential manager | Not implemented as complete HIOS feature | User/admin roles, authentication, credential policy, recovery, lockout and test evidence |
| O.AUDIT | FAU_GEN, FAU_SAR, FAU_STG and audit review/protection components | Audit/logging service | No persistent tamper-evident audit subsystem established | Event catalog, time/order, integrity, retention, export, full-storage/failure tests |
| O.CONTENT | FDP_IFC/FDP_ACC, FMT_MSA, FPT_FLS as applicable | Quarantine, parser sandboxes, file trust policy | Threat-model requirements only | Object binding, parser isolation, archive fuzzing, scan fail-closed, execution authorization |
| O.SUPPLY | ALC_CMC/CMS, ALC_DEL, ALC_DVS, ALC_LCD, ALC_TAT (exact SAR selection TBD) | Build/CI/provenance/source-lock/installer | Source locks and build manifest tools; workflow pinning evidence | Full configuration management, complete source BOM, license records, isolated build, compiler bootstrap |
| O.UPDATE | FPT_TUD, FPT_FLS, FMT_MOF/SMF as applicable | Package manager, update/recovery service | Not implemented as complete chain | Authenticated metadata, freshness, anti-rollback, atomicity, power-loss and recovery tests |
| O.RECOVERY | FPT_FLS, FRU_FLT/FRU_RSA as applicable | Guardian, Supervisor, rollback/update | Prototype rollback journal and lifecycle tests | Whole-system recovery, persistent state, recovery media and interrupted-update tests |
| O.SIDE | FDP_IFC/FDP_IFF / FPT_SEP where applicable; often partly residual-risk/OE treatment | Scheduler, CPU topology, crypto services | seL4 17.0.0 x86 side-channel limitations documented | Threat analysis and explicit SMT/co-residency policy; do not overclaim SFR coverage |
| O.GUIDANCE | AGD_PRE, AGD_OPE | Installation, admin/user docs | Project docs only | Complete evaluated configuration and secure operation guides |

The family names above are a navigation aid only. Exact SFR identifiers, operations, dependencies, assignments, selections, refinements, PP dependencies and Evaluation Activities must be taken from the selected CC edition and accepted PP/ST. No requirement is claimed satisfied by the table.

## 4. Evidence links and status discipline

- Architecture and kernel selection: `docs/ARCHITECTURE.md`, `docs/adr/0001-kernel-foundation.md`.
- Threat model: `docs/THREAT_MODEL.md` (status PROPOSED).
- Target facts and limitations: `docs/PLATFORM_TARGET_001.md`.
- seL4 qualification: `docs/research/SEL4-QUALIFICATION-PLAN.md`.
- Security audit: `docs/security/AUDIT-COVERAGE.md` (OPEN; old baseline must be reconciled).
- Universal donor/source-build policy: `docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md`.
- Exact repository file inventory: `docs/cc/TOE-COMPONENT-INVENTORY.md`.

Evidence states to use:
- **Implemented** — source exists and is integrated into the stated build.
- **Tested** — named test ran on exact source/config and passed.
- **Simulated** — emulator evidence only.
- **Observed on Target 001** — actual physical target observation; identify image and exact test.
- **Assumed** — operational-environment assumption, not proven.
- **Missing** — no implementation/evidence.
- **Independent evaluation** — only when performed by the appointed ITSEF and accepted by the certification body.

## 5. Traceability completion gates

1. Refine threats/assets/adversaries and security problem definition with the selected scheme/lab.
2. Freeze the TOE boundary and all product components, including the full bill of materials.
3. Select CC/CEM edition and PP/PP-Configuration or justify a custom ST.
4. Turn each objective into exact SFRs with rationale, dependencies and coverage.
5. Map every SFR to design, implementation, configuration, test, guidance and evaluator evidence.
6. Add explicit negative tests and attack-potential/vulnerability analysis.
7. Record OE objectives/assumptions and prove the Target 001 configuration satisfies them.
8. Obtain independent review and scheme/lab acceptance before calling this a Security Target ready for evaluation.
