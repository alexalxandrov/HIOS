# ADR-0009: Isolated VFS service v1

- Status: **ACCEPTED — LIMITED PROTOTYPE SCOPE**
- Date: 2026-12-25
- Decision owner: HIOS project owner
- Related: ADR-0001, ADR-0002, ADR-0007, ADR-0008
- Implementation plan: [Isolated VFS service v1](../research/HIOS-ISOLATED-VFS-SERVICE-IMPLEMENTATION-PLAN.md)

## Context

The existing read-only VFS namespace and badge-bound RPC policy are host-tested, and the seL4 endpoint transport has been exercised. However, the receive/dispatch/reply loop and VFS policy state still execute in the Bootstrap root task. That leaves parsing and request handling inside the most privileged initial protection domain.

The owner explicitly approved moving VFS dispatch into a dedicated isolated service TCB with its own CSpace and VSpace, a narrow endpoint capability, explicit shared-page mappings, supervised lifetime and restart invalidation. The approval is limited to the v1 prototype described here.

## Decision

Implement one dedicated, single-threaded VFS service TCB.

1. Bootstrap remains the trusted object creator, capability-policy owner, resource accountant, lifecycle supervisor and recovery executor.
2. VFS receives a distinct CSpace and VSpace. It receives no root CNode, Untyped, IRQControl, I/O-port, PCI, MMIO, DMA or IOMMU authority.
3. Bootstrap mints a receive-only endpoint capability to VFS. Each client receives a separately minted Call/Reply capability with a unique trusted badge.
4. The badge is obtained from seL4 receive metadata, never from request memory.
5. Each client receives its own 4 KiB shared page mapped only into that client and VFS. Bootstrap does not map client request pages during normal service operation.
6. VFS processes one request at a time. There are no worker threads, locks, parallel backend calls or software request queue in v1.
7. File/directory tokens and sessions are generation-tagged and session-owned. Revocation closes server-owned handles.
8. Bootstrap supervises service lifetime. A deadline does not imply cancellation; failed or faulted service resources are not reused until quiescence and revocation are established.
9. The first isolated-TCB proof uses a deterministic read-only fixture. FAT32/ext2 image-backed access follows only after the TCB/IPC proof; physical block devices remain outside scope.

This ADR does not freeze a public VFS ABI or accept ADR-0002 or ADR-0008. It authorizes only the v1 implementation and test scope above.

## Options considered

- **Keep VFS in Bootstrap:** rejected for the next prototype because filesystem/RPC processing remains in the initial privileged domain.
- **Reuse the existing generic IPC server TCB:** rejected because VFS would share a protection domain and lifecycle with unrelated supervisor/ping test logic; this would not provide a dedicated VFS service boundary.
- **Dedicated VFS TCB:** selected. It provides a separate CSpace/VSpace and explicit endpoint/shared-page authority while keeping Bootstrap as lifecycle supervisor.
- **Parallel VFS workers:** deferred. Existing FatFs and namespace/backend state are serialized; concurrency would require a separate re-entrancy and locking audit.

## Security consequences

Positive:
- VFS request parsing and namespace/RPC state move out of the Bootstrap root task.
- Clients cannot access each other's shared pages or VFS private memory.
- VFS cannot allocate kernel objects or access physical devices.
- Service restart can invalidate all session and handle generations.

Residual:
- Bootstrap remains highly privileged.
- A single VFS service is a single point of failure and processes one request at a time.
- Synchronous seL4 Call/Reply does not itself provide cancellation or a bounded timeout.
- Shared memory introduces aliasing, ordering, lifetime and TOCTOU risks.
- A read-only fixture proves transport/isolation, not FAT32/ext2 parser safety or physical storage support.
- This decision does not constitute a completed security audit or formal verification of the service.

## Licensing consequences

No external code is imported by this ADR. Existing HIOS-owned VFS and RPC sources retain their current SPDX notices. Any future donor backend requires exact-revision, file-level license/provenance review and a component record.

## Implementation progress (2026-12-27)

**Implementation: COMPLETE for the limited ADR-0009 v1 prototype scope.**

The branch `feature/fs01-isolated-vfs-20261227` implements a dedicated VFS service TCB with separate CSpace/VSpace, receive-only endpoint, separately badged clients, two private shared pages, read-only fixture RPC, badge-bound session authorization, replay rejection, session revocation, handle cleanup, unmount, bounded Supervisor timeout/rollback and generation-invalidating restart.

Validated source checkpoint `c5df69ff6e29e75fd8f29f175698854fe4cfd6f2`:
- QEMU [#52129346319](https://github.com/alexalxandrov/HIOS/actions/runs/52129346319): **PASS**; 10/10 cold boots, two-client isolation and six Supervisor/Display fault-injection scenarios.
- UEFI/GRUB2/OVMF [#52129346429](https://github.com/alexalxandrov/HIOS/actions/runs/52129346429): **PASS**; exact-source GPT/FAT32 removable image, GOP readback, PS/2 input path and 10/10 cold boots.
- Storage Host Core [#52128776680](https://github.com/alexalxandrov/HIOS/actions/runs/52128776680): **PASS** on `9d0d905`; subsequent commits through `c5df69f` changed documentation only, not executable sources or tests.

The implementation satisfies the approved v1 prototype exit gate. This does **not** qualify physical storage, filesystem writes, durability/crash recovery, production readiness, formal verification or a complete security audit. The first isolated-TCB proof remains based on a deterministic read-only fixture; image-backed FAT32/ext2 integration follows in later filesystem phases.


## Validation and acceptance

The implementation must satisfy the host, sanitizer, QEMU, fault-injection, restart/revocation and UEFI/OVMF gates in the linked implementation plan on the exact PR head. Physical Target 001 qualification is separate and is not implied by emulator results.

## Reversal

Before a public ABI is frozen, the internal service layout and transport may be revised. If the isolated service cannot be safely started or recovered, fail closed and retain Bootstrap-hosted VFS only as an explicitly temporary test harness; do not silently claim service isolation.
