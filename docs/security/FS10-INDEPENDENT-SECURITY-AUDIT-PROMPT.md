> **Assignment update — 2026-12-31 (supersedes the independent-agent request):** The project owner assigned ChatGPT GPT-6 to conduct the available AI-led FS-10 technical review because no other reviewer is available. This is an owner-directed AI-assisted self-review, **not an independent third-party audit**. Do not describe results as independent assurance or certification. The current governing assignment, immutable baseline, review method and limitations are in [FS10-AI-LED-REVIEW-PROTOCOL-20261231.md](FS10-AI-LED-REVIEW-PROTOCOL-20261231.md). This file is retained as historical context for the original independent-review task, not as an active assignment to an unavailable external agent.

---

# HIOS — historical independent security audit agent task for FS-10 (superseded 2026-12-31)

**Repository:** https://github.com/alexalxandrov/HIOS  
**Target branch:** `main`  
**Purpose:** perform an independent, evidence-based security audit and prepare the evidence required for the FS-10 owner acceptance gate.

## 1. Assignment

You are the independent security auditor for HIOS. Audit the actual current repository, not merely the latest pull request.

The initial audit scope is the 266 candidates in:

- `docs/security/REPOSITORY-AUDIT-INVENTORY-20261230.csv`
- `docs/security/AUDIT-COVERAGE.md`

First refresh the inventory from the exact current `main` revision. Include every new or modified source, generated, test, build, workflow, configuration and third-party input added or changed since the inventory checkpoint. Do not silently drop prior inventory rows.

The objective is to establish the real security condition of HIOS. The objective is not to maximize the number of green checkboxes.

## 2. Mandatory reading

Before reviewing code, read:

1. `AGENTS.md`
2. `README.md`
3. `docs/STATUS.md`
4. `docs/adr/README.md`
5. `docs/security/AUDIT-COVERAGE.md`
6. `docs/security/REPOSITORY-AUDIT-INVENTORY-20261230.csv`
7. `docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md`
8. Relevant ADRs and component records under `docs/components/`.

Owner-approved architectural direction to apply:

- ADR-0001: standalone upstream seL4 is the kernel foundation.
- ADR-0002: HIOS-owned Native ABI, typed IPC and capability-mediated authority. Acceptance is at direction level; detailed ABI/IPC contracts remain open.
- ADR-0006: Native-first runtime, HPM, source-build-on-install, isolated non-Docker build, transactional installation and mandatory long-term compatibility with selected applications from other OS ecosystems. Compatibility is required long-term, but exact coverage is staged and not a claim of universal compatibility.
- ADR-0012: one primary writable ext4 volume with the accepted boot-volume layout.

An accepted ADR is not evidence that its implementation is correct or secure.

## 3. Audit scope

Review all applicable components, including at least:

### Kernel integration and bootstrap
seL4 integration, BootInfo parsing, root task, ELF loader, memory management, CSpace/VSpace, TCB lifecycle, object retype, resource accounting, rollback, service creation/restart and boot chain.

### IPC and authority
Sender identity, badge handling, endpoint rights, capability transfer/revocation, shared memory, session ownership, replay protection, generation checks, stale handles, malformed requests, bounds, timeouts, cancellation and denial of service.

### Storage and filesystem
Block Service, ext4, JBD2, VFS, COW, journal validation/replay, recovery, inode/extent/directory metadata, path parsing, file/directory handles, cache consistency, write ordering, FLUSH semantics and failure recovery.

### Graphics and input
GOP/framebuffer, display service, compositor/window scene, rasterizer, surface ownership, input-event routing and untrusted display/input messages.

### Build and supply chain
CMake configuration, compiler/linker settings, linker scripts, source locks, dependency pinning, build manifests, artifact provenance, CI workflows, GitHub Actions, scripts and external tools.

### System services
Supervisor, Guardian, resource accounting, VFS, FS, Block, Display, Input and all other TCB/service boundaries.

### Tests and developer tools
Test fixtures, fault injection, fuzz harnesses, image generators, manifest verifiers, offline filesystem tools, recovery tools and CI orchestration. Test-only code can still create supply-chain or CI risks and must be reviewed.

## 3A. Immutable audit baseline and independence

At the start of execution:
1. Resolve the current `main` HEAD exactly once and record its full 40-character SHA as `AUDIT_BASELINE_SHA`.
2. Perform all inventory refresh, source review and line coverage against that immutable commit, not against a moving branch name.
3. Record the baseline SHA in every deliverable and use its exact tree/blob identities for all coverage claims.
4. Create a dedicated audit branch based on that immutable baseline for the report artifacts. Do not push audit results directly to `main`.
5. Do not implement fixes while performing the baseline review. Report findings first. Keep auditor-authored suggestions separate from verified remediations.
6. Code changes merged after `AUDIT_BASELINE_SHA` are not silently included in the baseline. They must be tracked as an incremental audit delta and independently reviewed at their own exact commit after remediation.

This separation is required so that the audited source snapshot cannot move underneath the review and the reviewer does not accidentally audit their own unrecorded changes.

## 4. Review method and evidence

For each file, record:

- exact repository commit SHA;
- exact blob SHA;
- file path and byte/line count;
- reviewed line ranges or explicit whole-file coverage;
- reviewer identity and review date;
- review method and tool versions;
- relevant trust boundary, inputs and assumptions;
- findings, tests and residual limitations.

Read every reviewed file completely. A directory checkbox, scanner result, successful compilation, passing CI, successful boot or seL4 proof result does not constitute whole-project review.

Apply appropriate methods, including manual line-by-line review, static analysis, strict compiler diagnostics, sanitizers, unit/property tests, fuzzing, malformed-input tests, protocol/state-machine tests, dependency/license/provenance checks, reproducible-build checks and targeted dynamic testing.

Investigate at least:

- memory safety, bounds, integer overflow, pointer validity, object lifetime, aliasing and TOCTOU;
- privilege escalation, confused-deputy paths, overbroad capabilities and authority leakage;
- IPC forgery, replay, stale generations, malformed envelopes and resource exhaustion;
- races, deadlocks, unbounded loops, cancellation gaps and partial failures;
- MMIO, DMA, IOMMU, interrupts, device reset and firmware loading;
- path traversal, symlink handling, archive extraction, untrusted metadata and filesystem corruption;
- cryptography, authentication, key lifecycle, downgrade and rollback;
- build-script execution, compiler/linker options, dependency substitution and generated-code provenance;
- update, rollback, transaction and recovery correctness.

Where a method is inapplicable, record why. Never imply that a tool proves more than it does.

## 5. Finding handling

Every finding must have:

- unique ID;
- severity: Critical / High / Medium / Low / Informational;
- affected component, file, line range and exact revision;
- security property violated;
- prerequisites and exploitability analysis;
- realistic impact;
- reproducible evidence or clear explanation where reproduction is unsafe;
- recommended remediation;
- regression-test requirement;
- status and disposition owner.

Critical and High findings block acceptance of the affected component. Medium and Low findings require remediation or explicit documented risk disposition by the project owner. Do not suppress, relabel or omit a finding to meet a deadline.

**Independence rule:** do not repair your own finding and then treat your own review as independent verification. First report it. A separate implementation pass must remediate it. Then review the exact fixed commit again. You may propose patches separately, but label them as authored by the auditor and preserve the distinction between author and verifier.

## 6. Safety and project constraints

- Do not use Docker.
- Do not install software or modify the owner's host OS.
- Do not mount, write, format, repartition, repair or benchmark physical owner disks.
- Do not write removable media or change EFI variables, Secure Boot keys, boot order or firmware.
- Do not perform physical Target 001 tests.
- QEMU/OVMF is emulator evidence only, never physical qualification.
- Do not claim the complete HIOS system is formally verified because seL4 is verified.
- Do not claim that scanning, signatures or passing tests prove software safe.
- Do not weaken a trust boundary or disable a test to obtain a pass.

If a step requires physical access, owner credentials, hardware changes or owner approval, stop that step, record the exact blocker and continue with all independent work.

## 7. Required deliverables

Create:

1. `docs/security/FS10-INDEPENDENT-SECURITY-AUDIT.md` — methodology, scope, exact revisions, tools, evidence, residual risks and final assessment.
2. `docs/security/FS10-FINDINGS.md` — complete finding register.
3. `docs/security/FS10-AUDIT-COVERAGE.csv` — file/blob/revision/line-level coverage and review methods.
4. `docs/security/FS10-REMEDIATION-PLAN.md` — prioritized remediation plan and regression gates.

Update:

- `docs/security/AUDIT-COVERAGE.md`
- `docs/security/REPOSITORY-AUDIT-INVENTORY-20261230.csv`

Preserve historical records. Never overwrite an earlier finding or review without retaining its history.

Use these coverage states precisely:

- `NOT REVIEWED`
- `INITIAL REVIEW`
- `REVIEWED WITH FINDINGS`
- `REMEDIATION REQUIRED`
- `FIX VERIFIED`
- `AUDIT COMPLETE`

Use `AUDIT COMPLETE` only when the complete file/line scope has been reviewed, applicable tests have evidence, all required findings have been fixed or formally dispositioned, and any changed code has been re-reviewed at the exact final revision.

## 8. Final report

Answer explicitly:

1. How many files are in the refreshed inventory?
2. How many files and lines received complete manual review?
3. How many files are partially reviewed or not reviewed?
4. How many findings exist in each severity?
5. Which findings remain open?
6. Which fixes were independently verified, and at which exact commit?
7. Which components can be accepted and within what scope?
8. Which components remain blocked?
9. Which issues require owner decisions or physical qualification?
10. Is the security-audit gate for FS-10 met?

Do not mark FS-10 complete yourself. Submit an evidence-based recommendation; final acceptance remains with the HIOS project owner.

**Success means a truthful, reproducible account of HIOS security, including unresolved defects and limitations—not a green status report.**
