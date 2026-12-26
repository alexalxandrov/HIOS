/* HIOS bounded software graphics core. SPDX-License-Identifier: MIT. */
#include "hios_graphics.h"
#include <string.h>

static int color_is_premultiplied(uint32_t color)
{
    const uint32_t alpha = (color >> 24) & 0xffu;
    const uint32_t red = (color >> 16) & 0xffu;
    const uint32_t green = (color >> 8) & 0xffu;
    const uint32_t blue = color & 0xffu;
    return red <= alpha && green <= alpha && blue <= alpha;
}

static hios_gfx_status_t surface_validate(const hios_gfx_surface_t *surface)
{
    if (surface == 0 || surface->pixels == 0) return HIOS_GFX_BAD_ARGUMENT;
    if (surface->format != HIOS_GFX_ARGB8888_PREMULTIPLIED)
        return HIOS_GFX_UNSUPPORTED_FORMAT;
    if (surface->width == 0u || surface->height == 0u ||
        surface->width > HIOS_GFX_MAX_DIMENSION ||
        surface->height > HIOS_GFX_MAX_DIMENSION ||
        surface->stride_pixels < surface->width)
        return HIOS_GFX_BAD_GEOMETRY;
    const uint64_t required_pixels = (uint64_t)surface->stride_pixels * surface->height;
    if (required_pixels > HIOS_GFX_MAX_SURFACE_PIXELS ||
        required_pixels > SIZE_MAX / sizeof(uint32_t))
        return HIOS_GFX_BAD_GEOMETRY;
    if (surface->buffer_bytes < (size_t)required_pixels * sizeof(uint32_t))
        return HIOS_GFX_BUFFER_TOO_SMALL;
    return HIOS_GFX_OK;
}

static int surface_overlaps(const hios_gfx_surface_t *left,
                            const hios_gfx_surface_t *right)
{
    const uintptr_t ls = (uintptr_t)left->pixels, rs = (uintptr_t)right->pixels;
    const uint64_t lb = (uint64_t)left->stride_pixels * left->height * sizeof(uint32_t);
    const uint64_t rb = (uint64_t)right->stride_pixels * right->height * sizeof(uint32_t);
    if (lb > UINTPTR_MAX - ls || rb > UINTPTR_MAX - rs) return 1;
    return ls < rs + (uintptr_t)rb && rs < ls + (uintptr_t)lb;
}

static void blend_pixel(uint32_t *destination, uint32_t source)
{
    const uint32_t sa = source >> 24;
    if (sa == 255u) { *destination = source; return; }
    if (sa == 0u) return;
    const uint32_t inverse = 255u - sa, dst = *destination, da = dst >> 24;
    const uint32_t oa = sa + (da * inverse + 127u) / 255u;
    const uint32_t sr = (source >> 16) & 0xffu, sg = (source >> 8) & 0xffu;
    const uint32_t sb = source & 0xffu, dr = (dst >> 16) & 0xffu;
    const uint32_t dg = (dst >> 8) & 0xffu, db = dst & 0xffu;
    const uint32_t r = sr + (dr * inverse + 127u) / 255u;
    const uint32_t g = sg + (dg * inverse + 127u) / 255u;
    const uint32_t b = sb + (db * inverse + 127u) / 255u;
    *destination = (oa << 24) | (r << 16) | (g << 8) | b;
}

hios_gfx_status_t hios_gfx_surface_init(hios_gfx_surface_t *surface,
                                        uint32_t width, uint32_t height,
                                        uint32_t stride_pixels, uint32_t format,
                                        void *buffer, size_t buffer_bytes)
{
    if (surface == 0 || buffer == 0) return HIOS_GFX_BAD_ARGUMENT;
    if (format != HIOS_GFX_ARGB8888_PREMULTIPLIED)
        return HIOS_GFX_UNSUPPORTED_FORMAT;
    hios_gfx_surface_t candidate = { width, height, stride_pixels, format,
                                     (uint32_t *)buffer, buffer_bytes };
    hios_gfx_status_t status = surface_validate(&candidate);
    if (status != HIOS_GFX_OK) return status;
    *surface = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_fill_rect(hios_gfx_surface_t *surface,
                                     int32_t x, int32_t y,
                                     int32_t width, int32_t height, uint32_t color)
{
    hios_gfx_status_t status = surface_validate(surface);
    if (status != HIOS_GFX_OK) return status;
    if (width < 0 || height < 0) return HIOS_GFX_BAD_GEOMETRY;
    if (!color_is_premultiplied(color)) return HIOS_GFX_BAD_COLOR;
    if (width == 0 || height == 0) return HIOS_GFX_OK;
    const int64_t left = x < 0 ? 0 : x, top = y < 0 ? 0 : y;
    int64_t right = (int64_t)x + width, bottom = (int64_t)y + height;
    if (right > surface->width) right = surface->width;
    if (bottom > surface->height) bottom = surface->height;
    if (left >= right || top >= bottom) return HIOS_GFX_OK;
    for (int64_t row = top; row < bottom; ++row) {
        uint32_t *line = surface->pixels + (size_t)row * surface->stride_pixels + (size_t)left;
        for (int64_t column = left; column < right; ++column) line[column - left] = color;
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_compositor_init(hios_gfx_compositor_t *compositor,
                                           hios_gfx_surface_t *target)
{
    if (compositor == 0) return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = surface_validate(target);
    if (status != HIOS_GFX_OK) return status;
    compositor->target = target;
    compositor->layer_count = 0;
    memset(compositor->layers, 0, sizeof(compositor->layers));
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_compositor_add(hios_gfx_compositor_t *compositor,
                                          uint32_t id, hios_gfx_surface_t *surface,
                                          int32_t x, int32_t y, int32_t z)
{
    if (compositor == 0 || id == 0u) return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = surface_validate(surface);
    if (status != HIOS_GFX_OK) return status;
    status = surface_validate(compositor->target);
    if (status != HIOS_GFX_OK) return status;
    if (compositor->layer_count > HIOS_GFX_MAX_LAYERS ||
        surface_overlaps(surface, compositor->target)) return HIOS_GFX_BAD_ARGUMENT;
    for (uint32_t i = 0; i < compositor->layer_count; ++i)
        if (compositor->layers[i].id == id) return HIOS_GFX_DUPLICATE_ID;
    if (compositor->layer_count >= HIOS_GFX_MAX_LAYERS) return HIOS_GFX_LAYER_LIMIT;
    uint32_t index = compositor->layer_count;
    while (index > 0u && compositor->layers[index - 1u].z > z) {
        compositor->layers[index] = compositor->layers[index - 1u];
        --index;
    }
    compositor->layers[index] = (hios_gfx_layer_t){ id, surface, x, y, z };
    ++compositor->layer_count;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_compositor_remove(hios_gfx_compositor_t *compositor,
                                             uint32_t id)
{
    if (compositor == 0 || id == 0u ||
        compositor->layer_count > HIOS_GFX_MAX_LAYERS) return HIOS_GFX_BAD_ARGUMENT;
    for (uint32_t i = 0; i < compositor->layer_count; ++i) {
        if (compositor->layers[i].id == id) {
            for (uint32_t j = i + 1u; j < compositor->layer_count; ++j)
                compositor->layers[j - 1u] = compositor->layers[j];
            --compositor->layer_count;
            memset(&compositor->layers[compositor->layer_count], 0,
                   sizeof(compositor->layers[0]));
            return HIOS_GFX_OK;
        }
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_compositor_set_layer(
    hios_gfx_compositor_t *compositor, uint32_t id,
    int32_t x, int32_t y, int32_t z)
{
    if (compositor == NULL || id == 0u ||
        compositor->layer_count > HIOS_GFX_MAX_LAYERS)
        return HIOS_GFX_BAD_ARGUMENT;
    uint32_t found = compositor->layer_count;
    for (uint32_t i = 0u; i < compositor->layer_count; ++i) {
        if (compositor->layers[i].id == id) {
            found = i;
            break;
        }
    }
    if (found == compositor->layer_count) return HIOS_GFX_NOT_FOUND;
    hios_gfx_layer_t layer = compositor->layers[found];
    for (uint32_t i = found + 1u; i < compositor->layer_count; ++i)
        compositor->layers[i - 1u] = compositor->layers[i];
    --compositor->layer_count;
    layer.x = x;
    layer.y = y;
    layer.z = z;
    uint32_t insert = compositor->layer_count;
    while (insert > 0u && compositor->layers[insert - 1u].z > z) {
        compositor->layers[insert] = compositor->layers[insert - 1u];
        --insert;
    }
    compositor->layers[insert] = layer;
    ++compositor->layer_count;
    return HIOS_GFX_OK;
}

static int surface_pixels_valid(const hios_gfx_surface_t *surface);

static hios_gfx_status_t compositor_compose_region_internal(
    hios_gfx_compositor_t *compositor, int32_t x, int32_t y,
    int32_t width, int32_t height, uint32_t background,
    const hios_gfx_surface_t *background_surface)
{
    if (compositor == NULL || compositor->target == NULL)
        return HIOS_GFX_BAD_ARGUMENT;
    if (width < 0 || height < 0) return HIOS_GFX_BAD_GEOMETRY;
    if (background_surface == NULL && !color_is_premultiplied(background))
        return HIOS_GFX_BAD_COLOR;

    hios_gfx_status_t status = surface_validate(compositor->target);
    if (status != HIOS_GFX_OK) return status;
    if (background_surface != NULL) {
        status = surface_validate(background_surface);
        if (status != HIOS_GFX_OK) return status;
        if (background_surface->width != compositor->target->width ||
            background_surface->height != compositor->target->height ||
            background_surface->format != compositor->target->format)
            return HIOS_GFX_BAD_GEOMETRY;
        if (surface_overlaps(background_surface, compositor->target))
            return HIOS_GFX_BAD_ARGUMENT;
    }

    if (compositor->layer_count > HIOS_GFX_MAX_LAYERS)
        return HIOS_GFX_LAYER_LIMIT;
    for (uint32_t i = 0u; i < compositor->layer_count; ++i) {
        status = surface_validate(compositor->layers[i].surface);
        if (status != HIOS_GFX_OK) return status;
        if (compositor->layers[i].id == 0u ||
            surface_overlaps(compositor->layers[i].surface, compositor->target) ||
            (background_surface != NULL &&
             surface_overlaps(compositor->layers[i].surface, background_surface)))
            return HIOS_GFX_BAD_ARGUMENT;
        if (!surface_pixels_valid(compositor->layers[i].surface))
            return HIOS_GFX_BAD_COLOR;
    }
    if (width == 0 || height == 0) return HIOS_GFX_OK;

    int64_t region_left = x < 0 ? 0 : x;
    int64_t region_top = y < 0 ? 0 : y;
    int64_t region_right = (int64_t)x + width;
    int64_t region_bottom = (int64_t)y + height;
    if (region_right > compositor->target->width)
        region_right = compositor->target->width;
    if (region_bottom > compositor->target->height)
        region_bottom = compositor->target->height;
    if (region_left >= region_right || region_top >= region_bottom)
        return HIOS_GFX_OK;

    const int32_t clipped_width = (int32_t)(region_right - region_left);
    const int32_t clipped_height = (int32_t)(region_bottom - region_top);
    if (background_surface == NULL) {
        status = hios_gfx_fill_rect(
            compositor->target, (int32_t)region_left, (int32_t)region_top,
            clipped_width, clipped_height, background);
        if (status != HIOS_GFX_OK) return status;
    } else {
        /* Validate only the affected source pixels before the first target write. */
        for (int64_t dy = region_top; dy < region_bottom; ++dy) {
            const uint32_t *source = background_surface->pixels +
                (size_t)dy * background_surface->stride_pixels +
                (size_t)region_left;
            for (int32_t column = 0; column < clipped_width; ++column)
                if (!color_is_premultiplied(source[column]))
                    return HIOS_GFX_BAD_COLOR;
        }
        for (int64_t dy = region_top; dy < region_bottom; ++dy) {
            const uint32_t row = (uint32_t)dy;
            const uint32_t *source = background_surface->pixels +
                (size_t)row * background_surface->stride_pixels +
                (size_t)region_left;
            uint32_t *destination = compositor->target->pixels +
                (size_t)row * compositor->target->stride_pixels +
                (size_t)region_left;
            memcpy(destination, source,
                   (size_t)clipped_width * sizeof(uint32_t));
        }
    }

    for (uint32_t li = 0u; li < compositor->layer_count; ++li) {
        const hios_gfx_layer_t *layer = &compositor->layers[li];
        const int64_t left = layer->x > region_left ? layer->x : region_left;
        const int64_t top = layer->y > region_top ? layer->y : region_top;
        int64_t right = (int64_t)layer->x + layer->surface->width;
        int64_t bottom = (int64_t)layer->y + layer->surface->height;
        if (right > region_right) right = region_right;
        if (bottom > region_bottom) bottom = region_bottom;
        if (left >= right || top >= bottom) continue;
        for (int64_t dy = top; dy < bottom; ++dy) {
            const uint32_t sy = (uint32_t)(dy - layer->y);
            const uint32_t *src = layer->surface->pixels +
                (size_t)sy * layer->surface->stride_pixels;
            uint32_t *dst = compositor->target->pixels +
                (size_t)dy * compositor->target->stride_pixels;
            for (int64_t dx = left; dx < right; ++dx) {
                const uint32_t sx = (uint32_t)(dx - layer->x);
                blend_pixel(&dst[dx], src[sx]);
            }
        }
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_compositor_compose_region(
    hios_gfx_compositor_t *compositor, int32_t x, int32_t y,
    int32_t width, int32_t height, uint32_t background)
{
    return compositor_compose_region_internal(
        compositor, x, y, width, height, background, NULL);
}

hios_gfx_status_t hios_gfx_compositor_compose_region_with_background(
    hios_gfx_compositor_t *compositor, int32_t x, int32_t y,
    int32_t width, int32_t height,
    const hios_gfx_surface_t *background_surface)
{
    if (background_surface == NULL) return HIOS_GFX_BAD_ARGUMENT;
    return compositor_compose_region_internal(
        compositor, x, y, width, height, 0u, background_surface);
}

hios_gfx_status_t hios_gfx_compositor_compose(
    hios_gfx_compositor_t *compositor, uint32_t background)
{
    if (compositor == NULL || compositor->target == NULL)
        return HIOS_GFX_BAD_ARGUMENT;
    return hios_gfx_compositor_compose_region(
        compositor, 0, 0, (int32_t)compositor->target->width,
        (int32_t)compositor->target->height, background);
}


static int memory_ranges_overlap(const void *left, size_t left_bytes,
                                 const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left, b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b) return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static hios_gfx_status_t font_validate(const hios_gfx_font_t *font)
{
    if (font == 0 || font->glyphs == 0 || font->glyph_count == 0u ||
        font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
        font->line_height == 0u ||
        font->line_height > HIOS_GFX_MAX_GLYPH_DIMENSION)
        return HIOS_GFX_INVALID_FONT;

    uint32_t previous = 0u;
    for (uint32_t i = 0; i < font->glyph_count; ++i) {
        const hios_gfx_glyph_t *glyph = &font->glyphs[i];
        if (glyph->codepoint > 0x10ffffu ||
            (glyph->codepoint >= 0xd800u && glyph->codepoint <= 0xdfffu) ||
            (i != 0u && glyph->codepoint <= previous) ||
            glyph->width > HIOS_GFX_MAX_GLYPH_DIMENSION ||
            glyph->height > HIOS_GFX_MAX_GLYPH_DIMENSION ||
            glyph->advance > HIOS_GFX_MAX_DIMENSION)
            return HIOS_GFX_INVALID_FONT;
        previous = glyph->codepoint;

        if (glyph->width == 0u || glyph->height == 0u) {
            if (glyph->width != 0u || glyph->height != 0u ||
                glyph->stride_bytes != 0u || glyph->bitmap != 0 ||
                glyph->bitmap_bytes != 0u)
                return HIOS_GFX_INVALID_FONT;
            continue;
        }
        const uint32_t minimum_stride = ((uint32_t)glyph->width + 7u) / 8u;
        if (glyph->bitmap == 0 || glyph->stride_bytes < minimum_stride ||
            glyph->stride_bytes > 32u)
            return HIOS_GFX_INVALID_FONT;
        const size_t required = (size_t)glyph->stride_bytes * glyph->height;
        if (required > glyph->bitmap_bytes || required > 8192u)
            return HIOS_GFX_INVALID_FONT;
    }
    return HIOS_GFX_OK;
}

static const hios_gfx_glyph_t *font_find_glyph(const hios_gfx_font_t *font,
                                               uint32_t codepoint)
{
    uint32_t low = 0u, high = font->glyph_count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        const uint32_t candidate = font->glyphs[middle].codepoint;
        if (candidate < codepoint) low = middle + 1u;
        else high = middle;
    }
    if (low >= font->glyph_count || font->glyphs[low].codepoint != codepoint)
        return 0;
    return &font->glyphs[low];
}

hios_gfx_status_t hios_gfx_draw_glyph(hios_gfx_surface_t *surface,
                                      const hios_gfx_font_t *font,
                                      uint32_t codepoint, int32_t pen_x,
                                      int32_t baseline_y, uint32_t color)
{
    hios_gfx_status_t status = surface_validate(surface);
    if (status != HIOS_GFX_OK) return status;
    status = font_validate(font);
    if (status != HIOS_GFX_OK) return status;
    if (!color_is_premultiplied(color)) return HIOS_GFX_BAD_COLOR;

    const hios_gfx_glyph_t *glyph = font_find_glyph(font, codepoint);
    if (glyph == 0) return HIOS_GFX_NOT_FOUND;
    if (glyph->width == 0u || glyph->height == 0u) return HIOS_GFX_OK;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (memory_ranges_overlap(surface->pixels, surface_bytes,
                              glyph->bitmap, glyph->bitmap_bytes))
        return HIOS_GFX_BAD_ARGUMENT;

    const int64_t left = (int64_t)pen_x + glyph->bearing_x;
    const int64_t top = (int64_t)baseline_y - glyph->bearing_y;
    for (int64_t gy = 0; gy < glyph->height; ++gy) {
        const int64_t dy = top + gy;
        if (dy < 0 || dy >= surface->height) continue;
        const uint8_t *row = glyph->bitmap + (size_t)gy * glyph->stride_bytes;
        uint32_t *destination = surface->pixels + (size_t)dy * surface->stride_pixels;
        for (int64_t gx = 0; gx < glyph->width; ++gx) {
            const int64_t dx = left + gx;
            if (dx < 0 || dx >= surface->width) continue;
            const uint8_t mask = (uint8_t)(0x80u >> ((uint32_t)gx & 7u));
            if ((row[(uint32_t)gx / 8u] & mask) != 0u)
                blend_pixel(&destination[dx], color);
        }
    }
    return HIOS_GFX_OK;
}


static hios_gfx_status_t a8_glyph_validate(const hios_gfx_a8_glyph_t *glyph)
{
    if (glyph == NULL || glyph->codepoint > 0x10ffffu ||
        (glyph->codepoint >= 0xd800u && glyph->codepoint <= 0xdfffu) ||
        glyph->width > HIOS_GFX_MAX_GLYPH_DIMENSION ||
        glyph->height > HIOS_GFX_MAX_GLYPH_DIMENSION ||
        glyph->advance > HIOS_GFX_MAX_DIMENSION)
        return HIOS_GFX_INVALID_FONT;

    if (glyph->width == 0u || glyph->height == 0u) {
        if (glyph->width != 0u || glyph->height != 0u ||
            glyph->stride_bytes != 0u || glyph->coverage != NULL ||
            glyph->coverage_bytes != 0u)
            return HIOS_GFX_INVALID_FONT;
        return HIOS_GFX_OK;
    }

    if (glyph->coverage == NULL || glyph->stride_bytes < glyph->width ||
        glyph->stride_bytes > HIOS_GFX_MAX_GLYPH_DIMENSION)
        return HIOS_GFX_INVALID_FONT;
    const size_t required = (size_t)glyph->stride_bytes * glyph->height;
    if (required > HIOS_GFX_MAX_GLYPH_DIMENSION *
                   HIOS_GFX_MAX_GLYPH_DIMENSION ||
        required > glyph->coverage_bytes)
        return HIOS_GFX_INVALID_FONT;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_draw_a8_glyph(
    hios_gfx_surface_t *surface, const hios_gfx_a8_glyph_t *glyph,
    int32_t pen_x, int32_t baseline_y, uint32_t color)
{
    hios_gfx_status_t status = surface_validate(surface);
    if (status != HIOS_GFX_OK) return status;
    status = a8_glyph_validate(glyph);
    if (status != HIOS_GFX_OK) return status;
    if (!color_is_premultiplied(color)) return HIOS_GFX_BAD_COLOR;
    if (glyph->width == 0u) return HIOS_GFX_OK;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    const size_t coverage_required =
        (size_t)glyph->stride_bytes * glyph->height;
    if (memory_ranges_overlap(surface->pixels, surface_bytes,
                              glyph->coverage, coverage_required))
        return HIOS_GFX_BAD_ARGUMENT;

    const int64_t left = (int64_t)pen_x + glyph->bearing_x;
    const int64_t top = (int64_t)baseline_y - glyph->bearing_y;
    for (uint32_t gy = 0u; gy < glyph->height; ++gy) {
        const int64_t dy = top + gy;
        if (dy < 0 || dy >= surface->height) continue;
        const uint8_t *coverage_row =
            glyph->coverage + (size_t)gy * glyph->stride_bytes;
        uint32_t *destination =
            surface->pixels + (size_t)dy * surface->stride_pixels;
        for (uint32_t gx = 0u; gx < glyph->width; ++gx) {
            const int64_t dx = left + gx;
            const uint32_t coverage = coverage_row[gx];
            if (dx < 0 || dx >= surface->width || coverage == 0u) continue;

            const uint32_t alpha =
                (((color >> 24) & 0xffu) * coverage + 127u) / 255u;
            const uint32_t red =
                (((color >> 16) & 0xffu) * coverage + 127u) / 255u;
            const uint32_t green =
                (((color >> 8) & 0xffu) * coverage + 127u) / 255u;
            const uint32_t blue =
                ((color & 0xffu) * coverage + 127u) / 255u;
            const uint32_t covered_color =
                (alpha << 24) | (red << 16) | (green << 8) | blue;
            blend_pixel(&destination[dx], covered_color);
        }
    }
    return HIOS_GFX_OK;
}


static hios_gfx_status_t a8_font_validate(const hios_gfx_a8_font_t *font)
{
    if (font == NULL || font->glyphs == NULL || font->glyph_count == 0u ||
        font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
        font->line_height == 0u ||
        font->line_height > HIOS_GFX_MAX_GLYPH_DIMENSION)
        return HIOS_GFX_INVALID_FONT;

    uint32_t previous = 0u;
    for (uint32_t i = 0u; i < font->glyph_count; ++i) {
        const hios_gfx_a8_glyph_t *glyph = &font->glyphs[i];
        if (i != 0u && glyph->codepoint <= previous)
            return HIOS_GFX_INVALID_FONT;
        hios_gfx_status_t status = a8_glyph_validate(glyph);
        if (status != HIOS_GFX_OK)
            return status;
        previous = glyph->codepoint;
    }
    return HIOS_GFX_OK;
}

static const hios_gfx_a8_glyph_t *a8_font_find_glyph(
    const hios_gfx_a8_font_t *font, uint32_t codepoint)
{
    uint32_t low = 0u, high = font->glyph_count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        const uint32_t candidate = font->glyphs[middle].codepoint;
        if (candidate < codepoint) low = middle + 1u;
        else high = middle;
    }
    if (low >= font->glyph_count ||
        font->glyphs[low].codepoint != codepoint)
        return NULL;
    return &font->glyphs[low];
}

hios_gfx_status_t hios_gfx_draw_a8_text(
    hios_gfx_surface_t *surface, const hios_gfx_a8_font_t *font,
    const uint32_t *codepoints, size_t count,
    int32_t start_x, int32_t baseline_y, uint32_t color,
    int32_t *final_x, int32_t *final_baseline_y)
{
    hios_gfx_status_t status = surface_validate(surface);
    if (status != HIOS_GFX_OK) return status;
    status = a8_font_validate(font);
    if (status != HIOS_GFX_OK) return status;
    if ((codepoints == NULL && count != 0u) ||
        count > HIOS_GFX_MAX_TEXT_CODEPOINTS ||
        final_x == NULL || final_baseline_y == NULL)
        return HIOS_GFX_BAD_ARGUMENT;
    if (!color_is_premultiplied(color)) return HIOS_GFX_BAD_COLOR;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (memory_ranges_overlap(surface->pixels, surface_bytes, font->glyphs,
            (size_t)font->glyph_count * sizeof(font->glyphs[0])) ||
        (count != 0u && memory_ranges_overlap(surface->pixels, surface_bytes,
            codepoints, count * sizeof(codepoints[0]))))
        return HIOS_GFX_BAD_ARGUMENT;

    /* Validate every coverage plane and pen position before the first write. */
    for (uint32_t i = 0u; i < font->glyph_count; ++i) {
        const hios_gfx_a8_glyph_t *glyph = &font->glyphs[i];
        if (glyph->width == 0u) continue;
        const size_t bytes = (size_t)glyph->stride_bytes * glyph->height;
        if (memory_ranges_overlap(surface->pixels, surface_bytes,
                                  glyph->coverage, bytes))
            return HIOS_GFX_BAD_ARGUMENT;
    }

    int64_t pen_x = start_x, pen_y = baseline_y;
    for (size_t i = 0u; i < count; ++i) {
        const uint32_t codepoint = codepoints[i];
        if (codepoint == 0x0au) {
            pen_x = start_x;
            pen_y += font->line_height;
        } else {
            const hios_gfx_a8_glyph_t *glyph =
                a8_font_find_glyph(font, codepoint);
            if (glyph == NULL) return HIOS_GFX_NOT_FOUND;
            pen_x += glyph->advance;
        }
        if (pen_x < INT32_MIN || pen_x > INT32_MAX ||
            pen_y < INT32_MIN || pen_y > INT32_MAX)
            return HIOS_GFX_BAD_GEOMETRY;
    }

    pen_x = start_x;
    pen_y = baseline_y;
    for (size_t i = 0u; i < count; ++i) {
        const uint32_t codepoint = codepoints[i];
        if (codepoint == 0x0au) {
            pen_x = start_x;
            pen_y += font->line_height;
            continue;
        }
        const hios_gfx_a8_glyph_t *glyph =
            a8_font_find_glyph(font, codepoint);
        status = hios_gfx_draw_a8_glyph(
            surface, glyph, (int32_t)pen_x, (int32_t)pen_y, color);
        if (status != HIOS_GFX_OK) return status;
        pen_x += glyph->advance;
    }
    *final_x = (int32_t)pen_x;
    *final_baseline_y = (int32_t)pen_y;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_draw_text(hios_gfx_surface_t *surface,
                                     const hios_gfx_font_t *font,
                                     const uint32_t *codepoints, size_t count,
                                     int32_t start_x, int32_t baseline_y,
                                     uint32_t color, int32_t *final_x,
                                     int32_t *final_baseline_y)
{
    hios_gfx_status_t status = surface_validate(surface);
    if (status != HIOS_GFX_OK) return status;
    status = font_validate(font);
    if (status != HIOS_GFX_OK) return status;
    if ((codepoints == 0 && count != 0u) || count > HIOS_GFX_MAX_TEXT_CODEPOINTS ||
        final_x == 0 || final_baseline_y == 0)
        return HIOS_GFX_BAD_ARGUMENT;
    if (!color_is_premultiplied(color)) return HIOS_GFX_BAD_COLOR;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (count != 0u &&
        memory_ranges_overlap(surface->pixels, surface_bytes, codepoints,
                              count * sizeof(codepoints[0])))
        return HIOS_GFX_BAD_ARGUMENT;
    if (memory_ranges_overlap(surface->pixels, surface_bytes, font->glyphs,
                              (size_t)font->glyph_count * sizeof(font->glyphs[0])))
        return HIOS_GFX_BAD_ARGUMENT;

    for (size_t i = 0; i < count; ++i) {
        if (codepoints[i] == 0x0au) continue;
        if (font_find_glyph(font, codepoints[i]) == 0) return HIOS_GFX_NOT_FOUND;
    }

    int64_t pen_x = start_x;
    int64_t pen_y = baseline_y;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t codepoint = codepoints[i];
        if (codepoint == 0x0au) {
            pen_x = start_x;
            pen_y += font->line_height;
        } else {
            if (pen_x < INT32_MIN || pen_x > INT32_MAX ||
                pen_y < INT32_MIN || pen_y > INT32_MAX)
                return HIOS_GFX_BAD_GEOMETRY;
            status = hios_gfx_draw_glyph(surface, font, codepoint,
                                         (int32_t)pen_x, (int32_t)pen_y, color);
            if (status != HIOS_GFX_OK) return status;
            const hios_gfx_glyph_t *glyph = font_find_glyph(font, codepoint);
            pen_x += glyph->advance;
        }
        if (pen_x < INT32_MIN || pen_x > INT32_MAX ||
            pen_y < INT32_MIN || pen_y > INT32_MAX)
            return HIOS_GFX_BAD_GEOMETRY;
    }
    *final_x = (int32_t)pen_x;
    *final_baseline_y = (int32_t)pen_y;
    return HIOS_GFX_OK;
}

static int surface_pixels_valid(const hios_gfx_surface_t *surface)
{
    for (uint32_t y = 0; y < surface->height; ++y) {
        const uint32_t *row = surface->pixels + (size_t)y * surface->stride_pixels;
        for (uint32_t x = 0; x < surface->width; ++x)
            if (!color_is_premultiplied(row[x])) return 0;
    }
    return 1;
}

hios_gfx_status_t hios_gfx_present(const hios_gfx_surface_t *source,
                                   const hios_gfx_scanout_t *scanout,
                                   uint32_t background)
{
    hios_gfx_status_t status = surface_validate(source);
    if (status != HIOS_GFX_OK) return status;
    if (scanout == 0 || scanout->buffer == 0) return HIOS_GFX_BAD_ARGUMENT;
    if (!color_is_premultiplied(background) || (background >> 24) != 255u)
        return HIOS_GFX_BAD_COLOR;
    if (scanout->width != source->width || scanout->height != source->height)
        return HIOS_GFX_BAD_GEOMETRY;

    uint32_t bytes_per_pixel;
    switch (scanout->format) {
    case HIOS_GFX_SCANOUT_RGBX8888:
    case HIOS_GFX_SCANOUT_BGRX8888:
        bytes_per_pixel = 4u;
        break;
    case HIOS_GFX_SCANOUT_RGB565_LE:
        bytes_per_pixel = 2u;
        break;
    default:
        return HIOS_GFX_UNSUPPORTED_FORMAT;
    }

    const uint64_t row_bytes = (uint64_t)scanout->width * bytes_per_pixel;
    const uint64_t required_bytes = (uint64_t)scanout->stride_bytes * scanout->height;
    if (row_bytes > scanout->stride_bytes || required_bytes > SIZE_MAX ||
        required_bytes > scanout->buffer_bytes)
        return HIOS_GFX_BUFFER_TOO_SMALL;

    const size_t source_bytes =
        (size_t)source->stride_pixels * source->height * sizeof(uint32_t);
    if (memory_ranges_overlap(source->pixels, source_bytes,
                              scanout->buffer, (size_t)required_bytes))
        return HIOS_GFX_BAD_ARGUMENT;
    if (!surface_pixels_valid(source)) return HIOS_GFX_BAD_COLOR;

    uint8_t *destination = (uint8_t *)scanout->buffer;
    for (uint32_t y = 0; y < source->height; ++y) {
        const uint32_t *src = source->pixels + (size_t)y * source->stride_pixels;
        uint8_t *dst = destination + (size_t)y * scanout->stride_bytes;
        for (uint32_t x = 0; x < source->width; ++x) {
            uint32_t pixel = background;
            blend_pixel(&pixel, src[x]);
            const uint32_t red = (pixel >> 16) & 0xffu;
            const uint32_t green = (pixel >> 8) & 0xffu;
            const uint32_t blue = pixel & 0xffu;
            if (scanout->format == HIOS_GFX_SCANOUT_RGBX8888) {
                dst[(size_t)x * 4u] = (uint8_t)red;
                dst[(size_t)x * 4u + 1u] = (uint8_t)green;
                dst[(size_t)x * 4u + 2u] = (uint8_t)blue;
                dst[(size_t)x * 4u + 3u] = 0u;
            } else if (scanout->format == HIOS_GFX_SCANOUT_BGRX8888) {
                dst[(size_t)x * 4u] = (uint8_t)blue;
                dst[(size_t)x * 4u + 1u] = (uint8_t)green;
                dst[(size_t)x * 4u + 2u] = (uint8_t)red;
                dst[(size_t)x * 4u + 3u] = 0u;
            } else {
                const uint16_t packed = (uint16_t)(
                    (((red * 31u + 127u) / 255u) << 11) |
                    (((green * 63u + 127u) / 255u) << 5) |
                    ((blue * 31u + 127u) / 255u));
                dst[(size_t)x * 2u] = (uint8_t)packed;
                dst[(size_t)x * 2u + 1u] = (uint8_t)(packed >> 8);
            }
        }
    }
    return HIOS_GFX_OK;
}
