# HIOS filesystem and desktop UX reference decisions

- Status: **OWNER-REQUESTED DECISIONS RECORDED; implementation remains gated**
- Date: 2026-12-24
- Target: HIOS Target 001, HP EliteBook x360 1030 G4, x86_64 UEFI
- Supersedes conflicting provisional filesystem and macOS-reference selections in earlier research notes.

## Filesystem decision

**Select ChaN FatFs R0.16, configured for FAT32 and read-only, as the first ready-made filesystem integration.** This is the initial filesystem implementation for host image fixtures and the first VFS mount experiment; it is not a commitment to FAT32 as the permanent writable root filesystem or native HIOS volume format.

Why:
- Ready-made, portable C implementation with a filesystem layer separated from its disk-access interface.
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

**Permanent HIOS filesystem/root format: undecided.** ext2 may be retained as an additional read-only parser/prototype or comparison target, but it is not the selected first ready-made filesystem integration. ext4 and exFAT remain future evaluations subject to separate design and test gates.

## Desktop visual decision

**Primary and sole visual reference: macOS Tahoe 26 (Liquid Glass era).** The target is the closest practical independent recreation of desktop composition, interface styling and user workflows—not a claim to be macOS and not a copy of Apple's implementation or assets.

**Appearance: dark-only.** HIOS will have one system-wide dark appearance. A light theme, automatic light/dark switching and an appearance-mode toggle are explicitly out of scope. Glass surfaces, blur, tint, subtle reflections, thin borders and layered translucency are implemented over dark materials. Opaque dark panels are permitted as a performance/contrast fallback, not as a separate theme.

The desktop design should include, in phased milestones:
- persistent top menu bar and system status/quick controls;
- bottom Dock with launch/running state and controlled motion;
- Finder-like file manager (sidebar, icon/list/column modes, previews, safe operations) consuming VFS capabilities only;
- HIOS-native window chrome, focus/raise behavior, minimize/zoom/close semantics, workspaces and keyboard shortcuts;
- global search/launcher and system settings;
- consistent dark typography, spacing, rounded surfaces, Liquid Glass materials, animations, accessibility and reduced-motion behavior;
- privacy/security permission surfaces that clearly expose HIOS capabilities and never impersonate Apple ID or Apple services.

### Asset and identity boundaries

Implement the style and interaction patterns independently. Do not copy Apple source code, proprietary icons, fonts, wallpapers, sounds or trademarks without a valid license. Use original HIOS assets with comparable visual geometry and polish. HIOS keeps its own name, identity, code and system-service semantics.

## Status / non-authorization

This records the selected initial filesystem integration and desktop visual direction, not a freeze of a public ABI, permanent disk format or full desktop architecture. No source donor has yet been imported. Implementation must follow the separate readiness plan, security gates, pinned source/license review and owner review. No physical NVMe, firmware, partition or writable storage operation is authorized.
