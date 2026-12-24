# HIOS filesystem and desktop design direction

**Status:** OWNER-DECIDED PRODUCT DIRECTION; implementation remains subject to the explicit gates in ADR-0008. This document records product choices, not a claim that either subsystem is complete.

## 1. Initial filesystem integration

**Decision: ChaN FatFs R0.16, configured for FAT32 and read-only, is the first ready-made filesystem integration.**

This is the first filesystem implementation target for host image fixtures and the initial VFS mount experiment. It is not a commitment to FAT32 as HIOS's permanent writable root or native volume format.

Reasons:
- Portable C implementation with a filesystem layer separated from its disk-access interface.
- Read-only configuration removes write, delete, rename, mkdir and related mutation paths.
- Broad interoperability with common FAT volumes and straightforward disposable image fixtures.
- The license permits use and modification subject to preserving the required source notice, condition and disclaimer.

Upstream references:
- FatFs official overview and release information: https://elm-chan.org/fsw/ff/
- Configuration, including `FF_FS_READONLY`: https://elm-chan.org/fsw/ff/doc/config.html
- Application note and license: https://elm-chan.org/fsw/ff/doc/appnote.html

Integration order:
1. Host-only deterministic block-image backend; no physical storage.
2. Separate bounded read-only GPT parser with CRC, range, overflow, overlap and malformed-layout checks.
3. Port FatFs R0.16 into an isolated user-level filesystem service; configure FAT32 read-only and preserve exact upstream provenance/license.
4. Add minimal VFS mount, name lookup, open/read/close, capability/session rights and generation-bound handles.
5. Fuzz GPT/FAT metadata parsers; run host sanitizers and disposable QEMU image tests.

**Permanent HIOS filesystem/root format: undecided.** ext2 remains a possible additional read-only implementation or comparison target, not the selected first integration. ext4 may be evaluated later for writable volumes after block-service, DMA/IRQ isolation, journaling/recovery, crash-consistency and testing gates. exFAT may be evaluated for removable-media interoperability. No filesystem may receive raw NVMe/device authority.

## 2. Desktop visual and interaction direction

**Decision: macOS Tahoe 26 Liquid Glass is the sole visual reference for the HIOS desktop.**

HIOS will use original code, assets, naming and system semantics while adopting the reference's visual principles:
- layered translucent dark materials, restrained blur, subtle reflections and thin luminous borders;
- rounded, spacious desktop and window geometry with consistent depth and hierarchy;
- cohesive menu bar, Dock, sidebars, panels and system-level surfaces;
- desktop widgets, quick settings, notification surfaces and file-management workflows;
- consistent motion, hover/focus states, spacing, typography and icon geometry.

**HIOS is dark-only.** There is no light theme, no automatic appearance switching and no light/dark theme control. All system surfaces and first-party applications use the same dark semantic palette. When blur/transparency is too expensive or harms legibility, use an opaque dark material that preserves the same visual hierarchy; this is a rendering fallback, not another theme.

This is a design reference, not a claim of macOS compatibility. HIOS must use original implementation, assets and branding; do not copy Apple proprietary source, artwork, fonts or trademarked product assets.

## 3. Implementation sequence

1. Establish the compositor/window manager and rendering capabilities before promising live blur/translucency.
2. Specify HIOS design tokens: dark palette, window radius, spacing, typography, shadow/blur/reflection policy, icon grid, motion timing and accessibility/focus behavior.
3. Implement reusable shell primitives (menu bar, Dock, window chrome, sidebar and dark glass panel surfaces).
4. Port and isolate FatFs R0.16 behind the block-session interface; connect it through a minimal capability-checked VFS.
5. Build system apps against shared primitives; prioritize settings and the file manager.
6. Validate keyboard navigation, reduced-motion behavior, readable contrast and performance on Target 001.

## 4. Source rationale

- Apple, macOS Tahoe 26 and Liquid Glass announcement: https://www.apple.com/newsroom/2025/06/macos-tahoe-26-makes-the-mac-more-capable-productive-and-intelligent-than-ever/
- FatFs official documentation and license references are listed above.

All storage work remains image-backed and read-only until the relevant security, DMA/interrupt-isolation and recovery gates are independently satisfied.
