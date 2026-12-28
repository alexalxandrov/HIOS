# HIOS ext4/JBD2 journal recovery safety design

- **Status:** FS-05 implementation gate (~90%); JBD2 v2 parser/CRC32C, bounded J0 journal map, J2 scanner, J3 manifest, fresh-scan snapshot builder, one-shot sealed private VFS store and live read-only VFS-to-Block-Service TCB transport are implemented. The VFS TCB mounts a synthetic ext4 image and routes two-client RPCs through the ext4 backend. Committed bitmap-update interpretation, live recovery-snapshot production, replay and durability are not implemented.
- **Date:** 2026-12-27.
- **Local code provenance:** HIOS-owned MIT implementation. No Linux kernel or e2fsprogs source imported.
- **Related:** [ADR-0012](../adr/0012-writable-filesystem-format.md), [ext4 read-only backend](../components/hios-ext4-profile-probe.md), [filesystem roadmap](HIOS-FILESYSTEM-END-TO-END-ROADMAP.md).

## Why journal handling is a hard gate

An ext4 metadata journal is not a single flag or a simple "clean" bit. JBD2 transactions may contain descriptor blocks followed by journaled data blocks, revoke records and a commit record. A transaction without a valid commit, or with checksum failure, must not be replayed as committed. JBD2 fields are stored big-endian; ext4 superblock fields are little-endian. The journal itself may be an internal reserved inode or an external journal device. [Kernel documentation](https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html) describes these on-disk layouts and the transaction commit boundary.

The JBD2 superblock carries block size, journal length, first log block, sequence, current log start, error state, feature masks, UUID, checksum type and fast-commit metadata. `s_start == 0` is not enough to assert that all transactions have been scanned or that prior history is clean. The `s_head` field is only current when the journal is empty; when `s_start != 0`, HIOS deliberately does not validate `s_head`.

A read-only ext4 mount must never silently issue writes to replay a log. Kernel ext4 documentation notes that journal recovery can be required for a read-only mount; HIOS keeps journaled filesystems rejected until its own recovery policy is implemented.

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

The validator rejects duplicate operations with the same target, TID and operation kind. DATA plus REVOKE for the same target/TID is allowed; repeated operations across different TIDs remain allowed. The `hios_vfs_recovery_store` holds up to 192 entries (3944 bytes total) in a dedicated 4-KiB RW/NX frame mapped only into the VFS TCB at `0x00611000`. Its lifecycle is one-shot: EMPTY -> SEALED -> RETIRED. Store schema v3 copies the summary, full fixed-capacity entry array and an immutable binding containing the partition start LBA, partition block count and VFS mount/service generation. Commit validates that the binding is non-empty and its end-LBA calculation cannot overflow, validates entry/summary coherence and duplicate policy, and includes the binding in the CRC32C integrity seal. Every copy-out validates the seal before exposing data. Clear scrubs the complete payload and permanently retires the current generation; commit and re-init cannot recycle it. CRC32C is only an accidental-corruption detector, not a signature, MAC or standalone authorization. The authorization boundary is the VFS-private frame plus trusted VFS code; clients receive neither the frame capability nor a PTE at that address. The VFS startup probe remains synthetic and confirms private-frame initialization, scrub/retirement and refusal to reinitialize the same generation. Host tests exercise commit/copy-in isolation, CRC seal validation, summary/entry tamper detection, recommit refusal and retirement. Bootstrap removes its temporary zeroing mapping before service startup. Separately, `hios_block_service_client` adapts `hios_block_device_t` reads to bounded sequenced Block Service requests, with staging-buffer chunking and fail-closed status/sequence/length checks. The hosted integration test grants READ-only authority, reads the synthetic ext4/JBD2 image through `hios_block_service_dispatch`, builds the verified snapshot and commits it to the private store; WRITE and FLUSH provider hooks fail closed. Separately, QEMU proves that the VFS TCB can issue a READ-only request over `seL4_CallWithMRs` to the isolated Block Service TCB using a delegated READ session/badge `0xd20`; the live two-client namespace uses the ext4 fixture backend. Real JBD2 snapshot production into this store is not yet wired into VFS runtime.


## Exact-source verification — 2026-12-28

Latest checked source: `a041da32c36200ede419d8d76dcbb3144f1201b1` (PR #120, Draft).

- [Storage Host Core #52331989521](https://github.com/alexalxandrov/HIOS/actions/runs/52331989521) passed strict builds, ASan/UBSan, ext4/JBD2/VFS integration and CMake/CTest 14/14. Recovery-store test: 3,971 checks, structure size 3,944 bytes, capacity 192.
- [QEMU #52331989461](https://github.com/alexalxandrov/HIOS/actions/runs/52331989461) passed 10/10 independent cold boots and Supervisor timeout/rollback fault-injection. [QEMU evidence artifact](https://github.com/alexalxandrov/HIOS/actions/runs/52331989461/artifacts/18066096168).
- [UEFI/OVMF #52331989588](https://github.com/alexalxandrov/HIOS/actions/runs/52331989588) passed 10/10 independent cold boots and GOP banner readback; the removable GPT/FAT32 image provenance check passed. [OVMF evidence artifact](https://github.com/alexalxandrov/HIOS/actions/runs/52331989588/artifacts/18065228129).
- Python, Resource Accounting and hosted workflow lint passed. The X64 proof checkpoint was skipped; this does not constitute formal verification.

The sealed store's v3 partition/mount binding is currently validated in host integration tests. The runtime VFS mount still uses the non-journaled synthetic ext4 fixture; real JBD2 snapshot production into the VFS-private store has not yet been wired. The store's CRC32C detects accidental mutation only and is not cryptographic authentication.

### Still not implemented

The current JBD2/ext4 journal code does **not**:
- connect the fresh-scan JBD2 recovery-snapshot builder to the live VFS TCB Block Service reader and commit a real on-disk journal snapshot into the private store;
- interpret committed journaled block/inode bitmap updates to admit newly allocated DATA targets safely;
- wire snapshot build/commit into the live VFS reader, pass the exact partition bounds and current mount/service generation into store v3, and require a future replay entry point to match that binding;
- prove replay idempotence, write/FLUSH ordering or crash recovery;
- replay, repair or write any block.

The active ext4 mount continues to reject journaled and recovery-required volumes. The standalone parsers and sealed synthetic store are safety groundwork only.

## Required recovery phases before writable ext4

1. **J0 — internal journal inode resolution: COMPLETE for the bounded read-only mapping gate.** Resolve `s_journal_inum` through the read-only inode path; validate regular-file mode, allocation bit, link count, size and i_blocks; walk every logical journal block (maximum 32,768), reject holes/EOF overflow, check allocation for every data/index block and reject primary/backup filesystem metadata aliases. Support internal inode journals only; reject external/shared devices.
2. **J1 — journal block binding/integrity: PARTIAL.** JBD2 s_uuid must match ext4 filesystem s_uuid; ext4 s_journal_uuid is external-journal-only. CRC32C is verified for checksum-v2/v3. Remaining: pin the exact supported JBD2 feature profile and transaction checksum policy.
3. **J2 — transaction scanner: IMPLEMENTED as a read-only integrity scan.** Bounded ring traversal with wrap-around, sequence progression, descriptor tags, data blocks, revoke records and commit blocks; verifies the accepted CRC32C profile; rejects checksum-v1, 64-bit tags, async commit and fast commit. It returns counters and tail state.
4. **J3 — candidate manifest and verified snapshot: PARTIAL.** Bounded DATA/REVOKE entries are emitted only for committed transactions; revoke ordering and sequence wrap are covered. A second authoritative pass now rereads/reparses the JBD2 superblock, performs a fresh complete scan, compares the candidate field-by-field, applies duplicate policy and repeats destination validation into a separate snapshot array. Duplicate same-target/same-TID/same-kind operations fail closed; DATA+REVOKE at the same target/TID remains allowed. The copy-only output is stored in a dedicated VFS-private RW/NX frame. The store is one-shot (EMPTY -> SEALED -> RETIRED), copies caller input plus partition start/count and mount/service generation, includes all of them in its CRC32C integrity seal, rejects recommit/re-init, and scrubs the complete binding and payload before retirement. Host tests exercise sealing and tamper detection. The QEMU startup probe keeps only a small frame lifecycle check (init -> scrub/retire -> re-init denied), while separate QEMU tests confirm client access to the private page is denied. CRC32C is not cryptographic authorization; the authority boundary remains capability/PTE isolation. Remaining: wire the real ext4/JBD2 snapshot builder to the live VFS Block Service reader and store its output with the store-v3 partition/mount-generation binding; require any future replay entry point to match that binding; interpret committed bitmap updates to admit newly allocated DATA targets; then establish replay idempotence and write/FLUSH durability. No writes.
5. **J4 — disposable-image replay:** replay only committed, checksum-valid transactions. Define exact write/FLUSH barriers for descriptor, data, commit, checkpoint and superblock transitions. Inject power loss after every write/flush boundary and verify idempotent recovery.
6. **J5 — writable namespace:** enable VFS mutations only after allocator, journal, clean unmount, formatter, offline checker and recovery-tool gates all pass.

## Safety and licensing

All journal fixtures, scans and replay tests must use synthetic disposable file-backed or disposable QEMU images. Do not mount, replay, repair, format or benchmark the owner's physical NVMe/EFI storage. No physical-storage authority is granted by this document.

The JBD2 parser is independently authored HIOS code based on public on-disk documentation. A future donor implementation still needs file/revision-level source, license, notice, dependency, security and maintenance review under the case-by-case rule in ADR-0012.
