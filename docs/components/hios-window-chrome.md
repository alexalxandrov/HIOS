# HIOS Liquid Glass window chrome

**Status:** bounded CPU renderer for the dark titlebar and window controls.

## Rendered elements

- Dark Liquid Glass panel using the shared glass material, clipped backdrop blur, tint, border and top reflection.
- Three antialiased circular controls with separate close, minimize and maximize colors when the window is key/focused; inactive windows use a muted neutral control color.
- Active and inactive styles share the same titlebar geometry and Liquid Glass material; only foreground/control emphasis changes.
- `hios_gfx_window_chrome_hit_test` classifies the three controls, the remaining titlebar drag region, left/right/bottom resize edges and lower resize corners. Control targets extend two pixels beyond the drawn outer control boundary; resize zones use a dedicated six-pixel inner hit width.
- A one-pixel separator and an optional title rendered through the existing caller-owned glyph font API.
- Title rendering uses Unicode codepoint arrays and a clipped titlebar viewport; callers remain responsible for UTF-8 decoding, shaping, kerning, bidi and font selection.
- Blur workspace is caller-owned and sized before rendering. No heap allocation or device authority is used.

The renderer does not draw resize borders or shadows, and does not execute system-menu/control actions or implement hover/pressed/accessibility states. Resize zones are invisible hit targets only; the shell returns a resize request and leaves allocation of a replacement backing surface to the window manager.

The scene manager can call this renderer through `hios_gfx_scene_render_chrome`: it strictly decodes the stored UTF-8 title, preflights glyph coverage across visible windows, renders each titlebar into its window surface, and marks the corresponding screen regions for damage-aware composition.
