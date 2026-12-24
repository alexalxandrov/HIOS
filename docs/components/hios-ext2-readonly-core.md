# HIOS ext2 read-only filesystem core

**Status:** host-testable optional ext2 read-only parser. It is not the selected first ready-made filesystem integration, a production filesystem service or a boot root filesystem.

## Implemented surface

- Validates ext2 superblock magic, revision, block size, inode size, group geometry, partition bounds, group descriptor table bounds, and the mandatory root inode.
- Revalidates the public volume descriptor on every operation. Forged or caller-mutated geometry and unsupported feature bits are rejected before block access.
- Explicitly allow-lists a small set of ext2 features. Unknown compatible, incompatible, or read-only-compatible feature bits fail closed. Journaled/ext3/ext4-specific layouts are not accepted.
- Resolves inode table blocks via group descriptors and validates inode table extents within each block group.
- Reads regular file data using 12 direct pointers plus single, double and triple indirect mapping, including sparse file holes.
- Retains 64-bit file size and offset for LARGE_FILE-enabled files.
- Supports one-component linear directory lookup with record-length, alignment, name-length and inode-number checks. A sparse directory block is treated as corrupt metadata.
- Uses caller-owned two-block scratch space. No heap allocation is required by the component.

## Deliberate exclusions

No writes, journal replay, extents, ext4 metadata checksums, metadata block groups, inline data, compression, encryption, casefolding, symlink traversal, hard-link policy, directory mutation, permission enforcement, mount namespace, page cache or file locking are implemented. Unsupported features are rejected at mount or while traversing metadata. A separate experimental VFS-style path layer provides bounded absolute-path lookup and regular-file reads; it does not create an IPC service, mount namespace or permission model.

The block API remains read-only. Only synthetic in-memory devices are used in tests. There is no PCI/NVMe/AHCI/USB driver, DMA or interrupt path, no hardware discovery, and no target disk access. The user's active Kali NVMe, EFI partition, LVM and firmware are outside scope.

## Validation

The ext2 host fixture covers metadata mount, root-inode validation, inode reads, regular file reads, single-indirect mapping, sparse reads above 4 GiB, directory lookup, out-of-range reads, invalid directory record lengths, unsupported feature flags, corrupt block pointers and forged volume descriptors. CI applies strict compiler warnings, ASan/UBSan and CMake/CTest.

This work does not assert compatibility with arbitrary ext2 images. A larger corpus of mkfs-generated fixtures, fuzzing, malformed-image testing and on-target read-only validation remain required.
