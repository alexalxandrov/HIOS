# HIOS FS-10 independent security audit — full-run checkpoint

**Status: NOT COMPLETE — repository-wide security/release gate NOT MET.**  
**Immutable baseline:** 39baddd5285347d0528154bbf57c82c2f459ec24  
**Dedicated branch:** audit/fs10-full-20261230  
**Audit date:** 2026-12-30 UTC  
**Auditor:** ChatGPT GPT-6, AI-assisted source reviewer

## 1. Executive result

This is an expanded independent audit checkpoint, not a completed repository-wide security audit. The exact baseline is frozen at 39baddd5285347d0528154bbf57c82c2f459ec24. The audit branch was created from this commit; no audit files or source changes were committed to main.

The refreshed inventory contains 266 candidates and 3,736,934 bytes. All 266 paths exist at the baseline. Six previous SHA/byte records were stale and are corrected in this branch.

Manual source review recorded:
- 61 complete files / 15,740 lines;
- 7 partial files / 7,762 inspected lines;
- 198 files remain NOT REVIEWED;
- zero files are marked FIX VERIFIED or AUDIT COMPLETE.

Nine current-run findings are recorded: four Medium (synchronous IPC without cancellation/deadline; DesignWare I2C post-start error recovery; kernel ELF PT_LOAD W^X metadata; upstream seL4 tag authenticity) and five Low (documentation drift; storage API aliasing; freestanding memmove pointer ordering; nested graphics menu-model validation; and the coverage-ledger integrity defect, corrected on this audit branch). The historical governance finding (unprotected main) remains open. No Critical or High finding was confirmed in the inspected evidence; this is not a repository-wide negative result because 198 files remain unreviewed and several high-risk modules have only partial coverage.

## 2. Immutable baseline and repository state

- Baseline commit: 39baddd5285347d0528154bbf57c82c2f459ec24.
- main at audit start: the same commit.
- main branch protection: GitHub reported protected=false; no branch-protection gate is enforced.
- All source/coverage evidence is tied to baseline commit/blob identities, not a moving ref.
- The six stale inventory SHA/size entries are refreshed from the exact baseline tree. The paths existed; the defect was revision-to-evidence integrity, not missing source files.
- The earlier preliminary PR #131 was based on a prior baseline (6132c7b…) and is superseded by this full-run checkpoint. It is not the source of truth for this report.

## 3. Mandatory documents and architecture context

Read for this pass:
- AGENTS.md, README.md, docs/STATUS.md, docs/adr/README.md;
- docs/UNIVERSAL-DONOR-SECURITY-AND-SOURCE-BUILD-POLICY.md;
- the entire existing docs/security/AUDIT-COVERAGE.md and the 266-row inventory;
- ADR-0001 through ADR-0012, including driver, DMA/IOMMU, graphics/input, VSpace, storage, VFS, Display, donor and writable-filesystem direction;
- all 28 files under docs/components/;
- relevant seL4 BootInfo/source-lock/proof-map, writable ext4, VFS and filesystem research records.

Relevant architecture conclusions:
- seL4 17.0.0 is the accepted kernel foundation, but X64 formal assurance is limited to C refinement; this is not a proof of the linked kernel binary, HIOS services, Target 001 or complete system security.
- seL4 17.0.0 does not provide VT-d interrupt remapping for MSI/MSI-X; untrusted DMA-capable device assignment is not qualified. Device bus mastering must stay disabled unless a separately evidenced DMA/interrupt-isolation design exists.
- Graphics components are CPU/off-screen models. The shell, menu and launcher return typed events or IDs; they do not execute commands or grant device authority. The Display TCB currently has zero GOP/framebuffer capabilities; Bootstrap remains the scanout writer.
- VFS namespace/RPC policy is a host-testable serialized policy core. The live endpoint receiver remains in Bootstrap; the permanent isolated app-facing VFS TCB, process lifecycle, package installer and complete mounted installed system are not delivered.
- Block Service TCB is a prototype with a bounded RAM fixture and no PCI/MMIO/IRQ/DMA/IOMMU authority. It is not physical-storage qualification.
- ADR-0006 is accepted only as product/architecture direction. Native ABI, HPM package format, source-build sandbox, transactional install/recovery engine and compatibility ABIs/runtimes remain open.
- HIOS source-build policy requires authenticated immutable source inputs and compile-on-install; this pipeline is not implemented. The seL4 source-lock record states the annotated release tag signature returned unknown_key; exact commit pins provide reproducibility but do not authenticate the upstream publisher.
- Current STATUS/README contain contradictory or stale statements about PR #130 and ADR-0006; a Low finding records this documentation drift.

## 4. Coverage and method

### 4.1 Exact line-level status

| Status | Files | Lines |
|---|---:|---:|
| Complete-file initial review / review with findings | 61 | 15,740 |
| Partial-range initial review / review with findings | 7 | 7,762 |
| NOT REVIEWED | 198 | Not collected |
| FIX VERIFIED | 0 | 0 |
| AUDIT COMPLETE | 0 | 0 |
| Total inventory | 266 | 23,502 inspected lines across whole and partial reviews (not total repository LOC) |

The exact per-file baseline SHA, byte size, line count where collected, review status, reviewer, date and ranges are in FS10-AUDIT-COVERAGE.csv. This pass expanded the whole-file review by seven files: freestanding string runtime (49 lines), graphics menu controller (311), menu popover (593), two headers (80 and 130), and two associated tests (149 and 172). Blank line counts for unreviewed files are intentional; no line count was collected and no review is implied.

Whole-file reviewed files include rollback/ELF/Supervisor IPC primitives; FS, VFS and Block child service paths; input broker, i8042, PS/2, HID boot, DesignWare I2C, HID touch and HID-over-I2C transport; VFS namespace/RPC/client/transport/file manager/ext4 backend; Block Service policy core; seL4 source-lock verifier/recorder; and relevant headers/build glue. The CSV contains the exact complete list.

Partial files include:
- bootstrap/src/main.c: 13 disjoint reviewed ranges; the root task is 9,510 lines and remains partially reviewed.
- services/storage/src/hios_ext4.c, hios_jbd2.c and hios_ext4_write.c: selected mount/metadata/recovery/writer ranges only.
- services/input/src/hios_input_i2c_hid.c: parser/packet-layout ranges only.
- tests/c/hios_input_i2c_dw_test.c and tests/c/hios_ext4_write_test.c: selected failure and nested-file-operation test regions only.

### 4.2 Methods

Applied to inspected code:
- Manual source reading, caller/callee and trust-boundary tracing.
- Fixed-buffer, length/overflow, alias, generation, replay and rights checks.
- seL4 TCB/CSpace/VSpace/endpoint ownership and service startup/teardown review.
- VFS badge/session/scope/handle lifecycle and namespace path validation.
- Input report bounds, I2C command/status sequencing and controller-failure state.
- ext4/JBD2 profile, group metadata and writer/unlink selected-range review.
- Build/source-lock/workflow pinning and artifact inspection.

Not performed in this environment:
- A local repository checkout or rebuild. A git clone attempt failed because this container could not resolve github.com (DNS/network blocker).
- New local strict builds, CTest, ASan/UBSan, fuzzing, static analysis or fault-injection runs. The current-main evidence below is from already completed GitHub Actions jobs, not runs performed by this reviewer.
- Full line-by-line review of all 266 candidates; 198 remain not reviewed.
- Formal proof execution or binary verification.
- Physical Target 001, USB, internal disk, EFI, firmware, TPM, DMA/IOMMU or physical input/display testing. No host hardware, firmware, disks or settings were modified. No Docker or package installation was used.

## 5. Current-run findings

Severity totals for the 26 records in the findings register (17 carried-forward records plus 9 current-run findings): Critical 0; High 0; Medium 14; Low 12. Existing IDs and historical dispositions are preserved; no previous remediation is upgraded to FIX VERIFIED merely because an earlier PR merged.

### HIOS-AUDIT-IPC-001 — Medium — OPEN

Affected files:
- bootstrap/child/hios_fs_service_proxy.c, blob 00f307c194526ccbb0da786339bc2787efcfbc4e, lines 6-18 / seL4_CallWithMRs line 11.
- services/vfs/src/hios_vfs_rpc_sel4_transport.c, blob e8cbbcf1654c6c596805763faac4a50414244d56, lines 16-68 / seL4_CallWithMRs lines 44-48.
- bootstrap/child/hios_fs_service.c, blob 1a00706085705937a7ea9b1243cba668c9dde080, lines 104-155 and 408-423 / seL4_CallWithMRs lines 146 and 420.

Property: bounded availability and fault containment across app→VFS, VFS→FS and FS→Block. The inspected synchronous Call/Reply paths have no local deadline/cancellation protocol and no safe late-reply drain/reuse state. A peer that stops servicing the endpoint can leave its caller blocked. A single service thread can stop processing unrelated work. This is a Medium prototype availability gap, not demonstrated remote code execution or privilege escalation.

Remediation: define deadline, cancellation/quiescence, late-reply handling and request retirement. Do not reuse shared request state until the old call is known quiescent; connect health/restart to Supervisor. Regression evidence must cover no-reply peer, peer exits before reply, late reply after timeout, caller teardown, repeated request after timeout and unrelated-client liveness.

### HIOS-AUDIT-INPUT-001 — Medium — OPEN

Affected file: services/input/src/hios_input_i2c_dw.c, baseline blob 6fc4eae711a8c897c858217c6b0646dd971a798c, 497 lines, function hios_i2c_dw_pio_transfer lines 379-497. Related test: tests/c/hios_input_i2c_dw_test.c, blob bec892411153b49baa2d06ba9efbee96be4d3eca, model lines 43-75 and failure tests lines 510-552.

After a non-STOP READ command is queued, a subsequent DATA_CMD read failure returns IO_ERROR without a shared bounded cleanup path. The test model sets controller activity on that command; the next call sees ACTIVITY and returns BUSY. Existing tests assert the first error code but do not assert recovery and a second successful transaction. An MMIO callback failure or poll timeout after START can leave the controller unavailable until external reset/reinitialization. This is a Medium availability/recovery finding, not demonstrated memory corruption or privilege escalation.

Remediation: add a common fail path that attempts STOP/abort, clears abort/STOP/FIFO state, disables/reinitializes with a bounded handshake, and marks the device unavailable if idle cannot be verified. Regression evidence must inject failure at every post-START read/write/poll, including address NACK, data NACK, arbitration loss and TX/RX FIFO waits; after each recoverable failure, the next known-good transfer must succeed.

### HIOS-AUDIT-WX-001 — Medium — OPEN (artifact/loader assurance gap)

Affected artifact: kernel.elf from current-baseline bootstrap QEMU run 52832797280, artifact 18275345871; ELF SHA-256 457a77cc462cf11cb11333255667bc61c76c0d66ef1969d14383fefb479d02d1.

The archived readelf -lW output has three PT_LOAD segments and all three advertise RWE. The section layout itself separates .text AX, .rodata A and .bss WA; the HIOS X64 patch/verifier also implements per-page permission logic for the initial user ELF. Therefore this does not prove every runtime kernel PTE is RWX. It is an assurance gap: the kernel ELF program-header contract itself does not express W^X, and exact loader/early mapping semantics were not proven from this artifact.

If the loader maps PT_LOAD according to flags, kernel executable ranges may be writable during early boot. If a later mapping uses section boundaries or explicit permissions, the runtime risk may be narrower; that mapping behavior was not established from the artifact alone.

Remediation: document the exact multiboot/elfloader and early kernel mapping semantics; split linker PT_LOAD permissions or deliberately override them from trusted section/page metadata; add exact artifact CI checks. Regression must inspect the produced kernel ELF and verify effective early page-table permissions under QEMU/OVMF.

### HIOS-AUDIT-SOURCE-001 — Medium — OPEN

Affected records: docs/research/SEL4-17.0.0-SOURCE-LOCK.md and tools/verify-sel4-source-lock.sh. The source-lock record says GitHub returned unknown_key for seL4 17.0.0 and l4v release-tag signatures; the verification-manifest commit is reported unsigned. The verifier checks exact repository commits and manifest blobs but does not authenticate release signatures and does not cover untracked files. Commit pins establish reproducibility/identity, not publisher authenticity.

Remediation: verify release tags offline against a separately trusted seL4 maintainer key/fingerprint; preserve signed tag object, target commit, verifier output and trust root. Ensure untracked build inputs are excluded or included in an immutable manifest. Regression: clean-room fetch, valid/invalid signature tests, manifest tampering and untracked-input rejection.

### HIOS-AUDIT-DOC-002 — Low — OPEN

Affected docs: docs/STATUS.md FS-09 section and README.md application runtime bullet. At baseline main is the merge commit for PR #130, but STATUS still says PR #130 is a draft and not merged. README describes ADR-0006 as PROPOSED while ADR-0006/STATUS accept the product direction and leave implementation details open. This can mislead contributors on code and decision status.

Remediation: update STATUS and README to reflect exact main commit/PR state and ADR-0006 accepted-direction-only status, preserving explicit limits: no frozen ABI, HPM CLI/package format, installer or universal compatibility guarantee. Regression: docs/ADR consistency check verifies referenced PR states and ADR statuses against exact main.

## 6. Historical findings carried forward

The existing 17 IDs in AUDIT-COVERAGE.md are retained in FS10-FINDINGS.md with their original historical descriptions and disposition. No prior merge is treated as independent FIX VERIFIED evidence. They include CONFIG-001, ARCH-001, IMPL-001, ELF-001/002/003, BUILD-001, VSPACE-001/002, SERVICE-001/002, TCB-001, BOOTINFO-001, MANIFEST-001, CI-001, GOV-001 and DOC-001.

Outstanding items include:
- child stack-protector/unwind exceptions and trusted canary/unwinder decisions;
- the 9,510-line monolithic root task and source-build/install architecture;
- exact-source independent review of historical ELF/build/BootInfo fixes;
- actual seL4 syscall boundary fault injection for VSpace/service/TCB lifecycle;
- unsigned manifest and upstream-source authenticity;
- full 13-workflow supply-chain review and main-branch protection;
- stale status/inventory history.

## 7. Current-main automated evidence (existing Actions results, not reviewer-run tests)

All runs below were completed on immutable baseline 39baddd5285347d0528154bbf57c82c2f459ec24; the audit reviewer inspected GitHub status and selected job logs/artifacts.

- Storage Host Core run #52832797274 PASS; CTest 29/29, ASan/UBSan and storage parser fuzz smoke 5,000 iterations. The fuzz target covers GPT/ext2/ext4/JBD2/VFS parsers; it is not an ext4 writer fuzz campaign.
- Python run #52832797651 PASS; 121 tests.
- Bootstrap/QEMU run #52832797280 PASS; ten cold-run logs and Supervisor timeout/rollback scenarios are included in the artifact. Emulator evidence only.
- Artifact #18275345871; ZIP SHA-256 0b1ca715757318b693346f58a163015bdcf88c2ad1044ae8b379c20e8a342fe7.
- UEFI/OVMF: PR #130 exact implementation-head evidence is recorded in that PR, but it is not a new run on merge commit 39baddd5285347d0528154bbf57c82c2f459ec24. No exact-baseline OVMF claim is made.
- No fresh CRefine/formal theorem result was established by this audit. Project docs describe X64 C-refinement limitations and state that CRefine does not verify the linked kernel ELF.

## 8. Final FS-10 gate decision

FS-10 remains OPEN and NOT COMPLETE. This checkpoint does not authorize a release-security claim, does not attest HIOS secure, and does not mark any component AUDIT COMPLETE. A further manual pass must review all remaining 198 candidates and finish partial ranges; findings must be fixed or explicitly dispositioned; fixes must be independently re-reviewed at exact commits; applicable tests/provenance/hardware gates must be evidenced; and the project owner must approve residual risk.

This branch does not change main or GitHub security settings.

## 9. Additional whole-file review and repository-wide observations — 2026-12-30

The baseline Git tree contains 413 tracked blobs. The 266-row security inventory is the candidate subset of executable, source, build, test, CI, linker, patch and imported inputs; the presence of a 266-row inventory does not mean all 413 repository blobs have been line-reviewed. Third-party FatFs source, the wider research/documentation corpus and the remaining candidate rows are not all independently line-reviewed.

Seven additional inventory files received complete manual review in this pass (1,484 lines total):
- `bootstrap/child/freestanding/string.c` — complete; HIOS-AUDIT-FREESTANDING-MEMMOVE-001.
- `services/graphics/src/hios_gfx_menu_controller.c` — complete; HIOS-AUDIT-GFX-001.
- `services/graphics/src/hios_gfx_menu_popover.c` — complete.
- `services/graphics/include/hios_gfx_menu_controller.h` — complete.
- `services/graphics/include/hios_gfx_menu_popover.h` — complete.
- `tests/c/hios_gfx_menu_controller_test.c` — complete.
- `tests/c/hios_gfx_menu_popover_test.c` — complete.

Coverage integrity was repaired in this branch: the earlier CSV contained 289 data rows for 266 unique paths, with 23 duplicate storage paths and stale NOT REVIEWED statuses. It now contains 266 unique data rows and is synchronized to the inventory: 198 NOT REVIEWED, 60 INITIAL REVIEW, 8 REVIEWED WITH FINDINGS. The inventory and coverage files were parsed after generation to confirm exact path-set equality, no duplicate paths, and identical status counts.

Project-level implementation boundaries and gaps confirmed against the baseline documentation/source:
- HPM/source-first compile-on-install, authenticated build sandbox, transactional package install/recovery and the package CLI/format are requirements/direction, not implemented.
- Long-term Windows, macOS/Darwin, POSIX/Linux and other OS compatibility is an accepted product requirement in ADR-0006, but compatibility ABI/runtime components and qualification are not implemented yet.
- The app-facing VFS service remains a finite Bootstrap-hosted integration path; a permanent per-application endpoint/join service and complete process lifecycle are not delivered.
- Display TCB authority remains control-plane-only with no GOP/framebuffer capability; Bootstrap remains the scanout writer.
- Block Service remains a bounded RAM fixture/prototype, not a physical storage device driver or hardware qualification.
- DMA/IOMMU/MSI-X interrupt-remapping isolation, physical Target 001, Secure Boot, TPM and firmware qualification remain separate uncompleted gates.
- Child stack protector and runtime unwind tables remain disabled by explicit freestanding policy exceptions; a trusted canary seed and runtime unwinder decision remain open.
- `bootstrap/src/main.c` remains a roughly 9,510-line authority-heavy root-task translation unit.
- X64 C-refinement evidence does not prove the linked kernel binary, HIOS services, device drivers or the complete hardware system.
- The graphics/UI APIs are state models and event/ID routers; they do not themselves execute app commands or grant device authority.

These are implementation/qualification boundaries, not all security vulnerabilities. No local test, build, fuzz, sanitizer or formal proof was run in this continuation. Existing exact-baseline Actions evidence remains historical CI evidence. No physical hardware or firmware was tested or changed.
