# FS-10 finding addendum — GPT partition-selection TOCTOU

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/storage/src/hios_gpt.c`  
**Git blob SHA:** `1f88f8e85bcc209a44c876a7fe47e0eb8ab243aa`  
**Affected function:** `hios_gpt_get_partition()`.

## Finding HIOS-AUDIT-GPT-002 — P2 (provisional) — partition selection rereads mutable GPT entries after validation

**Status:** OPEN. This is distinct from `HIOS-AUDIT-GPT-001` (primary/backup array CRC32 collision).

### Evidence

1. `hios_gpt_get_partition()` calls `hios_gpt_validate()`, which validates the primary header/array and the backup header/array.
2. After validation returns, the baseline function computes the primary array size and calls `read_blocks()` again on `info.primary_entries_lba` into workspace.
3. The second read is not followed by CRC verification, entry validation or a comparison against the validated array. It is the second-read data that is used to populate the returned partition object.
4. The block device is a caller-supplied read callback over external storage; the API does not establish that media contents are immutable between reads. A removable/faulting device or concurrent writer can therefore change the primary array after validation but before the second read.

### Reproduction

A deterministic callback test changes the on-disk primary entry after `hios_gpt_validate()` has consumed the final backup-array sector, but before the old `hios_gpt_get_partition()` second primary-array read. The original validated partition is LBA 100-199; the changed primary array reports 300-399. The baseline function returns the changed, unvalidated extent.

### Impact and assumptions

This is a time-of-check/time-of-use integrity defect at the untrusted storage boundary. A changing disk can cause HIOS to select a partition extent that was not covered by the successful GPT validation. The storage bridge performs device bounds checks but relies on the GPT result for usable-range integrity. No code execution or privilege escalation is demonstrated. P2 is provisional; owner confirmation of supported media mutation/concurrency assumptions is required.

### Required remediation

- Preserve the validated primary entry array in caller workspace after validating the backup array.
- Make `hios_gpt_get_partition()` consume that exact validated snapshot without rereading media.
- Document the workspace postcondition in the public header.
- Add a deterministic test that mutates the primary on-disk array during the final backup-array read and confirms partition selection still returns the validated snapshot.

### Remediation status

PR #186 now implements the snapshot-based selection and mutation regression test. Exact-head Storage Host Core passed before this latest change; CI must rerun on the updated PR head. The finding remains OPEN pending exact-head validation and owner disposition.
