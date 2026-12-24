# HIOS Apple-like desktop experience target

- Status: **PROPOSED PRODUCT/DESIGN DIRECTION**
- Date: 2026-12-24
- Target platform: HIOS Target 001 (HP EliteBook x360 1030 G4, Intel x86_64)
- Related: ADR-0008 (storage), ADR-0006 (application runtime/packages), future desktop/compositor/UI ADRs

## Direction

HIOS should pursue a **high-fidelity Apple/macOS-inspired desktop experience**: visual language, interaction patterns, window behavior, system settings, file management, menu bar, Dock, keyboard shortcuts, transitions and consistency should be as close as practical to the selected macOS reference, while HIOS remains an independently implemented operating system with its own name, identity, code and assets.

**Primary design reference: macOS Tahoe 26 (Liquid Glass era).** Use Tahoe as the visual north-star for current desktop composition, translucency/materials, rounded surfaces, desktop widgets, Dock/menu-bar presentation and system-level polish. The reference is a design target, not a promise to duplicate every Apple feature or reproduce proprietary Apple assets/code.

**Secondary interaction reference: macOS Big Sur 11 through Monterey 12.** Use their comparatively clear, cohesive desktop interaction conventions as a baseline when Tahoe-specific effects are costly, unclear, or unsuitable for HIOS's seL4 environment. Big Sur is especially useful as a documented major redesign reference for menu bar, Dock, Control Center, sidebars and icon treatment.

Reference notes:
- Apple macOS desktop is organized around desktop/workspace, top menu bar, Dock, Finder, Spotlight/search and system settings. Apple's starter guide describes these primary surfaces: https://www.apple.com/business/enterprise/docs/resources/Employee_Starter_Guide-Mac_Basics-macOS_Ventura.pdf
- macOS Tahoe 26 introduced Liquid Glass visual language (translucent and customizable interface elements) according to contemporary version-history coverage: https://www.macworld.com/article/672681/list-of-all-macos-versions-including-the-latest-macos.html
- macOS Big Sur was a major interface redesign with refreshed menu bar, Dock, icons, sidebars and Control Center: https://www.appleinsider.com/inside/macos/

## Required experience areas (design backlog)

1. **Desktop/compositor:** persistent menu bar; Dock with launch, running indicators, magnification/animation as configurable effects; workspace and window focus model; coherent desktop wallpaper and surface materials.
2. **Window management:** traffic-light-inspired controls (close/minimize/zoom with HIOS-native semantics), title bars, resize, drag, snap/tiling, focus/raise order, keyboard navigation, predictable animations and reduced-motion mode.
3. **System navigation:** global search/launcher comparable in role to Spotlight; application menu; system status area; Control-Center-like quick settings; coherent system settings.
4. **File manager:** Finder-inspired two-pane/sidebar navigation, icon/list/column views as phased work, breadcrumbs, preview, metadata, search, volumes, safe file operations and explicit permission surfaces. It must consume VFS capabilities and never own raw disk/device authority.
5. **Design system:** semantic tokens for spacing, typography, color, corner radii, shadows, material/blur, focus, selection, disabled/error/warning states; high-DPI and keyboard accessibility.
6. **System applications:** settings, terminal, file manager, app launcher, process/activity monitor, network and security status; shared component library and common interaction model.
7. **Privacy/security UX:** permission prompts explain the exact capability being granted; clear source/provenance/quarantine indicators; no deceptive Apple login, Apple ID or Apple-branded identity flows.
8. **Performance:** effects degrade gracefully; reduced motion and low-resource modes; compositor does not require GPU features that Target 001 has not been qualified to support.

## Fidelity and legal boundaries

- Reimplement interaction and styling concepts in HIOS code; do not copy Apple's source code, private APIs, proprietary icons, fonts, wallpapers, sounds, or trademarked app assets without a valid license.
- Prefer original HIOS icons and assets that follow the reference's geometry and visual rhythm.
- No claim that HIOS is macOS, Apple software, or compatible with Apple's proprietary system services.
- High visual fidelity must not weaken seL4 isolation, least privilege, explicit capability authorization, accessibility, or user-visible security state.

## Milestones

- **UI-0 — reference inventory:** create annotated screenshots/reference matrix by surface and interaction, distinguishing visual properties from behavioral rules.
- **UI-1 — design tokens and compositor/window model:** define semantic tokens, focus, stacking, resizing, workspace, surfaces and animation policy.
- **UI-2 — shell prototype:** menu bar, Dock, desktop, launcher/search, status/quick settings; implement in isolated disposable QEMU environment.
- **UI-3 — Finder-like file manager:** bind to VFS prototype APIs after their rights and handle semantics are accepted; mock backend first.
- **UI-4 — system apps and polish:** settings, terminal, activity monitor, accessibility, performance/reduced-motion and consistent micro-interactions.
- **UI-5 — Target 001 display/hardware qualification:** only after compositor and graphics driver path is separately qualified; do not infer GPU acceleration from framebuffer boot success.

## Acceptance criteria

A milestone is accepted only with:
- reference matrix and screenshot comparisons for the targeted macOS Tahoe 26 surface;
- interaction scenarios and keyboard/accessibility coverage;
- performance budget and graceful fallback documented;
- all UI-facing filesystem operations mediated by VFS/capability checks;
- no copied Apple code/assets without verified license/provenance;
- host/QEMU tests and explicit Target 001 caveats.

This document records a proposed direction. It does not authorize copying Apple implementation code/assets, architecture changes, physical-device operations, or declare a finished macOS clone.
