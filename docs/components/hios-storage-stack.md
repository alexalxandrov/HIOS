# HIOS storage and filesystem stack

**Status:** host-testable read-only GPT/ext2/FatFs/VFS stack plus an experimental isolated Block Service TCB and write/flush policy prototype. This is not a production filesystem or physical storage driver.

## Current component layers

1. **Block primitives:** bounded block geometry and read-only GPT parsing validate protective MBR, primary/backup headers, CRCs, usable ranges, entry bounds, GUID uniqueness and non-overlap.
2. **Block Service policy:** `hios_block_service.c` implements volume-scoped INFO/READ/WRITE/FLUSH with badge-bound, generation-tagged sessions, whole-block range/size checks, replay rejection, partial-completion reporting, durability epochs and fail-closed device-gone/quarantine behavior.
3. **Block Service TCB prototype:** a dedicated seL4 TCB has its own CSpace/VSpace, receive-only endpoint, separate Supervisor/resource-ledger identity and one bounded shared page. The QEMU provider is a one-block private RAM image; the service receives no PCI/MMIO/IRQ/DMA/IOMMU/controller authority.
4. **Host file-image provider:** a test-only POSIX fixture creates a temporary file, keeps volatile bytes in memory, persists on FLUSH with pwrite/fdatasync, and verifies close/reopen, simulated power loss, torn writes and failed FLUSH.
5. **Filesystem parsers:** FatFs R0.16 configured read-only FAT32 is the first selected ready-made integration. ext2 is an optional additional read-only parser and comparison, not the permanent root format.
6. **VFS:** the isolated VFS service and its namespace/RPC policy own path routing, handles, per-session rights and generation/revocation semantics. Filesystem parsers do not receive controller authority.

## Block Service v1 boundaries

The current INFO operation returns only the granted volume ID, block count, volume generation, block size, transfer ceiling and the session's granted rights. It does not disclose parent-device first LBA, provider context or controller details.

READ/WRITE operate on whole logical blocks. WRITE completion is not durability; only a successful FLUSH advances the durable epoch. Partial/torn writes report exact completed bytes and never claim durability. Device disappearance is terminal; timeout/reset quarantines the service. Writes are never automatically retried.

The QEMU shared transport is serialized and bounded to one logical block. The provider's private staging buffer is separate from the shared data field. The host file-image adapter is a test fixture only; no host path is accepted in the client RPC.

## Validation evidence

Exact executable checkpoint: `dd1d81a72d63f295eca6fcafe8b59f57c10a374c`.

- Storage Host Core [#52155907693](https://github.com/alexalxandrov/HIOS/actions/runs/52155907693): block/GPT, file-image provider, ext2, FatFs, VFS/RPC, ASan/UBSan and CTest 8/8 — PASS.
- QEMU [#52155907702](https://github.com/alexalxandrov/HIOS/actions/runs/52155907702): 10/10 cold boots, seven Block Service RPC requests and timeout/rollback fault-injection suite — PASS.
- UEFI/GRUB2/OVMF [#52155907802](https://github.com/alexalxandrov/HIOS/actions/runs/52155907802): removable GPT/FAT32 image provenance, 10/10 cold boots and GOP banner write/readback (588 pixels) — PASS.
- Resource Accounting [#52155907701](https://github.com/alexalxandrov/HIOS/actions/runs/52155907701) and Python [#52155907750](https://github.com/alexalxandrov/HIOS/actions/runs/52155907750) — PASS.

## Explicit residuals

No physical NVMe/AHCI/USB driver, hardware discovery, PCI assignment, MMIO, IRQ, DMA, IOMMU, discard, format or partition writes exist. The active owner NVMe and EFI/Kali volumes are not test devices. Host simulated power loss is not a physical power-cut test. The block-service contract is an internal draft, not a frozen public ABI. The permanent writable filesystem format remains undecided; filesystem journaling, transactions and recovery have not been implemented.