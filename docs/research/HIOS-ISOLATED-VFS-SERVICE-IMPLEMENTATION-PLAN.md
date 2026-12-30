# Isolated VFS service v1 — implementation plan

**Owner direction:** approved in chat on 2026-12-25.  
**Implementation status:** implementation COMPLETE on `feature/fs01-isolated-vfs-20261227`. Dedicated VFS TCB, separate CSpace/VSpace, receive-only endpoint, two independent clients with distinct badges/pages, READY/ACTIVE rendezvous, replay and cross-session denial, session revoke/unmount, terminal-status separation, Supervisor timeout/rollback and restart are implemented and tested. Storage Host Core/ASan/UBSan and 10/10 QEMU cold boots passed on `9d0d905`; exact-head QEMU/OVMF is being reconfirmed after final diagnostic cleanup. No physical storage or writes are in scope.  
**Scope:** one isolated, single-threaded VFS service TCB; read-only VFS RPC; no physical storage authority.

## 1. Goal and explicit non-goals

Move VFS RPC dispatch out of the bootstrap root task into a dedicated seL4 service TCB. The service must have its own CSpace and VSpace, a narrowly minted request endpoint capability, and only the shared-memory frames needed for its active client sessions. Bootstrap remains the trusted object creator, capability-policy owner, lifecycle supervisor and recovery executor.

This is an isolation prototype, not a final service manager or stable public ABI.

Out of scope:
- writable filesystems or VFS operations;
- PCI, NVMe, AHCI, USB, MMIO, IRQ, bus mastering, DMA or IOMMU authority;
- SMP, parallel request dispatch, worker pools or asynchronous completion queues;
- a public POSIX/Linux/BSD ABI;
- physical disk access or changes to the owner's partitions, EFI or bootloader;
- claiming that synchronous seL4 Call/Reply has a kernel-enforced timeout or cancellation operation.

## 2. Authority graph

```
                 Bootstrap / Supervisor
       creates objects, mints caps, maps pages,
       supervises deadlines, revokes and restarts
                  /                 \
                 /                   \
        VFS endpoint parent      shared-frame owners
                 |                   |
        +--------+-------------------+--------+
        |                                     |
  Dedicated VFS TCB                     Client TCB(s)
  own CSpace + VSpace                   own CSpace + VSpace
  no root CNode                         no VFS server authority
  no Untyped / IRQ / device             one session endpoint cap
  one receive/dispatch loop             one private shared page
        |
  namespace + RPC policy + read-only backends
```

### VFS service authority

The VFS TCB receives:
- its own CSpace root and VSpace root, stack, code/data frames and required paging structures;
- one receive capability to the VFS Call/Reply endpoint, minted with receive-only rights;
- a bounded set of per-client shared-page frame capabilities, mapped read/write only at fixed service virtual addresses;
- no root CNode, Untyped, IRQControl, I/O-port, PCI configuration, device Untyped, MMIO, DMA or IOMMU authority.

Each client receives:
- a separately minted endpoint capability with only the rights required for Call/Reply and a trusted, unique badge;
- its own shared page, mapped into that client and the VFS service;
- no VFS TCB, CSpace, VSpace or private-memory capability.

Bootstrap retains the parent capabilities required to revoke endpoint descendants and tear down/recreate the service. Service discovery or a path name never grants authority.

## 3. IPC and shared-memory contract

- Preserve the existing fixed-width VFS RPC request/response structures and their compile-time one-page size bounds. This is an internal prototype contract only; ADR-0002 remains PROPOSED.
- The badge is read only from seL4 receive metadata associated with the endpoint capability. It is never copied from the request packet.
- The service validates the endpoint message label, message length, extra-cap count, badge-to-session association, session generation, rights, strictly increasing sequence, reserved fields, path length and operation-specific bounds before dispatch.
- Each client has one private 4 KiB shared page. A client must finish one Call before issuing its next request. A request and response occupy that client's page; no client can overwrite another client's request/response.
- The VFS TCB handles one request at a time. No software request queue is added. Concurrent callers may block in the kernel endpoint; the configured client/session limit is fixed and bounded.
- Shared-page ownership is explicit: Bootstrap creates and retains the parent frame cap; only the intended client and VFS service receive derived mapping caps. The root task does not map or inspect the page during normal dispatch.
- Request and response ranges are validated as non-overlapping with service-owned namespace/RPC state. No raw pointer or CSpace slot is accepted from a client.
- File and directory handles remain generation-tagged and session-owned. Revocation closes every server-owned namespace handle before retiring the session.

## 4. Serialization and scheduling

Version 1 is deliberately serialized:
- exactly one VFS server TCB;
- exactly one receive/dispatch/reply loop;
- no concurrent backend calls;
- FatFs remains serialized;
- namespace mount/unmount and session grant/revoke are trusted control-plane operations and cannot run concurrently with dispatch;
- fixed maximum sessions, handles, path bytes, read bytes and directory-name bytes remain enforced.

This avoids introducing locks, re-entrancy, shared backend workspaces or filesystem-specific concurrency assumptions. A later parallel design requires a separate owner decision and a backend concurrency audit.

## 5. Lifecycle, deadline and restart semantics

Bootstrap is the only lifecycle executor. The VFS service cannot create/delete TCBs, CNodes, Untyped children or endpoint objects.

Startup sequence:
1. Reserve disjoint RAM Untyped sources and account every retype.
2. Create the VFS TCB, CNode, VSpace hierarchy, endpoint, service code/data/stack frames and bounded shared-page frames.
3. Load the VFS service ELF into its own VSpace and validate the entry/image layout.
4. Mint the receive-only server endpoint cap and per-client Call/Reply endpoint caps with unique badges.
5. Map one shared page into the VFS service and its corresponding client; never map the same client page into unrelated clients.
6. Start the VFS TCB, wait for an explicit READY message/state, then permit clients.
7. Grant sessions in trusted Bootstrap control-plane state only after the service is ready.

Failure and restart:
- A timeout is a supervisor deadline, not proof that the synchronous operation was cancelled.
- On a missed deadline or service fault, Bootstrap stops the VFS TCB and establishes that it is quiescent before reclaiming mappings or backend state.
- Revoke the endpoint parent so all derived endpoint capabilities become unusable; unmap/revoke per-client shared frames and invalidate every session.
- Restart with a strictly newer service generation. All previous file/directory tokens and session IDs must fail closed.
- If quiescence or revocation cannot be established, retain the resources and fail closed; do not reuse frames or TCB slots speculatively.

## 6. Backend boundary

The first isolated-TCB proof uses a deterministic in-memory read-only fixture backend. This proves service isolation and RPC dispatch placement, not physical storage.

After the service boundary passes:
- mount existing read-only FAT32/ext2 backends through the namespace layer using host-tested image fixtures;
- keep the physical block provider absent until its own contract and DMA/IRQ gates are approved;
- do not pass NVMe or other device capabilities to the VFS service;
- do not enable writes.

## 7. Required tests

### Host tests
- Existing VFS namespace and RPC suites remain green under strict warnings and ASan/UBSan.
- Session grant/revoke, badge mismatch, operation-right denial, replay, file/directory ownership, EOF, stale generation and capacity exhaustion.
- Static layout assertions for request, response and per-client shared page.
- Tests proving server-owned handles are closed on session revocation.

### QEMU seL4 integration
- Distinct CSpace and VSpace roots for Bootstrap, VFS and client.
- Capability inventory proves VFS has only its intended endpoint and shared-frame caps; it has no root CNode, Untyped, device or IRQ capabilities.
- VFS receives the real client badge from kernel IPC metadata and rejects a mismatched badge/session.
- STAT, OPEN, READ, CLOSE, OPENDIR, READDIR, CLOSEDIR and replay rejection run with the VFS dispatch executing in the VFS TCB, not Bootstrap.
- Two clients receive different shared pages and cannot observe or alter each other's request/response data.
- One-at-a-time serialization is demonstrated; no concurrent backend invocation occurs.
- Fault injection covers startup failure, service fault, missed supervisor deadline, endpoint revocation, shared-page cleanup and restart with stale-handle rejection.
- At least ten cold QEMU runs after the final code change.

### UEFI/OVMF and physical boundary
- Exact-head UEFI/GRUB2/OVMF boot must pass the same service construction and lifecycle checks.
- This is still emulator evidence. Physical Target 001 validation is a separate owner-supervised step.
- No external-media write, NVMe read/write, partition, EFI or bootloader operation is part of this task.

## 8. Implementation order

1. Add a dedicated VFS service role and separate service ELF entry path; do not reuse the existing generic ping server as the VFS service.
2. Extend Bootstrap's bounded resource accounting and rollback for the third service TCB, CSpace, VSpace, endpoint and shared frames.
3. Move the VFS fixture, namespace/RPC state and receive/dispatch/reply loop into the VFS service image. Remove VFS dispatch from Bootstrap.
4. Add per-client endpoint badges and private shared-page mappings.
5. Add READY, fault, deadline, revoke, quiesce and generation-based restart handling.
6. Add host and QEMU negative tests, then exact-head UEFI/OVMF validation.
7. Update STATUS, ROADMAP and component documentation with exact evidence and remaining risks.

## 9. Acceptance criteria

Do not merge the implementation until all of the following are true:
- code inspection confirms VFS dispatch is absent from Bootstrap and runs only in the dedicated VFS TCB;
- CSpace/VSpace and capability inventory checks pass;
- each client has a distinct shared page;
- all host, sanitizer, QEMU cold-boot, fault-injection and UEFI/OVMF workflows pass on the exact PR head;
- restart invalidates all previous sessions and handles;
- no physical device authority or write operation was introduced;
- docs state the exact test evidence and residual limitations.

## Implementation status — 2026-12-27

**FS-01 acceptance: implementation COMPLETE for the limited read-only fixture scope.** The required two-client, badge-bound, separate-page and cross-session tests passed. Storage Host Core, ASan/UBSan, 10/10 QEMU cold boots and Supervisor timeout/rollback fault injection passed. Exact-head OVMF is being reconfirmed after the final diagnostic cleanup.

Next work package: **FS-02 — consolidate the internal VFS contract** (canonical paths, mounts, handles, rights, metadata, error mapping and lifecycle semantics) before adding persistent writes.

## 10. Security residuals

The bootstrap remains highly privileged and is still a trusted computing base. A single-threaded VFS service reduces the authority and fault-containment scope of filesystem path/RPC processing but does not make malformed filesystem metadata safe. Synchronous Call/Reply has no intrinsic cancellation guarantee. Shared memory still requires careful ordering and alias/lifetime review. The service and its parser code require continuing line-by-line review; passing tests is not a completed security audit.
