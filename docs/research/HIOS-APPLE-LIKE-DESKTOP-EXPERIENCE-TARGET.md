# HIOS desktop experience target

- Status: **OWNER-DECIDED DESIGN DIRECTION**
- Date: 2026-12-24
- Target platform: HIOS Target 001 (HP EliteBook x360 1030 G4, Intel x86_64)
- Related: future desktop/compositor/UI ADRs; ADR-0008 for storage and VFS boundaries

## Direction

HIOS will have an independently implemented desktop whose visual language is based on **macOS Tahoe 26 and Liquid Glass**. The objective is a polished, cohesive desktop with translucent dark materials, layered depth, carefully controlled blur, reflections, thin borders, rounded geometry and smooth transitions. HIOS retains its own name, identity, architecture, code, applications and assets; the macOS reference is not a compatibility claim.

**Appearance is dark-only.** HIOS will not implement a light theme, automatic light/dark switching, or a user-facing light-mode switch. System surfaces, applications and first-party UI components must use one coherent dark palette. This is a product decision, not a temporary default.

Liquid Glass is a visual-material reference, not a requirement to copy Apple's implementation. Where live blur or transparency is too expensive or would reduce legibility, HIOS may use a restrained opaque dark material while retaining the same hierarchy, geometry, edge treatment and visual identity. Such fallbacks do not create a second theme.

## Reference notes

- Apple's macOS Tahoe 26 announcement describes the new Liquid Glass design language and the system-level visual refresh: https://www.apple.com/newsroom/2025/06/macos-tahoe-26-makes-the-mac-more-capable-productive-and-intelligent-than-ever/
- The reference covers desktop composition, menu bar, Dock, window surfaces, system panels and the consistency of system applications. HIOS will implement its own equivalents and semantics.

## Required experience areas

1. **Desktop/compositor:** persistent menu bar; Dock with launch and running indicators; workspaces; coherent dark wallpaper and surface materials; bounded composition and explicit focus state.
2. **Window management:** HIOS-native close/minimize/zoom controls; title bars; resize and drag; snap/tiling; focus/raise order; keyboard navigation; predictable animations and reduced-motion behavior.
3. **System navigation:** global search/launcher comparable in role to Spotlight; application menu; status area; quick settings; notifications; coherent system settings.
4. **File manager:** sidebar navigation, icon/list/column views in phases, breadcrumbs, preview, metadata, search, volumes and safe file operations. It must consume VFS capabilities and never own raw disk/device authority.
5. **Design system:** dark-only semantic tokens for surfaces, text, focus, selection, disabled/error/warning states, spacing, typography, corner radii, shadows, translucency, blur, reflections and motion. No light palette or theme switch is part of the design.
6. **System applications:** settings, terminal, file manager, app launcher, process/activity monitor, network and security status; shared components and interaction rules.
7. **Privacy/security UX:** permission prompts explain the exact capability being granted; provenance and quarantine states remain visible; no deceptive Apple login, Apple ID or Apple-branded identity flows.
8. **Performance and accessibility:** effects degrade gracefully; keyboard accessibility, readable contrast, reduced motion and low-resource rendering remain mandatory. GPU effects must not be assumed before Target 001 qualification.

## Fidelity and legal boundaries

- Reimplement interaction and styling concepts in HIOS code; do not copy Apple's source code, private APIs, proprietary icons, fonts, wallpapers, sounds or trademarked app assets without a valid license.
- Prefer original HIOS icons, typography and assets that follow the reference's geometry and visual rhythm.
- Do not claim that HIOS is macOS, Apple software, or compatible with Apple's proprietary system services.
- High visual fidelity must not weaken seL4 isolation, least privilege, explicit capability authorization, accessibility or user-visible security state.

## Milestones

- **UI-0 — reference inventory:** create an annotated Tahoe 26 reference matrix by surface and interaction; record visual properties separately from behavioral rules.
- **UI-1 — design tokens and compositor/window model:** define the dark palette, materials, focus, stacking, resizing, workspace and animation policy.
- **UI-2 — shell prototype:** menu bar, Dock, desktop, launcher/search, status and quick settings in an isolated disposable QEMU environment.
- **UI-3 — file manager:** bind to VFS prototype APIs after rights and handle semantics are accepted; use a mock backend first.
- **UI-4 — system apps and polish:** settings, terminal, activity monitor, accessibility, reduced-motion behavior and consistent micro-interactions.
- **UI-5 — Target 001 display/hardware qualification:** only after compositor and graphics-driver paths are separately qualified; do not infer GPU acceleration from framebuffer boot success.

## Acceptance criteria

A milestone is accepted only with:
- reference comparisons for the targeted macOS Tahoe 26 surface and Liquid Glass material behavior;
- explicit verification that only the dark appearance exists and no light-mode switch is exposed;
- interaction scenarios and keyboard/accessibility coverage;
- performance budget and opaque dark fallback behavior documented;
- all UI-facing filesystem operations mediated by VFS/capability checks;
- no copied Apple code/assets without verified license/provenance;
- host/QEMU tests and explicit Target 001 caveats.

This document records the owner-selected direction. It does not authorize copying Apple implementation code/assets, architecture changes, physical-device operations, or declare a finished macOS clone.
