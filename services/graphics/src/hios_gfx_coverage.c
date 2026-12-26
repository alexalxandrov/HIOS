/* HIOS bounded software coverage rasterizer. SPDX-License-Identifier: MIT. */
#include "hios_gfx_coverage.h"
#include <stddef.h>
#include <stdint.h>
#define HIOS_GFX_AA_GRID 4u
#define HIOS_GFX_AA_SAMPLES 16u

static int color_is_premultiplied(uint32_t color)
{
    const uint32_t alpha = color >> 24;
    return ((color >> 16) & 0xffu) <= alpha &&
           ((color >> 8) & 0xffu) <= alpha && (color & 0xffu) <= alpha;
}

static hios_gfx_status_t validate_surface(const hios_gfx_surface_t *surface)
{
    if (surface == NULL || surface->pixels == NULL) return HIOS_GFX_BAD_ARGUMENT;
    if (surface->format != HIOS_GFX_ARGB8888_PREMULTIPLIED)
        return HIOS_GFX_UNSUPPORTED_FORMAT;
    if (surface->width == 0u || surface->height == 0u ||
        surface->width > HIOS_GFX_MAX_DIMENSION ||
        surface->height > HIOS_GFX_MAX_DIMENSION ||
        surface->stride_pixels < surface->width) return HIOS_GFX_BAD_GEOMETRY;
    const uint64_t pixels = (uint64_t)surface->stride_pixels * surface->height;
    if (pixels > HIOS_GFX_MAX_SURFACE_PIXELS ||
        pixels > (uint64_t)SIZE_MAX / sizeof(uint32_t)) return HIOS_GFX_BAD_GEOMETRY;
    if (surface->buffer_bytes < (size_t)pixels * sizeof(uint32_t))
        return HIOS_GFX_BUFFER_TOO_SMALL;
    return HIOS_GFX_OK;
}

static uint32_t scale_channel(uint32_t value, uint32_t coverage)
{
    return (value * coverage + HIOS_GFX_AA_SAMPLES / 2u) / HIOS_GFX_AA_SAMPLES;
}

static void blend_coverage(uint32_t *destination, uint32_t source, uint32_t coverage)
{
    if (coverage == 0u) return;
    const uint32_t alpha = scale_channel(source >> 24, coverage);
    const uint32_t red = scale_channel((source >> 16) & 0xffu, coverage);
    const uint32_t green = scale_channel((source >> 8) & 0xffu, coverage);
    const uint32_t blue = scale_channel(source & 0xffu, coverage);
    if (alpha == 255u) { *destination = source; return; }
    if (alpha == 0u) return;
    const uint32_t inverse = 255u - alpha, old = *destination;
    const uint32_t out_alpha = alpha + (((old >> 24) * inverse + 127u) / 255u);
    const uint32_t out_red = red + ((((old >> 16) & 0xffu) * inverse + 127u) / 255u);
    const uint32_t out_green = green + ((((old >> 8) & 0xffu) * inverse + 127u) / 255u);
    const uint32_t out_blue = blue + (((old & 0xffu) * inverse + 127u) / 255u);
    *destination = (out_alpha << 24) | (out_red << 16) | (out_green << 8) | out_blue;
}

static int sample_inside(uint32_t sx, uint32_t sy,
                         uint32_t width4, uint32_t height4, uint32_t radius4)
{
    if (radius4 == 0u) return 1;
    uint32_t cx = sx, cy = sy;
    int corner = 0;
    if (sx < radius4) { cx = radius4; corner = 1; }
    else if (sx > width4 - radius4) { cx = width4 - radius4; corner = 1; }
    if (sy < radius4) { cy = radius4; corner = 1; }
    else if (sy > height4 - radius4) { cy = height4 - radius4; corner = 1; }
    if (!corner) return 1;
    const int64_t dx = (int64_t)sx - cx, dy = (int64_t)sy - cy;
    return (uint64_t)(dx * dx) + (uint64_t)(dy * dy) <=
           (uint64_t)radius4 * radius4;
}

hios_gfx_status_t hios_gfx_draw_rounded_rect_aa(
    hios_gfx_surface_t *surface, int32_t x, int32_t y,
    int32_t width, int32_t height, uint32_t radius, uint32_t color)
{
    hios_gfx_status_t status = validate_surface(surface);
    if (status != HIOS_GFX_OK) return status;
    if (width < 0 || height < 0) return HIOS_GFX_BAD_GEOMETRY;
    if (!color_is_premultiplied(color)) return HIOS_GFX_BAD_COLOR;
    if (width == 0 || height == 0) return HIOS_GFX_OK;
    const uint32_t w = (uint32_t)width, h = (uint32_t)height;
    if (w > HIOS_GFX_MAX_DIMENSION || h > HIOS_GFX_MAX_DIMENSION)
        return HIOS_GFX_BAD_GEOMETRY;
    const uint32_t max_radius = (w < h ? w : h) / 2u;
    if (radius > max_radius) return HIOS_GFX_BAD_GEOMETRY;

    const int64_t left = x < 0 ? 0 : (int64_t)x;
    const int64_t top = y < 0 ? 0 : (int64_t)y;
    int64_t right = (int64_t)x + width, bottom = (int64_t)y + height;
    if (right > surface->width) right = surface->width;
    if (bottom > surface->height) bottom = surface->height;
    if (left >= right || top >= bottom) return HIOS_GFX_OK;

    /* Eighth-pixel fixed-point coordinates place four samples per axis. */
    const uint32_t width8 = w * 8u;
    const uint32_t height8 = h * 8u;
    const uint32_t radius8 = radius * 8u;
    for (int64_t py = top; py < bottom; ++py) {
        uint32_t *row = surface->pixels + (size_t)py * surface->stride_pixels + (size_t)left;
        for (int64_t px = left; px < right; ++px) {
            uint32_t coverage = 0u;
            const uint32_t lx = (uint32_t)((int64_t)px - x);
            const uint32_t ly = (uint32_t)((int64_t)py - y);
            for (uint32_t sy = 0u; sy < HIOS_GFX_AA_GRID; ++sy) {
                const uint32_t sample_y = ly * 8u + sy * 2u + 1u;
                for (uint32_t sx = 0u; sx < HIOS_GFX_AA_GRID; ++sx) {
                    const uint32_t sample_x = lx * 8u + sx * 2u + 1u;
                    coverage += (uint32_t)sample_inside(
                        sample_x, sample_y, width8, height8, radius8);
                }
            }
            blend_coverage(&row[(size_t)(px - left)], color, coverage);
        }
    }
    return HIOS_GFX_OK;
}
