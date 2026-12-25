# macOS Tahoe 26 (macOS 26) Desktop Visual Research and HIOS Implementation Specification

**Status:** Research baseline; implementation gates are not yet satisfied.
**Reference:** macOS Tahoe 26, dark appearance, desktop UI.
**HIOS target:** Native HIOS desktop. No hosted macOS/Windows/Linux desktop or VM composition.

## Research basis

This specification is based on Apple's public descriptions of macOS Tahoe 26 and its Human Interface Guidelines / WWDC25 AppKit presentation. These sources establish the visual direction, but are not pixel-level design assets or a complete behavior specification.

- Apple Newsroom, macOS Tahoe 26 design: https://www.apple.com/newsroom/2025/06/macos-tahoe-26-makes-the-mac-more-capable-productive-and-intelligent-than-ever/
- Apple HIG, Designing for macOS: https://developer.apple.com/design/human-interface-guidelines/designing-for-macos/
- WWDC25, Platforms State of the Union / Liquid Glass: https://developer.apple.com/videos/play/wwdc2025/102/
- WWDC25, Build an AppKit app with the new design: https://developer.apple.com/videos/play/wwdc2025/310/

## Visual principles to reproduce

1. **Liquid Glass as a foreground functional layer.** Glass is translucent and context-sensitive; it should separate navigation and controls from content, not make all surfaces uniformly transparent. Preserve hierarchy and legibility.
2. **Dark-only HIOS appearance.** Reproduce the dark Tahoe visual language for HIOS's current product direction. Do not implement light, tinted, or clear variants unless a later owner decision changes this.
3. **Transparent menu bar.** Desktop wallpaper/content remains visible behind a top-level menu bar; contrast adaptation and a subtle backing gradient are needed for readable labels/icons.
4. **Floating toolbar and sidebar.** Toolbars are visually elevated above app content. Sidebars use a restrained, darker/tinted translucent treatment and clear selection state.
5. **Window shape and chrome.** Rounded window bounds, consistent titlebar height, separator, and macOS-like three traffic-light controls at top-left (close/minimize/full-screen). Their geometry, spacing, state, hit targets, and behavior must be specified and tested—not merely drawn.
6. **Dock.** Bottom-centered translucent capsule, icon tiles with layered depth/specular treatment, magnification/hover behavior where input capabilities permit, app-running indicators, separators, and predictable hide/show behavior.
7. **Control Center and menu extras.** A floating glass panel anchored to the menu bar, with grouped circular toggles, sliders, and status. Do not invent real functionality behind visual controls.
8. **Typography and spacing.** Use a legible system-style sans serif, restrained weight/size hierarchy, native-like control density, and consistent spacing. Actual Apple San Francisco font files are not automatically licensed for redistribution; use a properly licensed system font or documented substitute.
9. **Icons.** Prefer independently authored vector glyphs or assets with verified redistribution rights. Apple marks/logos and proprietary icon sets must not be copied into distributed HIOS assets without authorization.
10. **Motion.** Subtle state transitions, focus changes, and Dock responses; animations must be bounded, interruptible, and disabled/reduced when accessibility or performance requires it.

## HIOS implementation mapping

Existing repository work includes CPU-side software graphics/material primitives, damage-aware composition, a fixed-capacity window scene, and a dark Liquid Glass titlebar renderer. Those are foundations only; they are not yet a complete desktop shell, compositor/window manager, display service, or input stack.

**Stage A progress:** the glass-panel and window-titlebar values are centralized in the HIOS-owned token registry `services/graphics/include/hios_gfx_theme.h`. The first increment preserves the existing renderer's numeric values; a later addition introduces muted inactive-window foreground/control tokens without changing the original active rendering.

**Stage B progress:** the window scene selects separate active/key and inactive titlebar styles from its focused-window token. Focus changes invalidate old and new window bounds; the renderer preflights both visual paths before modifying surfaces. A pure geometry hit-test distinguishes Close, Minimize, Zoom, titlebar-drag and outside regions, with bounded hit areas. This is still not an input router, action dispatcher or complete window manager.

**Stage B progress — Dock:** a separate CPU/off-screen Dock component provides a fixed-capacity model, resolution-aware bottom-centered capsule layout, original tile glyphs, running indicators and item hit testing. It has explicit bounds, premultiplied-color validation and caller-owned blur workspace; launch, magnification, hover animation and auto-hide remain dependent on future input/application services.

**Stage B progress — menu bar:** a top-anchored translucent HIOS menu bar lays out an active-app label, application menu labels and right-aligned status glyphs/optional values. It tracks one open-menu highlight and provides hit testing for the HIOS mark, menu labels and status items. Menu popovers and action dispatch remain separate follow-up components.

**Stage B progress — Control Center:** a right-anchored dark glass overlay lays out a fixed set of toggle tiles and value sliders below the menu bar, renders bounded switch/track/thumb geometry, and reports hit-tested toggle IDs or slider percentages. Its state is explicitly local presentation state; it does not claim to change Wi-Fi, Bluetooth, display brightness, audio or other device services.

**Stage B progress — application menus:** a floating glass dropdown supports fixed-capacity command rows, separators, checked/disabled states, shortcut labels, selected-row highlight and screen-edge-aware placement. A menu controller binds each menu-bar ID to its dropdown, switches/closes the open menu, derives the anchor from measured bar geometry and returns validated command IDs without dispatching them.



**Stage B progress — wallpaper/scene integration:** Desktop Shell can now attach the wallpaper surface and the generation-tagged window scene. It redraws wallpaper, renders focused/inactive titlebars, restores dirty pixels from the wallpaper surface, composites the windows, then overlays menu bar, popover, Control Center and Dock. This first integration deliberately uses bounded full-frame damage for correctness; incremental damage scheduling is the next optimization.

**Stage B progress — wallpaper:** HIOS now has an original CPU-generated dark background with a three-stop gradient, diffuse color fields and layered curved light bands. It is resolution-adaptive, opaque, bounded and contains no downloaded/copied assets. The next frame integration will redraw this background before composing windows and shell surfaces.

**Stage B progress — integrated desktop frame:** Desktop Shell now validates the menu bar, popover, Control Center and Dock layouts before writing pixels, computes the maximum common blur workspace, then renders in z-order over a caller-precomposed wallpaper/window scene. Its pointer-down router prioritizes open popovers, Control Center, menu bar and Dock; transient overlays dismiss on outside clicks and Control Center/menu states are mutually exclusive. The shell returns typed events, never executes app/system commands. Wallpaper generation, application-window composition, hardware input, keyboard/focus navigation and app lifecycle remain separate milestones.

The following staged work is the required path:

### Stage A — pixel/geometry foundation
- Centralize design tokens: palette, opacity/tint levels, radii, border/highlight, blur bounds, shadows, titlebar/menu-bar/Dock metrics, typography scales, and spacing.
- Add deterministic render tests with reference surfaces and geometry assertions at supported GOP sizes (1280×800, 1600×900, 1920×1080, 2560×1440).
- Test clipping, edge cases, alpha blending, and contrast over light/dark/high-detail backgrounds.
- Make all surface effects bounded in CPU, memory, and input rectangle; retain a no-blur fallback.

### Stage B — desktop primitives
- Menu bar and app menus (draw + hit testing + open/close state).
- Dock layout, icon representation, hover/focus, app indicator, and basic interaction contract.
- Window chrome: traffic-light controls, title, toolbar/sidebar regions, active/inactive states, resize/move affordances.
- Control Center / menu-extra panel and basic status items.
- Shared input event contract and keyboard focus model.

**Stage B progress — resize affordances:** window chrome now classifies left/right/bottom resize strips and distinct lower corners. Desktop Shell emits a resize request with the exact hit direction; it deliberately does not resize a caller-owned surface or allocate new backing memory. The window manager must negotiate a new size and attach a replacement surface.

**Stage B progress — window pointer behavior:** the integrated shell hit-tests the window scene after menu bar, transient panels and Dock; it focuses selected windows, classifies titlebar Close/Minimize/Zoom as explicit requests, and routes titlebar drag through checked `scene_move_window` updates bounded by the graphics coordinate types. The shell never closes/minimizes/zooms an application on its own; those semantics remain the window/application manager's responsibility.

Tab traversal also dismisses Control Center before moving focus; keyboard scancode translation and layout selection remain the future input service's responsibility.

**Stage B progress — application launcher:** a centered dark glass launcher now filters a fixed local application catalogue by substring across app name/detail, displays up to eight rows, tracks selected/visible results, and returns validated IDs for launch requests. It supports bounded Unicode codepoint input and ASCII case folding; disabled apps are visible but never accepted. Process launch, executable resolution and capability authorization remain with the application manager.

**Stage B progress — keyboard navigation:** Desktop Shell accepts normalized logical key values from the future input service. Escape dismisses the top transient panel; Up/Down traverse enabled menu items while skipping separators and disabled entries; Enter returns the selected command ID; Tab/Shift+Tab cycles visible focusable windows through the scene focus API. Physical scancode decoding, keyboard layouts, text input and accessibility focus remain in the input/UI layers.

### Stage C — functional desktop shell
- Connect scene state to window controls, focus, stacking, movement, resizing, minimization, fullscreen, and close semantics.
- Integrate display/scanout service and input service only after their architecture and capability boundaries are designed.
- Implement launcher and a minimal file manager using the existing read-only VFS interfaces; do not expose unsupported writes as if functional.
- Establish desktop settings persistence only after the storage and security design permits it.

### Stage D — fidelity and qualification
- Capture HIOS render output and compare against legally obtained macOS Tahoe reference screenshots at matched resolution, scale, and state.
- Track per-region pixel error and perceptual similarity; review dynamic/translucent areas separately.
- Add golden-image regression tests, hit-target tests, state-transition tests, performance ceilings, and accessibility/contrast checks.
- Document every third-party component, exact revision, license, modifications, dependencies, and security boundary under docs/components/.
- Validate on QEMU/OVMF first; physical hardware qualification is a separate, explicitly controlled step.

## Acceptance criteria

A visual feature is not accepted because it “looks close” in a static mockup. For each element, acceptance requires:
- exact documented geometry and visual tokens;
- rendered output at multiple target resolutions;
- correct interaction/state behavior;
- bounded resource usage and test coverage;
- legibility over multiple backgrounds;
- no claims of physical hardware validation absent evidence.

“Indistinguishable” is a target aspiration, not a claim that can be made without matched screenshots, pixel/perceptual measurements, and interaction testing.

## Code provenance and licensing

HIOS's universal-donor policy permits evaluating and adapting code from any OS **only where exact source revision, file-level license, copyright notices, distribution rights, dependencies, security history, and architecture assumptions are reviewed**. Apple's public design descriptions and API documentation may inform independent implementation. Proprietary macOS source code, private frameworks, Apple font files, icons, or other restricted assets are not authorized for redistribution merely because the user requests similarity. Never claim that code is reusable without checking its actual license.

## Stop conditions

Stop before any operation that writes to physical media, modifies EFI variables/boot entries, changes Secure Boot, flashes firmware, or installs the OS without explicit approval for the exact operation. Also stop implementation where a required architecture decision, source/license review, missing toolchain, or required OS image prevents safe progress; report the blocker rather than fabricate completion.
