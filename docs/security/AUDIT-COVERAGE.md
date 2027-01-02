## 2027-01-02 — VFS RPC client and File Manager output publication review

- Completed full immutable-baseline reads of `services/vfs/src/hios_vfs_rpc_client.c` (535 lines; blob `884e96a4bbd81360a91e2da8e2dec7f1b9f791a8`), `services/vfs/include/hios_vfs_rpc_client.h` (149; `68dab1ddf771338e87dda18d38eb2034c136c71d`) and `tests/c/hios_vfs_rpc_client_test.c` (477; `9c3a32bd6477aad164f73caf653f538fa055344d`).
- Re-read the complete immutable-baseline `services/vfs/src/hios_vfs_file_manager.c` (461 lines; `f7de5ca600ee1d8f1532ce55ff52f5ffe5996475`), previously carried forward as complete; this pass identified a borrowed-client output alias issue and updates inventory status to `CARRIED FORWARD - COMPLETE WITH FINDINGS`.
- Completed full reads of `services/vfs/include/hios_vfs_file_manager.h` (89 lines; `7e8fabc9fe134209d871b562f0f545b681165d03`) and `tests/c/hios_vfs_file_manager_test.c` (569 lines; `3f13ad9026b509bbb41cf860df86ad985d01045e`).
- Opened `HIOS-AUDIT-RPC-CLIENT-001` (P3 provisional): `invoke()` publishes filesystem status before STAT/OPEN/READ/OPENDIR/READDIR/WRITE/APPEND perform semantic payload validation. A malformed but generically valid response can return `BAD_ENVELOPE` after changing `operation_status_out`. PR #190 stages and publishes status only after semantic validation; exact-head Storage Host Core and Python passed, QEMU/OVMF in progress.
- Opened `HIOS-AUDIT-FILE-MANAGER-OUTPUT-001` (P3 provisional): `read_selected()` checked outputs against the manager object and each other, but not the borrowed RPC client; destination data or the initial zero count could overwrite the client object. PR #191 adds both checks and two byte-preservation tests; exact-head Storage Host Core (File Manager 143 checks, CTest 29/29, ASan/UBSan, fuzz smoke) and Python passed; QEMU/OVMF in progress.
- PR #189 VFS path/namespace alias remediation now passed all four workflows, including QEMU and 10/10 OVMF cold boots.
- **CSV-derived coverage after this entry:** 99 reviewed rows / 29,445 lines; 71 `CARRIED FORWARD - COMPLETE`, 14 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 170 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row discrepancy against the historical 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — VFS path/output and backend mount alias review

- Completed full immutable-baseline reads of `services/vfs/src/hios_vfs.c` (152 lines; blob `1742a8796802e66e2dd9da5f1938e0b0aff2bc0b`), `services/vfs/src/hios_vfs_fatfs_backend.c` (141; `c31696315e1619051d9d540e28abff2343fd20d1`), `services/vfs/include/hios_vfs.h` (71; `d79c842ffa01b49a25887993a6b9a4f5e7dbc9f8`), `services/vfs/include/hios_vfs_backends.h` (13; `076da46757ceb7631884fae513cc3c7909e94162`) and `services/vfs/include/hios_vfs_namespace.h` (245; `9823a5d858caf29546b92aff59a9eda6887df4ee`).
- Re-read the complete immutable-baseline `services/vfs/src/hios_vfs_namespace.c` (865 lines; `065d717492d777bfbfd41f6598aa8fffdafb2c25`), previously carried forward as complete. This pass found a contract/implementation mismatch and updates its inventory status to `CARRIED FORWARD - COMPLETE WITH FINDINGS`.
- Existing exact-blob PASS-1 records for `services/vfs/src/hios_vfs_ext2_backend.c` (163 lines) and `services/vfs/src/hios_vfs_internal.h` (51 lines) remain unchanged. Relevant alias test ranges in `tests/c/hios_vfs_test.c` were inspected; that test file is not claimed as a complete read in this entry.
- Opened `HIOS-AUDIT-VFS-PATH-ALIAS-001` (P3 provisional): VFS initialization and lookup outputs can overlap the borrowed Block descriptor, corrupting device state. `hios_vfs_read()` already rejects the destination in its ext2 layer; the VFS boundary is now made explicit and regression-covered.
- Opened `HIOS-AUDIT-VFS-NS-MOUNT-001` (P3 provisional): `hios_vfs_namespace_mount()` did not reject an operations table stored inside namespace memory, despite the public pairwise-disjointness contract. A later directory open can zero the retained ops table before invoking its callback.
- PR #189 adds Block-descriptor alias checks and ops-table/namespace overlap rejection, plus negative tests. Exact-head CI pending.
- **CSV-derived coverage after this entry:** 95 reviewed rows / 28,161 lines; 69 `CARRIED FORWARD - COMPLETE`, 12 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 174 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — ext2 VFS backend full-file review

- Completed the full immutable-baseline manual read of `services/vfs/src/hios_vfs_ext2_backend.c`: 163 lines, blob `d0753e1895861ec2d022ad7c7e1065f4e2a2091b`. Review note: [FS10-VFS-EXT2-BACKEND-COMPLETE-REVIEW-20270102.md](FS10-VFS-EXT2-BACKEND-COMPLETE-REVIEW-20270102.md).
- No standalone finding was opened at PASS-1 depth. The adapter is read-only, stages dirent output, validates child inode type and advances directory cursor only after successful validation.
- No dedicated ext2-backend-specific test source is inventoried; VFS namespace and GPT-to-ext2 mount integration tests provide indirect coverage.
- **CSV-derived coverage after this entry:** 90 reviewed rows / 27,539 lines; 67 `CARRIED FORWARD - COMPLETE`, 9 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 179 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — recovery capture API alias finding

- Completed full immutable-baseline reads of `services/vfs/src/hios_vfs_recovery_capture.c` (178 lines), `hios_vfs_recovery_capture.h` (26), `hios_vfs_recovery_store.h` (82) and `tests/c/hios_vfs_recovery_store_test.c` (174; already covered in the recovery test-suite entry). Review note: [FS10-RECOVERY-CAPTURE-ALIAS-COMPLETE-REVIEW-20270102.md](FS10-RECOVERY-CAPTURE-ALIAS-COMPLETE-REVIEW-20270102.md).
- Opened provisional P3 `HIOS-AUDIT-RECOVERY-CAPTURE-001`: invalid-argument and overlap rejection paths scrub output buffers before proving they are disjoint, and the overlap matrix omits nested reader workspace / Block descriptor pairs. This can mutate protected recovery state while returning `BAD_ARGUMENT`.
- PR #187 avoids scrubbing on invalid/overlapping argument ranges, validates the complete pairwise matrix and adds regression tests. Exact HEAD `12b500c95a81333a35193c72bfc79fb05558a5bb` passed Storage Host Core (4,008 recovery-store/capture checks, CTest 29/29, ASan/UBSan, 5,000-run fuzz smoke) and Python; QEMU/OVMF remain in progress.
- **CSV-derived coverage after this entry:** 89 reviewed rows / 27,376 lines; 66 `CARRIED FORWARD - COMPLETE`, 9 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 180 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — storage CMake/test image symlink finding

- Completed the full immutable-baseline read of `services/storage/CMakeLists.txt`: 226 lines, blob `546e67423238a98bc49b0bd59c268ebafb72b810`. Review note: [FS10-STORAGE-CMAKE-TEST-IMAGE-SYMLINK-COMPLETE-REVIEW-20270102.md](FS10-STORAGE-CMAKE-TEST-IMAGE-SYMLINK-COMPLETE-REVIEW-20270102.md).
- Opened `HIOS-AUDIT-TEST-EXT4-001` (P2 provisional): CTest uses predictable image paths in shared `/tmp`; the image exporter uses `fopen(path, "wb")`, follows a pre-existing symlink and truncates its target. The offline utility's later `O_NOFOLLOW` does not mitigate the producer-side write.
- Required remediation: isolated per-build/test image directory, exclusive no-follow image creation, matching producer/consumer paths and a symlink-target-preservation test.
- PR #188 implements this fix and adds a regression that checks the symlink target remains unchanged. Exact-head CI is pending.
- **CSV-derived coverage after this entry:** 73 reviewed rows / 23,602 lines; 51 `CARRIED FORWARD - COMPLETE`, 8 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 196 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row discrepancy against the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — recovery replay and offline ext4 tool full-file review

- Completed full immutable-baseline reads of `services/vfs/src/hios_vfs_recovery_replay.c` (242 lines), `services/vfs/include/hios_vfs_recovery_replay.h` (51), `tests/c/hios_vfs_recovery_store_test.c` (174) and `tools/hios_ext4_offline.c` (649). Combined note: [FS10-RECOVERY-REPLAY-AND-OFFLINE-TOOL-COMPLETE-REVIEW-20270102.md](FS10-RECOVERY-REPLAY-AND-OFFLINE-TOOL-COMPLETE-REVIEW-20270102.md).
- Replay implementation uses ordered durable barriers and revalidates the fresh journal snapshot before writes. The current recovery-store test does not directly exercise the full replay path or its crash/failure boundaries; this remains a release-qualification gap.
- Offline recovery uses `fdatasync` barriers and an `O_NOFOLLOW` regular-file check, but assumes no concurrent external mutation of the image; no file lock/private snapshot is taken. This is recorded as an operational assumption, not a confirmed exploit.
- No standalone security finding was opened from these four files at PASS-1 depth.
- **CSV-derived coverage after this entry:** 85 reviewed rows / 26,864 lines; 64 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 184 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — Block service host test full-file review

- Completed the full immutable-baseline manual read of `tests/c/hios_block_service_test.c`: 366 lines, blob `42cec5ba5c32bb91253443307b06bf9b2c4ea11b`. Review note: [FS10-BLOCK-SERVICE-TEST-COMPLETE-REVIEW-20270102.md](FS10-BLOCK-SERVICE-TEST-COMPLETE-REVIEW-20270102.md).
- The test covers rights, badge/session binding, replay, range confinement, staging alias, write/flush durability, torn writes, device removal and fail-closed timeout quarantine. It is a host callback simulation, not live provider cancellation/quiescence qualification.
- No standalone test-code finding was opened. `HIOS-AUDIT-IPC-001` remains OPEN; live seL4 IPC and supervisor-confirmed provider quiescence are separate gates.
- **CSV-derived coverage after this entry:** 81 reviewed rows / 25,748 lines; 60 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 188 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — Block service public API header full-file review

- Completed the full immutable-baseline manual read of `services/storage/include/hios_block_service.h`: 190 lines, blob `0ef73b4c1207356f64c75902fde7ca07ac5575b4`. Review note: [FS10-BLOCK-SERVICE-API-HEADER-COMPLETE-REVIEW-20270102.md](FS10-BLOCK-SERVICE-API-HEADER-COMPLETE-REVIEW-20270102.md). Inspected the matching implementation's initialization generation bound.
- No standalone finding was opened from the header at PASS-1 depth. It explicitly documents synchronous serialized provider callbacks, quarantine on timeout/reset, retained staging buffers until quiescence, badge-bound sessions and disjoint memory ranges.
- **CSV-derived coverage after this entry:** 80 reviewed rows / 25,382 lines; 59 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 189 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — FatFs public API header full-file review

- Completed the full immutable-baseline manual read of `services/storage/include/hios_fatfs.h`: 95 lines, blob `6e83499a7b95f1afc5f3c96096bfeb48227b42dc`. Review note: [FS10-FATFS-API-HEADER-COMPLETE-REVIEW-20270102.md](FS10-FATFS-API-HEADER-COMPLETE-REVIEW-20270102.md).
- No standalone finding was opened from the header. It explicitly documents serialized single-volume use, borrowed Block callback context and buffer-overlap constraints.
- **CSV-derived coverage after this entry:** 79 reviewed rows / 25,192 lines; 58 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 190 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — storage regression test suite full-file review

- Completed full immutable-baseline reads of five storage tests: `hios_ext2_test.c` (209 lines), `hios_ext4_format_test.c` (343), `hios_fatfs_test.c` (424), `hios_storage_mount_test.c` (151) and `hios_storage_test.c` (134). Combined review note: [FS10-STORAGE-REGRESSION-TESTS-COMPLETE-REVIEW-20270102.md](FS10-STORAGE-REGRESSION-TESTS-COMPLETE-REVIEW-20270102.md).
- Baseline test gaps corroborate the ext2 allocation/metadata finding, formatter alias finding, and GPT CRC-collision / partition-selection TOCTOU findings. PRs #184-#186 add separate regression cases; those are post-baseline remediation tests, not baseline review coverage.
- FatFs test coverage was reviewed without opening a standalone test-code finding.
- **CSV-derived coverage after this entry:** 78 reviewed rows / 25,097 lines; 57 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 191 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — ext4 public API header full-file review

- Completed the full immutable-baseline manual read of `services/storage/include/hios_ext4.h`: 460 lines, blob `b6da95a66ae134dc84c6faac72e33589fa915887`. Review note: [FS10-EXT4-API-HEADER-COMPLETE-REVIEW-20270102.md](FS10-EXT4-API-HEADER-COMPLETE-REVIEW-20270102.md).
- No new standalone finding was opened from the header. The missing formatter argument non-overlap contract is part of `HIOS-AUDIT-EXT4-FORMAT-001`; other ext4/JBD2 implementation findings remain separate.
- **CSV-derived coverage after this entry:** 73 reviewed rows / 23,836 lines; 52 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 196 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — JBD2 public API header full-file review

- Completed the full immutable-baseline manual read of `services/storage/include/hios_jbd2.h`: 204 lines, blob `b587827726cb3269a57dd2a057dc1f1d29b08410`. Review note: [FS10-JBD2-API-HEADER-COMPLETE-REVIEW-20270102.md](FS10-JBD2-API-HEADER-COMPLETE-REVIEW-20270102.md).
- No standalone finding was opened from the header at PASS-1 depth. It explicitly distinguishes structural parsing, checksum scope, candidate plans and replay authorization; the ext4/JBD2 alias finding remains separate.
- **CSV-derived coverage after this entry:** 72 reviewed rows / 23,376 lines; 51 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 197 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — storage mount API header full-file review

- Completed the full immutable-baseline manual read of `services/storage/include/hios_storage.h`: 29 lines, blob `ba7d2711d251ab9f6ff86bec95a979ef4d358a49`. Review note: [FS10-STORAGE-API-HEADER-COMPLETE-REVIEW-20270102.md](FS10-STORAGE-API-HEADER-COMPLETE-REVIEW-20270102.md).
- No standalone finding was opened from the API header; GPT and ext2 trust-boundary findings remain tracked separately.
- **CSV-derived coverage after this entry:** 71 reviewed rows / 23,108 lines; 50 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 198 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — GPT partition-selection TOCTOU finding

- Further review of baseline `hios_gpt_get_partition()` identified `HIOS-AUDIT-GPT-002`: it calls the full GPT validator and then rereads the primary partition array without revalidating the second-read bytes. Mutable media can therefore change the selected partition after validation.
- Addendum: [FS10-GPT-GET-PARTITION-TOCTOU-20270102.md](FS10-GPT-GET-PARTITION-TOCTOU-20270102.md).
- PR #186 now preserves the validated primary array in workspace and consumes that snapshot in `hios_gpt_get_partition()`. A callback-driven test mutates on-disk primary entries after backup-array validation and requires the API to return the original validated extent. Exact-head CI is pending for this updated commit.
- This is a separate OPEN finding from `HIOS-AUDIT-GPT-001` (CRC32 collision between different primary/backup arrays).

---
## 2027-01-02 — Block public API header full-file review

- Completed the full immutable-baseline manual read of `services/storage/include/hios_block.h`: 48 lines, blob `4bd8335c944c9f0cb1122542b34dcc40478e823a`. Review note: [FS10-BLOCK-API-HEADER-COMPLETE-REVIEW-20270102.md](FS10-BLOCK-API-HEADER-COMPLETE-REVIEW-20270102.md).
- No standalone finding was opened at PASS-1 depth. The public contract is read-only and explicitly forbids destination overlap with the device descriptor.
- **CSV-derived coverage after this entry:** 70 reviewed rows / 23,079 lines; 49 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 199 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — ext2 public API header full-file review

- Completed the full immutable-baseline manual read of `services/storage/include/hios_ext2.h`: 102 lines, blob `1d65a15346ee9a4bc036481b051bf2d50b761d21`. Review note: [FS10-EXT2-API-HEADER-COMPLETE-REVIEW-20270102.md](FS10-EXT2-API-HEADER-COMPLETE-REVIEW-20270102.md).
- No new standalone finding was opened from the API header. `HIOS-AUDIT-EXT2-001` remains an implementation-level finding and is tracked separately.
- **CSV-derived coverage after this entry:** 69 reviewed rows / 23,031 lines; 48 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 200 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — bounded Block read primitive full-file review

- Completed the full immutable-baseline manual read of `services/storage/src/hios_block.c`: 64 lines, blob `bb00ae4d5e956dfd50d2ef9f5539ed0b0339df43`; inspected the 48-line public header. Review note: [FS10-BLOCK-READ-PRIMITIVE-COMPLETE-REVIEW-20270102.md](FS10-BLOCK-READ-PRIMITIVE-COMPLETE-REVIEW-20270102.md).
- No standalone finding was opened at PASS-1 depth. The API bounds transfer geometry, LBA range and destination capacity and rejects destination overlap with the device descriptor. Driver context ownership/aliasing remains caller-specific.
- **CSV-derived coverage after this entry:** 68 reviewed rows / 22,993 lines; 47 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 201 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — GPT-to-ext2 mount bridge full-file review

- Completed the full immutable-baseline manual read of `services/storage/src/hios_storage.c`: 44 lines, blob `3f992603ed14628461ff23d473671add835defda`. Review note: [FS10-STORAGE-MOUNT-BRIDGE-COMPLETE-REVIEW-20270102.md](FS10-STORAGE-MOUNT-BRIDGE-COMPLETE-REVIEW-20270102.md).
- No standalone finding was opened at PASS-1 depth. The bridge delegates GPT and ext2 trust-boundary validation to their dedicated components; their OPEN findings remain separate.
- **CSV-derived coverage after this entry:** 67 reviewed rows / 22,929 lines; 46 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`; 202 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — GPT validator full-file review and OPEN finding

- Completed the full immutable-baseline manual read of `services/storage/src/hios_gpt.c`: 321 lines, blob `1f88f8e85bcc209a44c876a7fe47e0eb8ab243aa`. Review note: [FS10-GPT-VALIDATOR-COMPLETE-REVIEW-20270102.md](FS10-GPT-VALIDATOR-COMPLETE-REVIEW-20270102.md). Inspected the 134-line `tests/c/hios_storage_test.c` as corroborating context.
- Opened `HIOS-AUDIT-GPT-001` (P2 provisional): primary and backup GPT entry arrays are validated independently by CRC32 but never compared byte-for-byte. A deliberately constructed CRC32 collision allows different valid partition arrays to pass.
- PR #186 adds bounded byte-for-byte backup-array comparison, preserves the validated primary-array snapshot for partition selection, and adds deterministic CRC-collision and media-mutation regression tests. Exact HEAD `952336aa7e824939b56108616455ac5157008f30` passed Storage Host Core (26 GPT/storage checks, CTest 29/29, ASan/UBSan, 5,000-run fuzz smoke), Python, 10/10 cold QEMU boots and 10/10 UEFI/OVMF cold boots. Both findings remain OPEN pending owner review/disposition.
- **CSV-derived coverage after this entry:** 66 reviewed rows / 22,885 lines; 44 `CARRIED FORWARD - COMPLETE`, 7 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 15 `PASS 1 - manual read; no sign-off`; 203 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved four-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — FatFs read-only adapter full-file review

- Completed the full immutable-baseline manual read of `services/storage/src/hios_fatfs.c`: 308 lines, blob `24c4dae5284fd31a643c24027280332ad4f31ac8`. Review note: [FS10-FATFS-READONLY-ADAPTER-COMPLETE-REVIEW-20270102.md](FS10-FATFS-READONLY-ADAPTER-COMPLETE-REVIEW-20270102.md).
- Inspected the 424-line `tests/c/hios_fatfs_test.c` as corroborating integration context. No standalone finding was opened at PASS-1 depth; this does not audit upstream FatFs internals or the diskio implementation.
- **CSV-derived coverage after this entry:** 65 reviewed rows / 22,564 lines; 44 `CARRIED FORWARD - COMPLETE`, 6 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 15 `PASS 1 - manual read; no sign-off`; 204 rows remain `NOT REVIEWED` out of 269 CSV rows. The unresolved 4-row difference from the earlier 273-candidate count remains open.
- Full-file PASS-1 reading is not security sign-off. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — inventory reconciliation and ext4 formatter review

- Completed the full immutable-baseline manual read of `services/storage/src/hios_ext4_format.c`: 358 lines, blob `b30d495970bf9d081d068dad53927201745b530a`. Review note: [FS10-EXT4-FORMATTER-COMPLETE-REVIEW-20270102.md](FS10-EXT4-FORMATTER-COMPLETE-REVIEW-20270102.md). Inventory status is `CARRIED FORWARD - COMPLETE WITH FINDINGS` for lines `1-358`.
- Opened provisional P3 `HIOS-AUDIT-EXT4-FORMAT-001`: formatter argument ranges are not checked for overlap. In particular, UUID/workspace aliasing lets the blank-target preflight overwrite a previously validated UUID before it is written to the filesystem and journal superblocks; output-pointer aliasing can mutate the UUID or device before validation.
- **Authoritative counts from the checked-in CSV on this audit branch:** 269 inventory rows, of which 64 have full-file PASS-1 coverage (44 `CARRIED FORWARD - COMPLETE`, 6 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, 14 `PASS 1 - manual read; no sign-off`) totalling **22,256 lines**; 205 rows remain `NOT REVIEWED`; no partial rows are recorded.
- **Inventory discrepancy:** several earlier coverage entries state 273 candidates and 67/66 reviewed files. Those totals do not match the current CSV (269 rows, 64 reviewed). The 4-row / 3-file discrepancy is not yet reconciled against the immutable Git tree; use the CSV-derived counts above only as inventory coverage, not as proof the candidate universe is complete. A tree-to-inventory reconciliation remains required.
- Complete-file PASS-1 coverage is not an audit sign-off. The 6 `COMPLETE WITH FINDINGS` files retain OPEN findings. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — ext2 backend full-file read and OPEN finding

- Completed the full immutable-baseline manual read of `services/storage/src/hios_ext2.c`: 669 lines, exact blob `0ce66eddd0a706192b14ec6bb668dde8d443fe88`. Inventory status is `CARRIED FORWARD - COMPLETE WITH FINDINGS` for lines `1-669`.
- Review note: [FS10-EXT2-COMPLETE-REVIEW-20270102.md](FS10-EXT2-COMPLETE-REVIEW-20270102.md).
- Opened `HIOS-AUDIT-EXT2-001` (P2 provisional): ext2 inode reads do not enforce inode allocation; direct/indirect block pointers do not enforce block allocation or metadata exclusion; the group descriptor inode-table pointer is only range-checked. The GPT-to-ext2 storage mount and VFS ext2 adapter make this more than an isolated parser helper, although ext2 remains an optional experimental backend.
- PR #184 adds group-layout, inode/block bitmap and sparse-super backup-region validation, rejects unmodeled `RESIZE_INODE`, and adds read/indirect/GPT/VFS regression fixtures. Exact HEAD `fd8f55238c1ffbd1eb0905c0d536755ee76de3be` passed Storage Host Core, host Python, native QEMU and UEFI/OVMF workflows; the latter completed 10/10 independent cold boots. The finding remains OPEN pending owner review/disposition; CI success alone does not close it.
- **Updated cumulative immutable-baseline coverage:** 67 complete-file manual reads / 33,806 lines; 0 partial files; 206 of 273 candidates remain without baseline review coverage.
- `CARRIED FORWARD - COMPLETE WITH FINDINGS` means full-file manual read at PASS-1 depth with an OPEN finding, not `AUDIT COMPLETE`. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — repository inventory reconciliation

- Recomputed aggregate coverage directly from the immutable-baseline CSV after the latest parser/test checkpoints. The inventory now contains **66 full-file baseline reads / 33,137 source lines**, consisting of 46 `CARRIED FORWARD - COMPLETE`, 6 `CARRIED FORWARD - COMPLETE WITH FINDINGS`, and 14 `PASS 1 - manual read; no sign-off` entries.
- **207 of 273 candidates remain `NOT REVIEWED`**. There are no remaining partially covered files in the current inventory.
- `PASS 1 - manual read; no sign-off` and `CARRIED FORWARD - COMPLETE` are evidence of reading coverage only. They do not indicate a security sign-off. `COMPLETE WITH FINDINGS` explicitly retains open findings. FS-10 remains OPEN; no residual risk is owner-dispositioned.
- This is owner-directed AI-assisted self-review, not independent third-party assurance, certification or formal verification.

---
## 2027-01-02 — FS-10 inventory reconciliation and HID-over-I2C parser

- Completed the full 570-line baseline manual read of `services/input/src/hios_input_i2c_hid.c`, blob `5f59e14c100a8fba055ddd1b2128afa8080af257`; inventory now records lines `1-570` as `CARRIED FORWARD - COMPLETE`. Review note: [FS10-I2C-HID-PARSER-COMPLETE-REVIEW-20270102.md](FS10-I2C-HID-PARSER-COMPLETE-REVIEW-20270102.md).
- No standalone security finding was opened at PASS-1 depth. `hios_i2c_hid_parse_input_packet()` clears `view_out` before packet validation; explicit non-aliasing documentation or overlap rejection is a follow-up because direct untrusted pointer reachability was not established.
- Reconciled the immutable-baseline CSV after completing the ext4 writer and HID parser: **66 complete manual reads / 33,137 lines; 0 partial files; 207/273 candidates still without baseline coverage**. All 66 previously touched candidates are now represented as complete file reads at PASS-1 depth. Six of those complete files have OPEN findings; complete read does not mean security sign-off.
- FS-10 remains OPEN. This remains owner-directed AI-assisted self-review, not independent third-party assurance. No residual risk is owner-dispositioned and no file is marked `AUDIT COMPLETE`.

---
## 2027-01-02 — ext4 write-test harness full-file manual read completed

- Completed the remaining baseline ranges in `tests/c/hios_ext4_write_test.c`; the inventory now records the complete 2,076-line file, blob `c787f87c82999e2883d33efe58060c34c3f2899b`, as `CARRIED FORWARD - COMPLETE`.
- Review note: [FS10-EXT4-WRITE-TEST-COMPLETE-REVIEW-20270102.md](FS10-EXT4-WRITE-TEST-COMPLETE-REVIEW-20270102.md). It records the deterministic durable-image model, COW/recovery assertions, 7 FLUSH and 19 write-boundary fault matrices, VFS RPC integration, selected alias tests and hardware-model limitations.
- No new standalone finding was opened from the test harness at PASS-1 depth. Its alias tests are selected cases only and do not replace implementation-level pairwise buffer-range validation.
- **Updated cumulative immutable-baseline coverage:** 65 unique complete-file manual reads / 32,567 lines; 1 partial file / 466 inspected lines; 207 of 273 candidates remain without baseline review. Thus 66/273 candidates have some recorded coverage; total inspected line coverage is 33,033.
- `CARRIED FORWARD - COMPLETE` means full-file manual read at PASS-1 depth, not `AUDIT COMPLETE`. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — ext4 writer full-file read and OPEN finding

- Completed the full immutable-baseline manual read of `services/storage/src/hios_ext4_write.c`: 2,492 lines, exact blob `305e0af4cb322f6c6c2a2fed69330f5b4b64f896`. Inventory status is `CARRIED FORWARD - COMPLETE WITH FINDINGS` for lines `1-2492`.
- Review note: [FS10-EXT4-WRITE-COMPLETE-REVIEW-20270102.md](FS10-EXT4-WRITE-COMPLETE-REVIEW-20270102.md).
- Opened `HIOS-AUDIT-EXT4-002` (P2, OPEN): `hios_ext4_journal_commit_blocks()` clears `result` before validation and does not enforce pairwise disjointness between result, descriptor/plan/workspace ranges and ordered/metadata payload buffers. A result↔metadata-payload alias can alter bytes that are subsequently journaled. Direct app-controlled pointer injection is not established; the impact is persistent corruption from a faulty trusted internal caller.
- PR [#183](https://github.com/alexalxandrov/HIOS/pull/183) contains a bounded pairwise range validator and direct result↔payload and payload↔workspace tests. The exact-head Storage Host Core run first exposed an unused local under `-Werror`; that declaration was removed and CI is rerunning. No remediation is accepted until exact-head tests pass.
- **Updated cumulative immutable-baseline coverage:** 64 unique complete-file manual reads / 30,491 lines; 2 partial files / 687 inspected lines; 207 of 273 candidates remain without baseline review. Thus 66/273 candidates have at least some recorded coverage; total inspected line coverage is 31,178.
- `CARRIED FORWARD - COMPLETE WITH FINDINGS` means full-file manual read at PASS-1 depth with an OPEN finding, not `AUDIT COMPLETE`. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — ext4 backend full-file read and OPEN finding

- Completed the full immutable-baseline manual read of `services/storage/src/hios_ext4.c`: 2,213 lines, exact blob `233e937581bd52e32afe4597d76312b16f70df66`. Inventory status is now `CARRIED FORWARD - COMPLETE` for lines `1-2213`.
- Review note: [FS10-EXT4-COMPLETE-REVIEW-20270102.md](FS10-EXT4-COMPLETE-REVIEW-20270102.md).
- Opened `HIOS-AUDIT-EXT4-001` (P2): the ordinary ext4 inode/file-read path does not enforce inode bitmap allocation, data-block bitmap allocation or reserved metadata exclusion. Existing journal-specific validation does not protect ordinary VFS reads. Confirmed the bypass is still present on main commit `114737441ed190e5a662ea7a3104e7e83066eb5e` (ext4 blob `8c0ec54530cff8b3c4c23f61de76e689e2983844`).
- This finding is distinct from journal replay destinations, which must retain their specific metadata-target semantics. No code remediation or regression validation is claimed yet.
- **Updated cumulative immutable-baseline coverage:** 63 unique complete-file manual reads / 27,999 lines; 3 partial files / 1,113 inspected lines; 207 of 273 candidates remain without baseline review. Thus 66/273 candidates have at least some recorded coverage; total inspected line coverage is 29,112.
- `CARRIED FORWARD - COMPLETE` means full-file manual read at PASS-1 depth, not `AUDIT COMPLETE`. FS-10 remains OPEN; no residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — JBD2 journal scanner full-file manual read completed

- Completed the remaining baseline ranges `services/storage/src/hios_jbd2.c:1-66` and `279-316` (98 additional lines). Inventory now records exact blob `36a8ccd77ba1ad0a0159a5766d62a9dfe3e98e6d`, all lines `1-922`, status `CARRIED FORWARD - COMPLETE`.
- Review note: [FS10-JBD2-COMPLETE-REVIEW-20270102.md](FS10-JBD2-COMPLETE-REVIEW-20270102.md). The note records the supported journal profile, bounded scanner/plan contract, checksum and ring helpers, and limits. It is a full-file manual read, not a security sign-off.
- No new standalone finding was opened at PASS-1 manual-triage depth. The scanner rejects unsupported fast-commit in its actual scan profile and is not a replay engine. The broader ext4/JBD2/Block recovery path remains subject to separate review.
- **Updated immutable-baseline coverage:** 62 unique complete-file manual reads / 25,786 lines; 4 partial files / 2,504 inspected lines; 207 of 273 candidates remain without baseline review. Thus 66/273 candidates have some recorded coverage; total inspected line coverage is 28,290.
- `CARRIED FORWARD - COMPLETE` means full-file manual read at PASS-1 depth only, not `AUDIT COMPLETE`. FS-10 remains OPEN; no file has final security sign-off or owner risk disposition. No new compiler/static-analysis/sanitizer/fuzz/QEMU/OVMF/physical-storage validation is claimed.
- This remains owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — Bootstrap main.c full-file manual read completed

- Immutable baseline: `b79d382154677981e5ee42853df8c84082500dd1`; tree `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`.
- Completed the two remaining ranges `bootstrap/src/main.c:1-819` and `1161-1380` (1,039 additional lines). The inventory now records the exact baseline blob `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`, all lines `1-9510`, and status `CARRIED FORWARD - COMPLETE`.
- Consolidated review note: [FS10-BOOTSTRAP-MAIN-COMPLETE-REVIEW-20270102.md](FS10-BOOTSTRAP-MAIN-COMPLETE-REVIEW-20270102.md). Earlier range-specific notes retain the detailed observations and limitations.
- No new standalone finding was opened from the last two ranges at PASS-1 manual-triage depth. Existing OPEN `HIOS-AUDIT-IPC-001` remains corroborated by synchronous Block calls without local cancellation. The initial child READY/fault `seL4_Recv` waits remain a test-harness liveness limitation.
- **Updated immutable-baseline coverage:** 61 unique complete-file manual reads / 24,864 lines; 5 partial files / 3,322 inspected lines; 207 of 273 candidates remain without baseline review. Thus 66/273 candidates have at least some recorded coverage; total inspected lines are 28,186.
- `CARRIED FORWARD - COMPLETE` means the file was read in full at PASS-1 source-review depth; it does not mean `AUDIT COMPLETE` or final security sign-off. No file has final sign-off, no risks are owner-dispositioned, and no new compiler/static-analysis/sanitizer/fuzz/QEMU/OVMF/physical-hardware validation is claimed.
- FS-10 remains **OPEN**. This is owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-02 — Bootstrap child-isolation and framebuffer-path review

- Added 1,910 exact baseline lines from `bootstrap/src/main.c:7601-9510`, blob `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`.
- Review note: [FS10-BOOTSTRAP-MAIN-RANGES-7601-9510-REVIEW-20270102.md](FS10-BOOTSTRAP-MAIN-RANGES-7601-9510-REVIEW-20270102.md).
- The reviewed range covers child CSpace/TCB setup, separate-VSpace tests, capability sealing/W^X probes, framebuffer Untyped carving and UC/NX mapping, debug readback and root-task startup. The early child READY/fault `seL4_Recv` calls remain a documented prototype liveness limitation.
- No new standalone finding was opened at PASS-1 depth. No new build, static-analysis, sanitizer, fuzz, QEMU, OVMF or hardware validation is claimed.
- **Updated cumulative partial coverage:** 6 files / 11,793 inspected lines; 60 unique complete files / 15,354 lines; 207 candidates remain without baseline review. 66/273 candidates have some recorded coverage. `bootstrap/src/main.c` remains PARTIAL; lines 1–819 and 1161–1380 are not yet recorded as reviewed.
- FS-10 remains OPEN; no file is marked `AUDIT COMPLETE`, no risk is owner-dispositioned, and this remains owner-directed AI-assisted self-review rather than independent third-party assurance.

---
## 2027-01-02 — Bootstrap Display and Block service-path review

- Added 1,245 exact baseline lines from `bootstrap/src/main.c:6356-7600`, blob `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`.
- Review note: [FS10-BOOTSTRAP-MAIN-RANGES-6356-7600-REVIEW-20270102.md](FS10-BOOTSTRAP-MAIN-RANGES-6356-7600-REVIEW-20270102.md).
- The reviewed path includes the bounded Display notification protocol, Block service construction/capability grants, Block request transport, VFS read-only integration and rollback. The synchronous Block `seL4_CallWithMRs` path is corroborating evidence for the existing OPEN `HIOS-AUDIT-IPC-001`, not a separately counted finding.
- No new standalone finding was opened at PASS-1 depth. No additional build, static-analysis, sanitizer, fuzz, QEMU, OVMF or hardware validation is claimed.
- **Updated cumulative partial coverage:** 6 files / 9,883 inspected lines; 60 unique complete files / 15,354 lines; 207 candidates remain without baseline review. 66/273 candidates have at least some recorded coverage. `bootstrap/src/main.c` is still PARTIAL.
- FS-10 remains OPEN; no file is marked `AUDIT COMPLETE`, no risk is owner-dispositioned, and this remains owner-directed AI-assisted self-review rather than independent third-party assurance.

---
## 2027-01-02 — Additional Bootstrap main.c lifecycle and rollback ranges

- Added 148 exact baseline lines from `bootstrap/src/main.c`: `2796-2814` (Supervisor transition-policy check), `3671-3797` (journal-aware service dispatch and grouped Block volume-frame allocation/mapping/rollback), and `4599-4600` (VSpace cleanup declaration). Baseline blob remains `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`.
- Review note: [FS10-BOOTSTRAP-MAIN-RANGES-2796-2814-3671-3797-4599-4600-REVIEW-20270102.md](FS10-BOOTSTRAP-MAIN-RANGES-2796-2814-3671-3797-4599-4600-REVIEW-20270102.md).
- No new standalone finding was opened at PASS-1 depth. No new build, static-analysis, sanitizer, fuzz, emulator or hardware validation is claimed. The file remains PARTIAL.
- **Updated cumulative partial coverage:** 6 files / 8,638 inspected lines. Across the immutable baseline, 60 files / 15,354 lines have complete-file manual reads, 6 files / 8,638 inspected partial lines, and 207 candidates remain without baseline review. FS-10 remains OPEN; no file is marked `AUDIT COMPLETE`.

---
## 2027-01-02 — Bootstrap main.c partial baseline review

- Immutable baseline remains `b79d382154677981e5ee42853df8c84082500dd1`; tree `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`.
- Added 656 exact baseline lines from `bootstrap/src/main.c:1763-2418`, blob `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac` (the file is 436,648 bytes / 9,510 lines).
- Review note: [FS10-BOOTSTRAP-MAIN-RANGE-1763-2418-REVIEW-20270102.md](FS10-BOOTSTRAP-MAIN-RANGE-1763-2418-REVIEW-20270102.md). The existing Bootstrap main.c entry remains PARTIAL; this update does not mark the complete file reviewed.
- The inspected range covers i8042 port authority, bounded input timestamp conversion, BootInfo Untyped selection and physical-range exclusion helpers, parent CSpace slot selection, child CSpace checks, and service slot layout assertions. Contextual caller reads are not counted as additional line coverage.
- No new standalone finding was opened at PASS-1 manual-triage depth. No static-analysis, compiler/sanitizer, fuzz, QEMU, OVMF or physical Target 001 run is claimed by this partial review.
- **Updated immutable-baseline coverage:** 60 unique complete files / 15,354 lines; 6 partial files / 11,793 inspected lines; 207 candidates remain without baseline review. Thus 66/273 candidates have at least some recorded coverage.
- No file is marked `AUDIT COMPLETE`; no risk is owner-dispositioned. FS-10 remains **OPEN** and this remains owner-directed AI-assisted self-review, not independent third-party assurance.

---
## 2027-01-01 — complete baseline review: clock source and deadline queue

- Immutable baseline remains `b79d382154677981e5ee42853df8c84082500dd1`; inventory denominator remains 273 candidates / 3,802,800 bytes.
- Added four unique complete-file reads / 467 lines: `bootstrap/child/hios_clock_source.c` (120), `bootstrap/child/hios_deadline_queue.c` (181), `bootstrap/include/hios_deadline_queue.h` (88), and `bootstrap/include/hios_clock_source.h` (78). Exact blob SHAs, byte counts, reviewed ranges, reviewer and date are recorded in the immutable-baseline CSV.
- Review note: `FS10-CLOCK-DEADLINE-REVIEW-20270101.md`.
- No new finding was opened. The reviewed code explicitly assumes single-threaded/single-writer ownership; these components do not provide cross-TCB synchronization and do not establish that expiry proves process quiescence.
- **Updated baseline coverage:** 60 unique complete files / 15,354 lines; 6 partial files / 8,490 inspected lines; 207 files have no baseline review coverage. Therefore 66/273 candidates have at least some recorded review coverage. This remains initial manual triage only.
- No file is marked `AUDIT COMPLETE`; no owner disposition or independent audit is claimed. FS-10 remains **OPEN**.

# FS-10 owner-directed AI review assignment — 2026-12-31

The project owner assigned ChatGPT GPT-6 as the available reviewer. This is an AI-assisted technical self-review, not an independent third-party audit. Review scope is not reduced. The governing protocol is [FS10-AI-LED-REVIEW-PROTOCOL-20261231.md](FS10-AI-LED-REVIEW-PROTOCOL-20261231.md).

- Immutable assignment baseline: `b79d382154677981e5ee42853df8c84082500dd1`; tree `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`.
- Audit branch: `audit/fs10-ai-led-20261231`.
- The 2026-12-30 266-candidate inventory is historical; it was refreshed against the exact baseline above to 273 candidates / 3,802,800 bytes.
- The initial checkpoint count of 10 complete-file reads / 1,931 lines is historical; see the current exact-blob reconciliation below for the updated inventory totals.
- FS-10 remains OPEN. No file has final security sign-off; owner acceptance and residual-risk disclosure remain mandatory.

---


## 2026-12-31 — current immutable-baseline coverage reconciliation

- **Baseline:** `b79d382154677981e5ee42853df8c84082500dd1`; tree `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`.
- **Inventory:** `REPOSITORY-AUDIT-INVENTORY-FS10-B79D382-20261231.csv`, blob `02020f1b7bf9b2e34fad2f3d1f7818bf02d59abd`; 273 candidate files / 3,802,800 bytes.
- **Complete-file review:** 56 unique files / 14,887 lines. This consists of 10 direct baseline reads (1,931 lines) plus 46 exact-blob carry-forward files (12,956 lines; 41 with no recorded finding and 5 with findings). The same file is never counted twice.
- **Partial review:** 6 files / 7,834 explicitly inspected line ranges. This is the sum of inclusive ranges in the inventory, not the total length of those six files.
- **Not reviewed:** 211 files. Therefore 62 of 273 candidates have at least some recorded review coverage; 211 remain without baseline review.
- The previous 10-file / 1,931-line summary below is retained as a dated checkpoint snapshot, not the current total. Complete-file PASS 1 and byte-identical carry-forward statuses are initial review evidence only; they are not final security sign-off.
- Additional partial review: `bootstrap/src/main.c:820-1160` at baseline blob `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac`; 341 lines. See `FS10-BOOTSTRAP-CHILD-VSPACE-PARTIAL-REVIEW-20261231.md`. This updates the partial-line total only; `main.c` remains partial and no new finding is claimed.
- Additional complete-file review: `bootstrap/child/payload.c`, blob `25707b627914c82f2a67e0fb5e60da864eee849f`, 1,083 lines. See `FS10-BOOTSTRAP-CHILD-PAYLOAD-REVIEW-20261231.md`. It corroborates existing IPC-001 (synchronous child→VFS Call) and opens no new finding; the file remains initial triage, not security sign-off.
- Additional complete-file review: `bootstrap/child/hios_vfs_service.c`, blob `efe5827f356e7a5149eb95055ee81aa333d468c3`, 441 lines. See `FS10-VFS-SERVICE-LIFECYCLE-REVIEW-20261231.md`. It documents the fixed two-client/finite-loop implementation boundary for PM-3/PM-5; it opens no new security finding.
- Additional complete-file review: `services/vfs/src/hios_vfs_rpc.c`, blob `e2d54a1183ace9d218727e9cecfe62800840b55b`, 874 inventory lines. See `FS10-VFS-RPC-AUTH-HANDLE-REVIEW-20261231.md`. It confirms badge+session authorization, generation-bound handle ownership, per-operation rights and replay rejection; the baseline only scopes by mount ID, while PR #165 adds per-app path-prefix enforcement. No new finding is opened.

### Current finding disposition

- **OPEN:** HIOS-AUDIT-IPC-001 (P2), HIOS-AUDIT-SOURCE-001 (P2), and HIOS-FS10-PM-003 (P2). PM-002 is remediated/retested for the fixed embedded child-image launch path; see the post-baseline delta below.
- **REMEDIATED / RETESTED:** HIOS-FS10-PM-001 (external source-registry mutation path; PR #168; strict C11 + ASan/UBSan #53013984639, Python #53013984648, QEMU #53013984666, OVMF #53013984665); HIOS-FS10-PM-004 (bounded metadata-manager concurrency; PR #166; strict C11 and ASan/UBSan contention workflows #53012316737 and #53012357250).
- **REMEDIATED / RETESTED for the bounded issue only:** HIOS-FS10-PM-005 (PR #151), HIOS-FS10-SUP-001 (PR #149), and HIOS-AUDIT-DOC-002 (documentation consistency correction).
- No finding is owner-dispositioned. No file is marked `AUDIT COMPLETE`; FS-10 remains **OPEN**.
- PR #134's asynchronous VFS transport remains a draft/unmerged change and is not credited as remediation of IPC-001. At its latest inspected head, QEMU, Storage Host Core, Python and hosted-refinement workflows passed; UEFI/OVMF was cancelled, so exact-head boot qualification is incomplete.
- This work is an owner-directed AI-assisted self-review, not an independent third-party audit, certification or formal verification. No physical Target 001 qualification is claimed.

## 2027-01-01 — post-baseline PM-003 allocation-coupled remediation delta

- PR #179 merged to main as `fbbc912e7b4b63a74cc68ef22a66433445b59589`; exact functional head `5ac59ac469b0112a32212470a1dc8e191c2ab9ac`.
- Exact-head QEMU #53131332612 passed strict build, exact linked ELF/BootInfo checks, 10/10 cold boots and Supervisor timeout/rollback fault injection. Exact-head UEFI/GRUB2/OVMF #53131332616 passed removable-media build, provenance manifest and OVMF cold boot.
- The PM-2 VSpaceProbe now reserves each actual kernel retype against exact instance ID + generation, including TCB, CNode capacity, initial IPC frame, RX/data/shared/stack/IPC frames, page tables and execute-protection test frame. CI derives the frame allocation count from the validated child ELF RX page count.
- This is a targeted code/test delta, not a complete-file baseline review and does not alter the immutable 273-file baseline denominator or the 56-file / 14,887-line complete-read count.
- PM-003 remains OPEN for instance/generation accounting of PM-3 VFS service/test clients, PM-4 File Manager resources and other app-owned service allocations. PR #179 does not close the repository-wide finding.
- FS-10 remains OPEN. IPC-001 and SOURCE-001 remain OPEN; 211 baseline candidates have no review coverage; no file has final security sign-off and no risk is owner-dispositioned. This remains AI-led self-review, not independent assurance or certification.

 
## 2027-01-01 — post-baseline PM-002 remediation delta

- PR #178 merged to main as `0901e6ed48b5ec06215045d6dd18e4fb1a9fea04`; exact functional head `adeb8764d598f32effc5e995276b51f73917eaa2`.
- Exact-head host tests #53128350120, QEMU #53128350135 and UEFI/OVMF #53128350128 all passed. The QEMU root-ELF artifact records `HIOS_CHILD_PAYLOAD_IMMUTABLE_PASS bytes=674192 start=0x451ef0 end=0x4f6880 pt_loads=3 owner_flags=5 owner_executable=1 writable_aliases=0`.
- Complete post-remediation source reads: `bootstrap/embed_binary_asm.py` (blob `53c945f175f70fea96268d40e908f62b9434e88c`, 95 lines), `tools/verify_hios_child_payload_immutability.py` (blob `9ed746043e55cedbe0653f2c84466be0418e2fd3`, 222 lines), and `tests/test_hios_child_payload_immutable.py` (blob `c0cb34193b2151b9682093d12e821ae29e81a4e8`, 114 lines): 3 files / 431 lines. The QEMU workflow change was inspected as a targeted exact-head delta at blob `d1ee9a6c8a474eba04f399c413339bf42b557d73`; the 934-line workflow was not fully re-reviewed here and remains outside complete-file coverage.
- Do not add these post-baseline files to the immutable 273-file denominator or inflate the 56-file / 14,887-line baseline complete-read count. Baseline coverage remains 56 complete files, 6 partial files and 211 files with no baseline review.
- PM-002 is remediated/retested for the fixed embedded child-image launch path. PM-003, IPC-001 and SOURCE-001 remain OPEN. PM-003 PR #179 is a draft bounded to PM-2 VSpaceProbe; service-role VFS allocations and the PM-4 application lifecycle still need instance/generation-coupled accounting. IPC-001 remains open because synchronous calls still exist in the FS/Block path; PR #134 is a bounded, unmerged transport prototype. SOURCE-001 still needs an owner-approved independent seL4 release-signing trust anchor and full toolchain provenance.
- FS-10 remains OPEN. No file is marked AUDIT COMPLETE, no risk is owner-dispositioned, and this remains AI-led self-review rather than independent assurance or certification.

## 2026-12-31 — immutable-baseline AI-led review checkpoint 02 (Bootstrap, rollback, accounting, Supervisor)

- Owner-assigned reviewer: ChatGPT GPT-6. AI-assisted self-review only; not independent third-party assurance.
- Baseline: `b79d382154677981e5ee42853df8c84082500dd1`; tree `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`.
- Inventory: 273 executable/source/build/test/CI candidates, 3,802,800 bytes; exact blob SHA for each entry in `REPOSITORY-AUDIT-INVENTORY-FS10-B79D382-20261231.csv`.
- Unique complete-file manual reads: 10 files / 1,931 lines (6 in PM-1 checkpoint; 4 new in this checkpoint). All are PASS 1 / TRIAGED only, not security sign-off.
- New finding: HIOS-FS10-SUP-001 (P2), stale Supervisor event at queue head blocks progress after a service-generation restart. See `FS10-AI-LED-REVIEW-CORE-20261231.md` and `FS10-FINDINGS-20261231.md`.
- Existing PM-001…PM-005 remain OPEN. No finding is FIX VERIFIED or OWNER-DISPOSITIONED; no file is AUDIT COMPLETE.
- No static-analysis, fuzz, whole-system runtime, formal-proof, physical-target or external third-party audit is claimed. FS-10 remains OPEN.

---
# HIOS security audit coverage ledger

Status: **AUDIT OPEN — no file has received final security sign-off**.

## 2026-12-31 — immutable-baseline AI-led review checkpoint (PM-1)

- Owner-assigned reviewer: ChatGPT GPT-6. This is an AI-assisted self-review, not independent third-party assurance or certification; the owner retains final acceptance authority.
- Immutable baseline: `b79d382154677981e5ee42853df8c84082500dd1`; tree `856c7c63f1d97b1a408d3aa3662e6da2a1398b0c`.
- Refreshed inventory: `REPOSITORY-AUDIT-INVENTORY-FS10-B79D382-20261231.csv`; 273 executable/source/build/test/CI candidates; 3,802,800 bytes; exact baseline blob SHA recorded for every row. All entries began `NOT REVIEWED`; six fully reviewed files are now `PASS 1 - manual read; no sign-off` with line counts.
- Complete-file review coverage in this checkpoint: 6 files / 1,073 lines (Process Manager header and implementation, PM host tests, PM CI workflow, bootstrap CMake, and resource-accounting interface). No static-analysis/fuzz/physical-target claim is made.
- Review note: `FS10-AI-LED-REVIEW-PM1-20261231.md`.
- Open findings: HIOS-FS10-PM-001 (P2 registry immutability not enforced); PM-002 (P2 image digest only checked for nonzero, no byte-level comparison in PM-1); PM-003 (P2 resource quotas declarative metadata, not actual seL4 allocation enforcement); PM-004 (P2 manager operations not concurrency-safe); PM-005 (P3 image-range alias not covered by output-pointer overlap checks). No exploit is asserted; see the review note for exact locations and remediation requirements.
- No file is `AUDIT COMPLETE`; repository-wide audit and FS-10 remain **OPEN**. Historical inventory and statuses are not promoted into this baseline without re-review.

Baseline: `main` at merge commit `8629ecf2180567fa6b29f3b68477a88057b7cf85` (PR #40).
Ledger created: 2026-12-24.

This ledger tracks code, tests, build logic, CI and other executable/configuration inputs. A "PASS 1" means only that an initial manual read was completed; it is **not** a security approval. "PARTIAL" is not complete line coverage. Every changed file or line range must be re-reviewed. Third-party seL4 sources and external toolchain inputs are tracked separately by their immutable source-lock/provenance records and must also be included in the broader supply-chain audit.

## 2026-12-30 — FS-01–FS-06 candidate code inventory (PR #120)

PR #120 adds the bounded isolated writable VFS/storage implementation and its validation infrastructure. The exact source SHA used for the FS-06 runtime acceptance is `2989fe90dba6cd7b18aa1433a580e854b33a6a56`; the branch tip at inventory capture is `7490f13bd66e26a6684e3d05f18e846ed16b989b` (documentation-only commits after the tested source).

**This inventory is not a security review.** Every executable, test, build and CI file changed by PR #120 is listed below with its exact branch blob SHA and byte size. Each is `NOT REVIEWED` for final security sign-off in this audit checkpoint. Functional tests, sanitizer runs and emulator boots do not replace line-by-line review, threat-driven analysis or finding disposition. This preserves the repository-wide audit-open status.

| Path | Change | Blob SHA | Bytes | Audit status |
|---|---|---|---:|---|
| `.github/workflows/hios-bootstrap-qemu.yml` | modified | `dc692322402fcbcecacb323243ef27019178ea36` | 50598 | NOT REVIEWED |
| `.github/workflows/hios-storage-host.yml` | modified | `31bfef94d808931c2afccd821c028c21c30dc947` | 19496 | NOT REVIEWED |
| `.github/workflows/hios-uefi-grub-ovmf.yml` | modified | `3ddec3ad9b4a4e28109eed5165a888f3b9a39fb4` | 56961 | NOT REVIEWED |
| `.github/workflows/python-tests.yml` | modified | `b39a6aaa5056cbd35ad893a7ae2335276442b48b` | 11305 | NOT REVIEWED |
| `bootstrap/CMakeLists.txt` | modified | `6b498dfe345c4f1afe54f8376ba63aab0f256b15` | 5590 | NOT REVIEWED |
| `bootstrap/child/CMakeLists.txt` | modified | `5a66c475aa25ac4b126f0215828b1a9b551f515f` | 4164 | NOT REVIEWED |
| `bootstrap/child/child.ld` | modified | `d4a7eeaa4b363665af7153fa34f22eb3ae042389` | 2624 | NOT REVIEWED |
| `bootstrap/child/freestanding/stdint.h` | modified | `8ea365cf244081ffd3346019adae299bd1dafe10` | 787 | NOT REVIEWED |
| `bootstrap/child/freestanding/string.c` | added | `8c6412570ddd6985b14cf5d7fd7d11fd1181b43d` | 1555 | NOT REVIEWED |
| `bootstrap/child/freestanding/string.h` | added | `cabbd48b83a252fbe9ace02dd910a6d4836e60c9` | 478 | NOT REVIEWED |
| `bootstrap/child/hios_block_service_tcb.c` | added | `385589811abe7dcae184023e4621c009db3dc930` | 33823 | NOT REVIEWED |
| `bootstrap/child/hios_fs_service.c` | added | `d298c50a6b479d414884fe68569ec0021ce220e2` | 35246 | NOT REVIEWED |
| `bootstrap/child/hios_fs_service.h` | added | `5af0a77d82107c9aa011ff4b95b8a29addf2e714` | 641 | NOT REVIEWED |
| `bootstrap/child/hios_fs_service_proxy.c` | added | `00f307c194526ccbb0da786339bc2787efcfbc4e` | 6746 | NOT REVIEWED |
| `bootstrap/child/hios_resource_accounting.c` | modified | `a2137d2676aeef14c83f80690dbdc4fef2492463` | 4918 | NOT REVIEWED |
| `bootstrap/child/hios_supervisor_state.c` | modified | `35a44daf8f1d9ff7052fd2e91d9b55442acc1e82` | 11220 | NOT REVIEWED |
| `bootstrap/child/hios_vfs_service.c` | modified | `efe5827f356e7a5149eb95055ee81aa333d468c3` | 18444 | NOT REVIEWED |
| `bootstrap/child/hios_vfs_service.h` | added | `008a5ac1628c681ba1e279d189ce407778b7deb0` | 289 | NOT REVIEWED |
| `bootstrap/child/payload.c` | modified | `25707b627914c82f2a67e0fb5e60da864eee849f` | 45415 | NOT REVIEWED |
| `bootstrap/include/hios_block_service_tcb.h` | added | `c64f685868c523d72028fcb950802a7bb8623079` | 2925 | NOT REVIEWED |
| `bootstrap/include/hios_fs_service_rpc.h` | added | `3108da8cafc9608098cdcf300439a4e68f41dda7` | 1881 | NOT REVIEWED |
| `bootstrap/include/hios_resource_accounting.h` | modified | `c2d0b63101c709b9699f0b24fcb512f54f9bd7b5` | 2316 | NOT REVIEWED |
| `bootstrap/include/hios_rollback.h` | modified | `cf04749d2da9cb5eac5e922516d60a8203a1bb27` | 3381 | NOT REVIEWED |
| `bootstrap/include/hios_supervisor_state.h` | modified | `a30ece5df7e09ca368d44bfa378d19cf829a794b` | 3382 | NOT REVIEWED |
| `bootstrap/include/hios_vfs_rpc_transport.h` | modified | `811e77f55e54b38a7268fac4d1c93e348ce02533` | 1732 | NOT REVIEWED |
| `bootstrap/src/hios_elf.c` | modified | `0c3367b25188686bee463d0113ab52841fc7311f` | 8610 | NOT REVIEWED |
| `bootstrap/src/hios_rollback.c` | modified | `7632d26f71e52cb1958697dc0b71338743b1a138` | 7105 | NOT REVIEWED |
| `bootstrap/src/main.c` | modified | `4a779997d634f32f5ac6a71a724e77fb5dc03fdf` | 436127 | NOT REVIEWED |
| `services/storage/CMakeLists.txt` | modified | `5c7659b9fc10411c5934c048f5c0d37197f08424` | 10333 | NOT REVIEWED |
| `services/storage/include/hios_block_service.h` | added | `0ef73b4c1207356f64c75902fde7ca07ac5575b4` | 6708 | NOT REVIEWED |
| `services/storage/include/hios_block_service_client.h` | added | `4320bf701b8b7ad41d6838aa7ab9f106d228f4b0` | 2358 | NOT REVIEWED |
| `services/storage/include/hios_block_service_rw_client.h` | added | `6f009dc337788f92ad0323cf7655aef12337bf53` | 1683 | NOT REVIEWED |
| `services/storage/include/hios_ext4.h` | added | `b6da95a66ae134dc84c6faac72e33589fa915887` | 15574 | NOT REVIEWED |
| `services/storage/include/hios_ext4_write.h` | added | `d6299e3eae583160724cf5c33ee8586579d85789` | 9386 | NOT REVIEWED |
| `services/storage/include/hios_jbd2.h` | added | `b587827726cb3269a57dd2a057dc1f1d29b08410` | 7499 | NOT REVIEWED |
| `services/storage/src/hios_block_service.c` | added | `091fc187631319f6c358623b6b1d39da7275cadb` | 20281 | NOT REVIEWED |
| `services/storage/src/hios_block_service_client.c` | added | `c5642f83b7052089cb34d8d49d55c610cbc125a8` | 6777 | NOT REVIEWED |
| `services/storage/src/hios_block_service_rw_client.c` | added | `a12791ebf491e239cb12d5dd5b8c9053bd1d5e1f` | 6462 | NOT REVIEWED |
| `services/storage/src/hios_ext4.c` | added | `233e937581bd52e32afe4597d76312b16f70df66` | 92603 | NOT REVIEWED |
| `services/storage/src/hios_ext4_format.c` | added | `b30d495970bf9d081d068dad53927201745b530a` | 14819 | NOT REVIEWED |
| `services/storage/src/hios_ext4_write.c` | added | `c0b351bb152d8b8d2675dc02b7b30190e0f2b542` | 98150 | NOT REVIEWED |
| `services/storage/src/hios_jbd2.c` | added | `36a8ccd77ba1ad0a0159a5766d62a9dfe3e98e6d` | 35374 | NOT REVIEWED |
| `services/vfs/include/hios_vfs.h` | modified | `d79c842ffa01b49a25887993a6b9a4f5e7dbc9f8` | 2600 | NOT REVIEWED |
| `services/vfs/include/hios_vfs_backends.h` | modified | `076da46757ceb7631884fae513cc3c7909e94162` | 393 | NOT REVIEWED |
| `services/vfs/include/hios_vfs_ext4_backend.h` | added | `b564f2ee049353de4c409854655c2dd2c09530c9` | 2699 | NOT REVIEWED |
| `services/vfs/include/hios_vfs_namespace.h` | modified | `9823a5d858caf29546b92aff59a9eda6887df4ee` | 10171 | NOT REVIEWED |
| `services/vfs/include/hios_vfs_recovery_capture.h` | added | `9473bcef099940c6e923c5bd44f89f0deceeac95` | 1175 | NOT REVIEWED |
| `services/vfs/include/hios_vfs_recovery_replay.h` | added | `7d0778f48e933c832f3a9f53991d2668d2220186` | 2025 | NOT REVIEWED |
| `services/vfs/include/hios_vfs_recovery_store.h` | added | `3f33fa35854f29e810856409e22adc2da12d3c30` | 3663 | NOT REVIEWED |
| `services/vfs/include/hios_vfs_rpc.h` | modified | `f464ca7b51571f842a2d2493aab8c6e674bd2cac` | 7586 | NOT REVIEWED |
| `services/vfs/src/hios_vfs.c` | modified | `1742a8796802e66e2dd9da5f1938e0b0aff2bc0b` | 6591 | NOT REVIEWED |
| `services/vfs/src/hios_vfs_ext2_backend.c` | modified | `d0753e1895861ec2d022ad7c7e1065f4e2a2091b` | 5876 | NOT REVIEWED |
| `services/vfs/src/hios_vfs_ext4_backend.c` | added | `e2e3280726bf83e43be426c6b61a8d136e58094c` | 27379 | NOT REVIEWED |
| `services/vfs/src/hios_vfs_internal.h` | added | `0eddb9463333c746d75e49fc87bedaaf456d9dd2` | 1831 | NOT REVIEWED |
| `services/vfs/src/hios_vfs_namespace.c` | modified | `065d717492d777bfbfd41f6598aa8fffdafb2c25` | 34259 | NOT REVIEWED |
| `services/vfs/src/hios_vfs_recovery_capture.c` | added | `cf4b112e5d0d2dbf2d8acd9d1dc98ca1cf0cdbc4` | 9634 | NOT REVIEWED |
| `services/vfs/src/hios_vfs_recovery_replay.c` | added | `65f0d403bda97606dded7a1324efca88546f3182` | 12430 | NOT REVIEWED |
| `services/vfs/src/hios_vfs_recovery_store.c` | added | `99b8ee6d677577378c794fbc609f3c7f245a3870` | 9476 | NOT REVIEWED |
| `services/vfs/src/hios_vfs_rpc.c` | modified | `e2d54a1183ace9d218727e9cecfe62800840b55b` | 35060 | NOT REVIEWED |
| `tests/c/hios_block_image_file_test.c` | added | `0145fdf0bc44a44900cfb7949ba5375653db7f40` | 12932 | NOT REVIEWED |
| `tests/c/hios_block_service_client_test.c` | added | `af8ebb2f1197eb08dff507352a06e0f349b7a0d2` | 4896 | NOT REVIEWED |
| `tests/c/hios_block_service_rw_client_test.c` | added | `6d7e1c6e766aae0752e9c6387b785ffd5097bbd8` | 3798 | NOT REVIEWED |
| `tests/c/hios_block_service_test.c` | added | `42cec5ba5c32bb91253443307b06bf9b2c4ea11b` | 17593 | NOT REVIEWED |
| `tests/c/hios_elf_test.c` | modified | `38748e1f77af6621d0b9179a1645780b2c02d44c` | 6442 | NOT REVIEWED |
| `tests/c/hios_ext4_format_test.c` | added | `3ff633189008ba20f6c2ce18a170b8c50ac73302` | 13923 | NOT REVIEWED |
| `tests/c/hios_ext4_profile_test.c` | added | `ce700233d069f00d53ae0f7847a5438ededd2538` | 12352 | NOT REVIEWED |
| `tests/c/hios_ext4_readonly_test.c` | added | `3cbaff55dd7a8e3555a06aa165ea0d8dcb0c91ff` | 76581 | NOT REVIEWED |
| `tests/c/hios_ext4_write_test.c` | `6c165159f06075087a2703fe23e2f5e62f051f0b` | 83653 | NOT REVIEWED |
| `tests/c/hios_fatfs_test.c` | modified | `a6dc8ff5f943ec12ac2e13dc671bac6dc7d25308` | 15870 | NOT REVIEWED |
| `tests/c/hios_jbd2_test.c` | added | `3fb75cc3300f9428ac51ef6597094624aa9f8f38` | 47771 | NOT REVIEWED |
| `tests/c/hios_resource_accounting_test.c` | modified | `3d5c82fc70bde7041ade82397d4483fa9d32c43d` | 22270 | NOT REVIEWED |
| `tests/c/hios_rollback_test.c` | modified | `848fb17ec3eb8879d649639f516dad642b51f95b` | 17946 | NOT REVIEWED |
| `tests/c/hios_supervisor_state_test.c` | modified | `432048ea2a484b4ee4ca5dfa17f4dc4074d2b002` | 15070 | NOT REVIEWED |
| `tests/c/hios_vfs_ext4_backend_test.c` | added | `e485434d78f3dff2025d4247ec642319809f882c` | 7653 | NOT REVIEWED |
| `tests/c/hios_vfs_recovery_store_test.c` | added | `4f15581b60ce99666a5a35ca0aa7a1efc6000859` | 9555 | NOT REVIEWED |
| `tests/c/hios_vfs_rpc_test.c` | modified | `fa631e321601ce380babddad9b73213866db6393` | 26940 | NOT REVIEWED |
| `tests/c/hios_vfs_rw_rpc_test.c` | added | `44f37ceccd31cdc95eaf9878d06f3e8939232e6d` | 21768 | NOT REVIEWED |
| `tests/c/hios_vfs_test.c` | modified | `502735ed9067703ed41bd4dc7cd50fc98ad2263b` | 30935 | NOT REVIEWED |
| `tests/test_hios_child_elf.py` | modified | `5a6bbb67deeefb2a4bf1cf2b3777c816e783f812` | 5585 | NOT REVIEWED |
| `tools/hios_ext4_offline.c` | added | `92c32f048441b9099e5fa3c82621ab79288e11df` | 14697 | NOT REVIEWED |
| `tools/verify_hios_child_elf.py` | modified | `8b0525595d713ef2fcb94dd32cc04f6ebea3bf99` | 6675 | NOT REVIEWED |

Revisit every row against the post-merge `main` blob and record exact reviewed line ranges, methods/tools/versions, findings, remediation commits and residual risks before assigning any `PASS 1` or `AUDIT COMPLETE` status.

## Status definitions

- **NOT REVIEWED** — no audit work recorded.
- **PARTIAL** — only the listed portions have been inspected.
- **PASS 1 — manual read; no sign-off** — initial code reading completed; independent review, threat-driven tests, static analysis and finding disposition remain.
- **AUDIT COMPLETE** — may be assigned only after line coverage, methods/tools/versions, findings, remediation commits, regression evidence and residual risks are recorded. No entry currently has this status.

## Initial findings

| ID | Severity | Location | Finding | Disposition |
|---|---|---|---|---|
| HIOS-AUDIT-CONFIG-001 | Policy gap / P2 | `bootstrap/child/CMakeLists.txt:17-79` | Main now defaults `HIOS_CHILD_DEBUG_PROFILE=ON`, compiles the freestanding child with `-Og -g3`, retains assertions and frame pointers, and CI requires `.debug_info` and `.debug_frame`. Explicit exceptions remain: stack protector and runtime unwind tables are disabled for the current freestanding child; `.debug_frame` remains available for debugger unwinding. | PARTIALLY REMEDIATED on main; old PR #52 is closed as superseded by the 25-page RX layout already present on main. No exploit was asserted. Residual hardening/maximum-debug policy review remains open pending a trusted canary-seed design, a runtime unwinder decision, and per-component exception records. |
| HIOS-AUDIT-ARCH-001 | Architecture risk / P2 | `bootstrap/src/main.c` (4,656 lines) | The root task is a very large monolithic translation unit combining ELF loading, CSpace/TCB/VSpace operations, resource accounting, supervisor orchestration and framebuffer mapping. This increases review complexity and makes line-level assurance difficult. | OPEN. No vulnerability asserted. Map authority boundaries and propose safe extraction into separately testable modules without changing behavior until tests exist. |
| HIOS-AUDIT-IMPL-001 | Requirements gap / P1 | Installer/package architecture (not implemented) | Compile-everything-during-installation, source-built compiler bootstrap, isolated builds and audit gates are requirements but are not yet implemented in the current repository. | OPEN. Track as architecture/implementation work; do not claim install-time compilation exists. |

## Initial manual-read pass (not security sign-off)

The following files received an initial manual read in this audit kickoff. No confirmed vulnerability is recorded from this limited pass; independent review and adversarial testing remain required:
- `bootstrap/child/hios_deadline_queue.c`
- `bootstrap/child/hios_guardian_policy.c`
- `bootstrap/child/hios_resource_accounting.c`
- `bootstrap/child/hios_supervisor_state.c`
- `bootstrap/child/hios_supervisor_wire.c`
- `bootstrap/src/hios_framebuffer.c`
- `bootstrap/include/hios_deadline_queue.h`
- `bootstrap/include/hios_framebuffer.h`
- `bootstrap/include/hios_guardian_policy.h`
- `bootstrap/include/hios_resource_accounting.h`
- `bootstrap/include/hios_supervisor_protocol.h`
- `bootstrap/include/hios_supervisor_state.h`
- `bootstrap/include/hios_supervisor_wire.h`

The review is not complete for `bootstrap/src/main.c` or `bootstrap/child/payload.c`.

## Repository executable/configuration inventory

Baseline tree contains 122 tracked files (62 executable, source, build, test, patch or CI candidates below). Blob SHA and size pin the exact reviewed baseline file. The line-level review record must add exact line ranges and the commit/hash after review.

| Group | Path | Bytes | Blob SHA | Status |
| CI and workflow | `.github/actionlint.yaml` | 123 | `adce7590c0b65c6aca1ee7a4a5a944cb0887efa6` | NOT REVIEWED |
| CI and workflow | `.github/workflows/hios-bootstrap-qemu.yml` | 27579 | `6e45fb9812aa0486ed901e25ed50c4f80d35f99d` | NOT REVIEWED |
| CI and workflow | `.github/workflows/hios-uefi-grub-ovmf.yml` | 36985 | `a1368fae47dfb13c3f55d1ae6d02cc9a122aeed8` | NOT REVIEWED |
| CI and workflow | `.github/workflows/python-tests.yml` | 3137 | `9c665b3ab7ab96b46c43812ccf9cb219aca9417c` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-smoke.yml` | 4312 | `8b1aef01d9931ddcc28cf121a687bda37ad008a7` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-crefine.yml` | 34294 | `744b41b74245c618276fe60227a11e37ec3e77a2` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-full-verification.yml` | 1817 | `2c9914379c3e5cd6898fa07c9ce311dc880b01d9` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-hosted-calibration.yml` | 18363 | `c85782240ff38742dacaae3c9d9c744aff0515e6` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-hosted-refinement.yml` | 39731 | `df2621ce6be7e656f4bfffc06b2fbfb51c7ca7fa` | NOT REVIEWED |
| CI and workflow | `.github/workflows/sel4-17.0.0-x64-proof-scope.yml` | 6501 | `7eaf6bfda52ebf4543ccab1f5bab028bea26b343` | NOT REVIEWED |
| Other build/config | `.gitignore` | 527 | `4a78aa4bb22cf057dd472a711c5202fd54c7f13b` | NOT REVIEWED |
| Bootstrap / C / headers / linker / embed | `bootstrap/CMakeLists.txt` | 2184 | `20402ea03f0481d6503f8ac22e38c6b9daa61042` | TRIAGE — build-policy finding |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/CMakeLists.txt` | 1497 | `b67be8b92960c2539b9bd9d96d8b2ba923fc7cbc` | TRIAGE — build-policy finding |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/child.ld` | 1319 | `122d27709476b6d40bab81114cbc4cdba0e8f458` | NOT REVIEWED |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_deadline_queue.c` | 5156 | `949a13a2dc5ad8e828df81b38f95743e9cb8d74e` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_guardian_policy.c` | 1354 | `8d8cd395455c05c7b47f045571e1e5c1eeadf139` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_resource_accounting.c` | 4231 | `53bc8323ba53849d438eaa885c094b01fae6e3ad` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_supervisor_state.c` | 10907 | `9b41fc4de34820c4136a441f88fe850d804d9b3f` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/hios_supervisor_wire.c` | 2355 | `5da75352b135aa1192c2b1ab32faebf135d14ad9` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/child/payload.c` | 19632 | `6cf4919ac197ce6838641ecc265f0ac73a72de90` | PARTIAL — 1–90 and 278–433; 91–277 not reviewed |
| Bootstrap / C / headers / linker / embed | `bootstrap/embed_binary_asm.py` | 1427 | `75c2d685b6612159bb0109e84e525d7a66da32ed` | NOT REVIEWED |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_deadline_queue.h` | 2437 | `1a24e95dcbd6dea2073587622b6cffbf5021f01b` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_framebuffer.h` | 1837 | `4f0d7486ceea1e8cec97f841be71b43c9aaa632a` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_guardian_policy.h` | 1031 | `ac063486d35377a59bef051a38879598f158f1a0` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_resource_accounting.h` | 2183 | `3af6e3f57409420021785ad1a4e7b4732d42b564` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_supervisor_protocol.h` | 803 | `e40811afb223d252f697d7d411941969583ecb20` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_supervisor_state.h` | 3209 | `18e7519f9c2bf4735a42b7ada4f617553e0d0093` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/include/hios_supervisor_wire.h` | 2350 | `103bf5c96b8f45d86c52d5d9a2dcce29e0ece953` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/src/hios_framebuffer.c` | 2427 | `1277ca871c06967059ce1689b4eba6b109f5f5ff` | PASS 1 — manual read; no sign-off |
| Bootstrap / C / headers / linker / embed | `bootstrap/src/main.c` | 225000 | `604526ab09883a071c74ec0c2e28a069d800518c` | PARTIAL — 175–753, 757–814, 996–1425, 1460–1567, 1616–1874, 1970–2078, 2298–2352, 2750–2820, 2960–3025, 3630–3725, 4483–4656 |
| Upstream patches | `patches/sel4-17.0.0/0001-x86-64-require-nx-and-enable-nxe.patch` | 1804 | `0f73c16adfcfd53fd122f1f1a055fbbd7f98c9b4` | NOT REVIEWED |
| Upstream patches | `patches/sel4-17.0.0/0002-multiboot2-request-framebuffer.patch` | 741 | `88525bcea87d982b711ea8487e2134b610c4ab37` | NOT REVIEWED |
| Tests | `tests/c/hios_deadline_queue_test.c` | 14964 | `0a6aa7a93c2f0f2695e0da965bd975e445968b84` | NOT REVIEWED |
| Tests | `tests/c/hios_framebuffer_test.c` | 3308 | `f6c7988c4e7534199fe7d13c662a4dd3c6f50269` | NOT REVIEWED |
| Tests | `tests/c/hios_guardian_policy_test.c` | 2264 | `7924477ec758b9c7421b0099f11b374f94f18d06` | NOT REVIEWED |
| Tests | `tests/c/hios_resource_accounting_test.c` | 17198 | `3287a0f7f4962d814d331ad186a38cc90546a1b0` | NOT REVIEWED |
| Tests | `tests/c/hios_supervisor_state_test.c` | 8070 | `48e653041e0c84734a0ca609d434fe2b75a14aaa` | NOT REVIEWED |
| Tests | `tests/c/hios_supervisor_wire_test.c` | 8001 | `394852291580ef293f35b23a167c340438d6d9d9` | NOT REVIEWED |
| Tests | `tests/test_capture_sel4_x64_build_evidence.py` | 3686 | `5ea307b07c8980c59a6098df7356a5ff961bf851` | NOT REVIEWED |
| Tests | `tests/test_hios_bootinfo.py` | 20441 | `6f182286c7cf87d56d0d15f750d23744fe19c76d` | NOT REVIEWED |
| Tests | `tests/test_hios_build_manifest.py` | 6247 | `a6a7efb38c3453cf7a803b57a8d7f7662df96d10` | NOT REVIEWED |
| Tests | `tests/test_hios_child_elf.py` | 2939 | `8a549e035d459e58b41141fe7e37d9360064baa3` | NOT REVIEWED |
| Tests | `tests/test_hios_framebuffer.py` | 14139 | `7ef40da4baf9f499c61f4c271006ac0bdd280664` | NOT REVIEWED |
| Tests | `tests/test_hios_supervisor_state.py` | 1400 | `233a23ce5c3a924d6a58c4965b91cfadd8bb1ff0` | NOT REVIEWED |
| Tests | `tests/test_run_sel4test_qemu.py` | 3687 | `ed78070c10bebd245b89e0d53613b3dcb8d4036a` | NOT REVIEWED |
| Tests | `tests/test_verify_uefi_image.py` | 5312 | `c8d9d9854faf8d1208db8cf2d1e97f139dfd7345` | NOT REVIEWED |
| Build and verification tools | `tools/apply_sel4_x64_execute_patch.py` | 13142 | `80b959d3d59d7510f9c876bd7ee415b504ea2f0f` | NOT REVIEWED |
| Build and verification tools | `tools/capture-sel4-x64-build-evidence.sh` | 3625 | `f61f5e6c563097ab811671bd736358b8b3851f02` | NOT REVIEWED |
| Build and verification tools | `tools/collect-dev-environment.sh` | 5764 | `5300bca156ae5770379ae8b0325708ff7e310c9d` | NOT REVIEWED |
| Build and verification tools | `tools/collect-hardware.sh` | 5741 | `1a398557a21657fda4db048072f83cee260d8b3e` | NOT REVIEWED |
| Build and verification tools | `tools/hios_bootinfo.py` | 14881 | `5e5df75a8dd7e2430aa0a1ca43dd98f4a12d2d08` | NOT REVIEWED |
| Build and verification tools | `tools/hios_build_manifest.py` | 9906 | `41a0e93b89de5e573d71db7d25cd2b654f1e3219` | NOT REVIEWED |
| Build and verification tools | `tools/hios_framebuffer.py` | 9265 | `488c2aab440e4ca32a2c1133f0017be64c946616` | NOT REVIEWED |
| Build and verification tools | `tools/hios_untyped_inventory.py` | 7058 | `31e259a96b3fe266a9723311650c56b3d61d72ab` | NOT REVIEWED |
| Build and verification tools | `tools/prepare_multiboot_module.py` | 5289 | `6b2c623c52dd0d8df4636add76b57f931d312daf` | NOT REVIEWED |
| Build and verification tools | `tools/provision-sel4-proof-host.sh` | 1527 | `f5d91e543bc438ea370e6f7f56d9915f7f79fa75` | NOT REVIEWED |
| Build and verification tools | `tools/record-source-lock.sh` | 2863 | `93e2729bd8ec04aee104c7ba3cb9e09c9a57b83b` | NOT REVIEWED |
| Build and verification tools | `tools/run-sel4test-qemu.py` | 6459 | `2a52e2cc3decc31c91e7c1f0f0a442f3a2ea49d8` | NOT REVIEWED |
| Build and verification tools | `tools/verify-sel4-source-lock.sh` | 4682 | `fc5832d1bd85b4d03db2e535015019e086b3496d` | NOT REVIEWED |
| Build and verification tools | `tools/verify_hios_child_elf.py` | 5496 | `a1bb23bbae0925549fadc0f4dbea9bb63f5d5296` | NOT REVIEWED |
| Build and verification tools | `tools/verify_multiboot2_framebuffer_header.py` | 3860 | `ef14f66cb7b2f7215895589ce6708233f4546727` | NOT REVIEWED |
| Build and verification tools | `tools/verify_uefi_image.py` | 10675 | `48ed48ad226848651282737c08434ee50fcf9556` | NOT REVIEWED |

## Required review record for each file

For each file, record:
1. Exact baseline commit, blob SHA, line count and reviewed line ranges (no unexplained gaps).
2. Reviewer(s), date, method, tool names/versions and relevant configuration.
3. Threat surfaces, trust boundary, inputs, authority and invariants.
4. Findings with severity, exploitability, exact line range and reproducer.
5. Fix commit, regression tests and re-review evidence, or an explicit owner-approved risk disposition.
6. Residual unreviewed code, conditional compilation paths, generated content and external dependencies.

## First audit order

1. Build and source provenance: `bootstrap/CMakeLists.txt`, `bootstrap/child/CMakeLists.txt`, toolchain settings and workflows.
2. ELF validation/loading and VSpace construction: `bootstrap/src/main.c` (especially lines 175–753 and 1616–1875), `bootstrap/child/child.ld`, `tools/verify_hios_child_elf.py`.
3. Capability creation/delegation and lifecycle cleanup: root-task CSpace, TCB configuration, Untyped retype/revoke and all cleanup paths.
4. Supervisor IPC parsing/state machine, Guardian decision logic and resource accounting.
5. Framebuffer/device-untyped parsing and mapping.
6. Python and shell build/verification tools; CI workflow permissions, pinned actions, downloaded sources and artifact provenance.
7. Test harnesses, fuzz/property coverage and negative/failure-path tests.

A successful existing test suite is regression evidence, not a substitute for source review. The first implementation priority is the most privileged code and parsers, not the easiest files.

## Bootstrap / ELF / VSpace audit — pass 1 (2026-12-24)

Reviewed selected ranges in `bootstrap/src/main.c` (see the exact line ranges in the inventory row). This is partial coverage of a 4,656-line translation unit; no final security sign-off is granted.

### Confirmed observations from inspected ranges

- On `main`, the embedded ELF parser bounds the ELF header and program-header table against the embedded blob, caps the program-header count, rejects dynamic/interpreter/TLS segments and writable+executable load segments, and requires exactly one single-page RX, one R and one RW segment. Draft PR #52 extends the RX contract to one-to-eight 4-KiB pages while keeping R/RW single-page, with page-level overlap checks in both validators. These checks are useful but are not proof that the parser is complete.
- The ELF parser does not visibly enforce an explicit alignment check on `e_phoff` or pairwise non-overlap of PT_LOAD virtual ranges. Record these as hardening questions for dedicated malformed-ELF tests; no exploitable issue is confirmed because the payload is currently an embedded build artifact and the current mapping path has further kernel map checks.
- The BootInfo validation checks region ordering/count limits and bounds `extraLen` by the mapped extra-BI page capacity. The framebuffer extra-BI parser validates chunk lengths and framebuffer arithmetic/ranges before retaining metadata. Add malformed chunk alignment/sequence tests; the BootInfo producer is the trusted seL4 boot chain, but parser hardening remains appropriate.
- The inspected service teardown paths suspend the affected TCB(s) before VSpace cleanup; the isolated-child fault path suspends after the expected fault before deleting its TCB and cleaning the VSpace. This is a positive lifecycle invariant observed in the current call paths, not a general proof for all error paths.
- `prepare_service_vspace` reuses the embedded ELF program-header table after the validation stage. Keep this call ordering explicit if code is refactored; consider passing a validated parsed-image object rather than reparsing global bytes.

### No confirmed vulnerability from this pass

No exploitable vulnerability is asserted from these selected ranges. Remaining review includes complete error-path resource cleanup, all callers and invariants, fuzzing malformed ELF/BootInfo, independent review, and actual compile/test evidence. The initial build-profile policy gap remains open.

## ELF loader/parser findings and remediation work (2026-12-24)

The following issues were found while comparing the privileged runtime parser with the host-side ELF verifier. They were hardening/consistency defects; no code-execution exploit was demonstrated.

| ID | Severity | Location at audit baseline | Finding | Remediation in current PR |
|---|---|---|---|---|
| HIOS-AUDIT-ELF-001 | Hardening / P2 | bootstrap/src/main.c:175-260 at baseline 911fa20 | The C parser bounded each PT_LOAD to one aligned page but did not reject two PT_LOAD headers naming the same virtual page. The Python verifier rejected page overlap. A duplicate mapping would be expected to fail during seL4 mapping and abort child setup; no W+X or privilege escalation was demonstrated. | Extracted a shared host-testable C validator; it rejects duplicate load pages before mapping. Added a C regression case. |
| HIOS-AUDIT-ELF-002 | Validator consistency / P2 | tools/verify_hios_child_elf.py:57-93 at baseline | The Python verifier retained only the last PT_GNU_STACK entry, so an executable stack header followed by a non-executable one could pass. The C parser rejected an executable entry. | Both validators now require exactly one non-executable GNU_STACK entry; added a duplicate-header regression case. |
| HIOS-AUDIT-ELF-003 | Validator consistency / P2 | `bootstrap/src/hios_elf.c`, `tools/verify_hios_child_elf.py`, `bootstrap/child/child.ld` | The original C/Python mismatch and single-page RX constraint are superseded. Current main accepts one contiguous RX PT_LOAD of up to 25 pages, retains single-page R/NX and RW/NX segments, rejects page overlap and applies matching C/Python bounds; linker assertions reserve the 25-page RX region. | IMPLEMENTATION REMEDIATION PRESENT on main; historical PR #52 closed as superseded. Keep final audit OPEN until exact-source line review and adversarial validator/mapping tests are recorded. |
| HIOS-AUDIT-BUILD-001 | Build-gate gap / P2 | bootstrap/CMakeLists.txt at baseline | The host ELF verifier ran in CI after the build but was not a dependency of the local CMake embed step. A local build could embed an ELF without running that verifier. | Added the verifier as a command and dependency before the ELF is embedded. |

### ELF validator implementation merged in PR #43

| File | Blob SHA | Lines | Review status |
|---|---|---:|---|
| bootstrap/include/hios_elf.h | 248e9356716a1e973d9f44de413550c7939f4ffc | 39 | PASS 1 — API reviewed; CI passed, no final sign-off |
| bootstrap/src/hios_elf.c | 7b0eec22e041deec6ed379a1382b609a5a45b81b | 211 | PASS 1 — manual implementation review; 15 host C checks passed, no final sign-off |
| bootstrap/src/main.c | 7fbbb76184b67934325d08d09c4b68be4c6ff33f | 4590 | PARTIAL — validator integrated; VSpace lifecycle and cleanup remain under review |
| bootstrap/CMakeLists.txt | 8fb8688005ddb4ed453ebcb76507c812fada5302 | 65 | PASS 1 — CMake pre-embed verifier passed in QEMU/UEFI CI |
| tools/verify_hios_child_elf.py | 233d67e85ed51b91601f31a172686f06dd227021 | 141 | PASS 1 — manual review; Python tests passed, no final sign-off |
| tests/c/hios_elf_test.c | 9ea601d183c0ab0c52dcd1198f31ba7f88e03c56 | 168 | PASS 1 — regression cases added; 15 C host checks passed, no final sign-off |
| tests/test_hios_child_elf.py | 60ecc820139ecddbdefbea85805472d3fcaab004 | 104 | PASS 1 — regression cases added; Python suite passed, no final sign-off |
| .github/workflows/python-tests.yml | d2760fd6f05c80458bfb4ec8c9dc1e7faa54baee | 104 | PASS 1 — 15 C validator checks and 103 Python tests passed |
| .github/workflows/hios-bootstrap-qemu.yml | e0b691328e267ed12134ef5e838573a51f15af87 | 516 | PASS 1 — staging fix, QEMU and UEFI/OVMF workflows passed |

The new C validator uses bounded range arithmetic, memcpy for potentially unaligned on-disk structures, compile-time ELF structure-size assertions, fixed x86-64/4 KiB constraints, duplicate-page rejection, a single non-executable GNU_STACK entry, exact segment layout and relocation-section rejection. The same contract is enforced by the Python verifier.

**Validation status — PR #43 merged as `7c6f85ae45f346964a59198dc16e0ea73559fa3a`:**
- Host-side CI: GCC 13.3 compiled and ran 15 C validator checks; Python unittest discovery passed 103 tests.
- Native x86_64/QEMU: PASS. CMake ran the verifier before embedding; the built child ELF was accepted; root task linked with the extracted validator and reached the required bootstrap marker.
- UEFI/GRUB2/OVMF: PASS on the final PR head.
- Hosted workflow lint: PASS.
- X64 one-session proof checkpoint: SKIPPED; no formal proof claim.
- No local test/build execution is claimed. These CI results validate the tested paths only; they are not a full security sign-off.

## VSpace and service lifecycle rollback audit — pass 2 (2026-12-24)

Baseline: main commit `7c6f85ae45f346964a59198dc16e0ea73559fa3a`; `bootstrap/src/main.c` blob `7fbbb76184b67934325d08d09c4b68be4c6ff33f`, 4,590 lines. Method: manual control-flow review of the complete VSpace construction and teardown functions and their call sites. No local execution or fault injection was performed in this pass.

### Findings

| ID | Severity | Exact range | Finding | Evidence / impact |
|---|---|---|---|---|
| HIOS-AUDIT-VSPACE-001 | P2 | `bootstrap/src/main.c` child VSpace construction | PR #46 is merged to main (`7d6edf11...`) and journals child VSpace construction/rollback. | PARTIAL. The modeled rollback path is implemented; failure injection at each actual seL4 retype/map/configure syscall and review of pre-transaction failures remain open. No exploit is demonstrated. |
| HIOS-AUDIT-VSPACE-002 | P2 | `bootstrap/src/main.c` child VSpace rollback | PR #46 is merged to main; child teardown uses a dependency-ordered rollback journal with per-action completion state and retry. | PARTIAL. Host tests cover ordering and modeled failure; injection at every actual seL4 unmap/delete/revoke syscall remains outstanding. |
| HIOS-AUDIT-SERVICE-001 | P2 | `bootstrap/src/main.c` service VSpace construction | PR #47 is merged to main (`ed0bd61b...`); post-initialization service retype/map failures enter the rollback journal and clean up owned service objects/sources. | PARTIAL. Early source/root-object failures before journal initialization remain outside the transaction; actual syscall-level failure injection at every retype/map/configure stage remains open. No privilege escalation is demonstrated. |
| HIOS-AUDIT-SERVICE-002 | P2 | `bootstrap/src/main.c` service teardown | PR #47 is merged to main (`ed0bd61b...`); service cleanup tracks suspend, unmap, delete and source-revoke actions in dependency order. | PARTIAL. Host tests model rollback order and suspend retry; failure injection at actual unmap/delete/revoke syscalls and a full post-resume matrix remain open. |

### Additional TCB lifecycle finding

| ID | Severity | Exact ranges | Finding | Disposition |
|---|---|---|---|---|
| HIOS-AUDIT-TCB-001 | P2 | Child, service and resident-supervisor TCB lifecycle | PR #46 and PR #47 are merged; child/service TCB suspension/deletion is journaled and tied to VSpace cleanup ordering. | PARTIAL. Resident-supervisor startup/invalid READY-handshake paths remain outside the service transaction; real TCB suspend/delete failure injection and exhaustive post-resume coverage remain outstanding. No privilege escalation is demonstrated. |

### Positive invariants observed

- Normal service teardown call sites suspend the client/server TCBs before calling `cleanup_service_vspace` (lines 2731-2737 and 2932-2942).
- Child VSpace teardown now suspends and deletes the child TCB through the journal before unmapping frames/page tables; the CNode/endpoints are deleted after VSpace rollback. This is implemented in PR #46 and awaits CI/fault-path validation.
- Service page tables are unmapped before their capability slots are deleted (cleanup function, lines 2247-2284).

### Remediation status — partial child VSpace integration in PR #46

- Child VSpace now reserves a delete action before each retype/copy and an unmap action before each frame/page-table map.
- Temporary parent staging mappings are journaled and marked complete only after successful immediate unmap; the intentionally retained shared-parent mapping remains pending until teardown.
- Child page-table hierarchy is unwound in dependency order: frame mappings, child PT, PD, PDPT; parent PT unmap is independent after frame unmaps.
- TCB suspension is itself a journal action. TCB deletion itself depends on successful suspension. Every child frame/page-table unmap depends on TCB deletion, and every VSpace capability deletion depends on completed unmaps; if suspension or TCB deletion fails, dependent cleanup remains pending.
- The source Untyped revoke is last and depends on deletion of all created/copy capabilities.
- The context has static lifetime in the caller, so failed rollback state is not lost when setup returns. Cleanup retries transient failures up to three times.
- Reused framebuffer parent page-table capability is deliberately not deleted; its presence is checked after rollback.
- Host tests model a one-shot TCB-suspend failure and assert the order suspend → delete TCB → unmap frames → unmap tables → delete VSpace caps → revoke source. Latest host job `159545701047` PASS: `HIOS_ROLLBACK_TEST checks=136 failures=0`; ASan/UBSan PASS; Python unittest discovery PASS (103 tests).

**Still not implemented:** service VSpace journaling, supervisor/service post-resume containment, syscall-level fault injection after every real seL4 operation, and exhaustive cleanup failure injection. Latest host job `159547743398` PASS: 136 rollback assertions, ASan/UBSan PASS, 103 Python tests PASS. Native QEMU job `159547871292` PASS: 10 independent cold runs, full Bootstrap/service/supervisor/isolation/W^X/cleanup markers, and NX-disabled fail-closed test. Workflow lint PASS; UEFI/GRUB2/OVMF remains in progress. Do not mark any lifecycle finding closed until those checks pass.

These are lifecycle/reliability/security-hardening findings, not evidence of an exploitable remote vulnerability.


## Rollback journal core — PR #45 (2026-12-24)

| File | Blob SHA | Lines | Review status |
|---|---|---:|---|
| `bootstrap/include/hios_rollback.h` | `4a4a6a2cc51a69325fb42d9eb3eaf0e18afdc84e` | 89 | PASS 1 — API review and host/sanitizer tests passed; no integration sign-off |
| `bootstrap/src/hios_rollback.c` | `47ecc0745a50fb8c3d2439926becb7a5c13fb2ec` | 215 | PASS 1 — dependency DAG, retries and completion markers passed host/sanitizer tests; no integration sign-off |
| `tests/c/hios_rollback_test.c` | `ed0d65372800695e3c75ad6117b5b69c9bfd0e4f` | 194 | PASS 1 — 118 host assertions and ASan/UBSan run passed |
| `bootstrap/CMakeLists.txt` | `026691ce7364adfb73e41df29aee5ad87c880bb1` | 66 | PARTIAL — journal added to target; QEMU/UEFI CI pending |
| `.github/workflows/python-tests.yml` | `e77eedf44c4aa34c55ca62b7ae13126a818082c9` | 125 | PASS 1 — GCC strict build, 111 host assertions, ASan/UBSan and 103 Python tests passed |

The journal uses fixed storage (64 actions, no heap allocation), reverse-order execution, explicit single-action dependency edges, retry retention for failed actions, independent-action continuation, and a clear operation that refuses to discard pending work. Dependency tokens must resolve to a later-registered action, ensuring a rollback dependency is visited earlier in reverse order.

**Scope limitation:** this is a tested generic primitive only. It is not yet called by child/service VSpace construction or cleanup. Findings HIOS-AUDIT-VSPACE-001/002 and HIOS-AUDIT-SERVICE-001/002 remain OPEN. No lifecycle defect is closed by this PR until integration and fault-injection tests exist.

**Validation history:** the initial single-edge journal head passed host CI with 95 assertions. Intermediate multi-edge revisions exposed two issues (a missing `<stdbool.h>` include and an escaped newline in the test source); both were corrected before the current successful run. Latest PR #45 final-head checks: host rollback tests, ASan/UBSan, Python suite (103 tests), native x86_64/QEMU, UEFI/GRUB2/OVMF, and workflow lint PASS. X64 one-session proof checkpoint SKIPPED.


## Child VSpace rollback integration — PR #46 (2026-12-24)

| File | Blob SHA | Lines | Review status |
|---|---|---:|---|
| \`bootstrap/src/main.c\` | \`44237a3f24ef6026c515ee7648ff8ae8d474cd71\` | 4971 | NOT REVIEWED — CI and runtime validation pending |
| \`tests/c/hios_rollback_test.c\` | \`d79b87ad92667c49b8cc85404ac29883926a73aa\` | 238 | PASS 1 — 136 host assertions and ASan/UBSan pass; source integration pending QEMU/OVMF |

Source ranges: child rollback context and callbacks \`203-590\`; child VSpace setup \`628-929\`; journal cleanup and retry wrapper \`931-1000\`; caller error and normal teardown \`3942-4005\`.

The journal is integrated only into the isolated child VSpace path. Service VSpace still uses the prior non-journaled path. Host dependency tests model suspension failure/retry ordering, but they do not inject failures into seL4 syscalls or prove kernel syscall atomicity. Runtime validation must confirm that the successful path retains the existing prototype behavior and that the new teardown order does not disturb the reused framebuffer page table.



## 2026-12-24 — current-main synchronization and additional findings

Current repository baseline: `main` at `7d6edf11b903fc5a682065bba693afb9c9e9397c`. The inventory table above remains a historical inventory for baseline `8629ecf2180567fa6b29f3b68477a88057b7cf85`; its 122-file count and recorded blob hashes must not be treated as current. The current main tree contains 129 tracked file blobs (148 tree entries including directories). A new exact-HEAD inventory and complete line coverage still need to be generated.

### Additional findings observed during this session

| ID | Severity | Location | Finding | Disposition |
|---|---|---|---|---|
| HIOS-AUDIT-BOOTINFO-001 | Input validation / P2 | `tools/hios_untyped_inventory.py` | The original helper lacked independent bounds validation for manually constructed `BootInfo` values. | REMEDIATION MERGED in PR #51 (`2ecd4b48...`): validates CNode size bits, untyped interval capacity, overlap with fixed slots, descriptor count and physical-range overlap. The function remains non-mutating and performs no allocator/retype operation. Final security audit and adversarial test review remain required. |
| HIOS-AUDIT-MANIFEST-001 | P2 | `tools/hios_build_manifest.py`, `tests/test_hios_build_manifest.py` | PR #48 removed output-symlink following; PR #128 (`c7b2a8e`) closes the input check/open race for regular-file inputs using `O_NOFOLLOW|O_NONBLOCK` plus `fstat`, pins output operations to a directory FD, and adds symlink-swap/FIFO/non-regular regression tests. | IMPLEMENTATION REMEDIATION MERGED. Exact PR #128 Python [#52814888805](https://github.com/alexalxandrov/HIOS/actions/runs/52814888805) PASS (29/29), QEMU [#52814888825](https://github.com/alexalxandrov/HIOS/actions/runs/52814888825) PASS (17/17), OVMF [#52814888816](https://github.com/alexalxandrov/HIOS/actions/runs/52814888816) PASS (10/10 cold boots). Inputs are opened no-follow/non-blocking and validated by descriptor; output writes use a pinned parent directory descriptor. Residual: this manifest is unsigned provenance, not a signature; parent artifact-directory trust and full independent line review remain in the global audit. |
| HIOS-AUDIT-CI-001 | Supply-chain hardening / P2 | `.github/workflows/*.yml` | PR #50 plus PR #127 pin every external GitHub Action reference across all 13 workflow files to immutable full commit SHAs; local reusable workflows remain local paths. | IMPLEMENTATION REMEDIATION MERGED in PR #127 (`5e23211`). Current-main scan found no mutable external Action references. Independent supply-chain review and owner-controlled branch protection/required checks remain separate governance requirements. |
| HIOS-AUDIT-GOV-001 | Repository governance / P2 | GitHub `main` branch settings | The GitHub branch metadata reports `protected=false`; required status checks and a protected merge gate are therefore not enforced by branch protection. | OPEN. Recommend owner review of branch protection, required CI checks and review policy. No settings were changed. |
| HIOS-AUDIT-DOC-001 | Documentation integrity / P2 | `docs/STATUS.md`, `docs/security/AUDIT-COVERAGE.md`, repository inventory | Previous chronology and older inventory snapshots are historical. | PARTIALLY REMEDIATED in PRs #127/#128: current-main inventory refreshed at `c7b2a8e017188b5aed3e86e32954755ac067712b` with 266 candidates and 3,700,520 bytes. Every row remains NOT REVIEWED; inventory is a coverage map, not line-level audit coverage or final sign-off. |

### Service rollback integration status — PR #47

PR [#47](https://github.com/alexalxandrov/HIOS/pull/47) was merged into `main` as `ed0bd61b148b281c99fdcd13dee9519aeee14f94`, integrating the rollback journal into server/client service VSpace lifecycle. Exact-head host tests, native QEMU and UEFI/GRUB2/OVMF passed; the UEFI run completed ten cold OVMF boots with GOP write/readback.

This is a material remediation of the earlier service rollback findings, but it is not a final security closure:
- Host tests model the dependency graph; they do not inject failures into actual seL4 syscalls.
- The resident Supervisor's own startup/READY-handshake containment remains outside the service transaction.
- Failures before service transaction initialization (early source selection/root-object creation) remain outside the journal.
- Exhaustive failure injection at each real retype, map, unmap, delete, suspend and revoke operation remains outstanding.

Therefore HIOS-AUDIT-SERVICE-001/002 and the service-related portion of HIOS-AUDIT-TCB-001 remain PARTIAL: implementation is merged, but independent line review, syscall-level fault injection and regression evidence for actual seL4 failure paths are still required. No lifecycle finding is closed solely by happy-path CI.

### Child VSpace rollback integration status — PR #46

The child VSpace rollback work from PR #46 is present in current main. Current-main host tests, QEMU and UEFI workflows passed on `7d6edf11...`. The old PR #46 "validation pending" note above is historical and superseded by these exact-main workflow results. However, the generic rollback test still does not establish correctness under failure of every actual seL4 syscall; complete syscall-level fault injection remains open.

### Scope remains open

No file has `AUDIT COMPLETE`. The manual review of `main.c` is still partial; the new service lifecycle changes require a fresh line-level review. The inventory must be regenerated against current main before any file-level status is upgraded. CI success, source hashes and boot markers are supporting evidence only, not a security sign-off.


### Debug-profile finding clarification from exact build evidence

The initial wording of HIOS-AUDIT-CONFIG-001 should not be read as evidence that the child ELF contains no debug information. Inspection of the exact PR #47 QEMU evidence artifact from run `51622388065` showed:

- `CMAKE_BUILD_TYPE=Debug` and `KernelDebugBuild=ON` in the captured `CMakeCache.txt`.
- The child ELF contains `.debug_info`, `.debug_abbrev`, `.debug_line`, `.debug_frame` and symbol/string tables.
- The loadable RX `.text` section is `0x0fe4` bytes (4,068 bytes) inside the single 4-KiB page enforced by `bootstrap/child/child.ld`, leaving only 28 bytes.
- The child target still explicitly defines `NDEBUG`, uses `-Os`, uses `-fomit-frame-pointer`, disables runtime unwind tables and disables stack protector. The ELF's `.debug_frame` is present, so the absence of runtime `.eh_frame` must not be described as absence of all unwind/debug metadata.

The original finding was a policy gap, not a confirmed vulnerability. Current main superseded the single-page/eight-page constraint with a contiguous 25-page RX region, one frame per mapped RX page, matching C/Python page-level overlap checks and linker assertions. `HIOS_CHILD_DEBUG_PROFILE` defaults ON; the debug profile uses `-Og -g3`, retains assertions and frame pointers, and the QEMU workflow explicitly checks `.debug_info`, `.debug_frame` and the cache setting. The old PR #52 branch (one-to-eight RX pages) was closed as superseded because it diverged 33 ahead / 1,834 behind main. Residual exceptions remain: stack protector and runtime unwind tables are disabled for the freestanding child; `.debug_frame` is retained. The default debug-profile portion is implemented; residual per-component maximum-debug policy and trusted canary/unwinder decisions remain open.


### GitHub Actions immutable pinning — PR #50

PR [#50](https://github.com/alexalxandrov/HIOS/pull/50) merged to main as `2e67caee48ab7a8a533fb2b3aa9aa2f6a5573007` and pins external GitHub Actions in most workflows to verified full commit SHAs. A current-main inventory then found four remaining mutable `actions/checkout@v4` references in graphics, input, resource-accounting and storage workflows. This FS-10 candidate pins those four to the same verified `11d5960a326750d5838078e36cf38b85af677262` commit; exact-head workflow validation is pending. Branch protection remains a separate owner-governance decision.


### Untyped inventory CNode bounds — PR #51

PR [#51](https://github.com/alexalxandrov/HIOS/pull/51) merged to main as `2ecd4b482fb1f3cd62156d55203700d42bb5c929`. Current `build_untyped_inventory()` validates root CNode capacity, fixed-slot overlap, descriptor count, alignment, 64-bit range overflow and physical-range overlap. It remains a non-mutating metadata inventory; no allocator or retype behavior was added. The implementation remediation is present; full line-level security sign-off remains open.



## 2026-12-30 — FS-08/FS-09/FS-10 candidate inventory

Candidate branch: `feature/fs08-runtime-cache-20261230`, tree/commit at inventory capture `24b26a4a3a2ca21b3354100f9768701229606e30`.

This inventory records files changed relative to `main` for the FS-08 candidate and the FS-09/FS-10 documentation. **It is not a security review or sign-off.** All executable, test, CMake and workflow changes below remain **NOT REVIEWED** for final security purposes. A targeted initial read of the cache contract and FS service wiring is not independent review and does not justify PASS 1 or AUDIT COMPLETE.

| Path | Change | Blob SHA | Bytes | Audit status |
|---|---|---|---:|---|
| `.github/workflows/hios-storage-host.yml` | modified | `ffc249a7b41af9739ba505f0d31e8f2015876455` | 24296 | NOT REVIEWED |
| `bootstrap/child/CMakeLists.txt` | modified | `09695a20803d4395f97043280bbc2a51db4943bd` | 4214 | NOT REVIEWED |
| `bootstrap/child/hios_fs_service.c` | modified | `e69991937ca2e8ab1fdc8f3b791ca148f58f8c9c` | 38665 | NOT REVIEWED |
| `services/storage/CMakeLists.txt` | modified | `ff767da71af5182e2272b2d32cd2b3581ba5895c` | 12159 | NOT REVIEWED |
| `services/storage/include/hios_block_cache.h` | added | `37895de16bfd62b88b34c55d75755044eb7f503c` | 2662 | NOT REVIEWED |
| `services/storage/src/hios_block_cache.c` | added | `f94059d93558d39dbecc865f3ce20e042161676f` | 9238 | NOT REVIEWED |
| `services/storage/src/hios_block_cache_compact.c` | added | `80ca0994a04d9714888c97bbb78059a766c199b6` | 3938 | NOT REVIEWED |
| `tests/c/hios_block_cache_test.c` | added | `19362f987dd08898327f2813f572f96aa7eb2a0f` | 7265 | NOT REVIEWED |
| `tests/c/hios_block_cache_compact_test.c` | added | `23ef23a4d1af3db7dc6953335be7b0aee9d5ec0a` | 2939 | NOT REVIEWED |
| `tests/c/hios_block_cache_bench.c` | added | `175c22eeaaf53bbfd496c94f2474c1ee4160d284` | 6539 | NOT REVIEWED |
| `tests/c/hios_vfs_ext4_backend_test.c` | modified | `d025e4e85b7d28dc3da4ac124e7e108e0bdfe0b9` | 8629 | NOT REVIEWED |
| `docs/research/HIOS-FS-08-CACHE-DESIGN-20261230.md` | modified | `43c583bef243b474d183514d9823eacee6b212ef` | 9626 | documentation review pending |
| `docs/research/HIOS-SYSTEM-MOUNT-LAYOUT-FS-09-20261230.md` | added | `23ccb2c7fc62f40441772f4988297628ab6047ef` | 8359 | documentation review pending |
| `docs/research/HIOS-FS-10-RELEASE-QUALIFICATION-20261230.md` | added | `6e6a04c1583445526935393817e24dcfb8a987a9` | 5599 | documentation review pending |
| `docs/STATUS.md` | modified | `c01d7dbda695da14bb1aaa9e94400621f8410cf7` | 196205 | documentation review pending |
| `docs/research/HIOS-FILESYSTEM-END-TO-END-ROADMAP.md` | modified | `d0f65e848b50e90114eac7d5b725e97bbc5c1aad` | 48298 | documentation review pending |

Before any file-level status is upgraded, regenerate this inventory against the final candidate tree, inspect the complete diff and exact line ranges, record review methods/tools/versions, enumerate findings and fixes, run the required regression set, and document residual risks. The repository-wide audit remains OPEN; no FS-08 or FS-09 change receives final security sign-off from CI success alone.


## 2026-12-30 — final FS-08 candidate inventory (runtime cache acceptance)

Final candidate tree: `addbcfd7dd840c91fcce02e59e833fc1df2318f9`. This inventory is a change map against `main`, **not** a line-by-line security review. Every executable, test, build and CI file remains `NOT REVIEWED` for final security sign-off. Documentation rows are `documentation review pending`. The self-referential ledger file is excluded from this table.

| Path | Change | Blob SHA | Bytes | Audit status |
|---|---|---|---:|---|
| `.github/workflows/hios-bootstrap-qemu.yml` | modified | `1e2554936bd181728527eff2ce6a79ae08b0df18` | 50636 | NOT REVIEWED |
| `.github/workflows/hios-storage-host.yml` | modified | `ffc249a7b41af9739ba505f0d31e8f2015876455` | 24296 | NOT REVIEWED |
| `bootstrap/child/CMakeLists.txt` | modified | `09695a20803d4395f97043280bbc2a51db4943bd` | 4214 | NOT REVIEWED |
| `bootstrap/child/child.ld` | modified | `6a96b033991f95318ba17f8bfb9a36630b82de0c` | 2623 | NOT REVIEWED |
| `bootstrap/child/hios_fs_service.c` | modified | `1a00706085705937a7ea9b1243cba668c9dde080` | 39372 | NOT REVIEWED |
| `bootstrap/src/hios_elf.c` | modified | `d5e2d70b6201a8d4c9e8536c016b68544afa3784` | 8610 | NOT REVIEWED |
| `bootstrap/src/main.c` | modified | `4a839d62f2e57f07312b64bb8b1f6eb4aada20ac` | 436648 | NOT REVIEWED |
| `services/storage/CMakeLists.txt` | modified | `ff767da71af5182e2272b2d32cd2b3581ba5895c` | 12159 | NOT REVIEWED |
| `services/storage/include/hios_block_cache.h` | added | `37895de16bfd62b88b34c55d75755044eb7f503c` | 2662 | NOT REVIEWED |
| `services/storage/src/hios_block_cache.c` | added | `f94059d93558d39dbecc865f3ce20e042161676f` | 9238 | NOT REVIEWED |
| `services/storage/src/hios_block_cache_compact.c` | added | `8a72c12bb7d94de1e24e74e73f913ec000369977` | 6085 | NOT REVIEWED |
| `tests/c/hios_block_cache_bench.c` | added | `175c22eeaaf53bbfd496c94f2474c1ee4160d284` | 6539 | NOT REVIEWED |
| `tests/c/hios_block_cache_compact_test.c` | added | `ac7bff7687359038333e030653ba1bb6601da34f` | 3529 | NOT REVIEWED |
| `tests/c/hios_block_cache_test.c` | added | `19362f987dd08898327f2813f572f96aa7eb2a0f` | 7265 | NOT REVIEWED |
| `tests/c/hios_elf_test.c` | modified | `30142159cd4d6d5d3e1fe5b7bd16b455e8479810` | 6622 | NOT REVIEWED |
| `tests/c/hios_vfs_ext4_backend_test.c` | modified | `d025e4e85b7d28dc3da4ac124e7e108e0bdfe0b9` | 8629 | NOT REVIEWED |
| `tests/test_hios_child_elf.py` | modified | `587a9e9eb3582f45b1ed8c12ec7ef2be721a1eed` | 5953 | NOT REVIEWED |
| `tools/verify_hios_child_elf.py` | modified | `c1cd9dda583db449141d713cd03dfc07764e5483` | 6675 | NOT REVIEWED |
| `docs/STATUS.md` | modified | `6b9b9079add44059cdabc7cec4085fca4618e366` | 200582 | documentation review pending |
| `docs/research/HIOS-FILESYSTEM-END-TO-END-ROADMAP.md` | modified | `ac9b91da918ff97670b5f02372055cbc5595b819` | 51063 | documentation review pending |
| `docs/research/HIOS-FS-08-CACHE-DESIGN-20261230.md` | added | `91e91855b8f00a42a104d36dab268b9168221c85` | 13192 | documentation review pending |
| `docs/research/HIOS-FS-10-RELEASE-QUALIFICATION-20261230.md` | added | `4e0ba8169f918cd0685a8bc1b0febd038210c100` | 8643 | documentation review pending |
| `docs/research/HIOS-SYSTEM-MOUNT-LAYOUT-FS-09-20261230.md` | added | `23ccb2c7fc62f40441772f4988297628ab6047ef` | 8359 | documentation review pending |

The source review needed for FS-10 must inspect every changed line and its call-chain/context; in particular: cache storage ownership and alias/bounds behaviour, invalidation ordering around all write/FLUSH failure paths, post-mount workspace lifetime, cache state transitions during unmount/remount/recovery, CSpace slot/quota arithmetic, grouped RX-frame rollback ordering, ELF page-boundary/W^X mapping, linker and validator agreement, and CI's exact-source image/provenance checks.

The QEMU/OVMF and sanitizer passes are functional evidence only. They do not upgrade any file above to PASS 1 or AUDIT COMPLETE. Repository-wide audit remains **OPEN**.


## 2026-12-30 — FS-09 rebased VFS client/file-manager candidate inventory

Candidate branch: `feature/fs09-vfs-client-rebased-20261230`, based on FS-08-complete main. The following additions and integration changes are inventoried here; this register is not a security sign-off. Final review remains **PENDING** for every executable, test, build and workflow file.

| Path | Blob SHA | Audit status |
|---|---|---|
| `services/vfs/include/hios_vfs_file_manager.h` | `7e8fabc9fe134209d871b562f0f545b681165d03` | NOT REVIEWED |
| `services/vfs/include/hios_vfs_rpc_client.h` | `68dab1ddf771338e87dda18d38eb2034c136c71d` | NOT REVIEWED |
| `services/vfs/include/hios_vfs_rpc_sel4_transport.h` | `b6e788bfbcbc496cb0bcbb40d7b5e8e9f3eda576` | NOT REVIEWED |
| `services/vfs/src/hios_vfs_file_manager.c` | `f7de5ca600ee1d8f1532ce55ff52f5ffe5996475` | NOT REVIEWED |
| `services/vfs/src/hios_vfs_rpc_client.c` | `884e96a4bbd81360a91e2da8e2dec7f1b9f791a8` | NOT REVIEWED |
| `services/vfs/src/hios_vfs_rpc_sel4_transport.c` | `e8cbbcf1654c6c596805763faac4a50414244d56` | NOT REVIEWED |
| `tests/c/hios_vfs_file_manager_test.c` | `3f13ad9026b509bbb41cf860df86ad985d01045e` | NOT REVIEWED |
| `tests/c/hios_vfs_rpc_client_test.c` | `9c3a32bd6477aad164f73caf653f538fa055344d` | NOT REVIEWED |
| `tests/c/hios_vfs_rpc_sel4_transport_test.c` | `bfbead040a968e74866442db3a05abfe45919a31` | NOT REVIEWED |
| `tests/stubs/sel4/sel4.h` | `450592768658acc42ffe0c497e50209d5c3a1ee3` | NOT REVIEWED |
| `services/storage/CMakeLists.txt` | `546e67423238a98bc49b0bd59c268ebafb72b810` | NOT REVIEWED |
| `.github/workflows/hios-storage-host.yml` | `af544782c3c2a271c8218fa413ee86f15634c833` | NOT REVIEWED |
| `docs/research/HIOS-FS-09-VFS-CLIENT-20261230.md` | `90ec638fba2c714f1cadb74b1518a782c15eb613` | documentation review pending |

An engineering pass added defensive overlap checks and regression cases for the file-manager object/client, read destination/output, and seL4 transport/shared-page ranges. That targeted defect work does not replace line-by-line security review, live seL4 IPC qualification, or the global audit. Global audit remains **OPEN**.


## 2026-12-30 — current-main source/build/test/CI inventory refresh

- Baseline main: `e5bef90923becf0913a6fd59c4393a555c047f6a`.
- Candidate source/build tree (four remaining workflow-action pins, QEMU/OVMF trigger alignment and exhaustive COW test candidate): `60953fef1eabd2667f5f518a08abcaac8db95457`.
- Inventory file: [REPOSITORY-AUDIT-INVENTORY-20261230.csv](REPOSITORY-AUDIT-INVENTORY-20261230.csv).
- Scope: 266 executable/source/build/test/CI/import candidates, 3,693,363 bytes total. Each row records exact path, byte count and blob SHA. `tests/c/hios_ext4_write_test.c` is updated in this PR candidate with an all-write/all-FLUSH COW overwrite recovery sweep.
- The inventory is a change-coverage map, not a line-level review. Every row remains `NOT REVIEWED`; no PASS 1 or AUDIT COMPLETE claims are created by this refresh.
- It excludes prose-only documentation, the audit ledger itself and the inventory CSV itself. Imported third-party code is included when it matches the executable/source/build candidate patterns; separate license/provenance review remains required.

### Current FS-08/FS-09 evidence state

FS-08 and the FS-09 client/model increment are merged. The latter is PR [#125](https://github.com/alexalxandrov/HIOS/pull/125), merged as `a6e79478188f77082dfc7ba34dd7c7af9399b315`. Exact functional source commit `115215635fa77717a0430d123d447337b4ddc72c` passed Storage Host Core (64 RPC client, 34 host transport shim, 138 file-manager checks; ASan/UBSan; CTest 29/29), Python, and 10/10 QEMU cold boots plus bounded rollback fault injection. The bounded same-inode COW overwrite + SYNC path is implemented. The exhaustive COW write/FLUSH recovery sweep passed exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271): 15 writes (9 old/6 new), 7 FLUSHes (4 old/3 new), ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke (source test blob `6c165159f06075087a2703fe23e2f5e62f051f0b`). The transport is still host-shim tested; no live app TCB IPC, persistent VFS service, process launcher or graphical file-manager application exists.

### Closed/superseded PR hygiene

- PRs #46 and #47 are merged; basic child/service rollback journals exist. Real syscall-level seL4 fault injection at every retype/map/unmap/delete/suspend/revoke step remains open.
- PRs #48, #50 and #51 are merged; build-manifest symlink, Action pinning (most workflows) and untyped-slot validation remediations are present in main.
- PR #52 is closed as superseded by current main's 25-page RX mapping and default debug profile; its stale branch is not to be merged.

Global audit remains **OPEN**. Main is currently unprotected; branch protection and required checks require an owner-controlled GitHub governance decision.


### FS-09 COW save transaction review note

The bounded backend does not implement a generic atomic rename-over-existing-target primitive. It does implement same-inode copy-on-write via `hios_ext4_overwrite_file()`: allocate a fresh contiguous extent, write/FLUSH ordered data, then atomically publish the new inode extent and free the old extent in one JBD2 metadata transaction. The File Manager model's existing-file replacement calls this through VFS WRITE (or TRUNCATE for empty data), then SYNC. The current C test `test_copy_on_write_recovery_boundaries()` checks a pre-commit fault (old contents survive) and a committed journal replay (new contents survive). PR #127's full cut sweep across every write and FLUSH callback in the COW transaction passed exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271): 15 writes (9 old/6 new), 7 FLUSHes (4 old/3 new), ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke. Do not overstate this as multi-file/package atomicity, a general POSIX rename guarantee, or end-to-end application save acceptance.


### Exact COW overwrite fault-matrix candidate

`tests/c/hios_ext4_write_test.c` now includes `test_cow_overwrite_power_loss_at_every_write_and_flush()`. It measures the actual callback write/FLUSH counts for one same-inode COW overwrite, injects a failure at each observed boundary, reverts volatile writes to the last durable image, replays any committed JBD2 transaction, and checks that the recovered inode reads exactly the old or new full payload and points at the old/new extent accordingly. It uses disposable memory-backed images only. The code is in PR #127 at blob `6c165159f06075087a2703fe23e2f5e62f051f0b`; exact Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387) passed with writes=15 old=9 new=6 and flushes=7 old=4 new=3. The source line review remains NOT REVIEWED. This test does not establish multi-file/package atomicity or live application IPC.


### PR #127 full exact-head validation record — 2026-12-30

Exact PR-head `0ad2e6022123b8a12837c28f4ce564ca7fb2117d` validation:
- Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387): PASS; COW matrix `writes=15 old=9 new=6 flushes=7 old=4 new=3`, ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke.
- Graphics Host Core [#52807935373](https://github.com/alexalxandrov/HIOS/actions/runs/52807935373): PASS.
- Input Host Core [#52807935553](https://github.com/alexalxandrov/HIOS/actions/runs/52807935553): PASS.
- Resource Accounting [#52807935493](https://github.com/alexalxandrov/HIOS/actions/runs/52807935493): PASS.
- Python [#52807935367](https://github.com/alexalxandrov/HIOS/actions/runs/52807935367): PASS (29/29).
- seL4 X64 hosted refinement [#52807935292](https://github.com/alexalxandrov/HIOS/actions/runs/52807935292): hosted checks PASS; the separate proof job was SKIPPED by its explicit runner policy.
- Native bootstrap/QEMU [#52807935393](https://github.com/alexalxandrov/HIOS/actions/runs/52807935393): PASS, including boot marker and bounded Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52807935775](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775): PASS, 10/10 independent cold boots; 588 GOP banner pixels read back per run; PS/2 keyboard/mouse event path and Files preview checked. Evidence artifact [#18265486720](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775/artifacts/18265486720).

This is functional CI evidence, not a security review. The 266-row inventory remains NOT REVIEWED; no candidate is marked PASS 1 or AUDIT COMPLETE. The hosted X64 proof step was skipped by the workflow's explicit policy. QEMU/OVMF are disposable emulators; Target 001 and Secure Boot remain unqualified.


### Supply-chain and documentation disposition — PR #127 candidate

All 13 GitHub workflow files were scanned. All external Action references are full immutable commit SHAs; nine local reusable-workflow references are intentionally local paths. The four last mutable checkout tags were pinned in this candidate. Exact PR-head workflow results are recorded in `HIOS-FS-10-RELEASE-QUALIFICATION-20261230.md`. `HIOS-AUDIT-CI-001` implementation remediation is present; full project security sign-off remains open.


## Current-main inventory refresh after PR #128 — 2026-12-30

- Main baseline: `c7b2a8e017188b5aed3e86e32954755ac067712b`.
- Git tree: `f4bb97313c98e186d3b9a3d667013865328f95d7`.
- Inventory: [REPOSITORY-AUDIT-INVENTORY-20261230.csv](REPOSITORY-AUDIT-INVENTORY-20261230.csv).
- Candidate scope: 266 executable/source/build/test/CI/import files, 3,700,520 bytes.
- Each row records path, byte size, exact blob SHA and `NOT REVIEWED` status. The inventory is not a security sign-off.
- PR #128 closes the build-manifest symlink TOCTOU/FIFO implementation finding on its exact source. Global line-by-line review remains open.

---

## 2026-12-31 — incremental remediation delta after immutable FS-10 baseline

- The immutable baseline remains `b79d382154677981e5ee42853df8c84082500dd1`; baseline inventory remains 273 candidates / 3,802,800 bytes. The 10-file / 1,931-line baseline review count is not inflated by later edits.
- **SUP-001 remediated/retested:** PR [#149](https://github.com/alexalxandrov/HIOS/pull/149), merged as `fb3580c637b8403049a8d0bab4240210b98190b3`. Three post-fix files were read completely at exact blobs: `bootstrap/child/hios_supervisor_state.c` (SHA `56427419420f3bb258951e81eaac291deed4bae6`, 314 lines), `tests/c/hios_supervisor_state_test.c` (SHA `c34e066c04204a6ed3d56f52366f5ab780042f59`, 226 lines), and `tests/test_hios_supervisor_state.py` (SHA `413c726cb88d893f7bd5ae1e4d4b9c9b12efbd56`, 23 lines). All three exact-head workflows passed: Python #52964031290, QEMU #52964031280, UEFI/OVMF #52964031255.
- **PM-005 remediated/retested:** PR [#151](https://github.com/alexalxandrov/HIOS/pull/151), merged as `385b094c8cba0e085319fc2fa08c11eab3c346ad`. Two post-fix files were read completely at exact blobs: `bootstrap/src/hios_process_manager.c` (SHA `bbe6539139d3faa43f90630df48d3327a6b173d3`, 501 lines) and `tests/c/hios_process_manager_test.c` (SHA `8967905ae28db6df25e5381881e30fc9a5822a7f`, 349 lines). Exact-head checks all passed: PM host #52964709304, Python #52964709448, QEMU #52964709452 and UEFI/OVMF #52964709334.
- PM-001…PM-004 remain open. PM-002 has a narrow PM-2 build-bound image identity mitigation for one fixed probe but the PM-1 registry API itself still does not recompute digest bytes. PM-003 remains metadata-only resource accounting; PM-004 requires a single trusted serialized manager owner or a reviewed concurrency model before multiple callers are enabled.
- Incremental post-fix review totals: **5 files / 1,413 lines** (3 Supervisor files / 563 lines for PR #149; 2 Process Manager files / 850 lines for PR #151). These are exact post-fix blob reads and are reported separately from the immutable-baseline **10 files / 1,931 lines**. Do not convert this into a 15/273 baseline coverage claim.
- **PM-005 remediated/retested** by PR #151. **SUP-001 remediated/retested** by PR #149. **PM-001…PM-004 remain OPEN**. Full audit, supply-chain review, static analysis, fuzzing, complete release qualification and owner disposition are not complete; FS-10 remains **OPEN**.
- Coverage is still initial triage only. The full 273-file audit, supply-chain review, tool-version capture, static analysis, fuzzing, complete release qualification and owner disposition are not complete. FS-10 remains **OPEN**; this AI-led review is not an independent third-party audit or certification.


---

## 2026-12-31 — exact-blob prior-review carry-forward

- Immutable current baseline: `b79d382154677981e5ee42853df8c84082500dd1`; current inventory: `REPOSITORY-AUDIT-INVENTORY-FS10-B79D382-20261231.csv` (273 candidates / 3,802,800 bytes).
- A prior AI-led review ledger from baseline `39baddd5285347d0528154bbf57c82c2f459ec24` contains 54 records whose blob SHA exactly match the current immutable baseline. Three are duplicates of the 10 files already read directly in this run: `bootstrap/child/hios_supervisor_state.c`, `bootstrap/src/hios_elf.c`, `bootstrap/src/hios_rollback.c`.
- Net new baseline coverage carried forward: **45 complete files / 11,873 lines**, plus **6 partial files / 7,493 inspected lines**. Combined with the direct 10-file / 1,931-line baseline review, this gives **55 complete files / 13,804 lines and 6 partial files / 7,493 inspected lines** — 61 distinct files, with 212 of 273 candidates still without baseline review.
- Detailed SHA/range/provenance mapping: `FS10-CARRYFORWARD-REVIEW-DELTA-39BADD-TO-B79D382-20261231.csv`. The baseline inventory marks carried files with their reviewed ranges, original reviewer/date and source baseline. Carry-forward is permitted only for exact byte-identical Git blobs.
- Separately, the full 118-line `docs/research/SEL4-17.0.0-SOURCE-LOCK.md` was read at SHA `452988fbd0cea3732bf7dbcb222d241ac5e4c9e1`; it is a supporting documentation file outside the 273-code/build/test candidate denominator. The supporting verifier is carried forward at exact blob SHA `fc5832d1bd85b4d03db2e535015019e086b3496d`. Review note: `FS10-AI-LED-REVIEW-SOURCE-LOCK-20261231.md`.
- Current exact-blob findings carried forward: HIOS-AUDIT-IPC-001 (synchronous VFS Call/Reply availability gap) remains OPEN. HIOS-AUDIT-SOURCE-001 (upstream release-signature and untracked-input provenance gap) remains OPEN. The source-lock note was re-read after its documentation change; the validator itself has the same blob.
- Other historical findings were not treated as current when their affected code/artifact SHA changed. Input, Storage alias, freestanding memmove and Graphics require fresh source review; the older kernel W^X artifact requires a current artifact-level check. DOC-002 was corrected in the current docs delta (README ADR-0006 status, duplicate ADR-0007 index row, PR #130 live status).
- Current dispositions in the register: PM-001…PM-004, IPC-001 and SOURCE-001 OPEN; PM-005, SUP-001 and DOC-002 REMEDIATED / RETESTED. The full audit, static analysis, fuzzing, complete release qualification, toolchain provenance capture and owner risk disposition remain open. FS-10 remains **OPEN**.

