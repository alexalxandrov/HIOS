# FS-10 remediation and completion plan

**Baseline:** 6132c7bf147d89357eaac738e1bfac3c3ff35d5e  
**State:** prioritized plan; no implementation fixes were made by this audit.

## P0 — Preserve audit integrity and change control

1. Merge or otherwise owner-review the inventory correction from HIOS-FS10-INV-001. Keep every candidate row and bind it to immutable commit/blob identities.
2. Protect main. Require pull requests, required checks and independent review; restrict bypass authority. Verify that direct pushes fail.
3. Treat this audit PR as a report checkpoint only. Do not merge it as an FS-10 completion claim.

**Exit evidence:** immutable baseline + refreshed inventory check; branch protection/ruleset evidence; required CI and reviewer enforcement.

## P1 — Close high-consequence architecture and lifecycle gaps

1. Design and implement a bounded VFS/FS IPC lifecycle for HIOS-AUDIT-IPC-001: deadline, cancellation/retirement, late-reply handling and per-client isolation.
2. Complete seL4 syscall-level fault injection for child VSpace, service VSpace and TCB lifecycle: every retype/map/configure/suspend/unmap/delete/revoke boundary, including early failures before journal initialization.
3. Complete source-build-on-install and package security architecture: authenticated/pinned source inputs, isolated unprivileged builds, resource limits, build provenance, transactional install/recovery, owner approval and reproducibility. Keep the compatibility scope staged and exact; do not claim universal application compatibility.
4. Map authority boundaries and reduce the root-task monolith only behind behavior-preserving tests and reviewable module boundaries.

**Exit evidence:** tests that fail each actual syscall boundary, prove rollback/retry and no leaked authority/resources, show no caller starvation on an unresponsive IPC peer, and provide end-to-end install/rollback evidence.

## P2 — Finish full repository review

1. Review all remaining 251 files and complete the partial ranges in the six partially inspected files.
2. Refresh any added/modified files against a new immutable commit if main moves. Preserve the original baseline audit and track subsequent commits as explicit audit deltas.
3. Review all 13 GitHub Actions workflows, all build scripts, test-only code, third-party FatFs inputs, linker scripts, patches and dependency/source locks.
4. Review the full ext4/JBD2 writer, crash consistency, metadata validation, block provider and VFS/ext4 backend. Add malformed-media, property, fuzz and crash-at-every-write/flush fault matrices.
5. Review graphics/input message boundaries, device access and memory ownership. The current audit has not reviewed these subsystems.

**Exit evidence:** complete line-level FS10-AUDIT-COVERAGE.csv; exact blob SHA and reviewed ranges for every inventory file; documented tool versions and command outputs; no silent exclusions.

## P3 — Independently verify remediations and qualification limits

1. A separate reviewer must re-review every changed code file at the exact remediation commit. The implementer must not self-verify their own finding.
2. Require strict compiler diagnostics, unit/property tests, ASan/UBSan where supported, parser fuzzing and targeted malformed-input/state-machine tests.
3. Keep hosted QEMU/OVMF evidence separate from physical qualification.
4. Owner must explicitly disposition all Medium/Low residual risks and approve the FS-10 security target scope.
5. Physical Target 001, DMA/IOMMU, interrupt remapping, firmware and Secure Boot remain separate owner-controlled gates. No such work was attempted here.

**FS-10 may be recommended for owner acceptance only after full file/line coverage, evidence for every applicable test gate, complete finding disposition, independent exact-commit fix review and explicit owner approval.** This audit branch does not mark FS-10 complete.
