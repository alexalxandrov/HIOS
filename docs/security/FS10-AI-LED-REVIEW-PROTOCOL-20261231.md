# FS-10 — AI-led whole-repository security review protocol

**Status:** ASSIGNED — review execution not complete.  
**Assignment date:** 2026-12-31.  
**Reviewer:** ChatGPT GPT-6 (AI assistant), explicitly assigned by the HIOS project owner.  
**Review mode:** owner-directed AI-assisted technical self-review; **not an independent third-party audit**.

## 1. Assignment and limitation

The project owner explicitly assigned ChatGPT to perform the available FS-10 security review because no other reviewer is available. The review must proceed against immutable source revisions and use evidence-based, line-level coverage.

This assignment changes the reviewer availability/operating mode only. It does not reduce the technical review scope or waive findings, tests, remediation, supply-chain checks or owner acceptance.

The reviewer is not an independent human or external audit firm. The result must never be described as an independent audit, certification, formal verification, penetration-test certification or guarantee of safety. The final report must state that reviewer independence was unavailable and identify the residual assurance limitation. The project owner retains final acceptance authority.

## 2. Immutable baseline

- Repository: `alexalxandrov/HIOS`
- Branch under review: `main` at assignment start
- `AUDIT_BASELINE_SHA`: `b79d382154677981e5ee42853df8c84082500dd1`
- `AUDIT_BASELINE_TREE`: `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`
- Audit branch: `audit/fs10-ai-led-20261231`
- Assignment date: 2026-12-31 UTC

All baseline inventory, source reading, line counts and coverage claims must be pinned to this exact commit and its Git blob identities. Do not audit against a moving `main` ref while claiming baseline coverage. Changes after this commit must be recorded as separate incremental deltas and reviewed at their exact commit/blob revisions.

The existing `REPOSITORY-AUDIT-INVENTORY-20261230.csv` and 266-file candidate snapshot are historical. Refresh the inventory from the immutable baseline, retain prior rows and dispositions, and include every current executable, source, test, build, workflow, configuration, generated and third-party input.

## 3. Mandatory repository policy

Follow:
- `AGENTS.md`
- `README.md`
- `docs/STATUS.md`
- `docs/adr/README.md`
- `docs/security/AUDIT-COVERAGE.md`
- `docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md`
- relevant ADRs and component records under `docs/components/`

Apply the accepted direction-level decisions without treating them as proof of implementation correctness:
- standalone upstream seL4 as the selected kernel foundation;
- HIOS-owned typed IPC and capability-mediated authority;
- Native-first application direction and compile-on-install requirements (implementation deferred to FS-11);
- one primary writable ext4 volume with the accepted FAT32 EFI boundary.

## 4. Review scope

The review covers the complete repository and its build/release inputs, not only the latest PR:
- bootstrap, BootInfo, ELF loading, memory management, CSpace/VSpace, TCB creation and teardown, resource accounting and rollback;
- IPC, endpoint badges, capabilities, shared-memory ownership, sessions, replay/generation checks, timeouts, cancellation and denial-of-service paths;
- block, ext4, JBD2, VFS, transaction/recovery, caches, path and handle handling;
- graphics, framebuffer/GOP, display, windowing, rasterization, input and event routing;
- Supervisor, Guardian, service boundaries, restart and resource lifecycle;
- compiler/linker flags, CMake, source locks, build manifests, third-party inputs, scripts and GitHub Actions;
- tests, fixtures, fuzz harnesses, offline tools, image generators and CI orchestration.

New FS-11 package/install code is not part of the baseline because it does not exist yet. It must receive incremental FS-10 review when introduced.

## 5. Required review record per file

For every reviewed file, record:
- immutable commit SHA, Git blob SHA, path, byte count and line count;
- complete-file or exact line-range coverage (no directory-level inference);
- review date, reviewer identity and AI-assisted method;
- trust boundary, privileged inputs, assumptions and attack surface;
- findings with severity, reachability, impact and reproducible evidence;
- remediation commit and retest evidence, or explicit owner-approved disposition;
- remaining uncertainty and tools that could not be run.

Use explicit statuses such as `NOT REVIEWED`, `TRIAGED`, `PARTIAL`, `REVIEWED — FINDINGS OPEN`, `REMEDIATED — RETESTED`, and `OWNER-DISPOSITIONED`. Do not use `AUDIT COMPLETE` for a file without full line coverage and documented disposition.

## 6. Method

1. Refresh a deterministic inventory at the immutable baseline, including blob SHA, bytes and lines.
2. Read every reviewed file completely; record exact ranges and do not claim whole-file review from snippets.
3. Trace privilege and data flow across trust boundaries rather than evaluating functions in isolation.
4. Review parsers, memory safety, integer arithmetic, aliasing, TOCTOU, object lifetime, state machines, concurrency, failure paths and resource exhaustion.
5. Check capability minimization, endpoint badge provenance, shared-page ownership, handle/session revocation and safe resource reuse.
6. Review dependency/source provenance, licenses/notices, pinned revisions, build isolation and workflow action references.
7. Use strict compilation, static analysis, sanitizers, fuzzing, malformed-input tests and targeted dynamic tests where available. Record tool names/versions and exact commands. CI success is supporting evidence, not a substitute for source review.
8. Record findings before implementing fixes. Keep remediation changes separate from the immutable audit baseline and re-review the exact remediation diff.
9. Re-run affected tests after fixes and review every incremental change. Do not sign off code solely on the basis of the author's or reviewer's own unverified claim.
10. Keep physical hardware and firmware gates explicitly unqualified unless the owner performs authorized tests on Target 001.

## 7. Review order

Start with the highest-authority and highest-risk paths:
1. root Bootstrap / initial authority / BootInfo / CSpace / Untyped / ELF loader;
2. TCB, CSpace/VSpace, rollback, Supervisor, Guardian and resource accounting;
3. VFS, FS, Block, ext4/JBD2, session and capability lifecycles;
4. input, graphics, display and untrusted event paths;
5. build, supply-chain, source locks, CI workflows and developer tools;
6. remaining documentation, component provenance and cross-system interfaces.

At each checkpoint, publish a ledger update with exact covered paths/lines and open findings. Do not wait until the end to disclose blockers.

## 8. Current execution state

At assignment creation:
- no file is counted as reviewed by this assignment;
- the old 266-candidate inventory is not accepted as current-baseline coverage;
- no finding is closed by this protocol document;
- FS-10 remains OPEN and no repository-wide security sign-off exists;
- no external independent reviewer is available; this review is explicitly AI-led and owner-directed.

This is an assignment/protocol record, not audit-result evidence.

