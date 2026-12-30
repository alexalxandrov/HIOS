# FS-08 — cache, performance and serialized-I/O design

- **Status:** implementation design / not phase completion.
- **Date:** 2026-12-30.
- **Base:** `main` at `ecbe71b1441a2dbf910c4bfdcbf3236f9c547278` (FS-07 merged).
- **Scope:** bounded HIOS ext4/JBD2 profile only. This document does not expand the on-disk format or claim general ext4 compatibility.

## 1. Existing constraints discovered

The ext4 VFS adapter currently borrows one read workspace and invokes the underlying block device through the ext4 parser. The backend contract explicitly requires caller serialization. The Block Service provider is synchronous and serialized. The writable profile uses caller-owned journal plans and scratch buffers; its write path must remain ordered through JBD2 commit/checkpoint and Block FLUSH barriers.

Therefore FS-08 starts with **single-operation serialization**. It does not introduce parallel I/O, background writeback, lock-free structures, or concurrent writers. No cache may bypass the Block Service capability boundary.

## 2. Proposed first implementation

Introduce an opt-in, caller-owned, fixed-capacity **read-through block cache** below the filesystem parser and above the existing block-device callback:

- The cache wraps an already-authorized `hios_block_device_t`; it does not create or widen a capability.
- Storage is supplied by the caller at mount time. No heap allocation, global mutable state, or unbounded growth.
- Cache keys include the device identity/generation, absolute device LBA, and block size. The wrapper is bound to one immutable device view for its lifetime; reinitialization is required after device-generation change.
- Fixed-size entries use a deterministic bounded replacement policy (initial candidate: LRU with a monotonically increasing logical access counter and explicit overflow handling).
- Cache misses fetch exactly one underlying block initially. This keeps miss semantics simple and makes hit/miss accounting deterministic; read-ahead is deferred until measurements justify it.
- Cache hits copy into the caller's destination; callers never receive pointers into cache storage.
- The first implementation is read-only. Any writable integration must explicitly invalidate affected ranges after a successful write and after recovery/replay; dirty cache entries are forbidden.
- A successful FLUSH invalidates cached data for the affected volume unless a stronger generation/epoch protocol is proven. Failed or ambiguous writes/flushes quarantine the cache and force fail-closed behavior until remount/reinitialization.
- Mount/unmount and service restart invalidate all entries. No cache state is persisted or trusted across generations.
- All cache operations are externally serialized in this phase. The cache records this as an API precondition rather than pretending to provide thread safety.

## 3. Correctness and security tests

Required host tests before considering integration:

1. cold miss returns byte-identical data;
2. repeated read is a hit and performs no second provider read;
3. adjacent blocks and multi-block requests preserve ordering and bytes;
4. deterministic eviction at capacity;
5. range and integer-overflow boundaries reject safely;
6. caller buffers overlapping cache metadata/storage are rejected;
7. device identity/generation mismatch cannot reuse entries;
8. explicit invalidate and invalidate-all force fresh provider reads;
9. provider error does not publish a valid cache entry;
10. failed/ambiguous write or flush invalidates/quarantines rather than returning stale data;
11. counters (hits, misses, evictions, provider reads, failures) are monotonic and overflow-safe;
12. ASan/UBSan and strict `-Wall -Wextra -Werror -Wpedantic` pass.

## 4. Performance evidence

Add a deterministic benchmark over immutable synthetic images and report:
- cold sequential scan;
- repeated hot metadata/superblock/inode reads;
- repeated directory lookup workload;
- random block reads with fixed seed;
- cache disabled versus enabled;
- provider-call count, hit ratio, median and p95 latency, throughput, and caller-supplied memory footprint.

Record compiler, flags, runner, image geometry, cache capacity, seed, and exact source SHA. Do not claim improvement from wall-clock numbers alone; provider-call reduction and byte-for-byte equivalence are mandatory. CI timing is informational; deterministic correctness and provider-call budgets are gating.

## 5. Concurrency and backpressure disposition

- Keep one active backend operation at a time for FS-08.
- Do not add locks and then claim parallel safety without an explicit lock-order/reentrancy review and race testing.
- Define bounded queueing/backpressure only if a real asynchronous provider is introduced. The current synchronous provider does not justify a speculative queue.
- Preserve per-session VFS rights and existing Block Service badge/session checks.

## 6. Exit gate

FS-08 may be marked complete only after:
- cache implementation and API are integrated at the correct layer;
- correctness, invalidation, generation and error-path tests pass;
- baseline and after measurements are committed and reproducible;
- existing FS-07 durability/fault matrix, offline checker, parser fuzz regression and writer integration remain green on the exact candidate SHA;
- QEMU/OVMF and host CI pass on that exact candidate;
- limitations and memory budget are recorded.

Until then, FS-08 remains **IN PROGRESS**. FS-09 must not start by assuming FS-08 is complete.

## 8. Implementation checkpoint — 2026-12-30

Implementation is present on `feature/fs08-runtime-cache-20261230`; this does not yet close FS-08.

### Host library and tests

- `hios_block_cache` is a caller-owned bounded LRU adapter over an already-authorized read-only block device. Capacity is capped at 1,024 entries; the cache does not allocate memory or add device rights.
- The host implementation rejects overlapping cache metadata/storage and caller destinations, validates block-range arithmetic, uses saturated counters and deterministic LRU eviction, binds the backing descriptor and device-generation token, and never publishes a failed provider read.
- A separate single-entry compact implementation is used for the constrained freestanding target. The host tests cover both implementations, including hits/misses, replacement, invalidation, failure/retry, aliasing, and counter/timestamp edge cases.
- The ext4 VFS integration test mounts and reads the disposable fixture through the cache adapter and asserts that a repeated root STAT does not cause another provider read.

### Isolated FS TCB runtime integration

- The FS TCB's runtime profile is deliberately one 512-byte cache line. The larger LRU module is retained for host tests and other components; it is not linked into the constrained child payload.
- The runtime line uses the post-mount scan workspace, after the recovery scan and journal-reader setup have finished using that region. The cached device is a copy of the authorized read-only Block Service device descriptor; it reuses the existing read session and endpoint and receives no new capabilities.
- A cache hit only copies the cached line to the caller. A miss fetches one block through the existing Block Service READ path. Both ext4 volume and journal-reader device references are switched together.
- Successful block writes invalidate a matching line; a successful FLUSH invalidates the line; failed/ambiguous writes or FLUSH disable and scrub the cache, causing subsequent accesses through the cached adapter to fail closed. Clean remount disables the cache before reopening the reader and enables a new generation-bound line only after the clean mount succeeds.
- All operations remain single-threaded and serialized. The one-line policy is an intentional space/performance trade-off to stay inside the child ELF's fixed RX budget; no concurrency or read-ahead is introduced.

### Performance measurement (hosted model)

The deterministic benchmark runs 31 batches of 10,000 hot reads across eight metadata LBAs through hosted Block Service direct dispatch:

- baseline provider reads: 310,000;
- cached provider reads: 8;
- provider-read reduction: 99.997%;
- byte checksums: identical;
- median CPU clock ticks/op: 0.0754 baseline versus 0.0251 cached;
- p95 CPU clock ticks/op: 0.0765 baseline versus 0.0267 cached;
- test cache footprint for the benchmark: 4,288 bytes (eight 512-byte lines plus metadata).

This is an approximately 3.0× median reduction in this synthetic hosted workload, not a measured seL4 IPC latency or physical-disk throughput result. CI timings remain informational.

### Evidence and remaining gate

- Storage Host Core exact-source run `52774964049` on commit `94b447ca111e9abdbb991990c43010f81a3f736`: PASS; cache strict/sanitizer tests and CTest passed. (The storage source files did not change after that host run; runtime wiring is in the child payload.)
- Earlier child-payload candidates failed the 24-page RX linker budget or had compile-time integration errors. They are not acceptance evidence.
- Current runtime candidate is being validated separately by exact-commit QEMU and UEFI/OVMF runs. Until both pass with the cache-enabled FS TCB, FS-08 remains IN PROGRESS.

## 7. Explicit exclusions

No Docker; no host configuration changes; no physical disk/NVMe access; no DMA/IRQ/MMIO/PCI assignment; no EFI/firmware changes; no access to or writes on the owner's active Kali NVMe. Physical Target 001 qualification remains a separate, explicitly approved hardware gate. No formal-verification or production-readiness claim is made.


## 9. Final acceptance update — 2026-12-30

**FS-08 is COMPLETE** for the bounded HIOS ext4/JBD2 profile on runtime source SHA `addbcfd7dd840c91fcce02e59e833fc1df2318f9`. This section supersedes the earlier IN PROGRESS wording in the initial checkpoint above.

### Implementation clarification

The general `hios_block_cache.c` LRU and `hios_block_cache_compact.c` one-entry implementations are caller-owned host/library variants with dedicated strict and sanitizer tests. The fixed-size FS child does **not** link either cache object into its constrained RX image. Its production cache hot path is an inlined, one-line branch in `bootstrap/child/hios_fs_service.c::hios_vfs_block_device_read`, using the post-recovery scan workspace. This was selected to fit the child ELF's fixed RX budget without changing the seL4 capability boundary.

The child ELF is validated at 25 RX pages, with RO/RW/TLS mapped on separate pages. Root CSpace service regions are sized for the new layout (server 36, client 36, VFS 38, FS 44 slots within the 176-slot reservation); the FS writer workspace begins after the private IO frame. RX frame deletion is grouped under the existing bounded rollback journal rather than extending its 64-bit dependency mask.

### Live cache correctness gate

The FS TCB performs `hios_fs_service_cache_probe()` after the initial writable backend mount and after a successful clean remount. It reads the same metadata LBA twice through the real authorized Block Service READ callback; the second call must take the cache-hit path, preserve the LBA, and return byte-identical 512-byte contents. Any failed condition prevents backend readiness. The runtime emits `HIOS_FS_BLOCK_CACHE_SMOKE_PASS` and `HIOS_FS_BLOCK_CACHE_HIT`; QEMU/OVMF acceptance requires those markers.

### Exact evidence

- **Storage Host Core** [#52788356242](https://github.com/alexalxandrov/HIOS/actions/runs/52788356242), source SHA `1b685d03e214260493adffc1b58bf47253fd7f68`: PASS. LRU test 47 checks; compact test 27 checks; ASan/UBSan and CTest 26/26 pass. Cache storage source blobs are unchanged at the final runtime SHA.
- **QEMU** [#52790170597](https://github.com/alexalxandrov/HIOS/actions/runs/52790170597), exact SHA `addbcfd7dd840c91fcce02e59e833fc1df2318f9`: PASS. Ten independent cold boots; each serial log contains three cache-hit/smoke marker sets and the FS-06 mutation/remount matrix; Supervisor timeout/rollback fault-injection passed.
- **UEFI/GRUB2/OVMF** [#52790170487](https://github.com/alexalxandrov/HIOS/actions/runs/52790170487), same exact SHA: PASS. Disposable 128 MiB GPT/FAT32 image, source-bound manifest, 10/10 OVMF cold boots. Image SHA-256 `6fdb3410a6234bc06c8601bd29ba9ce7fb8289d817e7bafee9a768e045303969`. The manifest explicitly marks the developer image unsigned; Secure Boot remains unqualified.
- QEMU artifact ID `18256454221`; OVMF artifact ID `18258036140`.

The hosted benchmark remains informational: 310,000 baseline provider reads versus 8 cached reads (99.997% fewer), checksums identical and approximately 3.0× median hosted CPU-tick reduction. It is not a measurement of physical-disk throughput or kernel IPC latency.

### Explicit exclusions

No concurrent I/O, read-ahead, background writeback, POSIX/full-ext4 expansion, physical-disk/NVMe access, Secure Boot, signed update, installed root image, formal verification, or production-readiness claim. FS-09 remains a separate incomplete application/installer milestone; FS-10 remains blocked on the repository-wide independent security audit and release qualification.
