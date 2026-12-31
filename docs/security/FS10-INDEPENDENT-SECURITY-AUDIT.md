# HIOS FS-10 security self-review — current checkpoint

**Status: NOT COMPLETE — FS-10 release/security gate NOT MET.**  
**Review type:** AI-assisted self-review only; not an independent audit.  
**Immutable baseline:** `5fdbb65d1fe7c21217b404014b384c05664d707c`  
**Audit branch:** `audit/fs10-self-review-20261231`  
**Checkpoint date:** 2026-12-31 UTC

## Executive result

The repository is inventoried against the immutable post-PR-#133 baseline tree. Later PR #135 was merged separately; this baseline is not silently advanced. No audit edits were made to `main`; this checkpoint is committed only to the dedicated self-review branch.

| Coverage state | Files | Lines |
|---|---:|---:|
| Complete-file review | 83 | 23,307 |
| Partial-range review | 8 | 9,683 |
| NOT REVIEWED | 176 | — |
| FIX VERIFIED | 0 | 0 |
| AUDIT COMPLETE | 0 | 0 |
| **Candidate inventory** | **267** | **32,990 inspected** |

The inventory contains 267 source/build/test/CI/import candidates (3,747,412 bytes) and is pinned to exact current-baseline blob SHAs. It carries forward earlier review evidence only where the exact file blob is unchanged. The PR #133-changed files were reviewed again; one new memmove test was added to the candidate set. The coverage CSV is duplicate-free and its path set matches the refreshed inventory.

## PR #133 merged changes

PR [#133](https://github.com/alexalxandrov/HIOS/pull/133) is merged to `main` at `5fdbb65d1fe7c21217b404014b384c05664d707c`. Exact PR-head `fc09a6fb7364200d10e4350a9d37300548733d6a` had five successful check runs: Python host tests, Graphics Host Core, Input Host Core, native QEMU root-task test, and disposable UEFI/GRUB2/OVMF boot. The QEMU job included strict C11 freestanding memmove testing and ASan/UBSan. These are functional CI results, not independent security verification.

Three implementation findings now have code changes on main:
- Freestanding `memmove` no longer relies on relational comparisons between unrelated C object pointers; the target-specific uintptr_t contract is documented and regression tested.
- Graphics controller validation checks nested popover item_count before indexed access.
- DesignWare I2C PIO has bounded post-start ABORT/disable/idle recovery and fail-closed state when cleanup cannot be proven.

All three findings remain open in the security register pending verification by a different reviewer. The I2C model test is not proof of electrical bus behavior or physical MMIO correctness.

## Stage-1 desktop renderer review

The complete 1,557-line `bootstrap/src/hios_desktop_boot.c` was reviewed at the current baseline. Bounds and lifecycle paths checked include 16.16 pointer movement, framebuffer dimensions/stride, software workspace and dock-underlay sizes, cursor backup indexing, window drag clipping, partial redraw regions, and the RGBX/BGRX in-place scanout conversion. No separate memory-safety finding was confirmed in this file. This was source review only; no new test run was performed in this checkpoint.

## Resource-accounting output alias review

The complete 76-line `bootstrap/child/hios_resource_accounting.c`, 39-line public header, 454-line test module, 45-line dedicated CI workflow and 118-line root Bootstrap CMake file were reviewed. **HIOS-AUDIT-RESOURCE-QUERY-ALIAS-001 (Low, OPEN)** was found: `hios_resource_query()` writes three output words without rejecting output-output or output-ledger overlap. This permits silent result clobbering or mutation of ledger quota/usage from a query call.

[PR #140](https://github.com/alexalxandrov/HIOS/pull/140) proposes overflow-safe range checks before any writes, a documented API contract and negative tests for aliased outputs and pointers into the ledger. It is open; exact-head strict/sanitizer validation has not yet completed. The baseline test had no alias cases. Do not mark FIX VERIFIED.

## Root bootstrap and framebuffer review expansion

The 9,510-line `bootstrap/src/main.c` was expanded to 6,192 explicitly recorded lines across seven disjoint ranges. The reviewed areas include BootInfo and extra-bootinfo length validation, ELF child image validation/loading and RX staging, rollback dependency wiring, untyped range-disjointness helpers, i8042 I/O-port capability setup, framebuffer mapping/carve arithmetic, and root resource-accounting initialization. No additional confirmed defect was found in these inspected ranges. The file remains partial: ranges 1763–2418, 2796–2814, 3671–3797, 6356–8409 and 9051–9510 are not yet reviewed.

The complete 123-line framebuffer geometry planner, 69-line public header and 140-line test module were reviewed. They check pitch, page rounding, base alignment, framebuffer physical range overflow, mapping ceiling and supported 32-bpp scanout geometry; the host test covers the corresponding rejected cases. No separate defect was confirmed.

## Storage API and filesystem alias review

Reviewed the complete ext2 (628 lines), GPT (304), FatFs (280), block (53) and GPT→ext2 bridge implementations, the public headers, the FatFs internal binding, and the ext2/GPT-to-ext2/FatFs integration tests. The existing **HIOS-AUDIT-STORAGE-ALIAS-001 (Low, OPEN)** is confirmed. In particular, ext2 file reads could pass overlapping scratch/destination ranges to `memcpy`; FatFs `dir_open` clears its output handle before opening and could erase mounted volume state if aliased; and other result/workspace/device descriptor boundaries were not consistently rejected.

[PR #138](https://github.com/alexalxandrov/HIOS/pull/138) was merged to main as `e4fa74e7e91f9dc1839cfbdec83ac6e985b370bb`. Its exact PR-head `b44a618ad7978fdd1fa8a43f1b706c861b8b02d4` passed Storage Host Core (strict tests, ASan/UBSan, parser-fuzz smoke, CTest 29/29), Python, QEMU and OVMF. The implementation is merged, but the finding is not FIX VERIFIED because independent review is unavailable. The opaque extent of a block-device callback's `context` cannot be validated by these API contracts.

## Build-provenance, ELF and UEFI verifier review

The full 361-line `tools/hios_build_manifest.py` was reviewed. It opens direct-child evidence as non-symlink regular files, binds the bootstrap run head SHA to the manifest source SHA, uses an atomic directory-fd output path, and explicitly distinguishes its unsigned checksum from a signature. The 154-line `tools/verify_hios_child_elf.py` was also reviewed; it validates ELF metadata and page-rounded PT_LOAD separation, but explicitly does not prove effective kernel/seL4 PTE permissions. **HIOS-AUDIT-WX-001 (Medium)** remains open for the kernel PT_LOAD and early loader mapping assurance.

The 242-line `tools/verify_uefi_image.py` exposed **HIOS-AUDIT-GPT-ENTRY-GEOMETRY-001 (Low, OPEN)**: primary and backup GPT headers were not required to agree on entry count and entry size. An image with 128 × 128-byte entries versus 64 × 256-byte entries has identical array byte length and could pass the existing array-byte/CRC checks. [PR #137](https://github.com/alexalxandrov/HIOS/pull/137) adds an exact check and a crafted negative test; it remains open/unmerged. The associated 157-line UEFI verifier test module was also reviewed and the missing case recorded.

The complete 1,166-line `.github/workflows/hios-uefi-grub-ovmf.yml` was reviewed. The workflow has read-only repository/action permissions, immutable action SHAs, exact-SHA automatic QEMU-run selection, and a deliberate manual same-branch run-ID override. The provenance manifest keeps source/bootstrap and workflow commit IDs separate; therefore a manually selected older run must be read as testing that selected source, not silently inferred to equal the current checkout. OVMF proves an emulator boot path, not physical hardware or Secure Boot qualification. No separate workflow defect was confirmed.

## Bootstrap child payload review

The complete 1,082-line `bootstrap/child/payload.c` was reviewed at the current baseline. It is an integration/test payload with service-role entry points and test clients; it is not a permanent dynamic application-facing VFS runtime. The VFS client still issues blocking `seL4_CallWithMRs` and lacks a client-side timeout/cancellation path around the call; this is recorded under existing **HIOS-AUDIT-IPC-001 (Medium)**. Readiness and teardown polling loops are bounded, but they do not bound the synchronous kernel call itself. No additional memory-safety finding was recorded in this file.

## Additional issue found during review of remaining build tooling

A full review of `tools/apply_sel4_x64_execute_patch.py` identified **HIOS-AUDIT-PATCH-ROOT-001 (Low, OPEN)**: paths are fixed relative strings, but the script does not reject symlinks or prove that the resolved read/write target remains beneath the supplied seL4 root. A hostile checkout can use a symlink component to redirect writes outside that source directory. This is a hardening issue in the build patch tool, separate from the ELF/W^X findings.

A remediation is proposed in [PR #135](https://github.com/alexalxandrov/HIOS/pull/135): explicit relative-path validation, symlink-component rejection, canonical-root containment, and unit tests. It is **not merged or verified yet**. The exact current-baseline 913-line script is fully reviewed in the coverage ledger.

## Existing FS-09 branch

PR [#134](https://github.com/alexalxandrov/HIOS/pull/134) remains a draft and is not merged. Its bounded two-client asynchronous VFS transport prototype has Python, Storage Host Core, QEMU and OVMF validation on code head `038399c44a95188d22bc814ec2e4ba8cab8991f8`; the seL4 hosted-refinement lint passed but the X64 proof checkpoint was skipped. The OVMF rerun completed successfully. This prototype is not a permanent dynamically joinable VFS service; **FS-09 remains PARTIAL**.

## Open findings and project-level gaps

The prior findings register is carried forward, with two new current-baseline findings (28 records: 14 Medium and 14 Low). Current implementation does not close:
- synchronous service IPC liveness, deadlines, cancellation/quiescence and late reply retirement on app→VFS→FS→Block paths;
- kernel ELF PT_LOAD and early-loader effective W^X permissions;
- authentication of seL4/l4v upstream release tags and trusted source provenance;
- storage public API aliasing between volume/device/workspace/output/handle objects;
- real seL4 syscall-level VSpace/service/TCB rollback fault injection;
- main-branch governance and full workflow/build input review;
- compile-on-install, isolated HPM/package build and transactional installation;
- permanent app-facing VFS/process lifecycle and a complete installed filesystem image;
- DMA/IOMMU/MSI-X interrupt remapping, signed updates, Secure Boot/TPM and physical Target 001 qualification.

No Critical/High issue was recorded in the reviewed slices. This is not a conclusion about the 184 files not reviewed.

## Method and limitations

- Manual current-blob source/header/test review; caller/callee and trust-boundary tracing; bounds, state, alias, lifecycle and failure-path inspection.
- The audit branch preserves the exact main baseline. Current rows in `FS10-AUDIT-COVERAGE.csv` include current blob SHA, byte size, line count, reviewed ranges, reviewer, method and disposition.
- Earlier review records are carried forward only when current blob SHA equals the previously reviewed blob SHA.
- Exact PR #133 CI runs are used as functional evidence; no claim is made that CI substitutes for source audit or independent verification.
- No physical hardware, firmware, EFI variables, disks, Secure Boot keys, or host settings were changed. No physical Target 001, real storage, or real I2C controller qualification was performed.
- No local full rebuild, fresh fuzzing campaign, full formal proof run, or independent audit was performed in this checkpoint.
- No Docker use or host package installation was performed.

## Required gate to finish FS-10

FS-10 can only be proposed for completion after all candidate files and partial ranges are covered at the exact release baseline, every finding has an owner disposition and exact remediation evidence, remediation commits receive independent review, applicable formal/physical qualification gates are met or explicitly excluded from the release target, and the owner accepts the residual-risk statement.

**Final disposition: FS-10 OPEN / NOT COMPLETE. FS-09 PARTIAL.**
