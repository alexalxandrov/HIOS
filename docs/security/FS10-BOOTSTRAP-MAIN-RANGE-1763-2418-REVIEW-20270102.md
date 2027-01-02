# FS-10 partial review — Bootstrap main.c, lines 1763–2418

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Baseline tree:** `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`  
**Path:** `bootstrap/src/main.c`  
**Git blob SHA:** `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`  
**File size:** 436,648 bytes / 9,510 lines  
**Coverage added:** lines 1763–2418 inclusive (656 lines)

This is an exact-range manual source review against the immutable FS-10 baseline. It extends an already-partial review of this file; it does not complete the file and is not final security sign-off, independent assurance, certification or formal verification.

## Trust boundaries and reviewed components

The range covers:
- root-task helpers for inspecting capability tags and issuing bounded x86 I/O-port caps for the i8042 controller;
- initialization and timestamp conversion for the input path;
- BootInfo Untyped descriptor selection, exclusion inventories and physical-range disjointness helpers;
- selection of empty root CSpace slots;
- the minimal child task entry and its exact CSpace capability-layout checks;
- service CSpace slot layout constants, compile-time assertions and service-context/resource identity types.

Relevant caller sites were inspected as targeted context to validate arguments and invariants. Those out-of-range caller lines are not included in the 656-line coverage count.

## Review observations

### i8042 authority and input clock

- The port-I/O wrappers accept only the two fixed i8042 ports and select the corresponding root-held capability. Read rejects a null context/output pointer; write rejects a null context and unsupported port. The driver does not receive unrestricted I/O-port authority through these helpers.
- Setup refuses to issue the port caps when BootInfo or the TSC frequency is unavailable. If the second cap issue or driver initialization fails, any cap already issued by this setup path is deleted before returning.
- The clock conversion checks subtraction ordering, large whole-second multiplication and the final addition. The multiplication of the sub-MHz remainder by 1,000 is bounded by the parsed 32-bit frequency value.
- At the immutable baseline, `hios_input_now_ns()` is called from the input polling path only. That polling function returns immediately unless successful setup has set `hios_input_i8042_ready`; successful setup requires a nonzero frequency. Thus the unchecked division by frequency is protected by the current caller invariant in this baseline. This must be re-evaluated if new callers bypass the ready gate.
- The timestamp is deliberately nondecreasing rather than strictly increasing. A caller must not interpret equal timestamps as proof that time advanced.

### Untyped selection and physical-range checks

- RAM selectors reject device Untyped objects, enforce a minimum size, exclude caller-specified capabilities and avoid the framebuffer page-table source.
- `select_ram_untyped_inventory()` uses a fixed bounded exclusion list at its inspected call sites. The helper itself trusts that `excluded_caps` is non-null whenever `excluded_count` is nonzero; current internal callers supply a valid array and bounded count. That remains a precondition, not a generally validated public API.
- `untyped_ranges_disjoint()` rejects null descriptors, unrepresentable size shifts and address-end overflow before comparing half-open physical ranges.
- `find_two_empty_parent_slots()` searches the remaining BootInfo empty-slot region after the endpoint slot. Its callers provide distinct output locals; each selected destination is checked again as NULL before the subsequent retype operation.
- The descriptor and BootInfo tables are treated as kernel-provided trusted metadata. No user-controlled descriptor input is accepted in this path.

### Child CSpace and service layout

- The initial child task checks the expected exact cap tags in its small CSpace and verifies that every slot outside the two intended endpoints is empty before sending its readiness message.
- Service slot ranges are encoded with compile-time assertions to prevent overlap between server, client, notification, VFS, FS and owner-copy regions. Several assertions are intentionally redundant; they do not weaken the checks.
- The service-role-to-resource-ID helper returns zero for an unknown role. Callers must continue to reject that sentinel rather than treat it as a valid resource identity.

## Findings

No new standalone finding is opened from this exact range at PASS-1 depth.

The bounded exclusion-array and internal-caller assumptions are recorded above for follow-up during the whole Bootstrap review. They are not independently exploitable from an untrusted caller in this code path as currently wired, but must be revisited if the helpers become externally callable or their callers change.

## Validation limits

- Manual review: complete for lines 1763–2418 of the exact baseline blob listed above.
- The caller-site inspections were contextual and are not counted as additional file-line coverage.
- No new build, static-analysis, sanitizer, fuzz, QEMU, OVMF or physical Target 001 run was executed by this review checkpoint.
- `bootstrap/src/main.c` remains PARTIAL. This note does not mark it `AUDIT COMPLETE`.
- FS-10 remains OPEN. This is an AI-assisted self-review, not an independent third-party audit; no file has final security sign-off and no owner risk disposition is implied.
