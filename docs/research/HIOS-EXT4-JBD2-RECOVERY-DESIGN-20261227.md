# HIOS ext4/JBD2 journal recovery safety design

- **Status:** **BOUNDED FS-05 WRITE-BACKEND PROTOTYPE IMPLEMENTED; OVERALL FS-05 IN PROGRESS.** The HIOS-owned 1KiB ext4/JBD2 prototype has a formatter, clean journal-aware check/mount path, single-group allocator, root-level regular-file create/unlink, durable sync/clean unmount and host-tested recovery replay. Exact limits/evidence: [HIOS bounded writable ext4 profile](HIOS-EXT4-WRITABLE-PROFILE-20261228.md). Runtime VFS still uses a read-only grant and does not retain/replay a committed snapshot; multi-group writable allocation and practical primary-volume mutation remain outstanding. No physical storage is enabled.
- **Date:** 2026-12-27.
- **Local code provenance:** HIOS-owned MIT implementation. No Linux kernel or e2fsprogs source imported.
- **Related:** [ADR-0012](../adr/0012-writable-filesystem-format.md), [ext4 read-only backend](../components/hios-ext4-profile-probe.md), [filesystem roadmap](HIOS-FILESYSTEM-END-TO-END-ROADMAP.md).

## Why journal handling is a hard gate

An ext4 metadata journal is not a single flag or a simple "clean" bit. JBD2 transactions may contain descriptor blocks followed by journaled data blocks, revoke records and a commit record. A transaction without a valid commit, or with checksum failure, must not be replayed as committed. JBD2 fields are stored big-endian; ext4 superblock fields are little-endian. The journal itself may be an internal reserved inode or an external journal device. [Kernel documentation](https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html) describes these on-disk layouts and the transaction commit boundary.

The JBD2 superblock carries block size, journal length, first log block, sequence, current log start, error state, feature masks, UUID, checksum type and fast-commit metadata. `s_start == 0` is not enough to assert that all transactions have been scanned or that prior history is clean. The `s_head` field is only current when the journal is empty; when `s_start != 0`, HIOS deliberately does not validate `s_head`.

A read-only mount path must never silently issue writes to replay a log. The generic hios_ext4_mount() probe continues to reject HAS_JOURNAL/RECOVER. The separate hios_ext4_mount_clean_journal() and hios_ext4_check_clean() paths are used by the bounded FS-05 backend: they validate the internal journal, require an empty/clean log and refuse recovery-required images. Recovery is explicit through the host-tested capture/replay API; no implicit journal replay occurs during a read-only mount.

## Current HIOS implementation boundary

### JBD2 superblock parser

`services/storage/include/hios_jbd2.h` and `services/storage/src/hios_jbd2.c` provide `hios_jbd2_parse_superblock`, a parser for a bounded 1024-byte JBD2 v2 superblock.

It validates:
- JBD2 magic and v2 superblock type;
- big-endian block geometry and journal-file capacity;
- first-log, start and head ring bounds (head only when start is zero);
- one journal user in the initial profile;
- caller-supplied UUID binding;
- known feature encodings and mutually exclusive checksum-v1/v2/v3 combinations;
- CRC32C for checksum-v2/v3 superblocks.

For checksum-v2/v3, `s_checksum` is the big-endian 32-bit value at offset `0xFC). The parser calculates CRC32C with initial value `~0` across the full 1024-byte superblock while treating that field as zero, then compares the stored value. It does not modify the read buffer. A mismatch returns `HIOS_JBD2_CHECKSUM_MISMATCH`. This follows the documented JBD2 layout and the Linux kernel's checksum routine. [JBD2 superblock layout](https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html) [kernel checksum code](https://github.com/torvalds/linux/blob/master/fs/jbd2/journal.c).

For legacy checksum-v1, the parser records the feature but does not claim the JBD2 superblock CRC32C was verified. It reports `checksum_verified = 1` only when v2/v3 CRC32C passes. It deliberately has no `clean` boolean and never supports replay.

### Ext4 journal reference extraction and internal UUID binding

`hios_ext4_journal_binding_parse` reads the ext4 `s_journal_inum`, `s_journal_dev` and `s_journal_uuid` fields from a 1024-byte superblock:
- HAS_JOURNAL + non-zero inode + zero device => internal journal inode;
- HAS_JOURNAL + zero inode + non-zero device + non-zero UUID => external journal device;
- empty/conflicting locators, stale locators without HAS_JOURNAL, an inode outside `s_inodes_count`, or an external reference without UUID => corrupt metadata.

This parser returns the external journal UUID bytes verbatim. The internal-journal path is separate: e2fsprogs initializes an internal JBD2 superblock s_uuid from the ext4 filesystem s_uuid; the external path instead copies the journal superblock UUID into ext4 s_journal_uuid. HIOS uses ext4 s_uuid for internal binding and reserves s_journal_uuid for the external-device case. The synthetic test verifies that a mismatch is rejected even when the JBD2 UUID matches the external journal UUID field. Public reference: [e2fsprogs journal superblock initialization](https://github.com/tytso/e2fsprogs/blob/76b5934a82daa43cd54125c7f31c66139c49bd3c/lib/ext2fs/mkjournal.c). No e2fsprogs code was imported.

### J0 extent-map validation

The inspection-only reader traverses every logical block in the internal journal inode, bounded by `HIOS_EXT4_MAX_JOURNAL_BLOCKS` (32,768). It requires complete logical coverage with no sparse holes, rejects any extent extending past `i_size`, checks that every data and external extent-index block is allocated in its block-group bitmap, and rejects physical aliases to primary/backup superblocks, GDT blocks, block/inode bitmaps and inode tables. Non-zero `s_reserved_gdt_blocks` is outside the first profile and fails closed. This verifies the journal file's mapping only; it does not read every JBD2 log record or prove transactional consistency.

### J2 read-only scanner and J3 candidate manifest

`hios_jbd2_scan_log` scans a bounded ring, checks transaction sequence progression and CRC32C for the strict checksum-v2/v3 profile, and emits only DATA/REVOKE entries from committed transactions. The incomplete tail is discarded; capacity, parser and I/O failures clear the output. The revoke pass selects the latest committed revoke per target and marks DATA at or before that TID as REVOKED; later DATA remains active, with sequence wrap-around covered by tests.

A manifest request requires a DATA-target callback. The ext4 reader checks each DATA target is in-range and allocated in the current block bitmap. The separate manifest validator repeats that check because the manifest is caller-owned, re-walks the internal journal map, and rejects DATA/REVOKE targets that alias the journal's own physical data or extent-index blocks. REVOKE targets are not required to be allocated. The current DATA allocation check is conservative: a DATA block newly allocated by a transaction but not yet reflected in the checkpointed on-disk bitmap is rejected until a future recovery planner can interpret bitmap updates from the committed prefix.

The new `hios_ext4_journal_reader_build_recovery_snapshot` helper does not trust a caller-supplied parsed JBD2 structure. It rereads logical journal block zero through the validated internal inode, reparses the superblock against the ext4 UUID and verifies its accepted feature/checksum profile, then performs a fresh bounded scan. It fails closed unless the scan is complete, reached the ring end and has no incomplete tail or scan-limit exhaustion. Candidate and fresh entries are compared field-by-field; destination validation is repeated before a separate snapshot array and summary are returned. The summary records both filesystem and journal UUIDs.

The validator rejects duplicate operations with the same target, TID and operation kind. DATA plus REVOKE for the same target/TID is allowed; repeated operations across different TIDs remain allowed. The `hios_vfs_recovery_store` holds up to 192 entries (3960 bytes total) in a dedicated 4-KiB RW/NX frame at `0x00611000`. Its lifecycle is one-shot: EMPTY -> SEALED -> RETIRED. Store schema v4 copies the summary, full fixed-capacity entry array and an immutable binding containing Block Service volume ID/generation, partition start LBA/count and VFS mount/service generation. Commit validates a nonzero identity/generation, zero reserved field, nonempty partition range and non-overflowing end LBA; it validates entry/summary coherence and duplicate policy, then includes the complete binding in the CRC32C integrity seal. Every copy-out validates the seal before exposing data. Clear scrubs the complete payload and permanently retires the current generation; commit and re-init cannot recycle it. CRC32C is only an accidental-corruption detector, not a signature, MAC or standalone authorization. The authorization boundary is the VFS-private frame plus trusted VFS code; clients receive neither the frame capability nor a PTE at that address. The VFS startup probe remains synthetic and confirms private-frame initialization, scrub/retirement and refusal to reinitialize the same generation. After this probe, the same `0x611000` frame is reused as the ext4 mount workspace; therefore the runtime does not retain a SEALED snapshot in that frame. Host tests exercise commit/copy-in isolation, volume/partition/mount binding match and mismatch, CRC seal validation, summary/entry tamper detection, recommit refusal and retirement. The hosted integration test grants READ-only storage authority, reads the synthetic ext4/JBD2 image through `hios_block_service_dispatch`, builds the verified snapshot and commits it to the store API; WRITE and FLUSH provider hooks fail closed. Separately, QEMU proves that the VFS TCB obtains volume ID/count/generation and block geometry via INFO, then issues sequenced READ over `seL4_CallWithMRs` to the isolated Block Service TCB using a delegated READ+INFO session/badge `0xd20`; the live two-client namespace still mounts the non-journaled ext4 fixture. Real JBD2 snapshot production into a persistent VFS-private store frame is not yet wired into runtime.


## Exact-source verification — 2026-12-28

The bounded profile completed on exact implementation commit 5dd8b408e42b4dabab7aebebaff587cdb801cdc7 in [Storage Host Core run #52369978137](https://github.com/alexalxandrov/HIOS/actions/runs/52369978137), then re-ran successfully on the documentation/test-marker head in [run #52370524185](https://github.com/alexalxandrov/HIOS/actions/runs/52370524185).

- ASan/UBSan: PASS.
- CMake/CTest: 17/17 PASS.
- HIOS_EXT4_FLUSH_FAULT_MATRIX_PASS: 7 flush barriers (4 pre-commit rollback, 3 committed recovery).
- HIOS_EXT4_WRITE_FAULT_MATRIX_PASS: 19 write boundaries (11 pre-commit rollback, 8 committed recovery).
- e2fsprogs e2fsck 1.47.2 -fn: all five checker passes, no repair, on clean, created-file, unlinked-file and three-group read-only disposable images.
- Resource Accounting and Python host workflows also passed on the same exact PR head. The hosted X64 refinement proof checkpoint was skipped; this is not formal verification.

All power-loss results come from the deterministic durable-image fixture: successful FLUSH snapshots the image; failure restores only the last successful snapshot and discards volatile state. They are not physical power-cut or controller-cache qualification.

### Still not implemented

The current JBD2/ext4 journal code does **not**:
- connect the fresh-scan JBD2 recovery-snapshot builder to the live VFS TCB Block Service reader and commit a real on-disk journal snapshot into the private store;
- interpret committed journaled block/inode bitmap updates to admit newly allocated DATA targets safely;
- wire snapshot build/commit into the live VFS reader, pass the exact partition bounds and current mount/service generation into store v3, and require a future replay entry point to match that binding;
- prove replay idempotence, write/FLUSH ordering or crash recovery;
- replay, repair or write any block.

The generic read-only hios_ext4_mount() path still rejects journaled images. The bounded FS-05 backend uses hios_ext4_mount_clean_journal()/hios_ext4_check_clean() for empty, clean internal-JBD2 images and refuses recovery-required state. Create/unlink/sync/unmount and explicit recovery replay are implemented and host-tested, but runtime VFS does not retain a sealed recovery snapshot or expose write operations through RPC. Multi-group writes and broad POSIX mutation remain unsupported.

## FS-05 recovery and mutation implementation status

1. **J0 — internal journal inode resolution: COMPLETE for the bounded profile.** The reader resolves the internal journal inode, validates its complete logical extent map, rejects holes/EOF overflow, checks allocation and metadata aliases, and binds the journal UUID to the ext4 filesystem UUID.
2. **J1 — journal block binding/integrity: COMPLETE for checksum-v2.** JBD2 v2 superblock structure, ring bounds, UUID and CRC32C are validated. The writer pins REVOKE + checksum-v2; checksum-v1/v3 transaction writers, 64-bit tags, async commit and fast commit remain unsupported and fail closed.
3. **J2 — transaction scanner: COMPLETE for the pinned read/verify profile.** Bounded ring traversal validates sequence progression, descriptor tags, DATA/REVOKE records, commit records and CRC32C. Revoke ordering and sequence wrap are tested.
4. **J3 — candidate manifest and verified snapshot: COMPLETE in host/backend tests.** A fresh on-disk scan is compared field-by-field with caller candidates, destination validation is repeated, and the result is copied into the one-shot sealed VFS recovery store with volume/partition/mount binding. The live VFS TCB does not retain this sealed snapshot at runtime; the two-client VFS boot path remains read-only.
5. **J4 — bounded transaction, checkpoint and recovery: COMPLETE for the supported single-group profile.** The writer performs ordered data + FLUSH, JBD2 descriptor/data/commit + FLUSH, s_start publication + FLUSH, fresh scan/validation, home checkpoint + FLUSH, empty marker + FLUSH, and RECOVER clear + FLUSH. Host tests inject failure at all 19 write boundaries and all 7 FLUSH boundaries. They discard volatile state, restore only the last successfully flushed image, then verify either rollback to the previous consistent state or explicit recovery of the committed state. Create/unlink/remount/sync/unmount are tested with allocator reuse; no physical power cut is claimed.
6. **J5 — bounded formatter/check/mutation prototype: IMPLEMENTED, but insufficient for overall FS-05 closure.** Formatter, clean journal-aware mount/audit, single-group root-level regular-file create/unlink, durable sync and clean unmount are host-tested. The formatter can produce up to 64 sparse-super groups, but multi-group writing is not enabled; those images are validated read-only. Runtime does not retain/replay a committed recovery snapshot, and the supported writable geometry/namespace is too limited for the selected primary volume. Public VFS/RPC writable namespace remains FS-06.

**Remaining to close FS-05:** implement practical multi-group writable geometry/allocation, extend file and directory mutation beyond the root-level single-block prototype, wire a persistent recovery snapshot and replay lifecycle into the runtime VFS mount path, and validate a usable offline check/recovery tool path on restartable disposable images. FS-06 then adds client-visible capability/session-safe writable RPC, rights, quotas and namespace confinement. See the [bounded profile record](HIOS-EXT4-WRITABLE-PROFILE-20261228.md) for the exact prototype limits and CI evidence.

## Safety and licensing

All journal fixtures, scans and replay tests must use synthetic disposable file-backed or disposable QEMU images. Do not mount, replay, repair, format or benchmark the owner's physical NVMe/EFI storage. No physical-storage authority is granted by this document.

The JBD2 parser is independently authored HIOS code based on public on-disk documentation. A future donor implementation still needs file/revision-level source, license, notice, dependency, security and maintenance review under the case-by-case rule in ADR-0012.
