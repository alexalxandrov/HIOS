# FS-10 baseline source review — Bootstrap main.c complete manual read

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Baseline tree:** `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`  
**Path:** `bootstrap/src/main.c`  
**Git blob SHA:** `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`  
**File size:** 436,648 bytes / 9,510 lines  
**Coverage:** lines `1-9510` (complete file-level manual read).

This note consolidates the exact-range review records for `bootstrap/src/main.c` and completes the manual baseline read of the whole file. It does **not** mark the file `AUDIT COMPLETE`, provide final security sign-off, constitute independent assurance, certification or formal verification, or imply that the whole repository audit is complete.

## Exact coverage reconciliation

The previously reviewed ranges were retained in the immutable inventory. The final uncovered ranges were `1-819` and `1161-1380` (1,039 lines). After reading and reconciling those ranges, the complete line interval is `1-9510`, without gaps or overlap omissions.

Existing range notes remain the detailed review records:

- `FS10-BOOTSTRAP-MAIN-RANGE-1763-2418-REVIEW-20270102.md`
- `FS10-BOOTSTRAP-MAIN-RANGES-2796-2814-3671-3797-4599-4600-REVIEW-20270102.md`
- `FS10-BOOTSTRAP-MAIN-RANGES-6356-7600-REVIEW-20270102.md`
- `FS10-BOOTSTRAP-MAIN-RANGES-7601-9510-REVIEW-20270102.md`

Previously inspected intervals already recorded in the CSV include `820-1160`, `1381-1762`, `2419-2795`, `2815-3670`, `3798-4162`, `4163-4598`, `4601-4923`, `4924-5046`, and `5047-6355`.

## Final ranges reviewed in this checkpoint

### Lines 1-819

- Project build-time assumptions are explicit: this is a disposable single-core classic (non-MCS) seL4 prototype, and the build requires debug capability identification. Address constants, role IDs, CSpace/VSpace layout and the compile-time Untyped capacity are fixed and tied to the pinned configuration.
- The ELF instruction-pointer predicate walks only RX `PT_LOAD` segments. It reads the embedded ELF header/program-header table directly, so it relies on the call-order invariant that `validate_embedded_child_elf()` successfully validates the exact embedded blob before the child fault probe. The root `main()` path performs that validation before starting the child CSpace/VSpace experiment; this helper must not be reused on an unvalidated or mutable image.
- Child VSpace construction state keeps distinct frame/table slots, bounded RX page count, per-page pending-unmap bits, rollback tokens and a dependency journal. The RX bitmap is 32-bit while the compile-time maximum is 25 pages, so each page shift remains within the mask width.
- Rollback reserves inverse operations before retype/copy/map operations. Failed operations whose destination remains empty complete the reservation; uncertain or partially completed operations keep their cleanup action pending. Text-page unmap clears each bit only after the corresponding unmap succeeds, allowing retries without repeating completed work.
- Table-map operations reserve unmap actions before mapping. The dependency builder orders TCB suspension before frame unmap, frame/table unmaps before object deletion, and parent page-table teardown according to the PT/PD/PDPT hierarchy. Cleanup is fail-closed when the journal cannot complete.
- Internal helpers without their own null/context checks are called behind higher-level context validation in this prototype. Their safety depends on keeping them private to the Bootstrap call graph; they are not general-purpose APIs.

### Lines 1161-1380

- Child IPC and fault checks validate message labels/lengths, expected shared-page values, VM-fault type, target address and expected RX/guard instruction ranges before classifying the isolation and stack-guard probes as successful.
- The child is suspended after each expected memory fault and the runtime state flag tracks whether suspension is required during rollback.
- The child VSpace rollback is retried a bounded three times. Completion is verified by checking page-table/frame capability slots, whether the parent page-table cap is expected to be reused, the original frame source and journal reset.
- The framebuffer BootInfo extension is packed and size-asserted; page size is compile-time matched to the framebuffer planner. Debug-console and Stage 1 addresses/limits are fixed constants, and the console becomes serial-only after scanout is transferred.

## Consolidated findings and limitations

- No new independent finding was opened from the final two ranges at PASS-1 manual-triage depth.
- Existing finding `HIOS-AUDIT-IPC-001` remains OPEN. Elsewhere in this file, Block transport and stop paths use synchronous `seL4_CallWithMRs()` without a local cancellation/deadline mechanism; higher-level timeouts do not prove an in-flight kernel call or serialized worker has stopped.
- The initial child READY/VM-fault waits use blocking `seL4_Recv()` in a disposable test harness. This is a liveness limitation of the bootstrap prototype and must not be mistaken for a general process-manager timeout contract.
- The ELF helper's direct header/program-header read is safe only under the documented validate-before-use call order; future refactors must preserve that invariant or pass a validated program-header view into the helper.
- No source import, architecture decision, risk acceptance, exception approval or physical-device operation is authorized by this review.

## Validation limits

- Complete manual baseline read: `bootstrap/src/main.c`, lines `1-9510`, exact blob SHA recorded above.
- This is PASS-1 manual source triage. No new build, static-analysis, sanitizer, fuzz, QEMU, OVMF or physical Target 001 execution was performed for this checkpoint.
- The file is now recorded as `CARRIED FORWARD - COMPLETE` in the line-coverage inventory, meaning the source was read in full at this review depth. It is **not** an `AUDIT COMPLETE` security sign-off; deeper design review, findings closure, remediation retest and residual-risk disposition remain required.
- FS-10 remains OPEN. This is owner-directed AI-assisted self-review, not independent third-party assurance.
