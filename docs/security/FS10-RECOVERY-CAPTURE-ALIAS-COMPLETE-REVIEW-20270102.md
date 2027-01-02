# FS-10 baseline source review — recovery capture API and alias handling

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  

All four files below were read in full:

| Path | Blob SHA | Lines | Bytes |
|---|---|---:|---:|
| `services/vfs/src/hios_vfs_recovery_capture.c` | `cf4b112e5d0d2dbf2d8acd9d1dc98ca1cf0cdbc4` | 178 | 9,634 |
| `services/vfs/include/hios_vfs_recovery_capture.h` | `9473bcef099940c6e923c5bd44f89f0deceeac95` | 26 | 1,175 |
| `services/vfs/include/hios_vfs_recovery_store.h` | `3f33fa35854f29e810856409e22adc2da12d3c30` | 82 | 3,663 |
| `tests/c/hios_vfs_recovery_store_test.c` | `4f15581b60ce99666a5a35ca0aa7a1efc6000859` | 174 | 9,555 |

Total: 460 lines / 24,027 bytes.

## Finding HIOS-AUDIT-RECOVERY-CAPTURE-001 — P3 (provisional) — invalid-argument scrubbing can corrupt aliased recovery state

**Status:** OPEN.  
**Exact immutable-baseline evidence:** `services/vfs/src/hios_vfs_recovery_capture.c`, blob `cf4b112e5d0d2dbf2d8acd9d1dc98ca1cf0cdbc4` (178 lines).

### Evidence

1. The initial bad-argument branch calls `scrub_outputs()` before checking whether candidate/verified/summary outputs overlap the recovery store, binding, reader, reader workspace or Block descriptor.
2. A concrete invalid request can set `candidate_entries` to point at the recovery store and use a zero `binding->volume_id`. The function returns `BAD_ARGUMENT` but first zeroes the first candidate entry, thereby mutating the store.
3. The later overlap-rejection branch also calls `scrub_outputs()` after discovering an overlap. If an output aliases the store, reader or another protected input, the error path writes through the aliased output.
4. The explicit overlap matrix omits the nested `reader->workspace` and Block descriptor from several pairwise checks. The public header says all buffers must be disjoint, but the implementation does not enforce all of those pairs before scanning.
5. The baseline recovery-store test exercises store sealing, provenance, corruption and retirement but does not call `hios_vfs_recovery_capture_from_reader()` or test invalid-argument alias rejection.

### Impact and limits

A malformed internal caller request can mutate or corrupt recovery state while the API reports `BAD_ARGUMENT`; a store/reader-workspace alias can also let scan scratch overwrite store state. The API is a trusted internal VFS service interface; no app-controlled arbitrary-pointer path or privilege escalation is demonstrated. P3 is provisional and requires owner confirmation of the caller trust boundary.

### Required remediation

- Do not scrub any output on basic argument or overlap rejection, because the output may be the aliased input that caused rejection.
- Validate every pairwise range among store, binding, reader object, reader workspace, Block descriptor, scan workspace, candidate entries, verified entries and summary output before any read, write or scrub.
- Only scrub outputs after all ranges have been proven disjoint.
- Add regression tests for candidate/store alias on an invalid binding and store/reader-workspace alias; verify rejection leaves the store and all outputs unchanged.

### Remediation status

PR #187 implements no-scrub-on-BAD_ARGUMENT behavior, complete pairwise overlap checks and regression tests. Exact-head CI is pending; the finding remains OPEN pending validation and owner disposition.

## Related API/test observations

- The capture header explicitly says all buffers are caller-owned and disjoint and the reader/provider/image must remain stable for the call.
- The store header defines a one-generation VFS-private frame, lifecycle EMPTY -> SEALED -> RETIRED, and correctly warns CRC32C is not a forgery-resistant signature.
- The baseline store test does not exercise capture or replay; replay integration/fault-injection remains a separate qualification gap documented in `FS10-RECOVERY-REPLAY-AND-OFFLINE-TOOL-COMPLETE-REVIEW-20270102.md`.

