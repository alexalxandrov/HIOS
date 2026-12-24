# HIOS font rasterizer and text layout

**Status:** bounded monochrome glyph renderer and codepoint-array layout prototype.

The graphics core now accepts caller-owned font tables sorted by Unicode scalar value. Each glyph is a caller-owned 1-bpp bitmap (MSB-first) with explicit width, height, row stride, byte capacity, advance and baseline bearings. The font descriptor provides glyph count and line height.

The rasterizer validates font ordering, Unicode scalar validity, glyph dimensions and backing-buffer sizes before drawing. It clips glyph pixels at the off-screen surface boundary and uses the same premultiplied ARGB color contract as the compositor. Text layout accepts codepoints (not UTF-8 byte strings), supports LF line breaks, advances glyphs without heap allocation, and returns the final pen coordinates. Missing glyphs and malformed font data are rejected.

No font files or glyph artwork are bundled in this increment. This keeps font licensing and visual identity separate from the rendering mechanism. A later font pack must be independently selected and audited. Antialiased grayscale glyphs, shaping, kerning, bidi, script-specific layout, UTF-8 decoding and fallback chains are not implemented. The initial renderer is for deterministic UI labels and diagnostics, not a complete international text stack.

Tests exercise glyph clipping, baseline placement, advance, newline layout, missing codepoints, malformed font ordering, color validation and bounded text length under ASan/UBSan.
