# FS-10 partial source review — Bootstrap child ELF/VSpace loader

**Review date:** 2026-12-31 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted technical self-review.  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**File:** `bootstrap/src/main.c`  
**Baseline blob SHA:** `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`  
**Reviewed range:** lines 820–1160 inclusive (341 lines).  
**Review status:** PARTIAL; the file is 9,510 lines and is not approved or fully reviewed.

## Scope

The inspected range covers the tail of the parent-side frame-staging helpers and the opening portion of `run_child_elf_in_separate_vspace()`. It includes CSpace slot-range checks and layout, capability retype/copy operations, VSpace page-table construction, ELF segment population, W^X-related frame sealing and mapping, private shared/stack/IPC frame setup, TCB configuration and the initial child resume/IPC path.

## Observations

- The function checks the BootInfo empty-slot interval before deriving a tail allocation range. It lays out the page-table, RX-frame, RO-data, RW-data, shared-page, stack and IPC slots, then checks the resulting slots for null caps (except the explicitly reused parent page-table cap).
- Retype and mapping steps are registered with the child rollback journal through helper routines. The function prepares page tables and maps RX, R/NX and RW/NX segments separately. Executable frames are populated while writable staging mappings are available, sealed, and then mapped into the child.
- The child receives a separate shared frame, stack frame and IPC frame. The IPC buffer is not borrowed from the root task. The TCB is configured with the child CSpace/VSpace and private IPC frame before its registers are written and it is resumed.
- This is a bounded one-off child ELF/VSpace probe path. It does not establish persistent PM process management, dynamic app registration, or a live VFS grant lifecycle.

## Finding disposition

No new confirmed security finding is recorded from this limited slice. The ELF header/program-header validation chain, helper implementations outside the reviewed range, rollback implementation and caller-side failure handling require separate review before any stronger conclusion. In particular, this record does not assert that the entire child-loading path is safe.

## Coverage ledger update

The inventory records this exact range as an additional partial review of `bootstrap/src/main.c`; it does not promote the file to PASS 1 or AUDIT COMPLETE. The 273-file immutable-baseline inventory now records 55 complete-file reviews / 13,804 lines, six partial files / 7,834 inspected lines, and 212 files with no review coverage. These figures describe documented source reading, not security sign-off.

No local compile, sanitizer, QEMU, UEFI/OVMF, formal-proof or physical-target test was performed as part of this partial source read. FS-10 remains OPEN.
