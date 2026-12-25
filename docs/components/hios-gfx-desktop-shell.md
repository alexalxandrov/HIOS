# HIOS desktop shell frame and pointer router

**Status:** First integration layer for the dark desktop chrome.
**License:** HIOS-owned MIT implementation.

## Frame composition

The shell can either take a caller-owned precomposed surface or attach a separate wallpaper surface and HIOS window scene whose compositor targets the shell surface. In attached-scene mode, each frame redraws the original dark wallpaper, applies active/inactive window chrome, composes visible windows over their wallpaper pixels, and then renders the shell surfaces. The attached-scene path performs a bounded full-frame redraw in this first increment; damage-only optimization can follow after frame scheduling is integrated. It renders in a fixed top-to-bottom z-order:

1. Transparent menu bar.
2. Active application-menu popover, anchored to the measured menu-bar item.
3. Control Center, when open.
4. Bottom-centered Dock.

Before the first pixel write, it validates the models and layouts of all visible components, computes the largest required blur workspace and rejects undersized or aliased workspace memory. All layers reuse one caller-owned aligned buffer.

## Pointer routing

Pointer-down is routed through the topmost visible component: open menu popover, open Control Center, menu bar, then Dock. Clicking outside a transient panel dismisses it before routing to the underlying element. A Control Center status item and application-menu item are mutually exclusive. The router returns typed events/IDs and slider percentages; the caller still owns command authorization, application launching and system-service calls. With an attached scene it focuses hit windows, returns Close/Minimize/Zoom as requests, classifies side/bottom resize edges and lower corners as resize requests, and supports a single-pointer titlebar drag through pointer-down/move/up. Dragging moves the scene window; resize requires a replacement backing surface, and lifecycle/zoom/maximize policy remain with the caller.

## Keyboard contract

The shell accepts logical keys rather than hardware scancodes. The input service is responsible for scancode decoding and keyboard-layout mapping. Escape dismisses the active menu or Control Center; Up/Down cycles through enabled menu items while skipping separators/disabled entries; Enter returns the selected command ID; Tab/Shift+Tab cycles visible focusable windows. The shell reports events and does not execute the returned command. Tab first dismisses Control Center, then traverses the scene focus chain; the caller can redraw the resulting focus state. Shift is accepted only as the Tab modifier in this increment.

## Boundary

This is not yet a complete desktop environment. Wallpaper/window composition is supplied by the caller; input devices and multi-pointer capture, keyboard focus/navigation, animations, workspace management, accessibility actions and application lifecycle dispatch remain separate work. No device or framebuffer authority is added. Wallpaper, scene, window surfaces and their backing buffers remain caller-owned and must outlive the shell.

## Launcher integration

The shell can optionally attach the fixed-capacity HIOS application catalog and render its launcher as the topmost overlay above the Dock. The launcher remains optional; without an attached catalog, the launcher key returns `NOT_FOUND`.

The logical launcher key toggles the panel and first dismisses the menu popover or Control Center. Unicode text input is supplied by the caller as validated codepoints; the shell appends the query, while Backspace removes one codepoint. Up/Down moves through enabled results, skipping disabled applications. Enter and a pointer click on an enabled result return an `APP_LAUNCH_REQUESTED` event containing the application ID and close the panel. Escape dismisses it. A click within the panel but outside a result is consumed; a click outside dismisses the panel and continues routing to the underlying desktop.

The shell never starts a process or grants application authority. The caller must validate the returned application ID against its own trusted application registry and launch policy. The launcher catalog, style and backing memory are borrowed and must outlive the shell. The input service still owns physical scancode decoding and keyboard-layout translation; this API receives logical keys and normalized Unicode codepoints only.
