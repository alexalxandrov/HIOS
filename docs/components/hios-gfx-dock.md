# HIOS dark desktop Dock

**Status:** CPU-rendered Dock capsule, fixed-capacity item model, adaptive layout, item hit testing and single-item hover enlargement.
**License:** HIOS-owned MIT implementation; icon glyph patterns are original, abstract symbols.

## Visual model

- Bottom-centered dark Liquid Glass capsule with bounded backdrop blur and a top reflection.
- Rounded app tiles with per-item dark-theme tint and simple original vector/bitmap glyph patterns.
- The currently hovered item grows by 8 logical pixels (4 px per edge); adjacent items retain their normal bounds in this implementation increment.
- Running applications receive a small status indicator below their tile.
- Separators are model items rather than hard-coded screen coordinates.
- Width adapts to the available display width, shrinking icons down to a documented minimum; if it cannot fit, layout returns a geometry error instead of clipping silently.

## Interaction boundary

`hios_gfx_dock_hit_test` maps a screen point to an item index. It prioritizes normal item bounds, then preserves the active item's visible 4 px magnified edge so hover does not drop while the pointer remains over the enlarged tile. It does not launch, activate, quit or minimize applications. Neighbor-wave magnification, hover animation/interpolation, tooltips, auto-hide and drag/reorder remain future input-router/shell work.

## Rendering and memory

The Dock draws into the caller-owned off-screen ARGB8888 surface. The caller supplies aligned blur workspace sized for the computed capsule. The renderer preflights geometry, buffer size and workspace aliases before the first write; short/overlapping workspaces are rejected without modifying the target surface. App items are copied into a fixed-capacity model (maximum 16), and validation rejects duplicate IDs, invalid colors, malformed separators and unknown flags. There is no heap allocation or device authority.

## Provenance

No Apple Dock source, icon asset, font, logo or screenshot is copied. The overall layout/material direction is informed by public macOS design references; all item glyphs, code and palette values are HIOS-authored. This first increment does not claim pixel-level Tahoe equivalence. The 8 px hover growth is an existing provisional HIOS value, not a measured Tahoe 26 value; the reference Dock scale, neighbor magnification curve, timing and exact geometry remain **NOT MEASURED** until captured from a real macOS Tahoe 26 system at a matched resolution and scale.
