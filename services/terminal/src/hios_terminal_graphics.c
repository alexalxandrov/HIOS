/* HIOS terminal graphics adapter; it only paints caller-owned surfaces. */
#include "hios_terminal_graphics.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
static bool memory_overlaps(const void *a, size_t an, const void *b, size_t bn)
{
    if (an == 0u || bn == 0u) return false;
    const uintptr_t as = (uintptr_t)a, bs = (uintptr_t)b;
    if (as > UINTPTR_MAX - an || bs > UINTPTR_MAX - bn) return true;
    return as < bs + bn && bs < as + an;
}
static bool scalar_valid(uint32_t cp)
{
    return cp <= UINT32_C(0x10ffff) &&
        !(cp >= UINT32_C(0xd800) && cp <= UINT32_C(0xdfff));
}
static bool premultiplied(uint32_t c)
{
    const uint32_t a = c >> 24;
    return ((c >> 16) & 0xffu) <= a &&
           ((c >> 8) & 0xffu) <= a && (c & 0xffu) <= a;
}
static hios_gfx_status_t validate_font(const hios_gfx_a8_font_t *font)
{
    if (font == NULL || font->glyphs == NULL || font->glyph_count == 0u ||
        font->glyph_count > HIOS_GFX_MAX_GLYPHS || font->line_height == 0u ||
        font->line_height > HIOS_GFX_MAX_GLYPH_DIMENSION)
        return HIOS_GFX_INVALID_FONT;
    uint32_t previous = 0u; bool fallback = false;
    for (uint32_t i = 0u; i < font->glyph_count; ++i) {
        const hios_gfx_a8_glyph_t *g = &font->glyphs[i];
        if (!scalar_valid(g->codepoint) || (i != 0u && g->codepoint <= previous) ||
            g->width > HIOS_GFX_MAX_GLYPH_DIMENSION ||
            g->height > HIOS_GFX_MAX_GLYPH_DIMENSION ||
            g->advance > HIOS_GFX_MAX_DIMENSION) return HIOS_GFX_INVALID_FONT;
        if (g->width == 0u || g->height == 0u) {
            if (g->width != 0u || g->height != 0u || g->stride_bytes != 0u ||
                g->coverage != NULL || g->coverage_bytes != 0u)
                return HIOS_GFX_INVALID_FONT;
        } else {
            if (g->coverage == NULL || g->stride_bytes < g->width ||
                g->stride_bytes > HIOS_GFX_MAX_GLYPH_DIMENSION)
                return HIOS_GFX_INVALID_FONT;
            const size_t need = (size_t)g->stride_bytes * g->height;
            if (need > HIOS_GFX_MAX_GLYPH_DIMENSION * HIOS_GFX_MAX_GLYPH_DIMENSION ||
                need > g->coverage_bytes) return HIOS_GFX_INVALID_FONT;
        }
        if (g->codepoint == (uint32_t)'?') fallback = true;
        previous = g->codepoint;
    }
    return fallback ? HIOS_GFX_OK : HIOS_GFX_INVALID_FONT;
}
static const hios_gfx_a8_glyph_t *find_glyph(
    const hios_gfx_a8_font_t *font, uint32_t cp)
{
    uint32_t lo = 0u, hi = font->glyph_count;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        if (font->glyphs[mid].codepoint < cp) lo = mid + 1u; else hi = mid;
    }
    return lo < font->glyph_count && font->glyphs[lo].codepoint == cp ?
        &font->glyphs[lo] : NULL;
}
hios_gfx_status_t hios_terminal_render(
    const hios_terminal_t *t, hios_gfx_surface_t *s,
    const hios_gfx_a8_font_t *font, uint32_t cw, uint32_t ch)
{
    if (t == NULL || s == NULL || t->cells == NULL) return HIOS_GFX_BAD_ARGUMENT;
    if (t->columns == 0u || t->rows == 0u ||
        t->columns > HIOS_TERMINAL_MAX_COLUMNS || t->rows > HIOS_TERMINAL_MAX_ROWS ||
        t->cell_capacity < (size_t)t->columns * t->rows) return HIOS_GFX_BAD_ARGUMENT;
    if (cw == 0u || ch == 0u || cw > HIOS_GFX_MAX_DIMENSION ||
        ch > HIOS_GFX_MAX_DIMENSION) return HIOS_GFX_BAD_GEOMETRY;
    const uint64_t rw = (uint64_t)t->columns * cw, rh = (uint64_t)t->rows * ch;
    if (rw > s->width || rh > s->height) return HIOS_GFX_BAD_GEOMETRY;
    if (s->pixels == NULL) return HIOS_GFX_BAD_ARGUMENT;
    if (s->format != HIOS_GFX_ARGB8888_PREMULTIPLIED)
        return HIOS_GFX_UNSUPPORTED_FORMAT;
    if (s->width == 0u || s->height == 0u || s->width > HIOS_GFX_MAX_DIMENSION ||
        s->height > HIOS_GFX_MAX_DIMENSION || s->stride_pixels < s->width)
        return HIOS_GFX_BAD_GEOMETRY;
    const uint64_t pixel_count = (uint64_t)s->stride_pixels * s->height;
    if (pixel_count > HIOS_GFX_MAX_SURFACE_PIXELS ||
        pixel_count > SIZE_MAX / sizeof(uint32_t)) return HIOS_GFX_BAD_GEOMETRY;
    if (s->buffer_bytes < (size_t)pixel_count * sizeof(uint32_t))
        return HIOS_GFX_BUFFER_TOO_SMALL;
    hios_gfx_status_t result = validate_font(font);
    if (result != HIOS_GFX_OK) return result;
    const hios_gfx_a8_glyph_t *fallback = find_glyph(font, (uint32_t)'?');
    const size_t surface_bytes = (size_t)pixel_count * sizeof(uint32_t);
    if (memory_overlaps(s->pixels, surface_bytes, t->cells,
            (size_t)t->columns * t->rows * sizeof(*t->cells)) ||
        memory_overlaps(s->pixels, surface_bytes, font->glyphs,
            (size_t)font->glyph_count * sizeof(*font->glyphs)))
        return HIOS_GFX_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < font->glyph_count; ++i) {
        const hios_gfx_a8_glyph_t *g = &font->glyphs[i];
        if (g->width != 0u && memory_overlaps(s->pixels, surface_bytes,
                g->coverage, (size_t)g->stride_bytes * g->height))
            return HIOS_GFX_BAD_ARGUMENT;
    }
    /* Validate all visible cells before changing any surface pixels. */
    for (uint32_t y = 0u; y < t->rows; ++y) {
        for (uint32_t x = 0u; x < t->columns; ++x) {
            const hios_terminal_cell_t *c = &t->cells[(size_t)y * t->columns + x];
            if (!scalar_valid(c->codepoint) || c->codepoint < 0x20u ||
                (c->codepoint >= 0x7fu && c->codepoint <= 0x9fu) ||
                !premultiplied(c->foreground) || !premultiplied(c->background))
                return HIOS_GFX_BAD_ARGUMENT;
            if (c->codepoint != (uint32_t)' ' &&
                find_glyph(font, c->codepoint) == NULL && fallback == NULL)
                return HIOS_GFX_NOT_FOUND;
        }
    }
    for (uint32_t y = 0u; y < t->rows; ++y) {
        for (uint32_t x = 0u; x < t->columns; ++x) {
            const hios_terminal_cell_t *c = &t->cells[(size_t)y * t->columns + x];
            uint32_t fg = c->foreground, bg = c->background;
            if ((c->attributes & HIOS_TERMINAL_ATTR_INVERSE) != 0u) {
                const uint32_t tmp = fg; fg = bg; bg = tmp;
            }
            const int32_t px = (int32_t)(x * cw), py = (int32_t)(y * ch);
            result = hios_gfx_fill_rect(s, px, py, (int32_t)cw, (int32_t)ch, bg);
            if (result != HIOS_GFX_OK) return result;
            if (c->codepoint == (uint32_t)' ') continue;
            const hios_gfx_a8_glyph_t *g = find_glyph(font, c->codepoint);
            if (g == NULL) g = fallback;
            const uint32_t offset = g->advance < cw ? (cw - g->advance) / 2u : 0u;
            const int32_t baseline = py + (int32_t)((ch - font->line_height) / 2u) +
                                     (int32_t)font->line_height - 1;
            const int32_t gx = px + (int32_t)offset;
            result = hios_gfx_draw_a8_glyph(s, g, gx, baseline, fg);
            if (result != HIOS_GFX_OK) return result;
            if ((c->attributes & HIOS_TERMINAL_ATTR_BOLD) != 0u &&
                g->width != 0u && g->width + offset + 1u <= cw) {
                result = hios_gfx_draw_a8_glyph(s, g, gx + 1, baseline, fg);
                if (result != HIOS_GFX_OK) return result;
            }
        }
    }
    return HIOS_GFX_OK;
}
