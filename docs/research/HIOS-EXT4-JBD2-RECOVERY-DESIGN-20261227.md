# HIOS ext4/JBD2 journal recovery safety design

- **Status:** FS-05 design gate; initial JBD2 v2 superblock structural parser implemented, transaction scan/recovery not implemented.
- **Date:** 2026-12-27.
- **Local code provenance:** HIOS-owned MIT implementation. No Linux kernel or e2fsprogs source imported.
- **Related:** [ADR-0012](../adr/0012-writable-filesystem-format.md), [ext4 read-only backend](../components/hios-ext4-profile-probe.md), [filesystem roadmap](HIOS-FILESYSTEM-END-TO-END-ROADMAP.md).

## Why journal handling is a hard gate

An ext4 metadata journal is not a single flag or a simple "clean" bit. JBD2 transactions may contain descriptor blocks followed by journaled data blocks, revoke records, and a commit record. The commit record completes a transaction; an incomplete transaction must not be replayed as committed. Journal block headers carry a magic value, block type and transaction sequence, and the journal's multi-byte fields are big-endian while ext4 superblock fields are little-endian.

The JBD2 superblock carries block size, journal length, first log block, sequence, current log start, error state, feature masks, UUID, checksum type and fast-commit metadata. Supported checksum/feature handling must be explicit. The value `s_start == 0` does **not** prove that the journal is clean; the log must be interpreted using transaction records and checksums.

A normal Linux ext4 read-only mount may still replay the journal unless replay is explicitly disabled. HIOS must not inherit that behavior accidentally: no storage mount operation may silently issue writes while presented as read-only.

## Current HIOS implementation boundary

`services/storage/include/hios_jbd2.h` and `services/storage/src/hios_jbd2.c` provide `hios_jbd2_parse_superblock`, a structural parser for a bounded, already-read 1024-byte JBD2 v2 superblock.

It validates:
- JBD2 magic and v2 superblock type;
- big-endian block geometry and journal file capacity;
- first-log, start and head ring bounds;
- one journal user (the first HIOS profile does not support shared external journals);
- journal UUID binding against ext4 `s_journal_uuid`;
- known compat/incompat/ro-compat feature encodings and checksum feature/type consistency.

It reports the sequence, start, error code and feature masks. Checksum-bearing formats are flagged as not verified. The result explicitly reports `checksum_verified = 0` and `replay_supported = 0`; it has no clean/dirty boolean.

The parser does **not**:
- locate/read the ext4 journal inode (`s_journal_inum`);
- accept or mount a journaled ext4 volume;
- verify the JBD2 superblock checksum;
- walk the journal ring;
- parse descriptor, data, revoke, commit or fast-commit records;
- verify transaction/tag checksums or revocation semantics;
- determine whether all committed transactions are replayed/checkpointed;
- replay, repair or write any block.

The ext4 mount profile continues to reject journaled volumes and recovery-required volumes. The standalone parser is diagnostic structural groundwork only.

## Required recovery phases before writable ext4

1. **J0 — journal binding:** read the internal journal inode reference and resolve its extent/size through the filesystem; reject external/shared journal devices for the first HIOS release. Define the precise UUID-binding rule for an internal journal from the on-disk fields before passing an expected UUID to the JBD2 parser. Do not treat the external-journal UUID field as an internal journal locator.
2. **J1 — superblock integrity:** verify the JBD2 superblock checksum and exact feature profile; pin the supported CRC variants and reject unknown flags.
3. **J2 — transaction scanner:** bounded ring traversal with wrap-around; enforce sequence progression; parse descriptor tags, data blocks, revoke records and commit blocks; verify all required checksums; handle 64-bit tags and fast-commit explicitly or reject them.
4. **J3 — recovery plan (read-only):** produce an immutable list of committed transactions and revocations to replay, validate all destination blocks against volume bounds and reserved metadata regions, and fail closed on gaps, duplicate/conflicting sequence IDs, malformed tags or checksum failure. No writes.
5. **J4 — disposable-image replay:** replay only committed, checksum-valid transactions. Define exactly which write/FLUSH barriers persist descriptor, data, commit, checkpoint and superblock transitions. Inject power loss after every write and flush boundary and prove idempotent recovery.
6. **J5 — writable namespace:** enable VFS mutations only after allocator, journal, clean unmount, formatter, offline checker and recovery-tool gates all pass.

The initial format profile must choose a narrow JBD2 feature subset. In particular, legacy checksum, checksum v2/v3, revoke, 64-bit tags, async commit and fast commit have materially different parsing/integrity requirements. No feature is implicitly enabled because the parser can decode its bit.

## Safety and licensing

All journal fixtures, scan and replay tests must use synthetic disposable file-backed or disposable QEMU images. Do not mount, replay, repair, format or benchmark the owner's physical NVMe/EFI storage. No physical-storage authority is granted by this document.

The JBD2 parser is independently authored HIOS code based on public format documentation. A future donor implementation still needs file/revision-level source, license, notice, dependency, security and maintenance review under the case-by-case rule in ADR-0012.
