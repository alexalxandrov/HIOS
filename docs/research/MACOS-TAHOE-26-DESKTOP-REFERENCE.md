# macOS Tahoe 26 desktop reference and HIOS visual acceptance

- Status: ACTIVE PRODUCT REFERENCE
- Reference release: macOS Tahoe 26
- HIOS direction: macOS desktop grammar and Tahoe 26 visual language; dark appearance is the initial required theme.
- Last researched: 2026-12-25
- Scope: desktop compositor, window manager, shell, system surfaces, controls, icons, typography, animation and input behavior.

## 1. Product objective

HIOS shall feel like a coherent desktop operating system whose primary visual reference is macOS Tahoe 26. This is not a generic "glassmorphism" theme. The goal is to reproduce the hierarchy, spatial relationships, material behavior, density, motion and interaction grammar of Tahoe, while keeping HIOS-native services, ABI, security model and implementation.

"Pixel-accurate" is an engineering target, not a claim that can be certified from prose alone. Each component must be compared against a known Tahoe reference capture at the same logical resolution, scale, appearance, wallpaper/content and interaction state. Do not declare a component matched without a recorded reference, test conditions and measured result.

The initial target machine inventory reports a 1920x1080 internal panel. UI geometry must nevertheless be resolution-independent and use a defined logical-pixel / scale-factor model. Do not hard-code a 1920x1080 desktop.

## 2. Observed Tahoe 26 design principles

### Liquid Glass is contextual, not a universal translucent overlay

Apple describes Liquid Glass as a translucent material that reflects and refracts surroundings, responds dynamically to movement, and changes with content/context. The Mac implementation is more restrained than the most expressive iOS/iPadOS examples. Independent launch reviews note that many macOS menus remain comparatively opaque and that the strongest glass treatment is concentrated in selected surfaces such as Control Center.

HIOS rules:
- Use glass only where Tahoe uses a distinct floating/system layer: Dock, selected controls, selected navigation/tool surfaces, popovers and system panels.
- Do not put the same blur/tint on every window, menu, toolbar and card.
- Preserve content contrast and legibility. Material color must be derived from the actual backdrop plus a controlled tint/contrast treatment.
- Keep the material stack separable: backdrop capture, blur, tint, edge/refraction highlight, shadow/elevation, clipping and foreground content.
- Support reduced transparency / reduced motion as explicit accessibility modes in the future; the baseline dark theme must not depend on blur for text contrast.
- Never approximate refraction with a static white border alone. It is a multi-layer optical effect; if the current software renderer cannot reproduce a stage, mark it as an intentional approximation.

### Desktop and menu bar

- Tahoe's menu bar is transparent by default; the desktop wallpaper remains visible behind it.
- Menu bar contents preserve familiar macOS grouping: app identity and application menus on the leading side; status extras and system controls on the trailing side.
- The menu bar must remain readable against bright, dark and high-detail wallpapers. A controlled backdrop gradient/contrast strategy is preferable to an opaque full-width slab.
- Menu order follows the familiar application structure: app menu, File, Edit, Format where relevant, View, app-specific menus, Window, Help.
- Menu bar commands remain keyboard-accessible and have stable shortcut labels.

### Dock

- Dock is a floating, visually separated surface near the bottom edge, not a Windows-style full-width taskbar.
- It contains persistent/favourite apps, running-app indicators, minimized-window affordances as appropriate, folders/downloads and Trash.
- Icons use a consistent system container/mask and coherent layered appearance. Light, dark, tinted and clear icon treatments are part of the Tahoe personalization model; HIOS starts with dark, with later variants implemented as theme tokens rather than separate hard-coded assets.
- Hover magnification, running indicators, bounce/attention state, context menus, separators and auto-hide must be stateful and input-tested.
- Dock context menus should expose both system window actions and app-provided actions; important actions must also exist elsewhere.

### Windows and window chrome

- Preserve the macOS traffic-light order and placement: close, minimize, zoom/full-screen at the upper-left.
- Model active/key, main and inactive window states separately. The inactive state must not simply be a lower-opacity copy of the active one.
- Support move, resize, minimize, zoom, full screen, close, focus, z-order, keyboard navigation and multiple windows.
- Window title and toolbar are structurally distinct even when visually integrated.
- Window content must remain the dominant visual layer; avoid heavy frames and excessive decoration.
- Window controls need hover/pressed/disabled states, correct hit targets, keyboard equivalents and reduced-motion behavior.
- Use consistent concentric corner geometry between window frame, toolbar, sidebar and controls.

### Toolbars and sidebars

- Toolbars group navigation, view title, frequent actions and search; items collapse into a managed overflow when width is constrained.
- In macOS, toolbar controls sit in the window frame, below or integrated with the title bar, and standard toolbar items do not need an extra bezel.
- Sidebars are navigation surfaces that can float above or visually refract content. Their visibility is controllable; their hierarchy and disclosure state must be modeled, not painted.
- Avoid overfilling toolbars. Keep essential commands available in menus even when toolbar items are hidden/customized.

### Menus, popovers and Control Center

- Menus are compact, readable and generally less glass-heavy than the Dock/Control Center. Do not blindly apply the most transparent material to all menus.
- Menu rows require deterministic hover, selection, disabled, checked, submenu, shortcut and keyboard-focus states.
- Control Center is a customizable collection of controls, with menu-bar pinning and user-arranged layout as product behavior, not just a static panel.
- Popovers need correct anchor geometry, edge avoidance, shadow, dismissal, focus transfer and keyboard navigation.

### Typography, symbols and icons

- Match the SF-like typographic hierarchy, optical sizing, baseline alignment, weight, tracking and line-height. The exact Apple font and symbol assets are subject to their own licensing terms; do not redistribute or embed them unless the applicable license expressly permits the intended use.
- Start with an explicitly licensed font with similar metrics and a HIOS-owned icon set. Record font file, version, license and glyph coverage.
- Icons must share optical weight, grid, stroke treatment and alignment. Avoid mixing unrelated icon libraries.
- Text rendering must support Unicode, fallback fonts, shaping, bidirectional text and fractional positioning before claiming visual fidelity.

## 3. Component fidelity matrix

| Component | Reference behavior to reproduce | Current HIOS status | Acceptance evidence |
|---|---|---|---|
| Liquid Glass material | Context-aware backdrop, blur, tint, highlight, edge and depth | CPU primitives exist; restrained material tuning incomplete | Golden-image tests at fixed backdrop and parameters |
| Window titlebar | Traffic lights, title layout, active/inactive states | Basic dark titlebar and scene title integration exist | Pixel diff + hover/pressed/focus tests |
| Window manager | Focus, z-order, move, resize, minimize, zoom, full screen | Fixed-capacity scene core only | Deterministic interaction/state tests |
| Menu bar | Transparent desktop strip, app menus, status extras | Not implemented | Geometry and state screenshots |
| Dock | Floating surface, app icons, running state, magnification, menus | Not implemented | Frame-by-frame animation and hit-test tests |
| Menus | Mac ordering, compact opaque/translucent treatment, keyboard navigation | Not implemented | State matrix and screenshot tests |
| Control Center | Customizable controls and menu-bar pinning | Not implemented | Layout persistence and interaction tests |
| Finder-like file manager | Sidebar, toolbar, views, selection, navigation, file operations | VFS groundwork only; no shell UI | Functional file-manager test suite |
| Typography | Metrics, shaping, fallback, Unicode | Basic bitmap glyph renderer only | Font metrics and raster golden tests |
| Motion | Duration/easing/interruptibility and reduced-motion | Not implemented | Deterministic animation timeline tests |
| Display service | Isolated scanout owner with bounded GOP access | Bootstrap diagnostic framebuffer only | Service isolation + QEMU/OVMF scanout evidence |

## 4. Selective Windows-derived functionality

macOS Tahoe remains the visual and interaction baseline. Windows 11 is a secondary donor for specific workflow features where its behavior is useful and can be integrated without changing HIOS's overall desktop grammar.

Approved candidates for independent HIOS implementation:
- **Snap Layouts / Snap Assist:** predefined 2-, 3- and 4-window arrangements, with keyboard, pointer and touch activation; dynamically resize adjacent windows and expose candidate windows to fill remaining slots.
- **Snap Groups:** preserve an identified arrangement of windows so a user can restore a work context after switching tasks.
- **Task View / virtual desktops:** provide a visual overview for windows and workspaces, with keyboard shortcuts to create, move and switch workspaces.
- **Keyboard-first window navigation:** provide deterministic task switching and predictable keyboard focus traversal.

Integration rules:
- These are HIOS features, not a Windows taskbar or a Windows visual skin.
- Snap overlays and workspace previews use the HIOS/Tahoe material and motion system.
- The macOS-style Dock, transparent menu bar, app menu conventions and window chrome remain the primary identity.
- Do not copy proprietary Windows implementation code or binaries. Reuse only independently licensed open-source components after provenance and license review.
- The window manager owns geometry and focus policy; the compositor only renders the resulting state.

Microsoft references:
- Snap windows, Snap Assist, Snap Layouts and Snap Groups: https://support.microsoft.com/en-us/windows/experience/snap-your-windows
- Task View, Alt+Tab and multiple desktops: https://support.microsoft.com/en-gb/windows/experience/how-to-multitask-in-windows
- Windows 11 Snap Layouts overview: https://www.microsoft.com/en-us/windows/learning-center/organize-desktop-snap-layouts

## 5. Pixel-accuracy workflow

For every visual component:
1. Capture a Tahoe 26 reference at a documented display resolution, scale, appearance, wallpaper and state.
2. Record the exact state: pointer position, focused window, open menu/panel, animation phase and system settings.
3. Define a HIOS component spec with logical geometry, corner radii, spacing, typography, colors, alpha, blur radius, shadow and motion curves.
4. Render HIOS at the identical resolution and state.
5. Compare using a deterministic image-diff harness. Report exact dimensions, mean absolute error, 95th percentile per-channel error, edge displacement and a heatmap. Mask only genuinely nondeterministic content and document each mask.
6. Keep a golden image and machine-readable parameters in the repository where redistribution rights permit. Otherwise store the reference's source URL, capture metadata and a user-provided local reference without committing copyrighted screenshots.
7. Add tests for every interactive state, not only the idle screenshot.
8. Do not tune a component by eye alone or call it "indistinguishable" until the defined comparison threshold is met.

Initial thresholds are not fixed in this document: establish them after the first lawful reference capture and renderer calibration. A single global pixel-diff score is insufficient for text and antialiased edges; evaluate geometry, text and materials separately.

## 6. Donor and licensing policy

HIOS can study macOS, Windows, Linux, BSD, Redox, Genode and other systems. Code reuse is conditional, not automatic:
- Never copy Apple proprietary source, private framework code, leaked code, decompiled implementation or restricted SDK material into HIOS.
- Apple documentation, public HIG guidance, public developer videos and lawfully obtained visual observations may inform an independent implementation.
- Reuse open-source components only after recording exact upstream repository, immutable commit/tag, file-level origin, SPDX/license expression, required notices, modifications, dependencies, security review and compatibility with HIOS architecture.
- Do not assume that an API description, screenshot, icon, font, symbol set or sample asset is freely redistributable.
- Windows may contribute ideas or eligible open-source components (for example, from independently licensed compatibility projects); proprietary Windows binaries/source are not a donor.
- Keep HIOS-owned ABI and service boundaries. Do not import a complete desktop stack merely to gain one visual feature.

## 7. Sources

Primary Apple references:
- macOS Tahoe 26 introduction: https://www.apple.com/newsroom/2025/06/macos-tahoe-26-makes-the-mac-more-capable-productive-and-intelligent-than-ever/
- Apple cross-platform Liquid Glass design overview: https://www.apple.com/newsroom/2025/06/apple-introduces-a-delightful-and-elegant-new-software-design/
- macOS Human Interface Guidelines: https://developer.apple.com/design/human-interface-guidelines/designing-for-macos/
- Windows: https://developer.apple.com/design/human-interface-guidelines/windows
- The menu bar: https://developer.apple.com/design/human-interface-guidelines/the-menu-bar
- Toolbars: https://developer.apple.com/design/human-interface-guidelines/toolbars
- Sidebars: https://developer.apple.com/design/human-interface-guidelines/sidebars
- Dock menus: https://developer.apple.com/design/human-interface-guidelines/dock-menus
- AppKit Tahoe design session: https://developer.apple.com/videos/play/wwdc2025/310/

Independent implementation observations (secondary, not normative):
- Ars Technica macOS Tahoe review: https://arstechnica.com/gadgets/2025/09/macos-26-tahoe-the-ars-technica-review/
- MacStories macOS Tahoe review: https://www.macstories.net/stories/macos-26-tahoe-the-macstories-review/
- The Verge Tahoe hands-on: https://www.theverge.com/apple/685052/apple-macos-tahoe-26-beta-hands-on-liquid-glass-themes-spotlight

## 8. Current limitation

The current HIOS graphics implementation is a CPU-side renderer and window-scene foundation. It is not yet a display service, full compositor, window manager, desktop shell or Finder replacement. No source in this document claims otherwise.
