# HIOS FS-10 findings register

**Baseline:** 6132c7bf147d89357eaac738e1bfac3c3ff35d5e  
**Date:** 2026-12-30 UTC  
**Disposition:** audit incomplete; no finding is silently closed by this report.

## New or reconfirmed in this pass

### HIOS-AUDIT-GOV-001 — Medium — OPEN (reconfirmed)

- **Affected asset:** GitHub repository settings for main.
- **Evidence:** GitHub branch metadata for main returned protected=false and required status checks disabled at baseline capture.
- **Security property:** change-control integrity and enforcement of mandatory review/test gates.
- **Preconditions:** a write-capable account, credential or automation path can update main; an accidental or compromised change can bypass branch-required gates.
- **Impact:** unreviewed or unvalidated changes can land directly on the security-sensitive baseline. This is a governance/control gap, not a demonstrated code-execution vulnerability.
- **Remediation:** enable branch protection or equivalent rules; require pull requests, required CI checks and at least one independent review; restrict bypass permissions; review admin bypass policy.
- **Regression evidence:** query branch/ruleset metadata and demonstrate that direct pushes are rejected and required checks are enforced.
- **Disposition owner:** HIOS project owner. No repository settings were changed by this audit.

### HIOS-AUDIT-IPC-001 — Medium — OPEN (new)

- **Affected files and exact baseline ranges:** `bootstrap/child/hios_fs_service_proxy.c:6-18` (blob `00f307c194526ccbb0da786339bc2787efcfbc4e`), `fs_call()`; `services/vfs/src/hios_vfs_rpc_sel4_transport.c:16-68` (blob `e8cbbcf1654c6c596805763faac4a50414244d56`), `hios_vfs_rpc_sel4_exchange()`; `bootstrap/child/hios_fs_service.c:104-155` and `:408-423` (blob `1a00706085705937a7ea9b1243cba668c9dde080`), `hios_vfs_block_service_call()` and `hios_vfs_block_service_recovery_seal()`. All ranges are bound to baseline `6132c7bf147d89357eaac738e1bfac3c3ff35d5e`.
- **Evidence:** these paths perform synchronous `seL4_CallWithMRs` at `hios_fs_service_proxy.c:11`, `hios_vfs_rpc_sel4_transport.c:44-48`, `hios_fs_service.c:146` and `:420`. The call paths wait for a peer reply without a local deadline, cancellation protocol or recovery path if a peer stops servicing its endpoint.
- **Security property:** service availability and fault containment across IPC boundaries.
- **Preconditions:** the peer TCB stalls, exits without replying, or otherwise stops servicing the endpoint while a caller is blocked in the synchronous call.
- **Impact:** the calling service thread can remain blocked indefinitely; a shared service thread can stop serving other work. This is currently assessed as a prototype/pre-production availability gap, not a demonstrated remotely exploitable vulnerability. Project status still describes the persistent per-app VFS/session lifecycle as incomplete.
- **Remediation:** define a bounded request lifecycle (deadline, cancellation/retirement and late-reply handling), isolate outstanding calls per client, and connect service health/restart policy to Supervisor. Do not reuse shared request state while a call remains outstanding.
- **Regression tests:** server-never-replies, server exits before reply, delayed/late reply after timeout, caller retirement, repeated requests after timeout, and proof that one blocked client cannot starve unrelated clients.
- **Disposition owner:** VFS/FS/Block service owners. No code changes were made in this audit.

### HIOS-FS10-INV-001 — Low — CORRECTED ON AUDIT BRANCH; NOT YET MERGED

- **Affected file:** docs/security/REPOSITORY-AUDIT-INVENTORY-20261230.csv.
- **Security property:** integrity of revision-to-coverage evidence.
- **Evidence:** six inventory records had blob SHA and byte counts that did not match the actual git tree for baseline 6132c7bf147d89357eaac738e1bfac3c3ff35d5e. All six paths existed; this was stale identity metadata, not a missing source file.
- **Exact differences:**
  - .github/workflows/hios-bootstrap-qemu.yml: 81c5a641304b5210766f32685c8f3d1cb71d103f / 50,776 bytes -> 67d69b201ae0f7755097bf52d1263396cfa1bd62 / 50,873 bytes.
  - .github/workflows/hios-uefi-grub-ovmf.yml: d1e5958bc12b228aaeb1f4f04035c706c3c868e1 / 57,514 bytes -> d27a91107b1d40db9baa09015172e13102d10dde / 57,611 bytes.
  - services/storage/include/hios_ext4_write.h: d6299e3eae583160724cf5c33ee8586579d85789 / 9,386 bytes -> fca654641eb689c239e43de20d3b483e895feef8 / 10,692 bytes.
  - services/storage/src/hios_ext4_write.c: c0b351bb152d8b8d2675dc02b7b30190e0f2b542 / 98,150 bytes -> 52885acb96c818023087499ba3f170187d5881f9 / 101,114 bytes.
  - services/vfs/src/hios_vfs_ext4_backend.c: e2e3280726bf83e43be426c6b61a8d136e58094c / 27,379 bytes -> cacd5b79c5a389748edbfb767c0f4e845c7e9c81 / 29,650 bytes.
  - tests/c/hios_ext4_write_test.c: 6c165159f06075087a2703fe23e2f5e62f051f0b / 85,262 bytes -> 299f5f7b592be7bcb6fa58e3a160471e7de76a43 / 89,469 bytes.
- **Impact:** without correction, a future coverage assertion could attach review evidence to the wrong file revision.
- **Remediation:** the inventory blob SHA and byte fields are refreshed from the immutable baseline git tree on this branch. All audit coverage references remain tied to the baseline SHA.
- **Regression test:** re-read every inventory entry from the same immutable tree and assert path presence, byte count and blob SHA equality before accepting future coverage CSVs.
- **Disposition owner:** FS-10 audit owner. This metadata-only correction is not an implementation fix and has not been independently reviewed by a second auditor.

## Historical findings carried forward from AUDIT-COVERAGE.md

The following 16 records predate this pass. Their original IDs and P1/P2 priority labels are preserved; their implementation status is not upgraded merely because prior PRs merged. Priority labels are not a replacement for the severity counts above.

| ID | Severity used in this register | Prior priority | Baseline disposition |
|---|---|---|---|
| HIOS-AUDIT-CONFIG-001 | Low | P2 | PARTIALLY REMEDIATED. Child stack protector and runtime unwind tables remain disabled; trusted canary-seed/unwinder decision and exception records open. No exploit asserted. |
| HIOS-AUDIT-ARCH-001 | Medium | P2 | OPEN. bootstrap/src/main.c is a very large monolithic root-task translation unit; reviewability/assurance risk, no vulnerability asserted. |
| HIOS-AUDIT-IMPL-001 | Medium | P1 | OPEN. Source-build-on-install, compiler bootstrap, isolated builds and security-gated package installation are not implemented. This is a release/requirements gap, not a demonstrated exploit. |
| HIOS-AUDIT-ELF-001 | Low | P2 | Remediation present in main; duplicate PT_LOAD virtual-page rejection was added. Exact current-source independent review remains pending. |
| HIOS-AUDIT-ELF-002 | Low | P2 | Remediation present in main; Python/C GNU_STACK validation consistency was improved. Exact current-source independent review remains pending. |
| HIOS-AUDIT-ELF-003 | Low | P2 | Current restricted multi-page RX profile is recorded as implemented; complete exact-source and adversarial integration review remains open. |
| HIOS-AUDIT-BUILD-001 | Low | P2 | Verifier dependency before ELF embedding is recorded as implemented; exact current build-flow review remains pending. |
| HIOS-AUDIT-VSPACE-001 | Medium | P2 | PARTIAL. Modeled rollback exists; actual seL4 retype/map/configure syscall failure injection and pre-transaction path review remain open. |
| HIOS-AUDIT-VSPACE-002 | Medium | P2 | PARTIAL. Actual unmap/delete/revoke syscall failure injection and retry coverage remain open. |
| HIOS-AUDIT-SERVICE-001 | Medium | P2 | PARTIAL. Early failures before rollback journal initialization and actual syscall-level failure matrix remain open. |
| HIOS-AUDIT-SERVICE-002 | Medium | P2 | PARTIAL. Actual unmap/delete/revoke failure injection and post-resume matrix remain open. |
| HIOS-AUDIT-TCB-001 | Medium | P2 | PARTIAL. Resident Supervisor startup/invalid READY paths and real suspend/delete failure injection remain open. |
| HIOS-AUDIT-BOOTINFO-001 | Low | P2 | Remediation merged in prior PR #51; current exact-source and adversarial test review remains pending. |
| HIOS-AUDIT-MANIFEST-001 | Medium | P2 | Remediation merged in prior PR #128 and historical CI results are recorded; manifest remains unsigned provenance, and exact-source review remains pending. |
| HIOS-AUDIT-CI-001 | Medium | P2 | Action pinning is recorded as implemented in prior PR #127; independent review of all workflows and branch governance remain open. |
| HIOS-AUDIT-DOC-001 | Low | P2 | PARTIALLY REMEDIATED. This pass found six stale blob/size entries in the current inventory and corrects them on this branch; chronology/history still needs owner review. |

## Severity count

For the 19 records represented above (three current/reconfirmed records and 16 carried-forward historical records): Critical 0; High 0; Medium 11; Low 8. The absence of Critical/High findings applies only to inspected evidence and must not be read as a repo-wide assurance because 251 inventory files remain unreviewed.
