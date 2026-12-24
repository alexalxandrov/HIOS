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

hios_gfx_status_t hios_gfx_compositor_compose(hios_gfx_compositor_t *compositor,
                                              uint32_t background)
{
    if (compositor == 0) return HIOS_GFX_BAD_ARGUMENT;
    if (!color_is_premultiplied(background)) return HIOS_GFX_BAD_COLOR;
    hios_gfx_status_t status = surface_validate(compositor->target);
    if (status != HIOS_GFX_OK) return status;
    if (compositor->layer_count > HIOS_GFX_MAX_LAYERS) return HIOS_GFX_LAYER_LIMIT;
    for (uint32_t i = 0; i < compositor->layer_count; ++i) {
        status = surface_validate(compositor->layers[i].surface);
        if (status != HIOS_GFX_OK) return status;
        if (compositor->layers[i].id == 0u ||
            surface_overlaps(compositor->layers[i].surface, compositor->target))
            return HIOS_GFX_BAD_ARGUMENT;
    }
    status = hios_gfx_fill_rect(compositor->target, 0, 0,
                                (int32_t)compositor->target->width,
                                (int32_t)compositor->target->height, background);
    if (status != HIOS_GFX_OK) return status;
    for (uint32_t li = 0; li < compositor->layer_count; ++li) {
        const hios_gfx_layer_t *layer = &compositor->layers[li];
        const int64_t left = layer->x < 0 ? 0 : layer->x;
        const int64_t top = layer->y < 0 ? 0 : layer->y;
        int64_t right = (int64_t)layer->x + layer->surface->width;
        int64_t bottom = (int64_t)layer->y + layer->surface->height;
        if (right > compositor->target->width) right = compositor->target->width;
        if (bottom > compositor->target->height) bottom = compositor->target->height;
        if (left >= right || top >= bottom) continue;
        for (int64_t dy = top; dy < bottom; ++dy) {
            const uint32_t sy = (uint32_t)(dy - layer->y);
            const uint32_t *src = layer->surface->pixels + (size_t)sy * layer->surface->stride_pixels;
            uint32_t *dst = compositor->target->pixels + (size_t)dy * compositor->target->stride_pixels;
            for (int64_t dx = left; dx < right; ++dx) {
                const uint32_t sx = (uint32_t)(dx - layer->x);
                blend_pixel(&dst[dx], src[sx]);
            }
        }
    }
    return HIOS_GFX_OK;
}
