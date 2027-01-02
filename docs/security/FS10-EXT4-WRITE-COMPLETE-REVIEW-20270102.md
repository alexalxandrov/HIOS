# FS-10 baseline source review — ext4 writer full-file read and finding

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/storage/src/hios_ext4_write.c`  
**Git blob SHA:** `305e0af4cb322f6c6c2a2fed69330f5b4b64f896`  
**File size:** 114,580 bytes / 2,492 lines  
**Coverage:** lines `1-2492` (complete file-level manual read).

This completes the manual read of the immutable-baseline ext4 writer. It is PASS-1 source triage, not final security sign-off, independent assurance, certification or formal verification.

## Trust boundary and purpose

The writer is a privileged filesystem-service component. It accepts caller-owned volume and journal-reader state, ordered data-block descriptors, metadata-block descriptors, candidate/verified JBD2 plan arrays, a transaction workspace, callbacks and a result structure. The header explicitly requires all mutable and borrowed buffer ranges to be mutually disjoint and says overlapping ranges must be rejected before result/output clearing.

## Finding HIOS-AUDIT-EXT4-002 — P2 — JBD2 transaction does not enforce pairwise buffer disjointness

**Status:** OPEN.  
**Exact immutable-baseline evidence:** `services/storage/src/hios_ext4_write.c`, blob `305e0af4cb322f6c6c2a2fed69330f5b4b64f896` (114,580 bytes / 2,492 lines).  
**Header contract:** `services/storage/include/hios_ext4_write.h`, baseline blob `2989d6805c1a9f548199636190c267da65f1764c`.

### Evidence

1. `hios_ext4_journal_commit_blocks()` clears `result` with `memset()` immediately on entry, before validating required pointers, counts, or memory-range relationships.
2. The subsequent range checks cover transaction workspace versus the descriptor arrays and plan arrays, and some plan/reader ranges. They do not include `result` and do not follow `ordered_blocks[i].block_bytes` or `metadata_blocks[i].block_bytes` to check payload ranges.
3. Thus `result` can alias a caller-owned metadata payload. The first `memset(result, 0, sizeof(*result))` overwrites the first bytes of that metadata block before journal construction. The mutated payload can then be encoded as transaction metadata and checkpointed to the filesystem.
4. A block payload can also alias transaction scratch/workspace or a plan buffer without the original checks rejecting it. The commit path reuses workspace for journal scanning and descriptor/data construction, so a payload alias can be changed before it is consumed.
5. The header's explicit writer memory contract requires `volume`, `reader`, `reader->workspace`, `workspace`, both plan arrays, input/replacement buffers, `result`, and scalar outputs to be pairwise disjoint. The low-level commit implementation did not uphold that contract for result and block payload buffers.
6. The seven in-file call sites route through trusted filesystem mutation wrappers. The review did not establish direct application-controlled pointer injection into this C API; the risk is a privileged internal caller/programming error that the API contract claims to reject.

### Security impact and severity

A faulty or aliased internal caller can cause the transaction code to modify caller-owned metadata/data before commit validation, potentially persisting corrupted filesystem metadata. This is an integrity/durability defect at a privileged storage boundary. No hostile-user pointer primitive, code execution or privilege escalation is demonstrated. P2 is provisional and should be confirmed by the project owner against the service trust model.

### Required remediation

- Build one bounded range set for volume, reader, reader workspace, transaction workspace, ordered/metadata descriptor arrays, candidate/verified plan arrays, result, and every ordered/metadata payload.
- Reject every pairwise overlap before clearing `result` or mutating any caller-owned output.
- Preserve zero-length optional ordered arrays, while validating all nonzero payload ranges and all count/capacity multiplications under the existing hard caps.
- Add direct low-level tests for result↔metadata-payload and metadata-payload↔workspace aliasing. On rejection, assert byte-for-byte unchanged memory and zero writes/flushes.

### Incremental remediation

PR [#183](https://github.com/alexalxandrov/HIOS/pull/183) adds a bounded pairwise-range helper and direct regression tests for both result/payload and payload/workspace aliases. It remains Draft pending exact-head strict, ASan/UBSan, CTest, fuzz and integration results. No remediation is credited as accepted until the exact PR head passes and is reviewed.

## Other review observations

- `hios_ext4_writer_buffers_disjoint()` already centralizes range checking for higher-level create/remove/rename/append/truncate entry points; the low-level journal commit path had duplicated, incomplete checks instead of reusing a complete bounded contract.
- The source stages ordered data, sets RECOVER before home metadata changes, writes/flushed journal descriptor/data/commit, publishes `s_start`, rescans and verifies the transaction, checkpoints home blocks, marks the journal empty and clears RECOVER. Failures after RECOVER require recovery before reuse of the in-memory volume.
- The high-level wrappers update in-memory free block/inode counters only after commit success; the exact transaction ordering and recovery boundaries remain a separate assurance concern and were not proven by reading this source file alone.
- Rename of an identical old/new name returns success before clearing the supplied result structure. This is a possible stale-output API-consistency issue, not elevated to a security finding in this review.

## Validation limits

- Manual review: complete for lines `1-2492` of the exact immutable baseline blob listed above.
- Existing tests were inspected. Before PR #183, the test suite did not directly call `hios_ext4_journal_commit_blocks()` with aliased result/payload buffers.
- No new build, sanitizer, fuzz, QEMU, OVMF or physical storage validation is claimed by this source review. PR #183 carries the regression tests and must pass on an exact head.
- Inventory status `CARRIED FORWARD - COMPLETE WITH FINDINGS` means full-file manual read at PASS-1 depth with an open finding; it is not `AUDIT COMPLETE`.
- FS-10 remains OPEN. This is owner-directed AI-assisted self-review, not independent third-party assurance.
