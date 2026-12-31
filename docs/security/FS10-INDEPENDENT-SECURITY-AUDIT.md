# HIOS FS-10 independent security audit

**Status: INCOMPLETE — FS-10 security-audit gate NOT MET.**  
**Repository:** https://github.com/alexalxandrov/HIOS  
**Immutable audit baseline:** 6132c7bf147d89357eaac738e1bfac3c3ff35d5e  
**Baseline branch:** main  
**Audit date:** 2026-12-30 (UTC)  
**Audit branch:** audit/fs10-independent-20261230  
**Auditor:** ChatGPT GPT-6, AI-assisted source reviewer.

## Executive result

This is an initial independent audit checkpoint, not a project-wide security sign-off. The repository contains 266 inventory candidates (3,711,462 bytes after refreshing metadata against the baseline tree). All 266 paths exist in the immutable baseline. Twelve files received whole-file manual review (5,255 lines); three additional files received partial range review (2,881 lines). The remaining 251 files were not reviewed. No file is marked AUDIT COMPLETE.

This pass confirmed two Medium findings and one Low audit-integrity finding. No Critical or High finding was confirmed in the inspected scope. That is not evidence that Critical or High defects do not exist elsewhere: 251 candidate files remain unreviewed and several very large/high-risk files have only partial coverage.

No source-code fixes were made. The audit branch contains reporting and inventory corrections only.

## 1. Baseline and independence

The main HEAD at audit start resolved to exactly 6132c7bf147d89357eaac738e1bfac3c3ff35d5e. All review references and inventory blob identities in this report are bound to that SHA. The audit branch was created from that exact commit. The review did not follow a moving branch name after baseline capture.

The current inventory file had six stale blob SHA/byte pairs. The source paths existed, but the recorded identities did not match the baseline tree. This audit corrects those metadata rows on the audit branch and preserves the old-versus-actual differences in HIOS-FS10-INV-001 below.

This is an AI-assisted review, not a third-party human penetration test or independent organizational assessment. The code review is manual and evidence-based, but no compiler, static analyzer, sanitizer, fuzz engine or QEMU/OVMF run was executed as part of this audit checkpoint. Previously recorded CI evidence in the repository ledger is historical evidence from earlier PRs; it is not represented as a test run performed by this audit.

## 2. Scope and coverage

| Coverage state | Files | Lines |
|---|---:|---:|
| Whole-file manual initial review | 12 | 5,255 |
| Partial manual range review | 3 | 2,881 |
| Not reviewed | 251 | Not collected |
| Audit complete | 0 | 0 |
| **Total inventory** | **266** | **8,136 reviewed/inspected lines** |

Whole-file reviewed paths:
- bootstrap/src/hios_elf.c
- bootstrap/src/hios_rollback.c
- bootstrap/src/hios_supervisor_ipc.c
- bootstrap/child/hios_fs_service_proxy.c
- bootstrap/child/hios_block_service_tcb.c
- bootstrap/child/hios_fs_service.c
- bootstrap/child/hios_vfs_service.c
- services/storage/src/hios_block_service.c
- services/vfs/src/hios_vfs_internal.h
- services/vfs/src/hios_vfs_namespace.c
- services/vfs/src/hios_vfs_rpc.c
- services/vfs/src/hios_vfs_rpc_sel4_transport.c

Partial reviewed paths and ranges:
- services/storage/src/hios_ext4.c: 195-438
- services/storage/src/hios_ext4_write.c: 158-1114 and 1337-2198
- services/storage/src/hios_jbd2.c: 67-278 and 317-922

The exact per-file SHA, byte count, line count where collected, reviewed ranges and state are in FS10-AUDIT-COVERAGE.csv. For unreviewed files line_count is intentionally blank: no line count was collected and no review is implied. Partial file line counts describe the complete file; reviewed_ranges delimit only the lines actually inspected.

## 3. Methods and limitations

Methods applied in the inspected ranges:
- Manual reading of the complete files or explicitly recorded ranges.
- Trust-boundary tracing for badge/session ownership, replay sequence, path validation, handle scoping, block-service rights and bounded I/O.
- Review of the ELF segment/profile checks, rollback journal control flow, bounded ext4 metadata profile and JBD2 scanner/recovery-manifest validation.
- Inspection of the synchronous seL4 Call/Reply boundary for the app-to-VFS, VFS-to-FS and FS-to-Block transports.

Not performed in this checkpoint:
- Strict rebuild or compiler diagnostics against the baseline.
- ASan/UBSan, static analysis, fuzzing, property testing or new malformed-input harnesses.
- Full manual review of every source, test, build, CI, third-party and configuration candidate.
- End-to-end boot, real seL4 syscall failure injection, hardware, physical Target 001, IOMMU/DMA or Secure Boot qualification.
- Independent re-review of the previously merged fixes recorded in the old ledger.

Passing CI, hosted emulation, or a security scanner is not treated as proof that HIOS is secure. QEMU/OVMF evidence is not physical hardware qualification.

## 4. Findings summary

New or reconfirmed findings in this pass:
- Critical: 0
- High: 0
- Medium: 2
- Low: 1

The two Medium findings are the repository's unprotected main branch (reconfirmed from GitHub branch metadata) and the unbounded synchronous Call/Reply wait in the app-to-VFS, VFS-to-FS and FS-to-Block transports. The Low finding is the stale inventory identity metadata, corrected on this report branch. Sixteen other historical findings are carried forward with their original IDs and P1/P2 priority labels; they have not been silently closed or treated as independently verified fixes.

See FS10-FINDINGS.md for the evidence, status, impact, remediation and regression requirements for every current and carried-forward finding.

## 5. Component-level assessment

No component receives FS-10 security acceptance from this checkpoint. The following observations are limited to the files/ranges reviewed:

- ELF loader validator: the inspected parser is bounded and enforces the current restricted ELF profile, including page overlap and W^X-related segment constraints. Full loader call-site, mapping rollback and adversarial integration review remain open.
- Rollback primitive: the inspected generic rollback journal has bounded capacity and dependency ordering. Actual seL4 retype/map/configure/unmap/delete/revoke failure injection remains open.
- VFS namespace/RPC: the inspected path canonicalization, mount-prefix boundary checks, badge/session binding, sequence checks and generation-tagged handles provide useful local invariants. Live service lifecycle, concurrency, timeout, revocation and complete client/server integration review remain open.
- Block service: the inspected policy core validates session generation, caller badge, sequence, rights, transfer size and volume bounds. The full production block-provider/device path and concurrency assumptions remain unreviewed.
- ext4/JBD2: reviewed ranges show a deliberately restricted filesystem profile, bounded scan limits, checksums and manifest reconstruction before journal checkpoint. This is not full ext4/JBD2 assurance; most of ext4.c and portions of the writer/scanner remain unreviewed, and fault-injected crash recovery has not been run here.
- app-to-VFS, VFS-to-FS and FS-to-Block service transports: synchronous calls lack a local deadline/cancellation path. This is an availability concern to resolve before exposing persistent app-facing services.

The full implementation requirements for source-build-on-install, isolated package builds, transactional installation, compatibility and the application runtime remain incomplete as recorded in the project status and prior audit ledger. These are requirements gaps, not proof of a specific exploit.


## 7. Incremental audit delta after the immutable baseline

The audit baseline remains 6132c7bf147d89357eaac738e1bfac3c3ff35d5e. During this audit, PR #130 was merged into main as commit 39baddd5285347d0528154bbf57c82c2f459ec24. It is a separate delta; it is not silently incorporated into the baseline coverage totals above.

### Exact current-main changed files

| File | Current-main blob SHA | Bytes | Lines | Delta review |
|---|---|---:|---:|---|
| services/storage/include/hios_ext4_write.h | 2989d6805c1a9f548199636190c267da65f1764c | 13,624 | 350 | Changed declarations and memory contract manually inspected |
| services/storage/src/hios_ext4_write.c | 305e0af4cb322f6c6c2a2fed69330f5b4b64f896 | 114,580 | 2,492 | All PR #130 diff hunks manually inspected; change-only, not full-file review |
| services/vfs/src/hios_vfs_ext4_backend.c | f14c253ad25d50cf219c38042ae090509b0b85ad | 29,581 | 753 | Full file manually inspected |
| tests/c/hios_ext4_write_test.c | c787f87c82999e2883d33efe58060c34c3f2899b | 98,612 | 2,076 | Changed nested RPC and zero-truncate/unlink block inspected; not full-file review |

### Delta review notes

- The changed writer introduces pairwise disjointness checks before output initialization, parent-inode file operations, bounded parent-directory validation and same-parent rename semantics.
- The VFS backend resolves the parent directory and rejects cross-parent rename. The shared namespace canonical path validator rejects dot and dot-dot components, repeated/trailing separators and control bytes before dispatch to the backend.
- The parent directory writer profile is deliberately limited to 1-KiB, one-block group-zero directories. The ext4 probe rejects nonzero reserved-GDT blocks, and the group audit validates per-group metadata and bitmaps. Unsupported layouts fail closed.
- The zero-length truncate/unlink path was specifically inspected. For a zero-block inode, the bitmap check/free loops execute zero iterations and the free-block counter delta is zero. The initial suspicion that it clears bitmap bit zero was disproven; it is not recorded as a finding.
- The new tests cover nested CREATE/OPEN/WRITE/APPEND/READ/TRUNCATE/RENAME/UNLINK, zero-length truncate/unlink, cross-directory rename denial and cleanup. The PR description reports exact-head Storage Host Core, Python, QEMU and OVMF passes; these are historical CI results from PR #130, not test runs performed by this audit.
- No new Critical or High finding was confirmed in the inspected PR #130 changes. This is not a statement that the complete new code or current main is security-audited: the writer and test file were reviewed at change-hunk level, and remaining unchanged lines and other repository files remain outside this delta pass.
- PR #130 implementation head was 1c3cd88617955dd853cef3bef81072afef390bed; the merge commit on main is 39baddd5285347d0528154bbf57c82c2f459ec24.

The audit branch remains based on the original immutable baseline by design. A full current-main acceptance review requires a separate exact-revision coverage pass and must not rewrite the original audit's evidence.

## 8. Final FS-10 gate answer

1. Refreshed inventory: 266 files.
2. Complete manual review: 12 files / 5,255 lines.
3. Partial: 3 files / 2,881 inspected lines. Not reviewed: 251 files.
4. New/reconfirmed findings in this pass: 0 Critical, 0 High, 2 Medium, 1 Low. Historical records are separately preserved with their original P1/P2 labels.
5. Open or partially remediated items include branch protection, unbounded synchronous IPC, source-build/install architecture, rollback syscall-level failure coverage, service/TCB lifecycle coverage and the outstanding line-level repository audit.
6. No fixes were independently verified by this audit. Existing remediations recorded in prior PRs remain pending this audit's exact-source re-review; inventory metadata correction and report artifacts are authored by this reviewer on this branch.
7. No component is accepted for FS-10. Several reviewed files have useful initial evidence, but file review is not component qualification.
8. All components outside the exact reviewed file/range list remain blocked from audit acceptance; even reviewed components remain provisional pending integration and dynamic evidence.
9. Owner decisions include branch protection/required checks and approval of the outstanding architecture/security gates. Physical Target 001, DMA/IOMMU, interrupt remapping and Secure Boot remain separate qualification gates and were not attempted.
10. **No. FS-10 security-audit gate is NOT met.** The audit must not be marked complete until all files and lines are covered, findings are dispositioned, fixes are independently re-reviewed at exact commits, and required evidence is recorded.

The purpose of this checkpoint is to preserve a reproducible, limited account of what was actually inspected and what remains unknown. It does not certify HIOS as secure.
