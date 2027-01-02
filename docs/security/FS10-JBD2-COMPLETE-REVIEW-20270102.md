# FS-10 baseline source review — JBD2 scanner complete manual read

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/storage/src/hios_jbd2.c`  
**Git blob SHA:** `36a8ccd77ba1ad0a0159a5766d62a9dfe3e98e6d`  
**File size:** 35,374 bytes / 922 lines  
**Coverage:** lines `1-922` (complete file-level manual read).

This completes the manual baseline read of this JBD2 source file, including the previously uncovered ranges `1-66` and `279-316`. It does not mark the file `AUDIT COMPLETE`, constitute security sign-off, independent assurance, certification or formal verification.

## Trust boundary and purpose

The file parses JBD2 superblock metadata and scans a bounded journal log using a caller-supplied block-read callback and fixed workspace/plan buffers. The scanner produces a plan; replay execution is outside this implementation and `replay_supported` remains false. Inputs include untrusted on-disk journal bytes, geometry, feature flags, tags, revoke entries, sequence numbers and callback results.

## Review observations

- Byte-order helpers operate on fixed-width fields. CRC32C update is bitwise and allocation-free. Superblock checksum calculation covers the declared 1024-byte superblock with the checksum field replaced by zero bytes and does not mutate the caller's read buffer.
- The zero-word CRC helper checks that the requested four-byte zero range is contained within the supplied block length before doing pointer arithmetic. Its current callers use fixed checksum offsets in the supported 1–4 KiB block profile; descriptor/revoke/commit parsers validate their enclosing block and fixed tail/field positions before comparing checksums.
- JBD2 ring advancement is used only after the scanner validates the start block against `[first_log_block, max_length_blocks)`; every block read rechecks the current index and scan budget. The caller rejects a scan budget larger than the ring capacity.
- The superblock parser bounds journal geometry, expected block size, total journal bytes, first/start/head block locations, UUID, user count, known feature masks, checksum feature combinations and checksum type before returning a populated result.
- Fast-commit is included in the set of recognized incompatibility bits for superblock parsing, but the actual scan profile requires the exact supported incompatibility set of REVOKE plus one checksum format and rejects any fast-commit blocks. This is conservative rejection rather than accidental acceptance for replay.
- The scan profile also rejects legacy/unknown compatibility and read-only compatibility features, unverified/missing checksums, multiple users, unsupported checksum combinations and invalid fast-commit metadata. The scanner does not claim to replay transactions.
- Descriptor parsing verifies block checksums, restricts tag flags, validates target block numbers and consults the optional caller-provided target validator. Data blocks are read through the same bounded callback and checksum/sequence handling. Revoke entries are range-checked and appended to the bounded plan only after their record checksum and used-byte layout are validated.
- Commit records require a supported checksum and an active transaction containing descriptor or revoke records. Sequence ordering uses a bounded half-range comparison suitable for 32-bit wrap semantics.
- All scans are bounded by explicit `max_scan_blocks`, `HIOS_JBD2_MAX_SCAN_BLOCKS`, ring capacity, caller-provided plan capacity and workspace size. A scan-budget exhaustion with pending transaction is reported as an incomplete tail; it is not treated as a committed transaction.
- `hios_jbd2_mark_empty_after_replay()` requires the selected checksum/revoke profile and a verified checksum before mutating the supplied superblock buffer; it then recomputes and reparses the checksum/metadata before returning. This helper's name/contract assumes a caller has separately completed and validated replay; it does not perform replay itself.

## Findings and limitations

- No new standalone finding is opened from the completed source read at PASS-1 manual-triage depth.
- The code is a bounded scanner/plan producer, not a general JBD2 implementation or replay engine. Unsupported features fail closed; writable recovery remains constrained by the caller's larger ext4 transaction protocol.
- The complete source read does not constitute a whole journal-stack review: callers, ext4 writer/recovery, Block transport, crash ordering, tests and build inputs require their own exact-baseline review.
- No new build, static analysis, sanitizer, fuzz, QEMU, OVMF or physical storage validation was run for this note.
- Inventory status `CARRIED FORWARD - COMPLETE` means full-file manual read at PASS-1 depth only. It is not `AUDIT COMPLETE`; FS-10 remains OPEN and this remains owner-directed AI-assisted self-review, not independent third-party assurance.
