# HIOS read-only storage foundation

**Status:** host-testable read-only block/GPT layer with an additional experimental ext2 mount and path-lookup chain. It is not a physical storage driver or production root filesystem.

## Block contract

The API accepts a caller-provided read callback and bounded geometry (512-byte or 4096-byte blocks, nonzero device capacity, and bounded transfer size). Every read checks LBA range, count, multiplication overflow, and destination capacity before invoking the callback. There is deliberately no write, flush, discard, firmware, or administrative method.

## GPT validator

The validator checks the protective MBR, primary and backup GPT headers, header CRCs, revision and reserved fields, header geometry, partition-array bounds and CRCs, agreement between the two headers, partition GUIDs, usable ranges, canonical empty entries, and non-overlapping extents. Hybrid MBR layouts and unsupported GPT revisions fail closed. The workspace is caller-owned and bounded to the fixed partition-entry maximum.

## Optional ext2 prototype path

This branch also includes a read-only GPT-to-ext2 mount bridge and a bounded VFS-style absolute-path lookup/regular-file-read layer over that ext2 parser. The path layer handles dot and dot-dot components with root clamping, enforces path/component limits, and rejects symlinks and unsupported inode types. It is an experimental additional parser path, not the selected first ready-made filesystem integration.

**Owner-selected first ready-made filesystem integration: ChaN FatFs R0.16 configured for FAT32 read-only.** FatFs is not included in this increment. The permanent HIOS writable/root format remains undecided; ext2 support here must not be described as the selected default root filesystem.

## Security / implementation boundary

This increment contains deterministic host memory-device fixtures only. No NVMe/AHCI/USB driver, DMA mapping, IRQ/MSI/MSI-X, PCI enumeration, physical block device, target disk access, mount namespace, permission policy, or IPC filesystem service is included. It is not linked into bootstrap and makes no claim of physical-device qualification. The target platform's DMA and interrupt isolation gate must be met before an actual NVMe backend is introduced.

The target platform's active Kali NVMe and EFI/LVM layout are not test devices. No user-disk, partition, firmware or EFI operation is part of this change.

## Validation

Host fixtures test block bounds, GPT metadata, CRC failures, backup mismatch, invalid empty entries, duplicate GUIDs, overlapping partitions, ext2 metadata and reads, VFS path bounds and path traversal behavior. CI uses strict GCC warnings, ASan/UBSan and CMake/CTest. No physical disk is read or modified.
