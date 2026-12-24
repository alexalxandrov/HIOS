# HIOS read-only storage foundation

**Status:** host-testable block-read contract and GPT metadata validator. This is not yet a storage driver, VFS, ext2 service, or bootable root filesystem.

## Block contract

The API accepts a caller-provided read callback and bounded geometry (512-byte or 4096-byte blocks, nonzero device capacity, and bounded transfer size). Every read checks LBA range, count, multiplication overflow, and destination capacity before invoking the callback. There is deliberately no write, flush, discard, firmware, or administrative method.

## GPT validator

The validator checks the protective MBR, primary and backup GPT headers, header CRCs, revision and reserved fields, header geometry, partition-array bounds and CRCs, agreement between the two headers, partition GUIDs, usable ranges, canonical empty entries, and non-overlapping extents. Hybrid MBR layouts and unsupported GPT revisions fail closed. The workspace is caller-owned and bounded to the fixed partition-entry maximum.

## Security / implementation boundary

This increment contains only a deterministic host memory-device test backend. No NVMe/AHCI/USB driver, DMA mapping, IRQ/MSI/MSI-X, PCI enumeration, physical block device, or target disk access is included. It is not linked into bootstrap and makes no claim of physical-device qualification. The target platform's DMA and interrupt isolation gate must be met before an actual NVMe backend is introduced.

The selected root filesystem remains ext2 read-only. ext2 inode/data-block lookup, VFS integration and a mounted root service are subsequent increments on top of this validated block/GPT layer. No writes to the user's active Kali NVMe, EFI partition, LVM, or firmware are part of this change.

## Validation

The host fixture builds a synthetic in-memory disk and tests block bounds, GPT metadata, CRC failures, backup mismatch, invalid empty entries, duplicate GUIDs and overlapping partitions. CI uses strict GCC warnings, ASan/UBSan and CMake/CTest. No physical disk is read or modified.
