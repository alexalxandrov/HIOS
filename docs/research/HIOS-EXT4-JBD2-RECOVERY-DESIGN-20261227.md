# HIOS ext4/JBD2 journal recovery safety design

- **Status:** FS-05 implementation gate; JBD2 v2 superblock parsing/CRC32C, full bounded J0 internal journal map, J2 scanner, ext4 reader integration and J3 committed DATA/REVOKE candidate manifest with revoke ordering and target validation implemented. Immutable recovery authorization and replay are not implemented.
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

### Still not implemented

The current JBD2/ext4 journal code does **not**:
- create an immutable or independently authenticated recovery authorization from the mutable caller-owned candidate manifest;
- fully reconcile duplicate/conflicting DATA destinations and verify their provenance against a second authoritative scan;
- interpret journaled block/inode bitmap updates to admit newly allocated DATA targets safely;
- prove replay idempotence, write/FLUSH ordering or crash recovery;
- replay, repair or write any block.

The active ext4 mount continues to reject journaled and recovery-required volumes. The standalone parsers are safety groundwork only.

## Required recovery phases before writable ext4

1. **J0 — internal journal inode resolution: COMPLETE for the bounded read-only mapping gate.** Resolve `s_journal_inum` through the read-only inode path; validate regular-file mode, allocation bit, link count, size and i_blocks; walk every logical journal block (maximum 32,768), reject holes/EOF overflow, check allocation for every data/index block and reject primary/backup filesystem metadata aliases. Support internal inode journals only; reject external/shared devices.
2. **J1 — journal block binding/integrity: PARTIAL.** JBD2 s_uuid must match ext4 filesystem s_uuid; ext4 s_journal_uuid is external-journal-only. CRC32C is verified for checksum-v2/v3. Remaining: pin the exact supported JBD2 feature profile and transaction checksum policy.
3. **J2 — transaction scanner: IMPLEMENTED as a read-only integrity scan.** Bounded ring traversal with wrap-around, sequence progression, descriptor tags, data blocks, revoke records and commit blocks; verifies the accepted CRC32C profile; rejects checksum-v1, 64-bit tags, async commit and fast commit. It returns counters and tail state.
4. **J3 — candidate manifest: PARTIAL.** Bounded caller-owned DATA/REVOKE entries for the committed prefix; incomplete-tail entries removed and errors scrub output. Latest-revoke ordering is applied across transactions and sequence wrap. DATA targets are checked against the current ext4 allocation bitmap, the caller-owned manifest is revalidated, and targets may not alias the journal's own extent map. REVOKE targets need only be in range. Still required: immutable provenance/consistency validation, duplicate/conflict policy, bitmap-update interpretation for newly allocated DATA targets, and a fully authorized immutable recovery plan. No writes.
5. **J4 — disposable-image replay:** replay only committed, checksum-valid transactions. Define exact write/FLUSH barriers for descriptor, data, commit, checkpoint and superblock transitions. Inject power loss after every write/flush boundary and verify idempotent recovery.
6. **J5 — writable namespace:** enable VFS mutations only after allocator, journal, clean unmount, formatter, offline checker and recovery-tool gates all pass.

## Safety and licensing

All journal fixtures, scans and replay tests must use synthetic disposable file-backed or disposable QEMU images. Do not mount, replay, repair, format or benchmark the owner's physical NVMe/EFI storage. No physical-storage authority is granted by this document.

The JBD2 parser is independently authored HIOS code based on public on-disk documentation. A future donor implementation still needs file/revision-level source, license, notice, dependency, security and maintenance review under the case-by-case rule in ADR-0012.
