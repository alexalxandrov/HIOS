# FS-10 baseline source review — storage regression test suite

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  

All five files below were read in full at the immutable baseline:

| Path | Blob SHA | Lines | Bytes |
|---|---|---:|---:|
| `tests/c/hios_ext2_test.c` | `a8d889475482475b3f799e7d276d8c99ef5f6972` | 209 | 9,629 |
| `tests/c/hios_ext4_format_test.c` | `3ff633189008ba20f6c2ce18a170b8c50ac73302` | 343 | 13,923 |
| `tests/c/hios_fatfs_test.c` | `39428ba4a3be7678c80c9e0fadb088dc850751c7` | 424 | 16,744 |
| `tests/c/hios_storage_mount_test.c` | `12215a33d4a90e007ee3712c3266faf29f959974` | 151 | 5,910 |
| `tests/c/hios_storage_test.c` | `9f921198ecd109aacbfe2ae29d9736727b41c407` | 134 | 5,812 |

Total: 1,261 lines / 52,018 bytes.

This is PASS-1 review of the five checked-in regression sources, not proof that the implementation is secure. Tests are evidence about covered behavior, not a substitute for source review, fuzzing or hardware qualification.

## Coverage observations

- `hios_ext2_test.c` covers ordinary/sparse/indirect reads, malformed directory records, unsupported features, range errors and caller-buffer overlap. The baseline fixture's group descriptor supplies an inode-table pointer but does not model block/inode bitmap allocation or reject metadata alias targets. Those gaps corroborate `HIOS-AUDIT-EXT2-001`; PR #184 adds allocation and metadata-exclusion cases.
- `hios_ext4_format_test.c` covers blank-target preflight, geometry, multi-group/sparse-super formatting, JBD2 initialization, durable flush barriers, offline checks and write/flush fault injection. It has no pairwise formatter argument-overlap tests. This corroborates `HIOS-AUDIT-EXT4-FORMAT-001`; PR #185 adds six alias-pair tests.
- `hios_storage_mount_test.c` covers GPT-to-ext2 mount and partition bounds. Its baseline ext2 fixture does not set allocation bitmaps, so it is not valid under the hardened ext2 profile. PR #184 updates the fixture with bitmap metadata.
- `hios_storage_test.c` covers normal GPT validity, header/array CRC failures, partition overlap, malformed entries, non-protective MBR and workspace bounds. It does not compare arrays byte-for-byte under a CRC collision and does not test mutation between validation and partition selection. PR #186 adds both cases.
- `hios_fatfs_test.c` covers mount, path handling, read-only file operations, directory iteration, stale handles and VFS namespace integration. No standalone security finding was opened from this test source at PASS-1 depth.

## Finding disposition

No standalone test-code vulnerability was opened. The uncovered scenarios are tracked as implementation findings `HIOS-AUDIT-EXT2-001`, `HIOS-AUDIT-EXT4-FORMAT-001`, `HIOS-AUDIT-GPT-001` and `HIOS-AUDIT-GPT-002`. This note records baseline test coverage gaps and does not credit later PR tests as part of the immutable baseline.

## Validation status

- All five baseline test files were read completely.
- No new build, sanitizer, fuzz, QEMU, OVMF or physical-device run was performed for this review note.
- Inventory status `CARRIED FORWARD - COMPLETE` means full-file PASS-1 reading only; no security sign-off. FS-10 remains OPEN and this is owner-directed AI-assisted self-review, not independent third-party assurance.
