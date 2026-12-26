# HIOS font rasterizer and text layout

**Status:** bounded monochrome glyph renderer, A8 grayscale glyph primitive, and codepoint-array layout prototype.

The graphics core now accepts caller-owned font tables sorted by Unicode scalar value. Each glyph is a caller-owned 1-bpp bitmap (MSB-first) with explicit width, height, row stride, byte capacity, advance and baseline bearings. The font descriptor provides glyph count and line height.

The rasterizer validates font ordering, Unicode scalar validity, glyph dimensions and backing-buffer sizes before drawing. It clips glyph pixels at the off-screen surface boundary and uses the same premultiplied ARGB color contract as the compositor. Text layout accepts codepoints (not UTF-8 byte strings), supports LF line breaks, advances glyphs without heap allocation, and returns the final pen coordinates. Missing glyphs and malformed font data are rejected.

No font files or glyph artwork are bundled in this increment. This keeps font licensing and visual identity separate from the rendering mechanism. A later font pack must be independently selected and audited. The new A8 glyph primitive accepts caller-owned one-byte-per-pixel coverage and composites it using the premultiplied ARGB source color. It validates glyph geometry, coverage capacity, Unicode scalar values and surface aliasing before writing. A8 font-table integration and grayscale text-run layout are still open. Shaping, kerning, bidi, script-specific layout, UTF-8 decoding and fallback chains are not implemented. The initial renderer is for deterministic UI labels and diagnostics, not a complete international text stack.

Tests exercise 1-bpp glyph clipping, baseline placement, advance, newline layout, missing codepoints, malformed font ordering, color validation and bounded text length. The A8 primitive has separate coverage tests for partial/full/zero coverage, bearings, clipping, malformed capacity, invalid scalar values, alias rejection and no-write-on-error under ASan/UBSan.
