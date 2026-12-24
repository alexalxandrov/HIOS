# HIOS read-only block and GPT prototype

**Status:** implementation submitted for review; exact-head host CI pending.  
**Date:** 2026-12-24  
**Branch:** `feature/storage-gpt-readonly-20261224`  
**Design parent:** PR #62, `docs/research/HIOS-STORAGE-AND-FILESYSTEM-IMPLEMENTATION-PLAN.md`.

## Scope

This increment establishes the first executable storage layer below a filesystem:

1. A bounded read-only block-device/session contract.
2. A deterministic memory-backed provider for generated disk-image fixtures.
3. A pure, host-testable GPT parser that validates both primary and backup metadata.
4. Host C tests and CI compilation with strict warnings.

It does not add a physical NVMe driver, device discovery, DMA, IRQ, block IPC, a VFS, ext2 parsing, mounting, writing, formatting or repair. The modules are **not linked into Bootstrap or the kernel**. They are host-testable prototype code and are not a stable public ABI.

## Read-only block contract

Files:
- `bootstrap/include/hios_block.h`
- `bootstrap/src/hios_block.c`

The prototype supports 512-byte and 4096-byte logical blocks. A device declares block count, maximum transfer (bounded to 128 blocks), and nonzero generation. A session captures the device generation, a transfer ceiling and exactly one right: `READ`.

Before invoking the provider, `hios_block_read` checks:
- active session, device/provider and generation;
- exact read-only rights;
- nonzero request length;
- caller/session/device transfer ceilings;
- `LBA < capacity`, then `count <= capacity - LBA` (no additive overflow);
- checked byte-count multiplication and destination length.

Generation advancement invalidates old sessions; generation exhaustion deactivates the device. The API deliberately has no write, flush, trim, format or admin operation. This models internal read rights only; it is **not yet a seL4 capability or caller-identity enforcement mechanism**.

The memory provider borrows a const byte image, records the logical block size explicitly, and never modifies the image. No file path, host block-device handle or physical address is accepted by the provider API.

## GPT parser

Files:
- `bootstrap/include/hios_gpt.h`
- `bootstrap/src/hios_gpt.c`

The parser is a pure consumer of a read-only block session. It performs no writes and has no repair path.

Current supported subset:
- GPT revision 1.0 with 92-byte-or-larger headers bounded by one logical block;
- protective MBR with signature, exactly one protective `0xEE` partition and no hybrid MBR entries;
- primary header at LBA 1 and backup header at the final LBA;
- 1–128 entries, each 128–512 bytes and 8-byte aligned;
- caller-supplied bounded workspace (worst case: three header/MBR blocks plus two 64 KiB entry-array copies);
- IEEE CRC32 for both headers and both exact entry-array byte streams;
- matching primary/backup disk GUID, reciprocal header LBAs, usable ranges, entry geometry and array CRC;
- byte-for-byte equality of primary and backup entry arrays;
- nonzero unique partition GUIDs, valid inclusive extents inside usable LBAs, no duplicate unique GUIDs and no overlapping partitions.

Hybrid MBRs, unsupported revisions, inconsistent metadata, unknown oversized tables, out-of-range extents, duplicate identifiers and overlapping partitions fail closed. The parser does not choose one copy as authoritative, repair a table, or expose a mount decision. GUIDs/attributes remain metadata and never grant authority.

The parser emits a bounded array of partition metadata into caller memory only after all checks pass. On failure it leaves the output partition array untouched and clears the disk-info result.

## Generated fixture tests

Files:
- `tests/c/hios_block_test.c`
- `tests/c/hios_gpt_test.c`

The block tests cover 512/4096-byte geometry, memory reads, range end, zero/oversized requests, short buffers, bad rights, stale generations, backend I/O errors and generation exhaustion.

The GPT tests build a synthetic 100×512-byte image containing a protective MBR, primary/backup GPT headers and matching partition arrays. Negative tests cover bad MBR signature, hybrid MBR, bad GPT signature, unsupported revision, bad header CRC, invalid entry count, out-of-range table, workspace/output bounds, bad array CRC, primary/backup disagreement, duplicate unique GUID, overlapping extents and out-of-usable-range partitions.

The image is generated in test memory. No test opens a host disk, loop device, NVMe namespace or user data.

## Current limits and risks

- Host-only provider/session structs are ordinary C structures, not capabilities. A caller able to mutate them can forge a session; the future service must construct sessions only after capability and caller-identity checks.
- This prototype is single-threaded. Device-generation transition and reads are not synchronized against concurrent mutation; a future service must serialize or atomically coordinate them.
- The generic provider contract requires all-or-error completion but cannot undo a partial destination buffer after a provider failure. Callers must discard output unless status is `HIOS_BLOCK_OK`.
- A maximum 128 KiB array workspace is caller-provided; parser memory budgets and service stack placement still require a service-level design.
- CRC32 detects accidental corruption, not malicious authenticity. No trust or signature claim is made.
- The initial parser deliberately rejects hybrid MBR and does not repair inconsistent primary/backup metadata.
- No fuzz campaign or sanitizer result is claimed until exact-head CI or a separate local run reports it.
- ext2 is the selected next filesystem proof, as recorded in the owner-selected direction in the storage implementation plan. It will remain read-only and must use this block-session interface; FAT32 is a possible later removable-media candidate, not the first root-FS proof.
