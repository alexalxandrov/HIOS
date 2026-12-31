# FS-10 findings register — current status overlay (2026-12-31)

**Current self-review baseline:** `5fdbb65d1fe7c21217b404014b384c05664d707c`  
**Status:** FS-10 OPEN / NOT COMPLETE. This overlay is written by the same AI reviewer/implementer and is not independent remediation verification.

## Current disposition of PR #133 findings

The following implementations are present on current `main` and were re-read at the current baseline. Exact PR-head CI passed, but none is marked FIX VERIFIED because no second reviewer exists:

- **HIOS-AUDIT-FREESTANDING-MEMMOVE-001 (Low):** uintptr_t ordering change is present in `bootstrap/child/freestanding/string.c`; full current file was re-read. New test covers overlapping, separate, adjacent and zero-length cases. Remains OPEN pending independent review of the exact merged blob and target/compiler assumptions.
- **HIOS-AUDIT-GFX-001 (Low):** popover `item_count` bound is checked in `controller_validate()` before indexing; current test mutates the public model above MAX and verifies fail-closed output handling. Remains OPEN pending independent review.
- **HIOS-AUDIT-INPUT-001 (Medium):** bounded ABORT/disable/idle recovery is present in `hios_input_i2c_dw.c`; synthetic model test injects post-START DATA_CMD read failure and verifies a subsequent request. Remains OPEN pending independent source review, expanded fault matrix, and physical controller validation. The model cannot prove electrical bus recovery or real MMIO behavior.

## Additional current-baseline review evidence

- `bootstrap/child/payload.c` (1,082 lines) was fully reviewed. Its synchronous VFS `seL4_CallWithMRs` remains within the existing **HIOS-AUDIT-IPC-001 (Medium)** liveness finding; readiness and shutdown polling loops do not add an IPC-call deadline. No additional distinct memory-safety finding was recorded.

## Additional build-verifier finding

- **HIOS-AUDIT-GPT-ENTRY-GEOMETRY-001 — Low — OPEN.** `tools/verify_uefi_image.py` validates primary/backup GPT CRCs and equal array bytes but does not compare `entry_count` and `entry_size`. A primary header with 128 × 128-byte entries and backup header with 64 × 256-byte entries describe the same byte extent and could pass. Remediation in [PR #137](https://github.com/alexalxandrov/HIOS/pull/137) compares both fields and adds a crafted valid-CRC negative test. Its latest head `399d69531f513d2c1fda624db03056a1bf685355` passed Python and QEMU; OVMF remains in progress. Not FIX VERIFIED.

## New finding from the 2026-12-31 self-review

- **HIOS-AUDIT-PATCH-ROOT-001 — Low — OPEN.** `tools/apply_sel4_x64_execute_patch.py` reads and writes fixed relative paths without rejecting symlink path components or proving resolved targets are beneath the supplied root. A malicious seL4 checkout can redirect writes outside that directory. Remediation in [PR #135](https://github.com/alexalxandrov/HIOS/pull/135) was merged to main as `7ffb23e9353e85c948f7fedd2711d2634071d62e`; exact PR-head Python, QEMU and OVMF workflows passed. The implementation fix is merged, but it is not FIX VERIFIED without independent review.

## Additional checkpoint state

- Historical findings are carried forward from the fixed `39baddd...` audit baseline; exact current code blob SHA and coverage are recorded in `FS10-AUDIT-COVERAGE.csv`.
- `HIOS-AUDIT-COVERAGE-002` duplicate-row defect is corrected in this branch's regenerated 267-row CSV; validation asserts unique paths and exact parity with the refreshed inventory.
- **HIOS-AUDIT-RESOURCE-QUERY-ALIAS-001 — Low — OPEN.** The complete `hios_resource_query()` implementation did not reject aliased `quota`, `used`, `available` pointers or outputs overlapping the ledger. Pairwise aliases overwrite returned values; pointers into the ledger can mutate quota/usage during a query. [PR #140](https://github.com/alexalxandrov/HIOS/pull/140) adds overflow-safe range checks, header contract and regression tests. Its current head `b0e49ecfa0585727271832a6bbb1b5c1eb960c46` passed the resource-accounting host workflow and Python; QEMU/OVMF remain in progress.
- The other Medium/Low and historical findings remain at their prior open/partial dispositions unless explicitly updated above. PR #137 is the proposed GPT-verifier remediation. PR #138 is merged to main as `e4fa74e7e91f9dc1839cfbdec83ac6e985b370bb` after exact-head Storage Host Core, Python, QEMU and OVMF PASS; independent verification remains outstanding. In particular: IPC liveness, kernel ELF W^X semantics, seL4 release authenticity, storage API aliasing, syscall-level rollback fault coverage, source provenance, and governance remain unresolved.
- No Critical/High finding was recorded in the reviewed slices; this is not a negative finding about the 179 unreviewed candidate files.

---

# HIOS FS-10 findings register

**Immutable baseline:** 39baddd5285347d0528154bbf57c82c2f459ec24  
**Audit date:** 2026-12-30 UTC  
**Disposition:** all findings remain open or historical until independently re-reviewed.

## Current-run findings

### HIOS-AUDIT-IPC-001 — Medium — OPEN

Affected files:
- bootstrap/child/hios_fs_service_proxy.c, blob 00f307c194526ccbb0da786339bc2787efcfbc4e, lines 6-18; synchronous seL4_CallWithMRs at line 11.
- services/vfs/src/hios_vfs_rpc_sel4_transport.c, blob e8cbbcf1654c6c596805763faac4a50414244d56, lines 16-68; synchronous Call at lines 44-48.
- bootstrap/child/hios_fs_service.c, blob 1a00706085705937a7ea9b1243cba668c9dde080, lines 104-155 and 408-423; synchronous Calls at lines 146 and 420.

Property: bounded availability and fault containment across app→VFS, VFS→FS and FS→Block. Preconditions are a peer that stalls or exits before replying. A synchronous caller can remain blocked and stall its serialized service thread. Medium prototype availability risk; no remote code execution or privilege escalation demonstrated.

Remediation: define deadlines, cancellation/quiescence, late-reply handling and request retirement. Do not reuse shared request state until the old call is known quiescent; connect health/restart to Supervisor.

Regression: peer never replies; peer exits before reply; reply arrives after timeout; caller is retired; repeated request after timeout; unrelated client continues to make progress.

### HIOS-AUDIT-INPUT-001 — Medium — OPEN

Affected file: services/input/src/hios_input_i2c_dw.c, blob 6fc4eae711a8c897c858217c6b0646dd971a798c, function hios_i2c_dw_pio_transfer lines 379-497. Related test: tests/c/hios_input_i2c_dw_test.c, blob bec892411153b49baa2d06ba9efbee96be4d3eca, model lines 43-75 and selected failure tests lines 510-552.

After a non-STOP READ command is queued, a subsequent DATA_CMD read failure returns IO_ERROR without a shared bounded cleanup path. The test model sets controller activity on that command; the next call sees ACTIVITY and returns BUSY. Existing tests assert the first error code but do not assert recovery and a second successful transaction. An MMIO callback failure or poll timeout after START can leave the controller unavailable until external reset/reinitialization.

Property: controller recovery and availability after a partially issued PIO transaction. Medium availability/recovery finding; not demonstrated memory corruption or privilege escalation.

Remediation: add a common bounded unwind: attempt STOP/abort, clear abort/STOP/FIFO state, disable/reinitialize, wait for idle, and mark the device unavailable if cleanup cannot be verified.

Regression: inject failure at every post-START read/write/poll, address NACK, data NACK, arbitration loss and TX/RX FIFO wait; after each recoverable failure, assert the controller is idle and a second known-good transfer succeeds.

### HIOS-AUDIT-WX-001 — Medium — OPEN (artifact/loader assurance gap)

Affected artifact: kernel.elf from current-baseline bootstrap QEMU run 52832797280, artifact 18275345871; ELF SHA-256 457a77cc462cf11cb11333255667bc61c76c0d66ef1969d14383fefb479d02d1.

Archived readelf -lW output has three PT_LOAD segments and all three advertise RWE. The sections themselves separate .text AX, .rodata A and .bss WA; HIOS's X64 patch/verifier also implements per-page permissions for the initial user ELF. This does not prove every runtime kernel PTE is RWX; it does show that the kernel ELF program-header contract itself does not express W^X and that exact loader/early mapping semantics need proof.

If the loader maps PT_LOAD according to flags, kernel executable ranges may be writable during early boot. If later mapping uses section boundaries or explicit permissions, risk may be narrower. This audit did not establish that behavior.

Remediation: document/prove exact multiboot/elfloader and early kernel mapping semantics; split linker PT_LOAD permissions or deliberately override them from trusted section/page metadata; add exact artifact CI checks. Regression must inspect the produced kernel ELF and verify effective early page-table permissions under QEMU/OVMF.

### HIOS-AUDIT-SOURCE-001 — Medium — OPEN

Affected: docs/research/SEL4-17.0.0-SOURCE-LOCK.md and tools/verify-sel4-source-lock.sh. The source-lock record says GitHub returned unknown_key for seL4 17.0.0 and l4v release-tag signatures; the verification-manifest commit is reported unsigned. The verifier checks exact repository commits and manifest blobs but does not authenticate release signatures and does not cover untracked files. Commit pins establish reproducibility/identity, not publisher authenticity.

Remediation: verify release tags offline against a separately trusted seL4 maintainer key/fingerprint; preserve signed tag object, target commit, verifier output and trust root. Ensure untracked build inputs are excluded or included in an immutable manifest.

Regression: clean-room fetch; valid and invalid signature tests; manifest tampering; untracked-input rejection.



### HIOS-AUDIT-STORAGE-ALIAS-001 — Low — OPEN

- **Affected files:** `services/storage/src/hios_fatfs.c` (blob `a41fffd1cf6006d64bfe1a8985562c5adf068790`), `services/storage/src/hios_ext2.c` (blob `ea4b2e230fb6e25b99961f3a5c10b828b53c750a`), `services/storage/src/hios_gpt.c` (blob `b05032a3313f811d273b9dd3dafe98a4d7642e30`).
- **Evidence:** FatFs public APIs `hios_fatfs_stat` (148-178), `hios_fatfs_read_file` (181-217), `hios_fatfs_dir_open` (219-235) and `hios_fatfs_dir_next` (237-267) accept result, descriptor, destination and count pointers without pairwise range checks against the mounted volume/active directory state. In particular, `dir_open` zeroes the caller's `directory` object before opening; if it aliases the volume object, it can destroy the mounted-volume state. Ext2 has a partial range check in `hios_ext2_readdir` (525-628), but `hios_ext2_mount`, `hios_ext2_inode_read`, `hios_ext2_read` and `hios_ext2_lookup` do not consistently enforce workspace/output/input disjointness. GPT `hios_gpt_validate` (205-272) and `hios_gpt_get_partition` (275-303) also do not reject result/workspace/device overlap. The public headers do not define a comprehensive aliasing precondition, and the reviewed FatFs/ext2 tests do not exercise these invalid-overlap cases.
- **Security property:** memory integrity of volume, handle and scratch state when callers supply output buffers.
- **Preconditions:** an in-process caller passes an output, destination or workspace pointer that aliases a volume/handle/scratch object. No remote or untrusted-pointer path was demonstrated by this finding.
- **Impact:** a malformed or buggy caller can corrupt live filesystem state or receive overlapping/corrupted data; this can cause service failure or stale/corrupt handles. Low severity because current bridge APIs are internal/serialized and the audit did not demonstrate an app-controlled raw-pointer route.
- **Remediation:** define disjointness contracts in public headers and apply overflow-safe overlap checks to each exported API. Reject output/input overlap with volume/device/handle/workspace and pairwise overlap among output buffers before mutating them.
- **Regression evidence:** pass overlapping pointers for each public API against volume, workspace, directory handle, result and destination; require BAD_ARGUMENT with state unchanged. Include boundary/overflow pointer-range tests.
- **Disposition owner:** storage/filesystem API owner.

### HIOS-AUDIT-DOC-002 — Low — OPEN

Affected docs: docs/STATUS.md FS-09 section and README.md application-runtime bullet. At baseline main is the merge commit for PR #130, but STATUS still says PR #130 is a draft and not merged. README describes ADR-0006 as PROPOSED while ADR-0006/STATUS accept the product direction and leave implementation details open. This can mislead contributors on code and decision status.

Additional verified documentation inconsistencies at this baseline:
- README.md lines 41, 66-67 describe ADR-0006 as PROPOSED; the ADR itself and docs/adr/README.md mark it ACCEPTED at direction level, with implementation details open.
- docs/adr/README.md contains two ADR-0007 rows pointing to the same file but describing different topics and conflicting statuses (ACCEPTED vs PROPOSED).
- docs/STATUS.md line 48 says PR #130 is a draft and must not be treated as merged. GitHub PR metadata confirms PR #130 was merged on 2026-12-30T20:22:43Z, with merge commit `39baddd5285347d0528154bbf57c82c2f459ec24`.

Remediation: update STATUS and README to reflect exact main commit/PR state and ADR-0006 accepted-direction-only status, preserving explicit limits: no frozen ABI, HPM CLI/package format, installer or universal compatibility guarantee. Add docs/ADR consistency check.



### HIOS-AUDIT-FREESTANDING-MEMMOVE-001 — Low — OPEN

Affected file: `bootstrap/child/freestanding/string.c`, blob `8c6412570ddd6985b14cf5d7fd7d11fd1181b43d`, lines 12-20 (the overlap test is at lines 17-18).

The freestanding `memmove` implementation tests `out < in` and `out >= in + length`. For valid memmove calls whose source and destination are distinct objects, relational pointer comparisons across those objects have undefined behavior under the C abstract machine. The implementation therefore relies on compiler/target behavior outside the C contract for a normal non-overlapping use case. No specific exploit or current app-controlled call path was demonstrated; this is a low-severity runtime portability/correctness defect.

Remediation: use a target-documented integer-address comparison with checked end-range arithmetic (or another implementation whose ordering assumptions are explicit for this freestanding target). Add overlapping, adjacent, non-overlapping distinct-object and zero-length regression cases under the actual child compiler.

### HIOS-AUDIT-GFX-001 — Low — OPEN

Affected file: `services/graphics/src/hios_gfx_menu_controller.c`, blob `043bf7c58fa5c47c4af583013a6696c6a869da34`. Relevant code: `controller_validate()` lines 16-43 and `hios_gfx_menu_controller_accept_hit()` at the end of the file (lines 280-312).

`controller_validate()` validates the popover pointer, magic, open flag and menu identity, but does not validate the nested popover's `item_count` against `HIOS_GFX_MENU_POPOVER_MAX_ITEMS`. `accept_hit()` then compares the caller-supplied `hit->item_index` against that unbounded `item_count` and indexes `popover->items[hit->item_index]`. If a caller-visible popover model has a corrupted `item_count` greater than 16 and submits an item hit with an index in that excess range, this path can read beyond the fixed array. The normal constructor and normal hit-test path validate the popover; no remote or app-controlled raw-memory route was demonstrated. This is a defensive API validation/memory-safety issue under corrupted in-process model state.

Remediation: make controller validation validate each full popover (including item_count and item contents), or add an explicit `item_count <= MAX_ITEMS` check before any indexing in `accept_hit()`. Add a regression that mutates the public model's count above the maximum and verifies a fail-closed status without an out-of-bounds access.

### HIOS-AUDIT-COVERAGE-002 — Low — RESOLVED IN AUDIT BRANCH; MERGE PENDING

Affected file: `docs/security/FS10-AUDIT-COVERAGE.csv`.

The prior coverage CSV had 289 data rows for 266 candidate paths. Twenty-three paths were duplicated, all in the recently added storage review set. The duplicate records carried stale `NOT REVIEWED` rows alongside their newer reviewed rows; the CSV therefore reported 228 unreviewed records while the inventory reported 205. The audit branch now deduplicates the CSV to exactly 266 unique paths and synchronizes each row's status, blob SHA and byte count to the 266-row inventory. Post-edit verification is recorded in the audit addendum. This is a reporting-integrity defect, not a source-code vulnerability; the correction remains unmerged until PR #132 is merged.

## Historical findings carried forward (not closed by this audit)

The existing 17 IDs in AUDIT-COVERAGE.md remain in the register with their original priority/history. No prior merge is treated as independent FIX VERIFIED evidence.

| Finding ID | Severity | Historical state / outstanding evidence |
|---|---|---|
| HIOS-AUDIT-CONFIG-001 | Low | PARTIALLY REMEDIATED. Child stack protector and runtime unwind tables remain disabled; trusted canary seed and unwinder decision open. |
| HIOS-AUDIT-ARCH-001 | Medium | OPEN. 9,510-line monolithic root task increases authority review complexity; no exploit asserted. |
| HIOS-AUDIT-IMPL-001 | Medium | OPEN. Compile-on-install, compiler bootstrap, isolated builds and transactional package install/recovery are requirements, not implemented. |
| HIOS-AUDIT-ELF-001 | Low | Remediation present; duplicate PT_LOAD virtual-page rejection. Exact-source independent review and adversarial mapping tests remain required. |
| HIOS-AUDIT-ELF-002 | Low | Remediation present; C/Python GNU_STACK validation consistency. Exact-source independent review remains required. |
| HIOS-AUDIT-ELF-003 | Low | Restricted multi-page RX profile is implemented; full adversarial loader integration review remains open. |
| HIOS-AUDIT-BUILD-001 | Low | Verifier dependency before ELF embedding is present; exact build-flow review remains pending. |
| HIOS-AUDIT-VSPACE-001 | Medium | PARTIAL. Modeled rollback exists; real seL4 retype/map/configure syscall injection and pre-transaction failures remain open. |
| HIOS-AUDIT-VSPACE-002 | Medium | PARTIAL. Real seL4 unmap/delete/revoke fault injection and retry coverage remain open. |
| HIOS-AUDIT-SERVICE-001 | Medium | PARTIAL. Early failures before rollback journal initialization and actual syscall failure matrix remain open. |
| HIOS-AUDIT-SERVICE-002 | Medium | PARTIAL. Actual unmap/delete/revoke fault injection and post-resume matrix remain open. |
| HIOS-AUDIT-TCB-001 | Medium | PARTIAL. Resident Supervisor invalid READY/startup and real suspend/delete failure injection remain open. |
| HIOS-AUDIT-BOOTINFO-001 | Low | Fix merged in prior PR #51; exact-source/adversarial review required. |
| HIOS-AUDIT-MANIFEST-001 | Medium | No-follow/descriptor-pinned remediation merged in PR #128; manifest remains unsigned and parent artifact-directory trust needs review. |
| HIOS-AUDIT-CI-001 | Medium | All 13 external GitHub Actions references are pinned to full SHAs; complete workflow/source review and branch governance remain open. |
| HIOS-AUDIT-GOV-001 | Medium | OPEN. GitHub main metadata reports protected=false; direct push/required review/checks are not enforced by branch protection. |
| HIOS-AUDIT-DOC-001 | Low | PARTIAL. Six old inventory SHA/size records were stale; refreshed against this baseline on the audit branch, pending owner review/merge. |

## Severity totals

For 29 records in the current overlay: Critical 0; High 0; Medium 14; Low 15. The zero Critical/High count applies only to reviewed evidence; 176 candidate files remain NOT REVIEWED.