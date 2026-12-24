# HIOS filesystem and macOS UX reference decisions

- Status: **OWNER-REQUESTED DECISION RECORDED; implementation remains gated**
- Date: 2026-12-24
- Target: HIOS Target 001, HP EliteBook x360 1030 G4, x86_64 UEFI
- Supersedes the provisional first-filesystem and desktop-reference selections in the storage readiness package where they conflict.

## Filesystem decision

**Select ChaN FatFs R0.16, configured for FAT32 and read-only, as HIOS's first ready-made filesystem integration.** This is the initial filesystem implementation for host image fixtures and the first VFS mount experiment; it is not a commitment to use FAT32 as the permanent writable root filesystem or native HIOS volume format.

Why:
- Ready-made, portable C implementation; the filesystem layer is separated from its disk-access interface.
- Configurable read-only mode removes write/delete/rename/mkdir and related write APIs.
- Broad interoperability with common FAT volumes and straightforward image-fixture testing.
- Its license permits use and modification subject to retaining the source notice, condition and disclaimer. Preserve upstream license and provenance exactly.

Upstream sources:
- FatFs official overview and current release: https://elm-chan.org/fsw/ff/
- Configuration, including `FF_FS_READONLY`: https://elm-chan.org/fsw/ff/doc/config.html
- Application note and license: https://elm-chan.org/fsw/ff/doc/appnote.html

### Integration boundaries and order

1. Host-only deterministic block-image backend; no physical storage.
2. Separate bounded read-only GPT parser (CRC, range/overflow, overlap and malformed-layout checks).
3. Port FatFs R0.16 as an isolated user-level filesystem service behind the internal block-session contract; configure read-only FAT32 and review exact source files/dependencies/license before import.
4. Minimal VFS mount/name lookup/open/read/close, capability/session rights and generation-bound handles.
5. Fuzz partition and FAT metadata parsers; run host sanitizers and disposable QEMU image tests.

FatFs does not provide the block service, GPT parser, VFS, capability policy, service isolation or recovery architecture. FAT32 has no journaling; read-only is the initial safety boundary. Physical NVMe assignment remains blocked until Target 001 DMA and interrupt isolation are independently qualified. No user disk reads, writes, partitioning, formatting, firmware operations or EFI changes are authorized by this decision.

**Permanent HIOS filesystem/root format: undecided.** Reassess only after block/VFS contracts, durability and recovery requirements, security tests and donor-license review. APFS itself remains proprietary and is not a target for format compatibility or Apple-code reuse; APFS-like semantics may inform a future independent HIOS design.

## macOS UX reference decision

**Primary high-fidelity visual reference: macOS Tahoe 26 (Liquid Glass era).** The target is the closest practical reproduction of desktop composition, interface styling and user workflows—not a claim to be macOS and not a copy of Apple's implementation or assets.

**Behavioral fallback/reference: macOS Big Sur 11 through Monterey 12**, using their established menu-bar, Dock, Finder, Control Center, window and interaction conventions where Tahoe effects are expensive, unsuitable, or unclear for HIOS.

The desktop design should include, in phased milestones:
- persistent top menu bar and system status/quick controls;
- bottom Dock with launch/running state and configurable motion;
- Finder-like file manager (sidebar, icon/list/column modes, previews, safe operations) consuming VFS capabilities only;
- macOS-like window chrome, focus/raise behavior, minimize/zoom/close semantics, workspaces and keyboard shortcuts;
- Spotlight-like global search/launcher and System Settings;
- consistent typography, spacing, rounded surfaces, translucency/materials, animations, light/dark themes, accessibility and reduced-motion mode;
- privacy/security permission surfaces that clearly expose HIOS capabilities and never impersonate Apple ID or Apple services.

Reference links:
- Apple overview of Tahoe 26's Liquid Glass design: https://www.apple.com/newsroom/2025/06/macos-tahoe-26-makes-the-mac-more-capable-productive-and-intelligent-than-ever/
- Apple guide to Mac desktop, menu bar and Dock: https://support.apple.com/guide/mac-help/desktop-menu-bar-and-dock-mchlws12345m2/mac

### Asset and identity boundaries

Implement the style and interaction patterns independently. Do not copy Apple source code, proprietary icons, fonts, wallpapers, sounds or trademarks without a valid license. Use original HIOS assets with comparable visual geometry and polish. HIOS keeps its own name, identity, code and system-service semantics.

## Status / non-authorization

This records the selected initial filesystem component and UX reference, not a freeze of a public ABI, disk format or full desktop architecture. No source donor has yet been imported. Implementation must follow the separate readiness plan, security gates, pinned source/license review and owner review. No PR is merged by this change.
