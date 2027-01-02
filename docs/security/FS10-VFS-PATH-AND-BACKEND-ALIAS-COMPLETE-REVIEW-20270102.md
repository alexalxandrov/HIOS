# FS-10 baseline source review — VFS path layer and backend adapters

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`

## Files read completely

- `services/vfs/src/hios_vfs.c`: 152 lines, blob `1742a8796802e66e2dd9da5f1938e0b0aff2bc0b`.
- `services/vfs/src/hios_vfs_fatfs_backend.c`: 141 lines, blob `c31696315e1619051d9d540e28abff2343fd20d1`.
- `services/vfs/include/hios_vfs.h`: 71 lines, blob `d79c842ffa01b49a25887993a6b9a4f5e7dbc9f8`.
- `services/vfs/include/hios_vfs_backends.h`: 13 lines, blob `076da46757ceb7631884fae513cc3c7909e94162`.
- `services/vfs/include/hios_vfs_namespace.h`: 245 lines, blob `9823a5d858caf29546b92aff59a9eda6887df4ee`.
- `services/vfs/src/hios_vfs_namespace.c`: 865 lines, blob `065d717492d777bfbfd41f6598aa8fffdafb2c25`; exact baseline blob carried forward from earlier PASS-1 review and re-read in full in this pass.
- `services/vfs/src/hios_vfs_ext2_backend.c`: 163 lines, blob `d0753e1895861ec2d022ad7c7e1065f4e2a2091b`; exact baseline blob already recorded as PASS-1 complete.
- `services/vfs/src/hios_vfs_internal.h`: 51 lines, blob `0eddb9463333c746d75e49fc87bedaaf456d9dd2`; exact baseline blob already recorded as PASS-1 complete.

Targeted corroborating tests inspected: `tests/c/hios_vfs_test.c`, blob `502735ed9067703ed41bd4dc7cd50fc98ad2263b`, 640 lines (including its path-layer and namespace alias-test sections). This test file is not claimed as a complete PASS-1 read in this note.

This is PASS-1 source review, not security sign-off, independent third-party audit, certification or formal verification.

## Finding HIOS-AUDIT-VFS-PATH-ALIAS-001 — P3 (provisional) — VFS output objects can overlap the borrowed Block descriptor

**Status:** OPEN.

### Evidence

1. `hios_vfs_init()` checks overlap between the `hios_vfs_t` output, the ext2 volume and workspace, but does not check `vfs` against `volume->device`. After validating the root inode it writes `vfs->volume`, `vfs->workspace` and `vfs->workspace_bytes`; if `vfs` aliases the Block descriptor, these writes overwrite the descriptor fields.
2. `hios_vfs_lookup()` checks `result` against path, VFS object, ext2 volume and workspace, but not against `vfs->volume->device`. It writes the completed stat fields after the lower-level ext2 lookup has returned. The lower-level ext2 functions cannot catch this alias because the outer stat result is not passed to them.
3. `hios_vfs_read()` also omitted an explicit device-descriptor overlap check, although its call to `hios_ext2_read()` independently rejects that destination overlap. This is included as a boundary-consistency fix rather than a separate impact path.
4. The public `hios_vfs.h` contract documents disjointness from the volume/workspace but does not explicitly include the borrowed Block descriptor.
5. `tests/c/hios_vfs_test.c` tests path/result and path/destination aliases but does not test output storage against the device descriptor.

### Impact and preconditions

A trusted caller that passes the Block descriptor storage as a VFS output object can corrupt the device context, geometry or callback pointer while the VFS API reports success (for init/lookup) or can cause later I/O to fail. No direct application-controlled arbitrary-pointer path, code execution or privilege escalation is established. P3 is provisional.

### Required remediation

- Reject `vfs` overlap with `volume->device` before any reads or writes in `hios_vfs_init()`.
- Reject `hios_vfs_lookup()` result overlap with `volume->device` before traversal/result publication.
- Keep `hios_vfs_read()` destination overlap rejection at the VFS boundary as well as in the ext2 implementation.
- Document the Block descriptor in the public VFS disjointness preconditions.
- Add tests that overlay each VFS output/destination with the live Block descriptor and verify `BAD_ARGUMENT` plus byte-for-byte preservation.

**Remediation PR:** #189 adds these checks and regression tests. Exact-head validation is pending.

## Finding HIOS-AUDIT-VFS-NS-MOUNT-001 — P3 (provisional) — mount accepts a backend ops table overlapping namespace storage

**Status:** OPEN.

### Evidence

1. `hios_vfs_namespace.h` requires the namespace, mount path, operations table and mount-id output to be disjoint; the general backend contract also says backend context must not alias the namespace or caller output storage.
2. `hios_vfs_namespace_mount()` validates namespace/path, namespace/mount-id, path/mount-id and ops/mount-id overlap, but omits namespace/ops and path/ops overlap checks.
3. The `ops` table is retained as a borrowed pointer in `ns->mounts[slot].ops`.
4. If the operations table is placed in an unused namespace directory-state buffer, mount accepts it. A later `hios_vfs_namespace_opendir()` selects that directory slot and clears `slot->backend_state` before invoking its backend `opendir` callback. This clears the retained operations table; the subsequent callback dereference can become a null function-pointer call. This is a deterministic service-availability failure under an invalid caller memory layout.
5. The baseline namespace tests exercise path/output alias rejection, but not an operations table overlaid on namespace storage.

### Impact and preconditions

A misconfigured or faulty trusted mount caller can register a borrowed callback table inside namespace-owned memory. Ordinary directory operations then overwrite that table and can crash the VFS service. No untrusted application-controlled mount API or privilege escalation is demonstrated. P3 is provisional.

### Required remediation

- Reject operations-table overlap with the namespace object and mount path during mount registration.
- Preserve the documented lifetime/non-aliasing contract for borrowed ops/context.
- Add a regression test that stores a valid ops table in a namespace-owned unused directory-state buffer and confirms mount fails before publishing a mount slot.

**Remediation PR:** #189 adds namespace/ops and path/ops overlap checks with the negative test. Exact-head validation is pending.

## Additional review observations

- The FatFs backend stages `stat` and directory-entry results through local objects before publishing outputs, validates directory state ownership against the active volume, and delegates output/volume alias checks to the FatFs adapter.
- The ext2 backend remains read-only, stages dirent output, and advances its cursor only after successful entry and child-inode validation. Its full-file PASS-1 review is recorded separately.
- The namespace API is caller-serialized and fixed-capacity as documented; this review does not establish thread safety or reentrancy.

## Validation status

- Full-file manual reads: the five VFS files listed above, plus the exact-blob namespace implementation and previously reviewed ext2 backend/internal path validator.
- Targeted alias test source ranges were inspected; no complete PASS-1 review is claimed for `tests/c/hios_vfs_test.c`.
- No build, sanitizer, fuzz, QEMU, OVMF or physical-device run has been performed for this review note. PR #189 carries the regression tests and awaits exact-head CI.
- FS-10 remains OPEN. No residual risk is owner-dispositioned. This is owner-directed AI-assisted self-review, not independent third-party assurance.
