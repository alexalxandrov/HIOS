# HIOS FatFs read-only integration

**Status:** host image-backed FAT32 mount/read prototype. It is not connected to physical storage or the seL4 service IPC layer.

## Source and security baseline

- ELM-Chan FatFs R0.16 from the pinned Zephyr mirror commit `4f60a12c58c3de4246857ad87c40239ecd93349b`.
- Source files are `ff.c`, `ff.h` and `diskio.h`; original copyright/license notices remain intact.
- The `ff.c` snapshot identifies itself as R0.16 with patch 2. The mirror README records upstream patch-1 and patch-2 (10 July 2026), plus a local CVE-2026-6686 fix.
- HIOS sets `FF_FS_READONLY=1`, `FF_FS_EXFAT=0`, `FF_USE_LFN=0`, `FF_FS_REENTRANT=0`; the low-level `disk_write` hook always returns write-protected.

See `third_party/fatfs-r0.16/README.md` and `patch-notes.md` for file-level provenance and the upstream security state.

## Data path

1. Caller supplies a validated HIOS read-only block device and an explicit GPT partition ordinal.
2. HIOS GPT validates the primary and backup table and selects exactly that partition.
3. A single serialized FatFs drive (volume 0) is attached to a partition-relative `disk_read` adapter.
4. FatFs mounts the FAT32 volume with read-only APIs and exposes stat, regular-file reads and directory iteration.
5. The disk adapter checks partition bounds and splits requests into the HIOS block-transfer maximum.

## Current limits

- One mounted volume per service instance; caller serializes all FatFs calls.
- FAT32 only; exFAT is compiled out.
- FAT short names only (8.3); LFN and Unicode conversion code are not linked.
- No writes, mkdir, unlink, rename, chmod, truncate, formatting, trim or partition mutation.
- No VFS session/capability IPC integration yet. This is the filesystem backend increment for subsequent VFS integration.
- No NVMe/AHCI/USB backend, DMA, IRQ, PCI enumeration, physical disk access or firmware operations.
- FAT32 file offsets are 32-bit. The permanent writable root format remains undecided.

## Validation

Tests build a synthetic GPT disk with a FAT32 volume above the FAT32 minimum cluster count, mount the explicit partition, stat/read a known file and enumerate the root directory. Corrupt GPT, out-of-partition reads, invalid paths and write-protected low-level calls are also covered. Host ASan/UBSan and CMake/CTest are required.
