# HIOS isolated Block Service

**Status:** internal v1 engineering prototype; host and emulator acceptance gates passed. Not a production storage driver, public ABI or physical-device qualification.

**Exact validated source checkpoint:** `564f3d754d0c5aada37819fd97a64c6bc754c823` on `feature/fs01-isolated-vfs-20261227`.

## Responsibility

The Block Service separates serialized block operations from VFS and filesystem parsers. It validates volume-scoped sessions, request sequence and bounds, applies operation rights, invokes a trusted registered provider and reports completion separately from durability.

It does not parse GPT or filesystem metadata, resolve paths, manage mount namespaces, create sessions from client RPC, enumerate PCI devices or issue controller commands.

## Operations

| Operation | Right | Behavior |
|---|---|---|
| INFO | INFO | Return granted volume ID/generation, block count, block size, transfer ceiling and session rights. Never returns parent-device first LBA or provider internals. |
| READ | READ | Read whole logical blocks within the granted volume. |
| WRITE | WRITE | Submit whole logical blocks; success is not a durability guarantee. |
| FLUSH | FLUSH | Persist prior accepted writes according to the provider contract and advance the durable epoch only on success. |

WRITE and FLUSH rights are paired. There is no DISCARD, FORMAT, controller-admin or raw-device RPC. Requests use a strictly increasing sequence and an opaque session token bound to service/session-slot generations. The kernel-derived endpoint badge is checked out of band.

## Isolation and transport

- Dedicated seL4 TCB, CSpace, VSpace and Supervisor registry identity.
- Separate resource-ledger owner and revoke/cleanup path.
- Server endpoint is receive-only. Bootstrap root has a full-rights Call/Reply capability with badge `0xb10`; a separate READ-only root client uses badge `0xc10`; the VFS TCB owns another separately minted READ-only endpoint capability at CSpace slot 7 with badge `0xd20`. These sessions are independently granted and sequence-checked.
- One 4 KiB shared request page contains fixed request/response fields and a 512-byte transfer-data region. The single outstanding request is serialized.
- READ results are copied from private service staging into the bounded data region; WRITE payload is copied from the region into private service staging. INFO/FLUSH carry no data.
- The service has no root CNode, Untyped, PCI, MMIO, I/O-port, IRQ, DMA, IOMMU or physical-controller capability.

## Providers and failure model

The host test provider creates a disposable file in the CI runner's temporary directory. It uses pwrite/fdatasync on FLUSH and close/reopen to verify durability boundaries. Fault injection covers a 100-byte torn write and failed FLUSH; simulated power loss discards volatile state and reloads the durable file view.

The QEMU TCB provider is deliberately RAM-only. Its four-sector disposable test volume contains a mutable test sector at LBA 0 and a generated minimal ext4 superblock sector at LBA 2. The latter exists only to exercise two VFS-originated READ calls through the isolated Block Service and the HIOS ext4 superblock parser. It is not a mountable ext4 image and does not emulate a physical NVMe controller. The host file-backed provider is a separate hosted test fixture, not a production seL4 driver adapter.

Provider timeout/reset quarantines the service; device-gone is terminal. Uncertain writes are not automatically retried.

## Validation

Exact source head `564f3d754d0c5aada37819fd97a64c6bc754c823`:

- Storage Host Core [#52276735654](https://github.com/alexalxandrov/HIOS/actions/runs/52276735654): PASS — ASan/UBSan; CMake/CTest 14/14; adapter 20 checks; ext4 read-only 1250; JBD2 185; VFS ext4 backend 25; recovery store 23.
- QEMU [#52276735719](https://github.com/alexalxandrov/HIOS/actions/runs/52276735719): PASS — 10/10 cold boots; VFS TCB READ-only badge `0xd20`, two sector reads and ext4 probe; Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52276735695](https://github.com/alexalxandrov/HIOS/actions/runs/52276735695): PASS — exact-source removable GPT/FAT32 image; 10/10 OVMF cold boots; all 588 GOP banner pixels read back.
- Resource Accounting [#52276735610](https://github.com/alexalxandrov/HIOS/actions/runs/52276735610) and Python [#52276735878](https://github.com/alexalxandrov/HIOS/actions/runs/52276735878): PASS.
- Hosted refinement lint [#52276735625](https://github.com/alexalxandrov/HIOS/actions/runs/52276735625): PASS; X64 proof checkpoint skipped.


## Limits and next phase

This component does not qualify physical storage, actual power-loss persistence, DMA cancellation, reset/rebind, multi-queue operation or filesystem transaction recovery. ADR-0012 has been accepted and selects ext4 as the primary volume format; HIOS still has no writable runtime filesystem. The four-sector QEMU image is a parser fixture, not a mountable image.