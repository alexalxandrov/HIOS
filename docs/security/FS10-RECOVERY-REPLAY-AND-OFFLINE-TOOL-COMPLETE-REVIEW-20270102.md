# FS-10 baseline source review — recovery replay and offline ext4 tool

**Review date:** 2027-01-02 UTC  
**Reviewer:** ChatGPT GPT-6, owner-directed AI-assisted self-review  
**Immutable baseline:** `b79d382154677981e5ee42853df8c84082500dd1`  

All four files below were read in full:

| Path | Blob SHA | Lines | Bytes |
|---|---|---:|---:|
| `services/vfs/src/hios_vfs_recovery_replay.c` | `65f0d403bda97606dded7a1324efca88546f3182` | 242 | 12,430 |
| `services/vfs/include/hios_vfs_recovery_replay.h` | `7d0778f48e933c832f3a9f53991d2668d2220186` | 51 | 2,025 |
| `tests/c/hios_vfs_recovery_store_test.c` | `4f15581b60ce99666a5a35ca0aa7a1efc6000859` | 174 | 9,555 |
| `tools/hios_ext4_offline.c` | `73847c232d0ffe844fee8e95869c7093f78fc823` | 649 | 24,780 |

Total: 1,116 lines / 48,790 bytes.

This is PASS-1 review of the bounded replay implementation, its API contract, store test and host offline utility. It is not a security sign-off, independent audit, certification or formal verification.

## Review observations

- The replay API validates the sealed recovery store and provenance binding, independently rebuilds a fresh JBD2 snapshot, compares the stored/fresh summary, re-reads the journal superblock, replays only ACTIVE DATA entries, flushes home blocks, writes the JBD2 empty marker, flushes, clears ext4 RECOVER and flushes before retiring/scrubbing the volatile store.
- The replay API documents that all buffers must be disjoint and enforces many pairwise ranges. The nested `reader->workspace` is also used as internal scratch; callers must keep it separate from store, result and other output buffers. The implementation's explicit overlap matrix does not enumerate every possible pair involving that nested workspace, so caller-side adherence to the documented precondition remains important.
- The recovery-store test covers sealed binding, provenance mismatch, duplicate operation rejection, caller mutation isolation, integrity corruption, retirement and payload scrubbing. It does not directly exercise the full replay sequence or crash/failure boundaries in `hios_vfs_recovery_replay_from_store()`.
- `tools/hios_ext4_offline.c` performs the replay path through a writable regular-file image, uses `fdatasync` barriers and then runs the offline clean checker. Its preflight `verify_status` is diagnostic; the replay function performs its own authoritative snapshot verification before writing.
- The offline utility opens with `O_NOFOLLOW` and requires a regular, aligned file, but does not take an advisory lock or create a private immutable copy. Correctness therefore assumes no other process mutates the image concurrently; the reader API also documents backing-image stability. This is recorded as an operational assumption, not a confirmed exploit.

## Finding disposition

No standalone security finding was opened at PASS-1 depth. The absence of a dedicated replay integration/fault-injection test is a release-qualification gap, not proof of an implementation vulnerability. The API's disjoint-buffer precondition and backing-image stability assumption should be enforced by trusted callers. `HIOS-AUDIT-IPC-001` and other recovery-related findings remain separate.

## Validation status

- Full manual reads: all 242 replay implementation lines, 51 public API header lines, 174 recovery-store test lines and 649 offline-tool lines.
- No new build, sanitizer, fuzz, QEMU, OVMF or physical-device run was performed for this review note.
- Inventory status `CARRIED FORWARD - COMPLETE` means full-file PASS-1 reading only; no security sign-off. FS-10 remains OPEN and this is owner-directed AI-assisted self-review, not independent third-party assurance.
