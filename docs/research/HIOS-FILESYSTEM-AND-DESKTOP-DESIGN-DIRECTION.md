# HIOS filesystem and desktop design direction

**Status:** DECIDED for the initial implementation direction; subject to the explicit implementation gates in ADR-0008. This document records product/architecture choices, not a claim that either subsystem is implemented.

## 1. Root filesystem

**Decision: ext2, initially read-only.**

Reasons:
- Supports files larger than 4 GiB; FAT32's single-file ceiling is 4 GiB minus one byte.
- Mature, well-documented on-disk format with a comparatively small feature surface.
- No journal replay is required for the first read-only mount path.
- A bounded, isolated parser/server is a more realistic first filesystem milestone for HIOS than implementing a writable modern filesystem immediately.

Initial scope:
- Host-only deterministic block backend and disposable disk-image fixtures.
- GPT partition parsing with bounds and CRC checks.
- ext2 read-only mount and bounded directory/file reads.
- Minimal VFS namespace and explicit capability-based client access.
- Parser fuzzing and host sanitizers; QEMU disposable image tests.
- No writes to the Target 001 physical NVMe device.

Limits and future direction:
- ext2 is selected for the first read-only root filesystem milestone, not as an irrevocable long-term storage-format policy.
- ext4 may be evaluated later for writable system/data volumes after block-service, DMA/IRQ isolation, journaling/recovery, crash consistency and testing gates are satisfied.
- exFAT may be considered later as an interoperability/removable-media filesystem; it is not the initial root FS.
- FAT32 is not selected for the HIOS root filesystem because its per-file size limit conflicts with the >4 GiB requirement.
- Do not import a donor implementation until file-level source provenance, license, dependencies, security boundaries and seL4 integration are reviewed.

## 2. Desktop visual and interaction reference

**Decision: macOS Tahoe 26 is the primary high-fidelity visual reference for HIOS's desktop shell.**

Use Tahoe's Liquid Glass-era direction as the visual north-star:
- Layered translucent materials and restrained glass effects, with legible contrast and opaque fallbacks.
- Rounded, spacious desktop and window geometry with consistent depth and hierarchy.
- Cohesive menu bar, Dock, sidebars, panels and system-level surfaces.
- Desktop widgets, quick settings, notification surfaces and Finder-like file management.
- Consistent motion, hover/focus states, light/dark appearance, spacing, typography and icon geometry.

**Secondary behavioral reference: macOS Big Sur 11 through Monterey 12.** Use their established menu-bar, Dock, Control Center, Finder, window and interaction conventions when Tahoe-specific visual effects are too expensive, unclear or unsuitable for HIOS's compositor or Target 001 hardware. Big Sur remains useful as a historical reference for the major desktop redesign, but it is no longer the canonical visual baseline.

Avoid mixing unrelated macOS eras or Windows conventions. Tahoe is the primary visual target; earlier macOS releases are a compatibility-minded source of interaction patterns and graceful simplification, not a competing visual target.

This is a design reference, not a claim of macOS compatibility. HIOS must use original implementation, original assets and its own naming/branding; do not copy Apple proprietary source, artwork, fonts or trademarked product assets. The objective is a close user-experience/design-language resemblance through independently created UI.

## 3. Implementation sequence

1. Establish the compositor/window manager and rendering capabilities before promising blur/translucency.
2. Specify the HIOS design tokens: window radius, spacing scale, typography, colors, shadow/blur policy, icon grid, motion timing and accessibility/focus behavior.
3. Implement shell primitives (menu bar, Dock, window chrome, sidebar, panel surfaces) as reusable components.
4. Build system apps against these primitives; prioritize file manager and settings.
5. Validate keyboard navigation, reduced-motion behavior, readable contrast and performance on Target 001.

## 4. Sources / reference rationale

- Apple, “macOS Big Sur is here” (2020): describes the redesigned rounded window geometry, refreshed palette, Dock icon consistency, Control Center and Notification Center. https://www.apple.com/newsroom/2020/11/macos-big-sur-is-here/
- Microsoft Learn filesystem comparison: FAT32 maximum file size is 4 GiB; exFAT supports files up to 2^64−1 bytes. https://learn.microsoft.com/en-us/windows/win32/fileio/filesystem-functionality-comparison
- Red Hat Enterprise Linux filesystem guide: ext4 adds extents, journal checksumming and large-storage features; these are reasons to defer writable ext4 complexity rather than expand the initial read-only ext2 milestone. https://docs.redhat.com/en/documentation/red_hat_enterprise_linux/9/htmlsingle/managing_file_systems/index

