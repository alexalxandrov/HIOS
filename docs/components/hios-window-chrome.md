# HIOS Liquid Glass window chrome

**Status:** bounded CPU renderer for the dark titlebar and window controls.

## Rendered elements

- Dark Liquid Glass panel using the shared glass material, clipped backdrop blur, tint, border and top reflection.
- Three antialiased circular controls with separate close, minimize and maximize colors.
- A one-pixel separator and an optional title rendered through the existing caller-owned glyph font API.
- Title rendering uses Unicode codepoint arrays and a clipped titlebar viewport; callers remain responsible for UTF-8 decoding, shaping, kerning, bidi and font selection.
- Blur workspace is caller-owned and sized before rendering. No heap allocation or device authority is used.

The renderer does not implement window resize borders, shadows, system menus, control actions, hover/pressed states, or accessibility semantics. It is a visual primitive; the scene manager and future input router own interaction state.
