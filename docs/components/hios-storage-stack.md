# HIOS storage and filesystem stack

**Status:** host-testable read-only parsing and mounting chain. No physical storage backend or boot-root integration yet.

## Current data path

1. A caller supplies a read-only block callback and bounded device geometry.
2. The GPT validator checks protective MBR, primary/backup headers, both CRCs, usable ranges, partition entry-array bounds, GUID uniqueness and non-overlap.
3. The mount bridge selects one explicitly requested non-empty GPT partition and hands its LBA range to ext2.
4. The ext2 reader validates superblock/group geometry and root inode, resolves inode tables and file blocks, and exposes read-only regular-file reads and single-component directory lookup.
5. A VFS path layer and read-only root service are still future work.

## Security boundaries

No write, flush, discard, journal replay, formatting, partition repair, PCI enumeration, NVMe/AHCI/USB driver, DMA, MSI/MSI-X, IRQ routing, firmware change, physical disk access or boot integration exists here. GPT partition selection is explicit; the bridge does not scan for a matching filesystem and silently choose one. ext2 unsupported features fail closed.

The target laptop's active Kali NVMe and EFI/ext4/LVM layout are not a test device. This work has no code path to access them: only caller-supplied block callbacks and synthetic host memory fixtures are present.

## Tests

Three suites validate the block/GPT primitives, ext2 primitives, and the combined GPT-to-ext2 mount/read path. The CI workflow compiles under strict GCC warnings, executes all fixtures under AddressSanitizer and UndefinedBehaviorSanitizer, then builds and runs CMake/CTest.

The next implementation increments are a bounded read-only VFS path resolver and a QEMU/host image-backed block provider. Real NVMe work remains gated by a separately qualified DMA and interrupt isolation design for Target 001.
