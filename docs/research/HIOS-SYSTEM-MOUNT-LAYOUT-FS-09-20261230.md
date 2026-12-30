# HIOS system mount layout and FS-09 integration contract

- **Status:** implementation contract / not phase completion.
- **Date:** 2026-12-30.
- **Related owner decision:** [ADR-0012](../adr/0012-writable-filesystem-format.md).
- **Related implementation:** [FS-09 roadmap](HIOS-FILESYSTEM-END-TO-END-ROADMAP.md), [isolated VFS RPC](../components/hios-vfs-rpc.md), [ADR-0006](../adr/0006-application-runtime-and-packages.md).

## 1. Decisions already fixed

ADR-0012 is the controlling owner decision for the first writable release:

1. One primary ext4 volume contains the HIOS root, system files, installed applications, service state, package data and user data.
2. The EFI System Partition remains FAT32 and is a boot-protocol partition, not a second general-purpose HIOS data volume.
3. littlefs is rejected. HIOS does not silently fall back to FAT32/ext2 for writable data.
4. The implemented writable ext4/JBD2 profile is deliberately bounded; it is not general ext4 or POSIX compatibility.

This supersedes the older FS-09 wording that could be read as requiring separate internal root and data volumes. **The initial release has no second internal writable data volume.** A removable volume is a separate, optional mount class, not a second system volume.

## 2. Proposed namespace layout

The mount graph for the first release is:

| Mount | Backing format | HIOS access | Purpose |
|---|---|---|---|
| `/` | one primary HIOS ext4 volume | writable only through the isolated FS service and granted VFS sessions | system, apps, service state, package metadata and user data |
| `/boot` | EFI System Partition, FAT32 | read-only or not mounted after boot | boot files needed by firmware/bootloader; no HIOS bootloader updates |
| `/media/<volume-id>` | removable filesystem selected by a later mount policy | read-only by default; writes require explicit per-volume policy and capability grants | removable-media exchange |

The logical directories `/system`, `/applications`, `/var`, `/home` and `/media` are intended to live on the single ext4 root; they are **not** separate partitions or volumes. Their exact ownership, service identities and directory creation order must be encoded by the installer once the directory/permission profile supports them.

No physical device or EFI write is authorized by this document. Every implementation and test remains limited to synthetic, disposable images and emulator memory-backed devices.

## 3. Mount and authority policy

- The Block Service owns device/block authority. Filesystem code receives only its session-scoped block endpoint.
- The FS TCB is the only component that parses or mutates the writable ext4 volume. VFS mediates paths, per-session rights, namespace scope, handles and replay/revocation.
- Ordinary applications must never receive raw block-device, PCI, MMIO, IRQ, DMA, Untyped or root-CNode authority.
- The default removable-media policy is read-only. A future writer grant must be per-volume, per-session and revocable; the application cannot select an arbitrary physical target by passing an LBA or path.
- `/boot` is not a package-data location. The HIOS package transaction must never update EFI files, firmware variables or boot entries as an implicit side effect.
- A mount generation and underlying volume generation must both be bound to handles and cache state. Unmount, media replacement, service restart and revocation invalidate all dependent handles and cached state.
- Cross-mount traversal is denied unless a trusted system policy explicitly grants it. Paths remain canonical absolute byte paths at the RPC boundary.

## 4. File-manager interface contract

The file manager must consume only an app-facing VFS client API. It must not call ext4, JBD2, Block Service or device callbacks directly.

Required operations are:

- directory navigation through OPENDIR/READDIR/CLOSEDIR;
- metadata through STAT;
- bounded OPEN/READ/CLOSE and explicit EOF handling;
- CREATE/WRITE/TRUNCATE/RENAME/UNLINK/MKDIR/RMDIR only when the session carries the corresponding capability;
- explicit durable SYNC for save/export operations;
- typed errors for permission denial, stale handles, end-of-directory, capacity exhaustion, I/O failure and unsupported filesystem features.

The bounded ext4 backend already implements same-inode copy-on-write replacement in `hios_ext4_overwrite_file()`: new data blocks are written and flushed before one JBD2 metadata commit switches the inode extent and frees the old blocks in that same transaction. The File Manager model routes non-empty `replace_selected()` through VFS WRITE (this COW path) followed by SYNC; empty replacement uses TRUNCATE, which also calls the COW overwrite primitive. Current tests prove the old content survives a pre-commit cut and the new content survives a post-commit cut. The exhaustive write/FLUSH sweep now also passes: Exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271) passed: `HIOS_EXT4_COW_OVERWRITE_FAULT_MATRIX_PASS writes=15 old=9 new=6 flushes=7 old=4 new=3`; the full ext4 writer reported 896 checks, CTest 29/29 passed, and ASan/UBSan plus parser-fuzz smoke passed. The final code/test blob was `6c165159f06075087a2703fe23e2f5e62f051f0b`. This is a bounded single-file, same-inode contract only. It does not make a series of file operations or a multi-file package install atomic, and a lost RPC response remains ambiguous.

### Current implementation boundary

The repository now contains the isolated FS TCB, synchronous VFS-to-FS proxy, bounded ext4 backend, app-facing VFS RPC client, a concrete seL4 Call/Reply transport adapter, and a fixed-memory UI-independent file-manager model. PR [#125](https://github.com/alexalxandrov/HIOS/pull/125) merged this increment to `main` as `a6e79478188f77082dfc7ba34dd7c7af9399b315`.

Exact functional-source evidence on `115215635fa77717a0430d123d447337b4ddc72c`:
- Storage Host Core [#52799125995](https://github.com/alexalxandrov/HIOS/actions/runs/52799125995): RPC client 64 checks, transport host shim 34 checks, file-manager model 138 checks, strict warnings, ASan/UBSan, parser fuzz smoke and CTest 29/29.
- Python [#52799126010](https://github.com/alexalxandrov/HIOS/actions/runs/52799126010): PASS.
- QEMU [#52799117909](https://github.com/alexalxandrov/HIOS/actions/runs/52799117909): 10/10 independent cold boots plus bounded Supervisor timeout/rollback fault injection.

The remaining application/system boundaries are:
- the VFS service's current seL4 loop is still a bounded integration harness (two fixed clients and a finite request budget), not a persistent service that accepts dynamically launched applications;
- the seL4 client adapter is exercised by a host ABI shim, not by an actual application TCB making kernel IPC with a supervisor-minted endpoint capability;
- no dynamic per-app endpoint/shared-page grant, join/revocation lifecycle, or native application process launcher exists;
- the launcher returns an `APP_LAUNCH_REQUESTED` event and does not execute applications or commands;
- the new file-manager model is UI-independent; there is no graphical file-manager application bound to a live application session;
- the bounded ext4 profile now has limited nested-directory create/remove support from PR #129; general ext4 directory trees, general file sizes, and a complete ownership/permission/metadata model remain unsupported. PR #130's nested-file CRUD work is separate and was still a draft at this checkpoint.

These are implementation and architecture blockers, not documentation-only issues.

## 5. Package-manager / installer dependency

ADR-0006 is **ACCEPTED at the direction level**. HPM package format, repository trust protocol, transaction database, public CLI and isolated source-build sandbox remain open technical specifications; they are not implemented. The owner-approved requirement remains that every installed component is built from authenticated, pinned source with maximum practical debugging enabled.

Before FS-09 can close, the accepted package/install direction must be translated into reviewed technical specifications and implemented. The implementation must provide:

1. a versioned package manifest and provenance chain (immutable source, license, recipe, dependencies, toolchain, options and resulting image/package hashes);
2. a capability-limited, resource-bounded build/install workflow with no privileged package-supplied scripts;
3. staging and atomic replacement semantics integrated with VFS and JBD2 durability barriers;
4. a complete disposable GPT image build that lays out the single ext4 root plus the FAT32 ESP, formats only those disposable targets and verifies all content;
5. a booted QEMU/OVMF runtime in which the desktop file manager performs the VFS operations through its granted client session.

The existing UEFI removable-media build path produces a GPT/FAT32 boot image. It is not evidence of a completed HIOS system installer or an installed ext4 system image.

## 6. FS-09 exit checklist

| Criterion | Current evidence | State |
|---|---|---|
| Owner-approved volume count and filesystem format | ADR-0012: one ext4 primary volume plus FAT32 ESP | **DECIDED** |
| Mount namespace and authority policy | This contract is now recorded; no complete runtime policy matrix | **DESIGN PARTIAL** |
| File-manager VFS client and UI | RPC client and 32-entry UI-independent model merged/tested; no native app process, live per-app session, or graphical file-manager application | **PARTIAL** |
| Atomic save / package replace / durable sync | Same-inode ext4 COW overwrite + JBD2 transaction and explicit SYNC; exhaustive 15-write/7-FLUSH cut matrix passes on exact PR #127 head. Multi-file package staging/atomic install transaction remains absent. | **PARTIAL** |
| Installer and source-build/package flow | ADR-0006 proposed only; no system installer | **BLOCKED** |
| Fresh image, boot, mount and desktop file operations | Existing QEMU/OVMF proves bounded service/boot paths, not the FS-09 end-to-end workflow | **NOT ACCEPTED** |

FS-09 remains **NOT COMPLETE** until every row except explicitly deferred physical qualification has an exact-source, reproducible acceptance result.

## 7. Safety and scope

All image creation, formatting and fault tests must use synthetic or disposable regular-file images and disposable QEMU/OVMF media. No physical disk/NVMe access, host storage changes, firmware/EFI-variable changes, or DMA/IRQ/MMIO/PCI delegation is part of this phase. Target 001 remains separately blocked on the documented DMA/IOMMU and interrupt-remapping qualification.


## 8. Post-merge implementation checkpoint — 2026-12-30

The status above supersedes the original 2026-12-30 implementation-boundary bullets. The VFS RPC client and UI-independent file-manager model are now in `main` through PR #125. This closes only the client/model code increment, not the complete FS-09 criterion. The test transport remains a host shim, and the desktop shell/launcher remains an event producer rather than a process manager.

The next implementation slice proceeds under the owner-accepted architectural directions in ADR-0002 and ADR-0006, while detailed native process/IPC and package/install specifications remain to be reviewed and validated. ADR-0006 now records the owner-directed source-first, compile-on-install policy for every installed component, using authenticated pinned source in a bounded isolated build. That policy is a requirement, not an implemented installer; the remaining HPM manifest, package transaction, sandbox, recovery and system-generation switch still require design and implementation.


### Bounded single-file save semantics

`hios_ext4_overwrite_file()` allocates a fresh contiguous extent while the old extent is still allocated, writes ordered data and FLUSHes it, then commits the inode extent pointer plus allocation/free bitmaps and super/group counters in one JBD2 metadata transaction. Thus a successful journal commit is intended to make the complete old or new file contents visible, not a partially overwritten buffer. `hios_ext4_truncate_file()` rebuilds the file through the same COW primitive for shrink/empty operations. `hios_vfs_file_manager_replace_selected()` uses this backend via VFS WRITE or TRUNCATE and then issues SYNC. The exhaustive write/FLUSH cut sweep passed exact Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387): 15 write cuts and 7 FLUSH cuts, recovering complete old or new contents. This is a same-inode regular-file contract, not multi-file package atomicity. This is not a multi-file transaction, package staging protocol, or generic POSIX atomic-rename guarantee.


### Exact COW fault-matrix result — 2026-12-30

Exact Storage Host Core [#52805374271](https://github.com/alexalxandrov/HIOS/actions/runs/52805374271) passed: `HIOS_EXT4_COW_OVERWRITE_FAULT_MATRIX_PASS writes=15 old=9 new=6 flushes=7 old=4 new=3`; the full ext4 writer reported 896 checks, CTest 29/29 passed, and ASan/UBSan plus parser-fuzz smoke passed. The final code/test blob was `6c165159f06075087a2703fe23e2f5e62f051f0b`. This validates the bounded same-inode file replacement path only; it does not provide multi-file package or whole-system transaction semantics.


### Exact PR #127 emulator gate

Exact PR-head `0ad2e6022123b8a12837c28f4ce564ca7fb2117d` validation:
- Storage Host Core [#52807935387](https://github.com/alexalxandrov/HIOS/actions/runs/52807935387): PASS; COW matrix `writes=15 old=9 new=6 flushes=7 old=4 new=3`, ext4 writer 896 checks, CTest 29/29, ASan/UBSan and parser fuzz smoke.
- Graphics Host Core [#52807935373](https://github.com/alexalxandrov/HIOS/actions/runs/52807935373): PASS.
- Input Host Core [#52807935553](https://github.com/alexalxandrov/HIOS/actions/runs/52807935553): PASS.
- Resource Accounting [#52807935493](https://github.com/alexalxandrov/HIOS/actions/runs/52807935493): PASS.
- Python [#52807935367](https://github.com/alexalxandrov/HIOS/actions/runs/52807935367): PASS (29/29).
- seL4 X64 hosted refinement [#52807935292](https://github.com/alexalxandrov/HIOS/actions/runs/52807935292): hosted checks PASS; the separate proof job was SKIPPED by its explicit runner policy.
- Native bootstrap/QEMU [#52807935393](https://github.com/alexalxandrov/HIOS/actions/runs/52807935393): PASS, including boot marker and bounded Supervisor timeout/rollback fault injection.
- UEFI/GRUB2/OVMF [#52807935775](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775): PASS, 10/10 independent cold boots; 588 GOP banner pixels read back per run; PS/2 keyboard/mouse event path and Files preview checked. Evidence artifact [#18265486720](https://github.com/alexalxandrov/HIOS/actions/runs/52807935775/artifacts/18265486720).

The OVMF evidence validates a disposable unsigned GPT/FAT32 boot image and does not qualify a production ext4 root, Secure Boot, physical storage or Target 001 hardware.


### Manifest build-evidence hardening — PR #128

PR #128 (`c7b2a8e`) makes the removable-image manifest input handling resilient to symlink substitution and FIFO blocking: input files are opened with `O_NOFOLLOW|O_NONBLOCK` and checked via `fstat`; output operations are pinned to a directory FD. Python 29/29, QEMU 17/17 and OVMF 10/10 passed. The provenance manifest remains unsigned and does not qualify Secure Boot.
