# FS-07 close-out — durability, recovery and consistency tooling

**Date:** 2026-12-30  
**Status:** COMPLETE for the declared bounded HIOS ext4/JBD2 writer profile.  
**Implementation branch:** `feature/fs07-recovery-fuzz-20261230`  
**Validated source SHA:** `b7c65ee1d166e6cc7299e331f861a34d1214f194`  
**Integration PR:** [#121](https://github.com/alexalxandrov/HIOS/pull/121)

## Delivered

### Transaction durability and recovery evidence

- Re-ran the existing deterministic ext4 writer fault matrix on this exact source: **19 write-failure boundaries** and **7 durable FLUSH barriers**. Each test restores the last durable image to simulate power loss and checks the committed/uncommitted recovery result. These matrix tests pre-date FS-07; they are re-validated evidence, not new FS-07 implementation.
- The writer regression suite also exercises copy-on-write recovery boundaries, committed visibility, uncommitted discard, sync and remount.
- Existing JBD2 tests validate v2/v3 checksum handling, descriptor/tag/commit checksums, sequence/UUID binding, malformed geometry, revoked targets, invalid and incomplete tails, and recovery snapshot consistency.
- Recovery-store tests cover CRC/integrity rejection, volume and partition provenance, generation binding, committed-prefix sealing and store retirement.
- The explicit offline `recover` operation re-reads and validates the internal journal, captures a bounded recovery snapshot, re-builds a fresh snapshot from the source journal, and lets replay verify that the stored summary still matches before writing. Home blocks are flushed before the JBD2 empty checkpoint and ext4 recovery flag are written. An image that does not require recovery is rejected; malformed, ambiguous or incomplete journal state is not silently replayed.

### Offline consistency checker

- `hios-ext4-offline check` operates on the image in read-only mode and never invokes the write/recovery path.
- The check combines the existing ext4 group/bitmap and clean-journal audit with a bounded HIOS namespace audit.
- It checks the root directory's `.`/`..` entries and link count; unique root names; directory-entry/inode type agreement; direct-child directory `.`/`..` references; regular-file link counts; inode block counts; and duplicate physical data-block ownership across reachable namespace objects.
- It rejects unsupported/ambiguous namespace shapes instead of declaring them clean.
- New CTest cases run the offline checker against the directory-created, directory-removed and directory-rename images produced by the writer integration fixture.

### Parser fuzzing

- Added a read-only libFuzzer harness for raw GPT, ext2 and JBD2 inputs.
- For deep FAT32 coverage it reuses the existing valid GPT+FAT32 fixture and applies bounded input-controlled byte mutations to the FAT32 partition.
- For ext4 it reuses both the clean ext4 fixture and the journaled ext4/JBD2 fixture. The latter exercises journal-reader and recovery-snapshot construction; the harness never invokes replay or writes to the backing fixture.
- CI runs **5,000 mutations** with ASan/UBSan, a 128 KiB input cap, a two-second per-input timeout and the checked-in format dictionary. The exact-head run completed all 5,000 iterations with no sanitizer report, crash or parser finding. The fuzzer reported `cov=1349`, `ft=2210`, and a minimized in-run corpus of 49 inputs / 3,607 bytes. No crash reproducer had to be added because this run found no crash; the deterministic fixtures and dictionary remain the reproducible starting corpus.

### Host-side audit coverage

- Recovery replay has explicit non-overlap checks for the recovery store, binding, reader, scan workspace, I/O workspace, candidate and verified plan arrays.
- Replay verifies the store's volume/partition/generation binding and compares a fresh source-journal snapshot before accepting the sealed plan.
- Existing VFS RPC regression tests cover badge/session rights, read-only denial, stale/replayed requests, revocation, quota/busy behavior and write lifecycle.
- Parser and integration tests are run under ASan and UBSan; the fuzzer target is also built and run under both sanitizers.

## Exact-source validation

All evidence below is tied to source SHA `b7c65ee1d166e6cc7299e331f861a34d1214f194`.

- Storage Host Core push run [#52752500037](https://github.com/alexalxandrov/HIOS/actions/runs/52752500037): **PASS**.
- Storage Host Core pull-request run [#52752507202](https://github.com/alexalxandrov/HIOS/actions/runs/52752507202): **PASS**.
- All steps passed: block/GPT; block-service policy and image-fault tests; read-only and read/write Block client adapters; file-backed block image tests; ext2; GPT-to-ext2 integration; VFS path and RPC policy; writable VFS capability tests; storage/parser ASan+UBSan; FAT32 integration and FAT32 ASan+UBSan; CMake/CTest; 5,000-run libFuzzer/ASan/UBSan smoke.
- CMake/CTest includes the three new offline namespace fixtures plus the existing ext4 write and recovery fault matrices.
- Exact libFuzzer terminal marker: `#5000 DONE cov: 1349 ft: 2210 corp: 49/3607b`; `Done 5000 runs`.

## Scope and explicit dispositions

FS-07 is closed **only for the bounded HIOS writer profile** defined by the FS-05 design/ADR:

- root-level regular files within the four-block writer limit and empty direct-child directories; the offline namespace checker has bounded entry/block limits and requires the supported one-block directory shape;
- the checker validates the reachable namespace and the mapped data-block ownership of those objects. It is not a general-purpose e2fsck replacement and does not claim a full forensic scan of every unreachable/orphan inode or every possible ext4 feature;
- unsupported namespace layouts and unsupported ext4/JBD2 features remain fail-closed;
- the 5,000-run fuzzer job is a deterministic smoke budget, not an exhaustive fuzz campaign or a proof that no parser defect exists;
- the transaction tests simulate power loss by restoring a durable host-side image snapshot. They do not qualify real hardware, physical NVMe, controller caches, electrical power loss or device firmware;
- no claim is made of general ext4 compatibility, production readiness, a whole-system security audit or formal verification.

**Exit decision:** FS-07 acceptance criteria are met for the declared bounded profile and exact source SHA above. FS-08 (cache, performance and controlled concurrency) is the next phase.
