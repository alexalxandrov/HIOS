# HIOS isolated Block Service

**Status:** internal v1 engineering prototype; host and emulator acceptance gates passed. Not a production storage driver, public ABI or physical-device qualification.

**Exact validated source checkpoint:** `dd1d81a72d63f295eca6fcafe8b59f57c10a374c` on `feature/fs01-isolated-vfs-20261227`.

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
- Server endpoint is receive-only; root client has a separately minted Call/Reply capability with badge `0xb10`.
- One 4 KiB shared request page contains fixed request/response fields and a 512-byte transfer-data region. The single outstanding request is serialized.
- READ results are copied from private service staging into the bounded data region; WRITE payload is copied from the region into private service staging. INFO/FLUSH carry no data.
- The service has no root CNode, Untyped, PCI, MMIO, I/O-port, IRQ, DMA, IOMMU or physical-controller capability.

## Providers and failure model

The host test provider creates a disposable file in the CI runner's temporary directory. It uses pwrite/fdatasync on FLUSH and close/reopen to verify durability boundaries. Fault injection covers a 100-byte torn write and failed FLUSH; simulated power loss discards volatile state and reloads the durable file view.

The QEMU TCB provider is deliberately RAM-only and one logical block. It validates the isolated IPC/lifecycle path and does not emulate a physical NVMe controller. The host file provider is not a production seL4 driver adapter.

Provider timeout/reset quarantines the service; device-gone is terminal. Uncertain writes are not automatically retried.

## Validation

- Storage Host Core [#52155907693](https://github.com/alexalxandrov/HIOS/actions/runs/52155907693): strict host, block/file-image fault tests, ASan/UBSan, CMake/CTest 8/8 — PASS.
- QEMU [#52155907702](https://github.com/alexalxandrov/HIOS/actions/runs/52155907702): INFO + six further RPC requests; 10/10 cold boots and all six bounded fault-injection scenarios — PASS.
- UEFI/GRUB2/OVMF [#52155907802](https://github.com/alexalxandrov/HIOS/actions/runs/52155907802): 10/10 cold boots on the exact-source removable GPT/FAT32 image, GOP 588-pixel readback — PASS.
- Resource Accounting [#52155907701](https://github.com/alexalxandrov/HIOS/actions/runs/52155907701) and Python [#52155907750](https://github.com/alexalxandrov/HIOS/actions/runs/52155907750) — PASS.

## Limits and next phase

This component does not qualify physical storage, actual power-loss persistence, DMA cancellation, reset/rebind, multi-queue operation or filesystem transaction recovery. The permanent writable filesystem format remains undecided. FS-04 is a separate comparison/PROPOSED ADR; implementation requires project-owner acceptance.