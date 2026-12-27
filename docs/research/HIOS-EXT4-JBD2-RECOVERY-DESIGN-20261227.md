# HIOS ext4/JBD2 journal recovery safety design

- **Status:** FS-05 design gate; JBD2 v2 superblock parsing and CRC32C verification for checksum-v2/v3 implemented; internal journal binding, transaction scan and recovery not implemented.
- **Date:** 2026-12-27.
- **Local code provenance:** HIOS-owned MIT implementation. No Linux kernel or e2fsprogs source imported.
- **Related:** [ADR-0012](../adr/0012-writable-filesystem-format.md), [ext4 read-only backend](../components/hios-ext4-profile-probe.md), [filesystem roadmap](HIOS-FILESYSTEM-END-TO-END-ROADMAP.md).

## Why journal handling is a hard gate

An ext4 metadata journal is not a single flag or a simple "clean" bit. JBD2 transactions may contain descriptor blocks followed by journaled data blocks, revoke records and a commit record. A transaction without a valid commit, or with checksum failure, must not be replayed as committed. JBD2 fields are stored big-endian; ext4 superblock fields are little-endian. The journal itself may be an internal reserved inode or an external journal device. [Kernel documentation](https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html) describes these on-disk layouts and the transaction commit boundary.

The JBD2 superblock carries block size, journal length, first log block, sequence, current log start, error state, feature masks, UUID, checksum type and fast-commit metadata. The value `s_start == 0` is not enough to assert that all transactions have been scanned or that a prior log history is clean. The `s_head` field is only current when the journal is empty; when `s_start != 0`, HIOS deliberately does not validate `s_head`.

A read-only ext4 mount must never silently issue writes to replay a log. Kernel ext4 documentation explicitly notes that journal recovery can be required for a read-only mount; HIOS keeps journaled filesystems rejected until its own recovery policy is implemented.

## Current HIOS implementation boundary

`services/storage/include/hios_jbd2.h` and `services/storage/src/hios_jbd2.c` provide `hios_jbd2_parse_superblock`, a parser for a bounded, already-read 1024-byte JBD2 v2 superblock.

It validates:
- JBD2 magic and v2 superblock type;
- big-endian block geometry and journal-file capacity;
- first-log, start and head ring bounds (head only when start is zero);
- one journal user in the initial profile;
- caller-supplied UUID binding;
- known compat/incompat/ro-compat feature encodings and mutually exclusive checksum feature profiles;
- the JBD2 v2/v3 superblock CRC32C.

For checksum-v2/v3, `s_checksum` is the big-endian 32-bit value at offset `0xFC). The parser calculates CRC32C with initial value `~0` across the full 1024-byte superblock while treating that field as zero, then compares the stored value. It does not modify the read buffer. A mismatch returns `HIOS_JBD2_CHECKSUM_MISMATCH`. This matches the documented JBD2 layout and the kernel's superblock checksum calculation. [JBD2 layout](https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html) [kernel checksum implementation](https://github.com/torvalds/linux/blob/master/fs/jbd2/journal.c).

For legacy checksum-v1, the parser records the checksum feature but does not claim that the JBD2 superblock CRC was verified. It reports the verified flag only when v2/v3 CRC32C passes. It deliberately has no `clean` boolean and never supports replay.

The parser does **not**:
- locate or validate the ext4 internal journal inode (`s_journal_inum`) or its extents;
- accept or mount a journaled ext4 volume;
- decide how the expected journal UUID is obtained for internal versus external journals;
- parse descriptor, data, revoke, commit or fast-commit records;
- verify transaction/tag/commit/revoke checksums;
- determine whether all committed transactions are checkpointed;
- create a recovery plan, replay, repair or write any block.

The ext4 mount profile continues to reject journaled and recovery-required volumes. The standalone parser is integrity groundwork only.

## Required recovery phases before writable ext4

1. **J0 — internal journal binding:** parse `s_journal_inum`, `s_journal_dev` and `s_journal_uuid`; select internal journal inode only for the first HIOS release and reject external/shared devices. Validate the journal inode type, link count, size and extents against volume bounds. Do not assume the external-journal UUID field provides the binding for an internal inode journal.
2. **J1 — superblock integrity:** retain v2/v3 CRC32C verification, pin the exact supported JBD2 feature subset and reject unknown or conflicting flags. Decide whether legacy checksum-v1 is excluded from the first release.
3. **J2 — transaction scanner:** bounded ring traversal with wrap-around; enforce sequence progression; parse descriptor tags, data blocks, revoke records and commit blocks; verify all required checksums; reject 64-bit tags, async commit and fast commit until explicitly implemented.
4. **J3 — recovery plan (read-only):** produce an immutable list of committed transactions and revocations to replay, validate destination blocks against volume bounds and reserved metadata regions, and fail closed on gaps, duplicate/conflicting sequence IDs, malformed tags or checksum failure. No writes.
5. **J4 — disposable-image replay:** replay only committed, checksum-valid transactions. Define exact write/FLUSH barriers for descriptor, data, commit, checkpoint and superblock transitions. Inject power loss after every write and flush boundary and verify idempotent recovery.
6. **J5 — writable namespace:** enable VFS mutations only after allocator, journal, clean unmount, formatter, offline checker and recovery-tool gates all pass.

## Safety and licensing

All journal fixtures, scan and replay tests must use synthetic disposable file-backed or disposable QEMU images. Do not mount, replay, repair, format or benchmark the owner's physical NVMe/EFI storage. No physical-storage authority is granted by this document.

The JBD2 parser is independently authored HIOS code based on public on-disk documentation. A future donor implementation still needs file/revision-level source, license, notice, dependency, security and maintenance review under the case-by-case rule in ADR-0012.
