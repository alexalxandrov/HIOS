# FS-10 baseline source review — GPT validator

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/storage/src/hios_gpt.c`  
**Git blob SHA:** `1f88f8e85bcc209a44c876a7fe47e0eb8ab243aa`  
**File size:** 14,545 bytes / 321 lines  
**Coverage:** lines `1-321` (complete file-level manual read).

Related test context inspected: `tests/c/hios_storage_test.c`, blob `9f921198ecd109aacbfe2ae29d9736727b41c407` (134 lines), and the storage CMake test registration.

This is PASS-1 manual review of the HIOS GPT validator and its direct regression test, not a review of every firmware/bootloader GPT consumer. It is not a security sign-off, independent audit, certification or formal verification.

## Scope and trust boundary

The validator reads the protective MBR, primary GPT header and entry array, then the backup header and backup entry array. It validates header/array CRCs, usable ranges, partition GUIDs and partition overlap, and publishes partition geometry to storage consumers. Disk contents are untrusted.

## Finding HIOS-AUDIT-GPT-001 — P2 (provisional) — primary and backup GPT entry arrays are not compared byte-for-byte

**Status:** OPEN.  
**Exact immutable-baseline evidence:** `services/storage/src/hios_gpt.c`, blob `1f88f8e85bcc209a44c876a7fe47e0eb8ab243aa` (14,545 bytes / 321 lines).  
**Related test fixture:** `tests/c/hios_storage_test.c`, blob `9f921198ecd109aacbfe2ae29d9736727b41c407` (134 lines).

### Evidence

1. `headers_match()` compares disk GUID, usable range, entry count/size and the `entries_crc` field. It does not compare actual entry-array contents.
2. `hios_gpt_validate()` reads the primary array into workspace, checks its CRC and validates its entries. It then reads the backup array into the same workspace, checks its CRC against the same header field, and validates the backup entries independently.
3. Two different byte arrays can have the same CRC32. The validator therefore accepts distinct primary and backup arrays if both are independently valid and share the CRC32 value recorded in both headers.
4. `hios_gpt_get_partition()` subsequently rereads and uses only the primary array. A different GPT consumer recovering from the backup header/array can therefore observe a different partition map.
5. The baseline test covers ordinary CRC failure, header mismatch, overlapping partitions and malformed entries, but does not construct two distinct arrays with a deliberate CRC32 collision.

### Reproduction

A deterministic test mutation changes a byte in the first partition entry's name and adjusts four other bytes within that same active entry to preserve the original CRC32. The resulting backup array remains a valid single-entry GPT array, differs byte-for-byte from the primary array, and has the same CRC32. The pre-fix validator's checks therefore accept the inconsistent arrays.

### Impact and assumptions

This is partition-map integrity inconsistency at the untrusted disk-image boundary. It can make HIOS and another GPT consumer disagree about the disk layout, especially during recovery or maintenance using the backup GPT. The primary HIOS lookup path continues to use the primary array. No code execution or privilege escalation is demonstrated. P2 is provisional; the owner should confirm how backup-GPT consumers are expected to behave in the HIOS boot/recovery model.

### Required remediation

- Retain the validated primary array in workspace and compare the backup array byte-for-byte while reading it in bounded chunks into the existing sector buffer.
- Independently recompute the backup array CRC during the comparison.
- Reject any content mismatch as `HIOS_GPT_BACKUP_MISMATCH`, even when both CRCs match.
- Add a deterministic collision regression test that proves the arrays differ while their CRC32 values are equal.
- Preserve existing workspace bounds and add no unbounded allocation.

### Validation status

- Full manual read: all 321 lines of the immutable-baseline GPT validator.
- Corroborating 134-line storage/GPT test source inspected.
- PR #186 implements byte-for-byte backup-array comparison and a deterministic collision test. Exact-head strict/ASan/UBSan/CTest/fuzz/QEMU/OVMF checks are pending; do not credit remediation until they pass.
- The finding remains OPEN and is not owner-dispositioned. FS-10 remains OPEN; this is owner-directed AI-assisted self-review, not independent third-party assurance.
