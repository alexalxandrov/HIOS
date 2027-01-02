# FS-10 baseline source review — HID-over-I2C parser full-file read

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/input/src/hios_input_i2c_hid.c`  
**Git blob SHA:** `5f59e14c100a8fba055ddd1b2128afa8080af257`  
**File size:** 22,317 bytes / 570 lines  
**Coverage:** lines `1-570` (complete file-level manual read).

This completes the PASS-1 manual read of the bounded HID-over-I2C descriptor, report-descriptor and packet parser. It does not constitute final security sign-off, independent assurance, certification or formal verification.

## Trust boundary and parser surface

The parser receives a fixed HID-over-I2C device descriptor, an untrusted HID report descriptor, and length-prefixed input packets. It emits bounded report-layout metadata and packet views that point into the caller-owned packet buffer. The code is allocation-free and uses fixed limits: a 30-byte device descriptor, 4 KiB maximum report-descriptor and report sizes, 8 global-stack levels, 16 collection levels, 128 input fields and 16 explicit usages per field.

## Review observations

- Device descriptor parsing requires exactly 30 bytes and the supported BCD version, bounds report-descriptor length and input/output lengths, and rejects zero critical register addresses. Output is copied from a local temporary only after all fixed-field validation succeeds.
- Report-descriptor parsing is bounded by caller length, the device-declared length and the 4 KiB limit. Item-size decoding is capped at four bytes, long items are length-checked before skipping, reserved item types are rejected, and unsupported Delimiter local items fail closed.
- Global Push/Pop and Collection/End Collection use fixed-depth stacks. Underflow, overflow, unclosed collections/global state, malformed usage ranges, duplicate usage endpoints, mixed report-ID/no-ID input reports and invalid Report IDs are rejected.
- Report Size and Report Count are validated before multiplying. Input bit accumulation uses 64-bit arithmetic and is capped at the maximum 4 KiB report size. Field count and explicit-usage count are separately bounded.
- Input fields record a bounded bit offset, report size/count, logical limits, report ID and enclosing collection metadata. Contact collection identity is derived from a bounded ancestor walk; the walk does not exceed the 16-level collection stack.
- Field usage lookup relies on parser-produced `has_usage_range` invariants for ordered 16-bit endpoints. The public structure is mutable, so consumers must not treat arbitrary caller-constructed field objects as validated parser output.
- Bit extraction uses 64-bit intermediates for offset and end calculations, validates the field/report ID and report length, extracts at most 32 bits, and sign-extends according to the validated logical minimum.
- Input packet parsing checks the two-byte length prefix before reading a report ID, recognizes reset-complete and spurious-interrupt sentinels, requires the packet length to fit the available buffer and device maximum, then requires the payload length to match the selected Report ID layout exactly.
- Returned `report_data` points into the caller's packet buffer. The API documents the lifetime dependency; the caller must retain the packet storage for the lifetime of the view.

## Findings and follow-up

- No new standalone security finding is opened from this full-file read at PASS-1 manual-triage depth.
- `hios_i2c_hid_parse_input_packet()` zeroes `view_out` before it validates the packet. The API should make the ordinary C input/output non-aliasing precondition explicit or reject overlap, because a caller that aliases `view_out` into packet/descriptor/layout storage can mutate that input before parsing. The review did not establish an untrusted app-controlled pointer path to this parser, so this is retained as an API-contract follow-up rather than a standalone finding.
- The parser validates structure and report lengths only; it does not translate HID usages into privileged actions or grant hardware authority. That policy and the transport/interrupt driver remain separate trust boundaries requiring their own review.

## Validation limits

- Manual review: complete for all 570 lines of the exact immutable baseline blob above.
- This note claims no new build, sanitizer, fuzz, QEMU, OVMF or physical-device execution. Existing parser tests and their negative fixtures are separate validation evidence and do not replace this source review.
- Inventory status `CARRIED FORWARD - COMPLETE` means full-file manual read at PASS-1 depth, not `AUDIT COMPLETE`.
- FS-10 remains OPEN. This is owner-directed AI-assisted self-review, not independent third-party assurance.
