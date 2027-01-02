# FS-10 baseline source review — ext4 formatter

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/storage/src/hios_ext4_format.c`  
**Git blob SHA:** `b30d495970bf9d081d068dad53927201745b530a`  
**File size:** 14,819 bytes / 358 lines  
**Coverage:** lines `1-358` (complete file-level manual read).

Related context inspected: `tests/c/hios_ext4_format_test.c` (343 lines, blob `3ff633189008ba20f6c2ce18a170b8c50ac73302`) and the formatter API contract in `services/storage/include/hios_ext4.h` (460 lines, blob `b6da95a66ae134dc84c6faac72e33589fa915887`, relevant declarations/comments around lines 340-379).

This is PASS-1 source review and test-context inspection. It is not a complete API-family review, security sign-off, independent audit, certification or formal verification.

## Scope and trust boundary

The formatter builds a constrained ext4/JBD2 image through caller-supplied filesystem-block write and durable-flush callbacks. It first scans the entire partition through the read-only Block device interface to require a blank target, then emits group metadata, bitmaps, inode tables, journal/root data, backup GDT/superblocks, and finally the primary superblock with two flush barriers. The callbacks and their context are trusted internal interfaces; the caller chooses all pointer arguments.

## Finding HIOS-AUDIT-EXT4-FORMAT-001 — P3 (provisional) — formatter does not reject overlapping pointer arguments

**Status:** OPEN.  
**Exact immutable-baseline evidence:** `services/storage/src/hios_ext4_format.c`, blob `b30d495970bf9d081d068dad53927201745b530a` (14,819 bytes / 358 lines).  
**Related API contract:** `services/storage/include/hios_ext4.h`, blob `b6da95a66ae134dc84c6faac72e33589fa915887`, formatter declarations and contract around lines 340-379. The contract requires adequate workspace and callback semantics but does not define or reject pointer overlap.

### Evidence

1. `hios_ext4_format_blank_profile()` writes `*filesystem_block_count_out = 0` before validating other arguments or checking whether the output range aliases the UUID, device object or workspace.
2. It calls `uuid_is_zero(filesystem_uuid)` before the blank-partition preflight.
3. The preflight loop repeatedly reads target blocks into `base`, where `base` is the caller's `workspace` pointer. There is no overlap check between the 16-byte UUID and the workspace range.
4. After preflight, `make_ext4_superblock()` and `hios_jbd2_initialize_empty_superblock()` consume `filesystem_uuid` again. If the UUID aliases workspace, the preflight can overwrite the previously validated nonzero UUID with bytes from the blank target (normally zeroes), and the formatter can proceed using the now-zero UUID.
5. If `filesystem_block_count_out` aliases `filesystem_uuid`, the initial output clear can modify the UUID before `uuid_is_zero()` checks it. If the output pointer aliases the device object, the initial clear can corrupt device fields before `hios_block_device_validate()`.
6. The current formatter tests cover blank preflight, geometry, write/flush fault injection, one-/multi-group geometry and offline consistency checking, but do not exercise overlapping argument ranges.

### Impact and limits

This is an API robustness and filesystem-identity integrity defect at a trusted internal caller boundary. An accidental or faulty caller can produce an unexpected all-zero filesystem UUID or corrupt an aliased device structure before validation. No app-controlled pointer path, privilege escalation, code execution or remote exploit is demonstrated. P3 is provisional; owner confirmation of the formatter's caller/trust model is required.

### Required remediation

- Define the non-overlap contract for `device`, `filesystem_uuid`, `workspace` and `filesystem_block_count_out` in the public header.
- Perform overflow-safe range-overlap checks before clearing the output or reading/writing through any argument.
- Reject workspace overlap with the device object, UUID and output range; reject output overlap with device and UUID. Alternatively, copy the UUID to a local fixed-size buffer before workspace use, while still protecting the output pointer from aliasing objects it mutates.
- Add tests for `filesystem_uuid == workspace`, output overlapping UUID, output overlapping device, and workspace overlapping device. Verify rejection happens before any Block read, write callback or flush.
- Keep the blank-target preflight and two durable flush barriers unchanged; retest the formatter, offline checker, multi-group geometry and fault-injection paths.

### Validation status

- Full manual read: all 358 lines of the immutable-baseline formatter source.
- Corroborating test source and public formatter contract were inspected as listed above.
- No new regression test, build, sanitizer, fuzz, QEMU, OVMF or physical-device run was performed for this finding.
- The finding remains OPEN and is not owner-dispositioned. FS-10 remains OPEN; this is owner-directed AI-assisted self-review, not independent third-party assurance.
