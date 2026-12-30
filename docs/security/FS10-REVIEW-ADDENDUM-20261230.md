# FS-10 continuation addendum — 2026-12-30

**Baseline:** `39baddd5285347d0528154bbf57c82c2f459ec24`  
**Branch:** `audit/fs10-full-20261230`  
**PR:** https://github.com/alexalxandrov/HIOS/pull/132  
**State:** documentation/audit update only; source implementation unchanged; FS-10 NOT COMPLETE.

## Coverage

Baseline repository tree: 413 tracked blobs. Security inventory: 266 candidate executable/source/build/test/CI/import paths.

- Whole-file review: 61 files / 15,740 lines.
- Partial review: 7 files / 7,762 inspected lines.
- Not reviewed: 198 candidate files.
- Fix verified / audit complete: 0.
- Total inspected whole + partial source lines: 23,502. This is not total repository LOC.

The seven additional complete files in this continuation are:
- `bootstrap/child/freestanding/string.c` — 49 lines.
- `services/graphics/src/hios_gfx_menu_controller.c` — 311 lines.
- `services/graphics/src/hios_gfx_menu_popover.c` — 593 lines.
- `services/graphics/include/hios_gfx_menu_controller.h` — 80 lines.
- `services/graphics/include/hios_gfx_menu_popover.h` — 130 lines.
- `tests/c/hios_gfx_menu_controller_test.c` — 149 lines.
- `tests/c/hios_gfx_menu_popover_test.c` — 172 lines.

## New findings

### HIOS-AUDIT-FREESTANDING-MEMMOVE-001 — Low — OPEN

`bootstrap/child/freestanding/string.c:12-20`. The overlap branch compares `out < in` and `out >= in + length`. When valid source and destination ranges belong to distinct objects, relational comparison of unrelated object pointers is undefined by the C abstract machine. This can make the freestanding runtime's overlap decision compiler/target-dependent. No exploit or app-controlled call path was established. Replace with explicit target-safe address-range handling and test overlapping, adjacent and unrelated ranges.

### HIOS-AUDIT-GFX-001 — Low — OPEN

`services/graphics/src/hios_gfx_menu_controller.c:16-43, 280-312`. `controller_validate()` does not validate nested `popover->item_count`. `hios_gfx_menu_controller_accept_hit()` then compares a caller-provided item index against that unbounded value and indexes the fixed 16-element `items` array. With a corrupted caller-visible popover model whose count exceeds 16, a fabricated hit can cause an out-of-bounds read. Normal constructors/hit-test APIs validate the model; no remote route was demonstrated. Validate the full nested popover before indexing and add a corrupted-state regression.

### HIOS-AUDIT-COVERAGE-002 — Low — RESOLVED IN THIS AUDIT BRANCH; MERGE PENDING

The prior `FS10-AUDIT-COVERAGE.csv` had 289 data rows for 266 unique candidate paths. Twenty-three storage paths were duplicated, leaving stale `NOT REVIEWED` rows alongside newer reviewed rows. This caused the CSV to report 228 unreviewed rows while the inventory reported 205. The CSV was deduplicated to 266 unique paths and status/blob/byte metadata was synchronized to the inventory. Post-generation validation confirmed identical path sets, no duplicates, and status counts 198 NOT REVIEWED, 60 INITIAL REVIEW, 8 REVIEWED WITH FINDINGS.

## Existing finding clarification

`HIOS-AUDIT-DOC-002` now also records:
- README.md labels ADR-0006 PROPOSED while the ADR and ADR register show ACCEPTED at direction level.
- docs/adr/README.md contains two conflicting ADR-0007 rows pointing to the same file.
- docs/STATUS.md line 48 still says PR #130 is a draft. GitHub confirms PR #130 merged at 2026-12-30T20:22:43Z as `39baddd5285347d0528154bbf57c82c2f459ec24`.

## Project-level gaps / unusual boundaries

These are current implementation or qualification limits, not all vulnerabilities:
- Source-first compile-on-install, HPM CLI/package format, isolated source-build sandbox and transactional install/recovery remain requirements, not implemented.
- Windows/macOS/Darwin/POSIX/Linux and other OS application compatibility is an accepted product requirement; compatibility ABI/runtime components and qualification are not implemented.
- A permanent app-facing isolated VFS endpoint/join service and complete process lifecycle are not delivered; the live receiver remains Bootstrap-hosted.
- Display TCB has no GOP/framebuffer authority; Bootstrap still owns scanout writes.
- Block Service is a bounded RAM fixture/prototype, not a physical storage driver.
- DMA/IOMMU/MSI-X interrupt remapping, Secure Boot, TPM, physical Target 001, physical storage/input/display and firmware qualification remain open.
- Freestanding child stack protector and runtime unwind tables are disabled by explicit policy exception pending canary-seed and unwinder decisions.
- `bootstrap/src/main.c` remains an approximately 9,510-line root-task monolith.
- X64 C-refinement does not prove the linked kernel ELF, all HIOS services or the complete hardware system.

## Test and environment limitations

No local checkout/rebuild, CTest, ASan/UBSan, fuzzing, static analysis, formal proof or physical hardware test was performed in this continuation. Existing GitHub Actions results already recorded in the main FS-10 report are not new runs by this reviewer. No hardware or firmware was modified. This addendum records static source review only.
