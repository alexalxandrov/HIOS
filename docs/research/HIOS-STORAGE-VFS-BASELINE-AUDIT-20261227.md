# HIOS storage/VFS baseline audit — 2026-12-27

- **Inspected main:** `25dea2c9ae8b75365f239b14b3a5e258eda41456`.
- **Scope:** current storage, GPT, ext2, FAT32/FatFs, VFS namespace/RPC, associated tests and CI workflow.
- **Classification:** repository/CI baseline review, not a completed line-by-line security audit.

## Existing code map

| Area | Source | Existing tests | Current boundary |
|---|---|---|---|
| Block I/O | `services/storage/src/hios_block.c`, `include/hios_block.h` | `tests/c/hios_storage_test.c` | Caller-provided read callback; no physical device driver and no write/flush API |
| GPT | `services/storage/src/hios_gpt.c`, `include/hios_gpt.h` | `hios_storage_test.c`, `hios_storage_mount_test.c` | Primary/backup validation, CRC, geometry and overlap checks against synthetic block devices |
| ext2 | `services/storage/src/hios_ext2.c`, `include/hios_ext2.h` | `tests/c/hios_ext2_test.c`, mount tests | Optional read-only parser; unsupported features fail closed |
| FatFs | `services/storage/src/hios_fatfs.c`, `hios_fatfs_diskio.c`, `third_party/fatfs-r0.16/` | `tests/c/hios_fatfs_test.c` | FAT32 read-only, serialized, short 8.3 names, image-backed |
| VFS backends | `services/vfs/src/hios_vfs_ext2_backend.c`, `hios_vfs_fatfs_backend.c` | storage/VFS tests | Backend adapters; no physical storage authority |
| VFS namespace | `services/vfs/src/hios_vfs.c`, `hios_vfs_namespace.c` | `tests/c/hios_vfs_test.c` | Fixed-capacity mounts, path routing, generation-tagged file/directory handles, caller-serialized |
| VFS policy/RPC | `services/vfs/src/hios_vfs_rpc.c` | `tests/c/hios_vfs_rpc_test.c` | Read-only operations, badges, session/rights/replay checks |
| seL4 endpoint transport | `bootstrap/src/main.c`, `bootstrap/include/hios_vfs_rpc_transport.h` | exact-head bootstrap/QEMU and OVMF workflow | Receive/dispatch/reply still executes in Bootstrap, not a dedicated VFS TCB |
| Resource accounting | `bootstrap/include/hios_resource_accounting.h`, `bootstrap/child/hios_resource_accounting.c` | resource-accounting tests and bootstrap workflow | VFS has a reserved ledger identity, but no VFS TCB/quota allocation is yet integrated |

## FS-00 findings

### F-01 — storage CI did not cover main pushes

At the inspected revision, `.github/workflows/hios-storage-host.yml` push triggers were restricted to two historical feature branches. The workflow had no `workflow_dispatch` trigger. As a result, the ordinary main-branch push workflow set did not provide a reliable, recurring Storage Host Core gate.

**Disposition:** corrected in this branch by enabling manual dispatch, main and active feature/fix/security/test branch pushes, and main-targeted pull requests. FatFs source and test paths are explicitly included in PR path filters.

### F-02 — no production block provider

The current block contract accepts a caller-supplied read callback. It does not implement physical NVMe/AHCI/USB block access, writes, flush or durability semantics.

**Disposition:** keep physical controller work out of this baseline. FS-03 must first build an image-backed block provider with deterministic write, flush, torn-write and power-loss fault injection.

### F-03 — VFS remains hosted in Bootstrap

The existing endpoint transport uses a real seL4 endpoint and obtains the caller badge from kernel IPC metadata, but `run_vfs_rpc_endpoint_transport()` maps the shared page and performs all VFS namespace/RPC setup and dispatch in the Bootstrap root task.

**Disposition:** implement the dedicated service boundary under accepted ADR-0009. Do not treat the existing endpoint prototype as VFS TCB isolation.

### F-04 — write and durable mutation APIs do not exist

The current namespace/RPC APIs expose STAT, OPEN, READ, CLOSE, OPENDIR, READDIR and CLOSEDIR only. There is no VFS write/create/remove/rename/truncate/sync API, and the permanent writable HIOS format remains undecided.

**Disposition:** preserve read-only behavior until the format decision and storage durability contract have been explicitly accepted.

### F-05 — historical plans contain stale baseline descriptions

Some 2026-12-24 storage-readiness paragraphs describe an earlier repository state as having no filesystem implementation. Those statements are historical and are superseded by the current source tree and the later 2026-12-25/26 status entries.

**Disposition:** use current source and the dated current-status entries as evidence. Do not treat the old repository inventory in the readiness plan as the present implementation state.

## Baseline validation evidence

At the inspected main SHA:

- HIOS host-side Python tests: PASS — [run 52094583896](https://github.com/alexalxandrov/HIOS/actions/runs/52094583896).
- Bootstrap prototype / disposable QEMU: PASS — [run 52094583907](https://github.com/alexalxandrov/HIOS/actions/runs/52094583907).
- UEFI GRUB2 / OVMF boot-chain prototype: PASS — [run 52094583840](https://github.com/alexalxandrov/HIOS/actions/runs/52094583840).

These are general host/bootstrap/boot-chain runs. They are **not** evidence that the specialized storage-host workflow ran on this main SHA. The revised workflow must report its own exact-head result before FS-00 is marked complete.

## Baseline completion — PASS

The revised Storage Host Core workflow passed on the exact PR head `c6c2bdd89045152ce29fa14f5a8d0477d034fa16` in [push run 52109452756](https://github.com/alexalxandrov/HIOS/actions/runs/52109452756) and [pull-request run 52109500775](https://github.com/alexalxandrov/HIOS/actions/runs/52109500775). Both runs completed the block/GPT, ext2, GPT-to-ext2 mount, VFS paths, badge-bound VFS RPC, ASan/UBSan, FAT32/FatFs, FatFs ASan/UBSan and CMake/CTest steps successfully.

FS-00 is therefore **COMPLETE**. This is a regression baseline for the current read-only prototype stack, not production filesystem qualification.

## Next stage

Proceed to FS-01 only after the storage-host baseline is green. FS-01 is the accepted ADR-0009 implementation: a dedicated single-threaded VFS TCB with separate CSpace/VSpace, a narrowly attenuated endpoint, per-client shared pages, supervised lifecycle and stale-session invalidation. The first isolated service uses the deterministic read-only fixture backend; it receives no device, DMA, IRQ, PCI, MMIO, I/O-port or Untyped authority.
