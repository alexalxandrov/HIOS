# HIOS dark desktop theme tokens

**Status:** Implemented token registry for the existing software glass panel and window titlebar.
**License:** MIT (HIOS-owned implementation; no third-party source imported).

## Scope

This component centralizes the visual constants already used by the HIOS graphics core. It is an implementation-maintenance step, not a claim that the current graphics primitives reproduce every Tahoe 26 surface.

The registry is intentionally dark-only. It does not define a light palette, runtime theme switching, system font assets, icons or wallpaper. It now includes the implemented window, Dock and top menu-bar metrics/colors; unused Control Center and popover tokens remain out of scope.

## Tokens

The public header is `services/graphics/include/hios_gfx_theme.h`.

- Glass panel: premultiplied ARGB tint, border and top reflection; corner radius, reflection height and bounded blur radius.
- Window titlebar: minimum and default heights, title baseline and paddings.
- Window controls: diameters, first center, spacing, and close/minimize/maximize colors.
- Text and separator: title foreground and titlebar separator colors.
- Inactive-window controls and title use separate muted dark-theme tokens; active/inactive geometry and material remain shared.
- Control hit targets extend two pixels beyond the drawn outer circle; this is an interaction token, not a drawn visual element.
- Window resize hit targets use a six-pixel inner strip on left/right/bottom edges, including distinct bottom-corner tokens; they are interaction-only geometry.
- Dock capsule geometry, dark material, tile, separator and running-indicator colors/metrics are centralized in the same header.
- The top menu bar's translucent strip, active/selected menu treatment, spacing, typography colors and status-indicator colors are centralized alongside the Dock tokens.
- Control Center panel geometry, toggle/sliders, active/inactive fills, track/thumb and text colors are centralized in the same dark-only registry.
- Floating application-menu dropdown geometry, row selection, checkmarks, separators, disabled text and keyboard-shortcut colors are registered there as well. All translucent values use premultiplied ARGB8888.
- The menu controller reuses the bar/popover geometry and therefore introduces no independent visual token set.
- Desktop Shell composes the existing surfaces in z-order and also introduces no new appearance values.

The values were moved without changing their numeric values, so the intended output of the existing glass panel and titlebar renderer remains unchanged.

## Rendering and memory contract

- Packed colors use premultiplied ARGB8888 and must satisfy channel <= alpha.
- The renderer remains CPU-only and uses caller-owned surfaces and blur workspace.
- The maximum blur radius remains bounded by the graphics API.
- This registry grants no framebuffer, GPU, DMA, MMIO, IRQ or other device authority.
- Consumers must continue to validate geometry, surface bounds and workspace size before drawing.

## Provenance and licensing

All tokens and source changes in this increment are authored within HIOS and retain the repository's MIT licensing. No Apple code, fonts, icons, screenshots or other proprietary assets are imported. The numerical values are HIOS design choices carried forward from the pre-existing renderer; they are not asserted as Apple's internal measurements.

## Validation

The existing window-chrome host regression test now verifies that the exported glass and titlebar style structs are backed by the centralized token definitions. The Graphics Host Core workflow is expected to compile the updated source and run the CMake/CTest and sanitizer suites on the exact pull-request head.

- The original dark desktop wallpaper uses dedicated gradient, diffuse-glow and layered-wave color tokens.
- The centered app launcher uses its own dark search surface, row highlight, disabled/running/favorite indicators and icon tile tokens.
