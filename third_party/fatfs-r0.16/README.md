# FatFs R0.16 source provenance

HIOS vendors these source files from the Zephyr FatFs module at immutable commit:

- Repository: https://github.com/zephyrproject-rtos/fatfs
- Commit: `4f60a12c58c3de4246857ad87c40239ecd93349b`
- Underlying module: ELM-Chan FatFs R0.16
- Upstream archive SHA-256 recorded by the pinned mirror: `20b07c8047b4976118f6488e9cd8c4b1126e0525479828986adca69bb31047d1`

The pinned mirror README records the upstream patch-1 and patch-2 baseline and its local CVE-2026-6686 fix. The original FatFs license headers are retained in all vendored source files.

## HIOS configuration

- `FF_FS_READONLY=1`: write APIs are compiled out.
- `FF_FS_EXFAT=0`: exFAT parsing is disabled.
- `FF_USE_LFN=0`: short names only; no Unicode table is linked.
- `FF_MIN_SS=512`, `FF_MAX_SS=4096`: native 512-byte and 4096-byte sectors are supported.
- `FF_FS_REENTRANT=0`: one serialized volume/service instance only.
- `FS_FATFS_WINDOW_ALIGNMENT=1`: no DMA-alignment requirement exists in this host/image-backed backend.

This is a first FAT32 backend, not a production VFS service or permanent writable root format.
