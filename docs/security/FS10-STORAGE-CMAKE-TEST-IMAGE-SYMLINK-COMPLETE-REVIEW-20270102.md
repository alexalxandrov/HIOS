# FS-10 baseline source review — storage CMake/test image integration

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  
**Path:** `services/storage/CMakeLists.txt`  
**Git blob SHA:** `546e67423238a98bc49b0bd59c268ebafb72b810`  
**File size:** 13,972 bytes / 226 lines  
**Coverage:** lines `1-226` (complete file-level manual read).

Related exact-baseline files inspected:

- `tests/c/hios_ext4_write_test.c`, blob `c787f87c82999e2883d33efe58060c34c3f2899b` (2,076 lines; previously reviewed at PASS-1). Relevant `export_partition_image()` helper uses `fopen(path, "wb")` at lines 101-108.
- `tools/hios_ext4_offline.c`, blob `73847c232d0ffe844fee8e95869c7093f78fc823` (649 lines; previously reviewed at PASS-1). CMake registers `recover` and `check` calls against generated image paths.

This is PASS-1 review of storage build/test integration, not a complete review of every CMake consumer or test. It is not a security sign-off, independent audit, certification or formal verification.

## Scope and relevant behavior

The CMake file builds the storage core, the offline ext4 utility and a set of host tests. It registers `hios-storage-ext4-write` as a CTest test, then adds dependent offline recovery/check tests against fixed `/tmp/hios-ext4-*.img` paths. It also uses fixed `/tmp` names for several directory-state images.

The producer test helper in `tests/c/hios_ext4_write_test.c` exports these fixed paths using `fopen(path, "wb")`: `hios-ext4-directory-created.img`, `hios-ext4-directory-removed.img`, `hios-ext4-directory-rename.img`, `hios-ext4-created-file.img`, `hios-ext4-unlinked-file.img`, and `hios-ext4-recovery-needed.img`.

`fopen(..., "wb")` follows a pre-existing symbolic link and truncates its target. Because the image paths are predictable and reside directly in the shared system `/tmp` directory, an unprivileged local user able to create the relevant symlink before the test runs can cause the CTest process to truncate a file that the test runner itself is permitted to write. The CMake `DEPENDS` relationship ensures the exporter is run before the offline recovery/check consumers; it does not make the export operation safe.

## Finding HIOS-AUDIT-TEST-EXT4-001 — P2 (provisional) — predictable /tmp test images are opened with symlink-following truncation

**Status:** OPEN.

### Evidence

1. `services/storage/CMakeLists.txt` registers `hios-storage-ext4-write` and offline recovery/check tests using fixed `/tmp/hios-ext4-*.img` paths.
2. `tests/c/hios_ext4_write_test.c` defines `export_partition_image()` at lines 101-108 and calls `fopen(path, "wb")` without `O_NOFOLLOW`, `O_EXCL`, a private directory, or an equivalent safe creation primitive.
3. The helper writes the complete disk image through the returned `FILE *`, so a symlink target is truncated before image bytes are written.
4. The offline consumer's `open_image()` uses `O_NOFOLLOW`, but that is too late: the producer already followed and wrote through the symlink.

### Impact and preconditions

An attacker with local write access to `/tmp` can pre-create a symlink at a predictable image path pointing to a file writable by the test runner. When the runner executes CTest, the exporter truncates that target. This is a local test-harness arbitrary-file truncation/denial-of-data issue, not a runtime HIOS kernel or storage-driver vulnerability. Exploitation requires the attacker to predict the test invocation and target a file writable by the test user. P2 is provisional and may be downgraded by owner disposition.

### Required remediation

- Stop exporting generated images directly to fixed paths in shared `/tmp`.
- Use an isolated per-build or per-test directory whose parent is not writable by other users, and make paths consistent between the CTest producer and offline consumer.
- Open image outputs with a no-follow, exclusive-create pattern (for example `open(..., O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC, 0600)` followed by writes), not a symlink-following `fopen("wb")`.
- Ensure cleanup cannot unlink or overwrite paths outside the test-private directory.
- Add a regression test that places a symlink at the candidate output path and proves the target file remains unchanged and export fails closed.

### Validation status

- Full manual read: all 226 lines of the immutable-baseline `services/storage/CMakeLists.txt`.
- Producer and consumer path handling inspected in the exact-baseline sources listed above.
- No remediation, new test, build, sanitizer or CTest run has been performed for this finding yet.
- FS-10 remains OPEN; no risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.


## Additional producer and consumer scope

Targeted inspection of the immutable-baseline tests/c/hios_ext4_format_test.c (blob 3ff633189008ba20f6c2ce18a170b8c50ac73302, 343 lines) found the same fopen(path, "wb") pattern in its export_partition_image() helper. It exports predictable /tmp/hios-ext4-one-group-format.img, /tmp/hios-ext4-small-ram-profile.img and /tmp/hios-ext4-multi-group-readonly.img files. The host workflow then invokes e2fsck against these and the writable-test images using fixed /tmp paths. This is in scope for the same finding; this targeted inspection does not claim a full-file PASS-1 of the formatter test.

PR #188 now applies the private build-directory / exclusive no-follow output contract to both hios_ext4_write_test.c and hios_ext4_format_test.c, shares the test-image directory through CMake compile definitions, updates offline CTest and e2fsck paths, and passes a dedicated symlink-target-preservation test in each test executable. The workflow's standalone ASan/UBSan invocations are also directed to a separate runner-temp test-image directory.
