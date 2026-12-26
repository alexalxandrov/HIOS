# HIOS original dark desktop wallpaper

**Status:** CPU-generated HIOS background renderer.
**License:** HIOS-owned MIT implementation; no downloaded or copied image assets.

## Visual structure

- Three-stop deep navy/charcoal vertical gradient.
- Three low-contrast diffuse color fields.
- Two broad curved bands with a restrained fine highlight.
- Opaque output preserves legibility and avoids background alpha ambiguity under Liquid Glass panels.

The renderer is resolution-adaptive, bounded to the graphics core's maximum surface dimensions, and does not allocate memory or require a GPU. It writes a validated caller-owned ARGB8888 surface.

## Provenance

This is an original HIOS procedural wallpaper inspired only by the broad visual qualities of a dark, layered, atmospheric desktop background. It does not reproduce the macOS Tahoe wallpaper artwork, colors pixel-for-pixel or use Apple assets.
