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

## 7. Explicit exclusions

No Docker; no host configuration changes; no physical disk/NVMe access; no DMA/IRQ/MMIO/PCI assignment; no EFI/firmware changes; no access to or writes on the owner's active Kali NVMe. Physical Target 001 qualification remains a separate, explicitly approved hardware gate. No formal-verification or production-readiness claim is made.
