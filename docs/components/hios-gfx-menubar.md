# HIOS transparent desktop menu bar

**Status:** CPU/off-screen top menu bar with fixed-capacity menu/status models, layout, open-state highlight and hit testing.
**License:** HIOS-owned MIT implementation; symbols are original simple pixel glyphs.

## Visual model

- A full-width, top-anchored, dark translucent glass strip with a subtle lower separator.
- A small HIOS-authored geometric brand mark, the active application label, application menu labels, and right-aligned status glyphs/optional labels.
- The currently open menu receives a restrained rounded highlight.
- Status symbols are original HIOS glyph patterns; they do not imply live network/audio/battery state unless a future service supplies that state.

## Interaction boundary

The model can mark one application menu as open and hit-test brand/menu/status regions. This increment does not draw menu popovers or Control Center panels, execute menu commands, poll real status services, or route pointer/keyboard events. Those require the separate menu surface and input/service contracts.

## Rendering and resource contract

All model capacities are fixed (8 application menus and 8 status items), text uses caller-provided glyph codepoints/font, the surface is caller-owned/off-screen, and backdrop blur workspace is caller-owned and preflighted before rendering. The renderer preflights font glyph coverage, dimensions, workspace size and all relevant surface/model/font/workspace aliasing before its first write. The model remains unchanged when initialization or layout validation fails. No framebuffer, GPU, DMA, MMIO, IRQ or device authority is added.
