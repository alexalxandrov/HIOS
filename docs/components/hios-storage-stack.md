# HIOS storage and filesystem stack

**Status:** host-testable read-only block/GPT foundation plus an experimental ext2 parser/mount bridge and bounded VFS-style path layer. No physical storage backend, IPC filesystem service or boot-root integration exists yet.

## Current prototype data path

1. A caller supplies a read-only block callback and bounded device geometry.
2. The GPT validator checks the protective MBR, primary/backup headers, header and array CRCs, usable ranges, partition-entry bounds, GUID uniqueness and non-overlap.
3. The mount bridge selects one explicitly requested non-empty GPT partition and hands its bounded LBA range to the ext2 reader.
4. The ext2 reader validates superblock/group geometry and root inode, resolves inode tables and file blocks, and exposes read-only regular-file reads and single-component directory lookup.
5. The experimental VFS-style path layer resolves bounded absolute paths over that ext2 reader and supports regular-file reads. It does not provide mount namespaces, permission checks, IPC sessions, directory enumeration or file handles.

**Filesystem decision:** the first ready-made filesystem integration selected by the owner is ChaN FatFs R0.16 configured for FAT32 and read-only. FatFs is not implemented by this prototype. The ext2 chain is an additional host-testable parser/path experiment, not the selected first integration or a declaration of the permanent HIOS root format. The permanent writable format remains undecided.

## Security boundaries

No write, flush, discard, journal replay, formatting, partition repair, PCI enumeration, NVMe/AHCI/USB driver, DMA, MSI/MSI-X, IRQ routing, firmware change, physical disk access or boot integration exists here. GPT partition selection is explicit; the bridge does not scan for a matching filesystem and silently choose one. ext2 unsupported features fail closed.

The target laptop's active Kali NVMe and EFI/ext4/LVM layout are not a test device. This work has no code path to access them: only caller-supplied block callbacks and synthetic host memory fixtures are present.

## Tests

Suites validate the block/GPT primitives, ext2 primitives, combined GPT-to-ext2 mount/read path, and bounded VFS path operations. The CI workflow compiles under strict GCC warnings, executes fixtures under AddressSanitizer and UndefinedBehaviorSanitizer, then builds and runs CMake/CTest.

The next filesystem increment is the selected FatFs R0.16 read-only FAT32 service behind the block-session interface, together with explicit IPC/capability contracts. Real NVMe work remains gated by a separately qualified DMA and interrupt-isolation design for Target 001.
