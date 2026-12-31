# FS-10 remediation and completion plan — current self-review checkpoint

**Merged remediation (independent review still pending):** `HIOS-AUDIT-PATCH-ROOT-001` (Low) was fixed by PR #135, merged as `7ffb23e9353e85c948f7fedd2711d2634071d62e`; exact PR-head Python/QEMU/OVMF checks passed. Do not mark FIX VERIFIED until another reviewer checks the exact merged blob.

**New open finding:** `HIOS-AUDIT-RESOURCE-QUERY-ALIAS-001` (Low): `hios_resource_query()` did not reject output pointer overlap with each other or the ledger; remediation PR #140 head `b0e49ecfa0585727271832a6bbb1b5c1eb960c46` passes resource-accounting host and Python; QEMU/OVMF are still running.

**Current baseline:** `5fdbb65d1fe7c21217b404014b384c05664d707c`  
**Gate:** OPEN. No independent auditor is available; fixes by the same reviewer cannot be self-certified as FIX VERIFIED.

## Immediate remaining work

1. Continue line-by-line review of the 176 NOT REVIEWED candidate files at this exact baseline. Complete all partial ranges; review exact current blob SHAs, not old paths alone.
2. Resolve the still-open Medium findings, including the blocking client VFS call in `bootstrap/child/payload.c` (readiness and teardown polls are bounded, but the synchronous call is not): app/VFS/FS/Block synchronous IPC liveness and cancellation/quiescence; kernel ELF PT_LOAD/early-map W^X semantics; authenticated seL4/l4v source release trust; actual seL4 rollback/syscall failure paths.
3. Re-review the merged storage API aliasing change in PR #138 on exact main blob `e4fa74e7e91f9dc1839cfbdec83ac6e985b370bb`; its exact PR-head Storage Host Core, Python, QEMU and OVMF all passed. A second reviewer is still required before FIX VERIFIED.
4. Review every workflow and build/import input, including the current QEMU workflow delta; pin and authenticate inputs, close manifest trust boundaries, and check artifact lineage.
5. Keep implementation/qualification gaps separate from vulnerabilities: HPM/package transactions, permanent app-facing VFS process lifecycle, full installed filesystem image, DMA/IOMMU/MSI-X interrupt-remapping, signed updates/Secure Boot/TPM, and physical Target 001 remain open/unqualified.
6. Obtain a different reviewer for exact-commit verification. If no independent reviewer remains available, record that release gate as unmet and do not claim FS-10 completion.

## Current baseline accounting

- Candidate files: 267; complete-file self-reviews: 83 / 23307 lines.
- Partial-file self-reviews: 8 / 9683 lines.
- Not reviewed: 176.
- FIX VERIFIED: 0. AUDIT COMPLETE: 0.
- All recorded review evidence is AI self-review, including carried-forward exact-blob reviews. No independent approval is implied.

---

# FS-10 remediation and completion plan

**Baseline:** 39baddd5285347d0528154bbf57c82c2f459ec24  
**Status:** prioritized work plan. No source implementation fix was applied by this audit reviewer.

## P0 — Change control and trust roots

1. Protect main. Require pull requests, required CI checks and independent review; restrict bypass permissions. Verify direct pushes fail.
2. Authenticate seL4/l4v release tag signatures against a separately trusted maintainer key. Preserve trust root and verification evidence.
3. Keep audit baseline fixed. Every later code change must be recorded as a new exact-commit delta, not silently folded into this review.

Exit evidence: branch rules/ruleset evidence, direct-push denial, required checks, key fingerprint/trusted signature output and exact source lock.

## P1 — Confirmed Medium availability and W^X gaps

1. I2C PIO: implement bounded error cleanup/reset/quiescence; add failure-at-every-stage and successful-next-transfer tests.
2. IPC: design bounded request lifecycle, cancellation/quiescence, late reply drain and resource retirement at app-to-VFS, VFS-to-FS and FS-to-Block; no shared-page reuse before quiescence.
3. Kernel ELF: prove or change PT_LOAD/early mapping W^X behavior; add exact artifact inspection and runtime PTE regression.
4. VSpace/service/TCB rollback: add injection at every actual seL4 syscall boundary and early failure before journal initialization.

Exit evidence: tests for each failed state, no resource/capability leak, subsequent requests progress, effective W^X permissions, and independent review of remediation commit by a different reviewer.

## P2 — Whole-repository source review

1. Manually inspect all remaining 176 candidate files and complete the partial ranges for all seven partially reviewed files.
2. Review every C/H/Python/shell/YAML/CMake/linker/patch/test file and all generated/embedded inputs that can affect the build.
3. Review all 13 GitHub workflows, their permissions, conditions, untrusted inputs, downloads, checksums and artifact handling. Action SHA pinning is a positive control, not a completed supply-chain audit.
4. Review full ext4/JBD2 parser/writer/recovery path, metadata assumptions, writer API alias contracts and all crash cut points. Add malformed-media, writer fuzz and write/flush fault matrices.
5. Review graphics/input/service authority integration, xHCI/USB/I2C, interrupt/device reset, DMA and physical scanout as implemented; maintain separate not-implemented and not-qualified states.
6. Review source manifest closure, signed inputs, toolchain identity and reproducible output. Compile-on-install and package transaction requirements need a real implementation before any installer security claim.

Exit evidence: per-file exact blob/ranges for all inventory entries; no hidden exclusions; test/build logs tied to exact source SHA; signed source provenance; all findings dispositioned.

## P3 — Independent regression and qualification

1. A different reviewer must verify every remediation at its exact commit. The implementer must not self-verify.
2. Reproduce strict build, CTest, ASan/UBSan, fuzz and fault-injection evidence locally or on a controlled exact-source CI run.
3. Keep QEMU/OVMF evidence separate from physical hardware. Target 001, DMA/IOMMU/MSI-X, Secure Boot, firmware, physical input/display/storage and recovery require separate explicit approval and evidence.
4. Obtain owner disposition for all residual Medium/Low findings and explicit acceptance of release target and limitations.

FS-10 may be proposed for owner acceptance only after all 266 files and lines have documented coverage, all applicable evidence gates pass, all findings are dispositioned, exact remediation commits are independently re-reviewed, and owner approval is recorded. This checkpoint does not satisfy that condition.

## Additional findings from 2026-12-30 continuation

- **Freestanding runtime:** replace undefined relational comparisons between unrelated object pointers in `memmove` with a documented target-safe address-range comparison and regression tests for distinct and overlapping objects.
- **Graphics menu controller:** validate full nested popover invariants, including `item_count <= HIOS_GFX_MENU_POPOVER_MAX_ITEMS`, before any item-array indexing in controller-facing APIs.
- **Coverage governance:** keep one coverage row per inventory path; validate duplicate-free set equality and status parity as part of the audit-report generation step. This data correction has been made on the audit branch; merge remains pending.
- **Documentation consistency:** reconcile README/ADR index/STATUS with the exact accepted ADR statuses and merged PR state. Add checks for duplicate ADR identifiers and stale PR-state claims.
