# HIOS local application launcher

**Status:** Initial CPU/off-screen search launcher with local catalog filtering, keyboard selection, result hit testing and command-ID return.
**License:** HIOS-owned MIT implementation; icon glyphs and visual tokens are original HIOS work.

## Visual model

- Centered dark glass panel with a prominent search field and selected-result surface.
- App tiles use distinct dark tints and small original glyphs; label and secondary detail sit alongside each tile.
- Running and favorite states have restrained indicators.
- Result list is bounded to eight visible rows; selection scrolling adjusts the visible result window without heap allocation.

## Search and interaction

The catalog is fixed at 32 apps. Search matches a substring in app label or detail. Disabled applications remain visible but are skipped by keyboard selection and cannot be accepted or hit-tested. ASCII A-Z is folded to a-z; other Unicode codepoints are compared exactly. Results preserve catalog order. Up/down moves the selected result with wrap-around and updates the visible row window. The component returns an app ID only; it does not launch a process, resolve executable paths or decide capability/permission policy.

## Rendering and resource contract

The caller owns catalog records, font/glyph data, off-screen surface and aligned blur workspace. Invalid app IDs, flags, glyph kinds, labels, colors, geometry and memory aliases are rejected. Disabled results are visible but cannot be accepted or hit-tested as launch candidates. No framebuffer, GPU, DMA, MMIO, IRQ or device authority is added.
