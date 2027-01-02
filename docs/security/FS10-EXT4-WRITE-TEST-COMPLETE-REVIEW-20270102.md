# FS-10 baseline source review — ext4/JBD2 writable-path test harness

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `tests/c/hios_ext4_write_test.c`  
**Git blob SHA:** `c787f87c82999e2883d33efe58060c34c3f2899b`  
**File size:** 98,612 bytes / 2,076 lines  
**Coverage:** lines `1-2076` (complete file-level manual read).

This completes the manual baseline read of the entire writable ext4/JBD2 host-test harness. It records test coverage and limitations; it is not a source-code security sign-off for the writer implementation, independent assurance, certification or formal verification.

## Test model and trust boundary

The harness uses an in-memory 512-byte-sector device, a bounded 1 KiB ext4 partition, an in-memory writable filesystem-block callback and a separate durable-image snapshot. A successful test FLUSH copies the full working image into the durable snapshot. Fault injection can fail a selected write, partially modify a selected block before reporting write failure, or fail a selected flush. `simulate_power_loss()` discards all unflushed writes by restoring the last durable snapshot.

This is a deterministic fault model for software ordering and recovery protocol tests. It is not a physical-disk model: it does not model controller caches, drive firmware, volatile device cache behavior, DMA, torn-sector granularity below the simulated partial-block write, power-cut timing, bus reorder or actual hardware FLUSH/FUA guarantees.

## Reviewed coverage

- Multi-block file create/read/unlink checks data integrity, 512-byte block accounting, six journaled metadata blocks, mount-after-write persistence, inode/block reclamation and a fresh group audit.
- Multi-group fixture construction marks group zero full, reconciles counters/bitmaps, and verifies allocation in group one, multi-block COW overwrite, append, truncate-to-size, truncate-to-zero, append-after-empty, unlink and final free-count restoration.
- Directory tests cover create/remove, nested directories, `.`/`..`, link counts, empty-directory rules, same-parent rename, collision rejection, inode identity preservation and post-rename file data integrity. Invalid component names are rejected before any block write.
- Writer preflight tests verify selected overlap cases are rejected before mutating result/output storage or issuing disk writes: result overlapping writer workspace and input data overlapping the candidate journal-plan array. This is not exhaustive coverage of every possible pointer/range overlap permutation; the implementation and independent buffer-alias review remain necessary.
- The basic transaction test verifies ordered data write, metadata manifest journaling and checkpoint counts, monotonically expected transaction sequence, durable flush count, post-remount lookup/readback, duplicate-create no-write behavior, unlink metadata accounting, unmount invalidation and inode/data block reuse.
- Committed-transaction recovery test injects a partial home-metadata write after the commit and start-block publication, restores the last durable image, captures a fresh recovery snapshot, replays it, remounts and verifies the new file contents and recovery-store retirement.
- COW boundary tests inject failures on both sides of the transaction publication boundary. After durable-image restoration and recovery, exactly the old complete file or the new complete file is accepted; extent identity is checked to reject accidental in-place reuse.
- The seven-barrier matrix injects a failed FLUSH at each transaction durability barrier and checks the expected recovery snapshot state, final namespace visibility and allocation counters. The nineteen-write matrix injects failure at every write boundary and verifies old-or-new recovery state after a fresh recovery generation.
- Dynamic COW fault matrices first measure the operation's write and flush counts, then inject failure at each measured write and FLUSH boundary. They verify full old-or-new file content and block identity, rather than accepting partially updated bytes.
- The VFS RPC integration test covers create/open/write/append/read/close/truncate/rename/stat/unlink, nested mkdir/readdir and directory operations through the ext4 backend and checks recovery/cleanup behavior.

## Findings

No new standalone finding is opened from the test harness at PASS-1 manual-triage depth. Its selected pointer-alias tests do not replace pairwise buffer-range validation in the writer implementation. The exact baseline write implementation, VFS adapter, recovery-store/replay implementation and their caller contracts require separate review.

## Validation limits

- Manual read: complete for lines `1-2076` of the exact immutable baseline blob listed above.
- The tests use deterministic callback injection and a durable-image memory copy. They do not establish physical device durability or real hardware crash consistency.
- The harness's assertion success is evidence only for the executed code/configuration. No new test execution was performed by this manual-read checkpoint itself; exact-head Storage Host Core evidence is tracked separately under the remediation PR record.
- Inventory status `CARRIED FORWARD - COMPLETE` means a full-file PASS-1 manual read only. It is not `AUDIT COMPLETE`, final security sign-off or a closure of the whole ext4/JBD2 writer risk.
- FS-10 remains OPEN. This is owner-directed AI-assisted self-review, not independent third-party assurance.
