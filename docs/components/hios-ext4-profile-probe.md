# HIOS ext4 profile probe and read-only metadata backend

- **Status:** The initial read-only probe milestone described below is historical. A bounded single-group ext4/JBD2 writer prototype is implemented and host-validated; exact masks, limits, fault matrices and e2fsck evidence are documented in [HIOS bounded writable ext4 profile](../research/HIOS-EXT4-WRITABLE-PROFILE-20261228.md). **Overall FS-05 remains in progress** because the writer is not target-scale, multi-group mutation is absent, and live VFS does not retain/replay a committed recovery snapshot. Runtime client-visible writable RPC remains FS-06.
- **Local provenance:** HIOS-owned code, SPDX-License-Identifier: MIT.
- **Upstream imported:** none. On-disk structure interpretation is based on published ext4/JBD2 format documentation; no Linux/e2fsprogs source was copied.
- **Related:** [ADR-0012](../adr/0012-writable-filesystem-format.md), [filesystem roadmap](../research/HIOS-FILESYSTEM-END-TO-END-ROADMAP.md), [JBD2 recovery design](../research/HIOS-EXT4-JBD2-RECOVERY-DESIGN-20261227.md).

## Supported ext4 read-only profile

The probe validates the primary ext4 superblock and requires FILETYPE + EXTENTS incompat bits, with SPARSE_SUPER and optional LARGE_FILE ro-compat. It rejects unreviewed feature bits, journaled/recovery-required volumes, 64-bit block-count mode, metadata checksums, flex_bg, HTree/indexed directories, xattrs and other unsupported feature combinations.

The current implementation:
- reads 32-byte group descriptors from the primary descriptor table;
- validates inode-table bounds and computes inode locations with checked 64-bit arithmetic;
- validates inline and bounded external extent-tree nodes, entry capacity, depth, sorted/non-overlapping logical ranges and physical block bounds;
- reads regular-file data via extents and returns zeroes for sparse holes;
- iterates classic linear directory entries and resolves names, checking record lengths, inode numbers, names and block boundaries;
- audits block/inode bitmaps and group descriptor metadata locations, reconciles bitmap free counts with group/superblock counters, checks metadata allocation bits and requires unused padding bits to be set.

The initial geometry profile uses 32-bit physical block addresses, caps ext4 volumes at 4096 block groups and currently assumes 32-byte non-64-bit group descriptors. It rejects non-zero `s_reserved_gdt_blocks`. Tests cover one group, a partial final group, a 33-group/two-block primary GDT and rejection of 8193 groups. The audit rejects flex_bg placement, uninitialized bitmap flags, exclude bitmap fields and descriptor/bitmap checksums until implemented.

## JBD2 superblock integrity and ext4 journal binding

The separate HIOS-owned `hios_jbd2_parse_superblock` parser accepts a bounded 1024-byte JBD2 v2 superblock. It validates:
- big-endian JBD2 magic/version and structural fields;
- expected block size, journal file capacity and ring bounds;
- one-user profile and caller-supplied UUID equality;
- known feature masks and mutually exclusive checksum-v1/v2/v3 combinations;
- CRC32C for checksum-v2/v3 superblocks.

For checksum-v2/v3 the checksum is read as big-endian at offset `0xFC) and calculated over all 1024 bytes after treating that four-byte field as zero. A mismatch returns `HIOS_JBD2_CHECKSUM_MISMATCH`; the caller's buffer is never modified. The tests include a fixed valid checksum vector and a mutated-superblock failure case. For legacy checksum-v1 the parser records the feature but does not claim the JBD2 superblock CRC32C was verified. It has no clean/recovered flag; `s_start == 0` is not treated as proof that the log is clean.

The ext4-side `hios_ext4_journal_binding_parse` extracts the journal reference fields from a 1024-byte ext4 superblock:
- `s_journal_inum` non-zero with `s_journal_dev == 0` is classified as an internal journal inode, after checking it is within `s_inodes_count`;
- `s_journal_inum == 0` with `s_journal_dev` non-zero is classified as an external journal device and requires a non-zero `s_journal_uuid`;
- both locators zero while HAS_JOURNAL is set, both non-zero, a stale locator without HAS_JOURNAL, an out-of-range inode or an external journal without UUID are rejected.

The parser returns the external journal UUID bytes verbatim. HIOS rejects external journals. For an internal journal inode, `hios_ext4_journal_reader_open` validates the complete logical extent map (bounded at 32,768 blocks) before reading the JBD2 superblock and comparing its `s_uuid` with ext4 filesystem `s_uuid`; it does not use ext4 `s_journal_uuid` for this binding. Every logical block must be mapped without holes, all data/extent-index blocks must be allocated, and extents beyond EOF or metadata aliases are rejected. `hios_ext4_journal_reader_read_block` exposes a callback for block-at-a-time scanner reads. The reader borrows caller workspace and assumes the backing image remains immutable during the scan. The generic hios_ext4_mount() probe remains non-journaled/read-only; FS-05 adds a distinct hios_ext4_mount_clean_journal()/hios_ext4_check_clean() path for empty, clean internal journals, plus explicit host-tested writer and recovery APIs. The running VFS TCB does not yet retain a sealed recovery snapshot.

The separate `hios_jbd2_scan_log` scans descriptor/data/revoke/commit records in a bounded ring. It validates transaction sequence, UUID/SAME_UUID tag binding, target block bounds, supported CRC32C checksums and wrap-around. The scanner accepts only REVOKE + checksum-v2 or checksum-v3; checksum-v1, JBD2 64-bit tags, async commit and fast commit are rejected. When the caller supplies a bounded `plan_entries` array, the scanner exports DATA and REVOKE candidate entries in log order. Entries from incomplete tails are removed; capacity/parser/I/O errors clear the whole output. A second bounded pass applies revoke semantics: DATA at or before the latest committed revoke for the same target is marked REVOKED; later DATA remains ACTIVE, including TID wrap-around.

For manifest scans, `validate_data_target` is mandatory. The ext4 callback requires DATA targets to be within the volume and currently allocated in the ext4 block bitmap. `hios_ext4_journal_reader_validate_manifest_targets` repeats DATA bitmap validation against the caller-owned array, verifies bounds, re-walks the internal journal inode map and rejects targets that alias the journal's own data or extent-index blocks. REVOKE entries are range-checked but are not required to be allocated. Ordinary ext4 metadata targets are not globally forbidden because committed JBD2 transactions may legitimately update them.

The candidate can now be checked by `hios_ext4_journal_reader_build_recovery_snapshot`: the helper rereads logical JBD2 block zero through the validated journal inode, reparses UUID binding, geometry, feature profile and CRC32C, performs a fresh bounded scan, rejects incomplete/limited scans, and compares every DATA/REVOKE field with the caller-owned candidate. It then reruns destination validation and emits a copied entry array plus a summary containing filesystem and journal UUIDs.

The validator rejects duplicate operations with the same target, transaction sequence and operation kind. DATA and REVOKE for the same target/sequence remain allowed; the same operation across distinct sequences remains allowed for JBD2 ordering.

This is still a read-only verified snapshot, not a replay engine. The bounded `hios_vfs_recovery_store` provides copy-in/copy-out storage in a dedicated RW/NX frame mapped only into the VFS TCB at `0x00611000`; Bootstrap removes its temporary zeroing mapping before service startup, and clients receive neither the frame capability nor a PTE there. A synthetic VFS startup probe tests copy/scrub behavior. A transport-neutral `hios_block_service_client` now converts the block-device read callback into bounded, sequenced Block Service READ requests, using a private staging buffer and fail-closed response/session handling. The hosted ext4/JBD2 integration test uses an actual READ-only Block Service grant and the direct-dispatch transport to scan a synthetic on-disk journal, build the verified snapshot and commit it to the VFS store; provider write/flush hooks fail closed. This validates a real `seL4_CallWithMRs` transport from the Bootstrap experiment to the isolated Block Service TCB, with a distinct READ-only session and badge `0xc10`. The adapter callback has not yet been moved into the isolated VFS TCB; that TCB still lacks the Block Service endpoint capability/session and continues to use its deterministic fixture backend at runtime. The store is not a cryptographic signature. The current DATA-target rule remains conservative and rejects data blocks allocated by an uncheckpointed transaction until committed bitmap updates can be interpreted.

## Explicit non-goals

This is not a writable filesystem. It does not:
- move the tested seL4 Call/shared-page adapter into the isolated VFS TCB, grant it only the READ endpoint/session in its CSpace, and route runtime ext4/JBD2 snapshot output into the VFS-private store;
- interpret committed bitmap updates so newly allocated DATA targets can be admitted safely;
- replay JBD2 transactions, prove idempotence and durable write/FLUSH ordering;
- write blocks or change inode/directory metadata;
- allocate/free blocks or update bitmaps;
- expose writable namespace operations;
- format an ext4 volume or run an offline checker;
- validate ext4 metadata checksums (metadata_csum remains rejected);
- access a physical storage device.

A writable mount remains prohibited until ext4 feature/checksum policy, J3 destination-block policy and revoke ordering, an immutable recovery authorization, replay correctness, write ordering/FLUSH semantics, allocator, formatter, offline checker and crash-injection gates are complete.

## Tests and exact-head validation

- The hosted adapter test covers sequenced multi-chunk reads, READ-only access, response validation, local volume bounds, wrong-badge denial and session revocation (20 checks). The ext4/JBD2 synthetic-image integration now reaches the snapshot builder through the Block Service dispatch path and then stores the verified result (ext4 read-only total: 1250 checks).
- Exact code checkpoint `8abaf016ed5e51e7aa85f27dc03ebc2111eceb1c`: Storage Host Core PASS with ASan/UBSan and CTest 14/14; ext4 readonly 1250 checks; adapter 20 checks; recovery store 23 checks. QEMU PASS: 10/10 cold starts, full timeout/rollback fault injection, private-frame client VM fault and READ-only Block Service adapter over a genuine `seL4_CallWithMRs`. UEFI marker expectation was updated afterwards; rerun pending on latest documentation/workflow head. The X64 formal-proof checkpoint was skipped.

- `hios-storage-ext4-profile-test`: superblock geometry/features plus internal/external journal reference parsing and malformed reference refusal.
- `hios-storage-ext4-readonly-test`: inode tables, extents, sparse files, directories, bitmap auditing, multi-group geometries, complete internal-journal coverage, holes/EOF bounds, unallocated data/index blocks, primary/backup metadata aliases, journal-size cap refusals, ext4-reader-to-JBD2-scanner integration, DATA-target bitmap validation and rejection of manifest targets that alias the internal journal extents.
- `hios-vfs-ext4-backend-test`: common namespace stat/open/read/opendir/readdir/close/unmount path on a synthetic image.
- `hios-jbd2-superblock-test`: JBD2 structure/UUID/geometry/features, CRC32C success for v2/v3, descriptor/data/revoke/commit scanner tests, wrap/sequence handling, incomplete tails, committed manifest export, capacity-failure cleanup, unsupported-feature refusal, latest-revoke selection, same-transaction revoke suppression and TID-wrap ordering.

Exact source checkpoint `261e56f42708e546f6b546f6120143633ec59ae6`: Storage Host Core passed ASan/UBSan and CMake/CTest **12/12**. Markers: ext4 profile `checks=38`, JBD2 `checks=185`, ext4/journal read-only `checks=1196`, VFS adapter `checks=25`. Resource Accounting and hosted-refinement workflow/lint passed; Python, QEMU and UEFI/OVMF were still running at this snapshot. X64 proof checkpoint was skipped. The full CI status is recorded in `docs/STATUS.md`.


## 2026-12-28 — VFS-owned Block Service ext4 probe

On exact source head `564f3d754d0c5aada37819fd97a64c6bc754c823`:

- The VFS TCB receives the Block Service endpoint at CSpace slot 7 with kernel-derived badge `0xd20`; its session has READ rights only. Root full-rights `0xb10` and root READ-only `0xc10` sessions remain distinct.
- VFS performs two 512-byte READ requests through `seL4_CallWithMRs` and invokes the actual HIOS `hios_ext4_probe()` within the VFS TCB. QEMU marker: `HIOS_VFS_EXT4_BLOCK_SERVICE_PROBE_PASS block_size=1024 fs_blocks=2 groups=1 reads=2 badge=0xd20 session_rights=READ`.
- QEMU [#52276735719](https://github.com/alexalxandrov/HIOS/actions/runs/52276735719): PASS — 10/10 cold boots, fixed child RX budget, runtime ext4 probe, Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52276735695](https://github.com/alexalxandrov/HIOS/actions/runs/52276735695): PASS — exact-source removable image, 10/10 OVMF cold boots, GOP readback of 588 pixels.
- Storage Host Core [#52276735654](https://github.com/alexalxandrov/HIOS/actions/runs/52276735654): PASS — ASan/UBSan, CMake/CTest 14/14; ext4 read-only 1250 checks, JBD2 185, VFS ext4 backend 25, recovery store 23.
- Resource Accounting [#52276735610](https://github.com/alexalxandrov/HIOS/actions/runs/52276735610) and Python [#52276735878](https://github.com/alexalxandrov/HIOS/actions/runs/52276735878): PASS. Hosted refinement lint [#52276735625](https://github.com/alexalxandrov/HIOS/actions/runs/52276735625): PASS; X64 proof checkpoint skipped.

The Block TCB provider is a four-sector RAM-only fixture that synthesizes a minimal ext4 superblock at LBA 2. It is **not a mountable filesystem image**. This proves the parser/transport boundary, not a mounted ext4 volume. VFS namespace still uses the deterministic fixture backend; no runtime JBD2 scan/recovery store population, journal replay, writable mount or physical storage access is claimed.
