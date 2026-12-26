/* HIOS dark Liquid Glass material primitives. SPDX-License-Identifier: MIT. */
#include "hios_glass.h"

#include <stdint.h>
#include <string.h>

const hios_gfx_glass_style_t HIOS_GFX_GLASS_DARK_PANEL = {
    .tint = HIOS_GFX_THEME_GLASS_PANEL_TINT,
    .border = HIOS_GFX_THEME_GLASS_BORDER,
    .reflection = HIOS_GFX_THEME_GLASS_TOP_REFLECTION,
    .corner_radius = HIOS_GFX_THEME_GLASS_CORNER_RADIUS,
    .reflection_height = HIOS_GFX_THEME_GLASS_REFLECTION_HEIGHT,
    .blur_radius = HIOS_GFX_THEME_GLASS_BLUR_RADIUS,
    .reserved = { 0u, 0u, 0u }
};

static hios_gfx_status_t validate_surface(const hios_gfx_surface_t *surface)
{
    hios_gfx_surface_t check;
    if (surface == NULL) return HIOS_GFX_BAD_ARGUMENT;
    return hios_gfx_surface_init(&check, surface->width, surface->height,
                                 surface->stride_pixels, surface->format,
                                 surface->pixels, surface->buffer_bytes);
}

static int color_valid(uint32_t color)
{
    const uint32_t alpha = color >> 24;
    return ((color >> 16) & 0xffu) <= alpha &&
           ((color >> 8) & 0xffu) <= alpha &&
           (color & 0xffu) <= alpha;
}

static int ranges_overlap(const void *a_ptr, size_t a_bytes,
                          const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr;
    const uintptr_t b = (uintptr_t)b_ptr;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static uint32_t channel(uint32_t pixel, unsigned shift)
{
    return (pixel >> shift) & 0xffu;
}

static uint32_t average_pixels(const uint32_t *pixels, size_t stride,
                               size_t count)
{
    uint64_t a = 0u, r = 0u, g = 0u, b = 0u;
    for (size_t i = 0u; i < count; ++i) {
        const uint32_t p = pixels[i * stride];
        a += channel(p, 24u);
        r += channel(p, 16u);
        g += channel(p, 8u);
        b += channel(p, 0u);
    }
    const uint32_t divisor = (uint32_t)count;
    return (((uint32_t)((a + divisor / 2u) / divisor)) << 24) |
           (((uint32_t)((r + divisor / 2u) / divisor)) << 16) |
           (((uint32_t)((g + divisor / 2u) / divisor)) << 8) |
           ((uint32_t)((b + divisor / 2u) / divisor));
}

static void blend(uint32_t *destination, uint32_t source)
{
    const uint32_t sa = source >> 24;
    if (sa == 0u) return;
    if (sa == 255u) {
        *destination = source;
        return;
    }
    const uint32_t inverse = 255u - sa;
    const uint32_t dst = *destination;
    const uint32_t da = dst >> 24;
    const uint32_t oa = sa + (da * inverse + 127u) / 255u;
    const uint32_t r = channel(source, 16u) +
        (channel(dst, 16u) * inverse + 127u) / 255u;
    const uint32_t g = channel(source, 8u) +
        (channel(dst, 8u) * inverse + 127u) / 255u;
    const uint32_t b = channel(source, 0u) +
        (channel(dst, 0u) * inverse + 127u) / 255u;
    *destination = (oa << 24) | (r << 16) | (g << 8) | b;
}

static uint32_t scale_color(uint32_t color, uint32_t numerator,
                            uint32_t denominator)
{
    if (denominator == 0u) return 0u;
    const uint32_t a = channel(color, 24u);
    const uint32_t r = channel(color, 16u);
    const uint32_t g = channel(color, 8u);
    const uint32_t b = channel(color, 0u);
    return (((a * numerator / denominator) & 0xffu) << 24) |
           (((r * numerator / denominator) & 0xffu) << 16) |
           (((g * numerator / denominator) & 0xffu) << 8) |
           ((b * numerator / denominator) & 0xffu);
}

static int rounded_inside(uint32_t px, uint32_t py,
                          uint32_t width, uint32_t height, uint32_t radius)
{
    if (radius == 0u) return 1;
    const uint32_t limit_x = radius;
    const uint32_t limit_y = radius;
    int64_t cx = 0, cy = 0;
    int corner = 0;
    if (px < limit_x && py < limit_y) {
        cx = (int64_t)radius - 1; cy = (int64_t)radius - 1; corner = 1;
    } else if (px >= width - limit_x && py < limit_y) {
        cx = (int64_t)width - radius; cy = (int64_t)radius - 1; corner = 1;
    } else if (px < limit_x && py >= height - limit_y) {
        cx = (int64_t)radius - 1; cy = (int64_t)height - radius; corner = 1;
    } else if (px >= width - limit_x && py >= height - limit_y) {
        cx = (int64_t)width - radius; cy = (int64_t)height - radius; corner = 1;
    }
    if (!corner) return 1;
    const int64_t dx = (int64_t)px - cx;
    const int64_t dy = (int64_t)py - cy;
    const int64_t rr = (int64_t)radius * radius;
    return dx * dx + dy * dy <= rr;
}


static int rounded_sample_inside(uint32_t sx8, uint32_t sy8,
                                 uint32_t width8, uint32_t height8,
                                 uint32_t radius8)
{
    if (radius8 == 0u) return 1;
    uint32_t cx8 = sx8, cy8 = sy8;
    int corner = 0;
    if (sx8 < radius8) { cx8 = radius8; corner = 1; }
    else if (sx8 > width8 - radius8) {
        cx8 = width8 - radius8; corner = 1;
    }
    if (sy8 < radius8) { cy8 = radius8; corner = 1; }
    else if (sy8 > height8 - radius8) {
        cy8 = height8 - radius8; corner = 1;
    }
    if (!corner) return 1;
    const int64_t dx = (int64_t)sx8 - cx8;
    const int64_t dy = (int64_t)sy8 - cy8;
    return (uint64_t)(dx * dx) + (uint64_t)(dy * dy) <=
           (uint64_t)radius8 * radius8;
}

static uint32_t rounded_coverage(uint32_t px, uint32_t py,
                                 uint32_t width, uint32_t height,
                                 uint32_t radius)
{
    if (radius == 0u) return 16u;
    const uint32_t width8 = width * 8u;
    const uint32_t height8 = height * 8u;
    const uint32_t radius8 = radius * 8u;
    uint32_t coverage = 0u;
    for (uint32_t sy = 0u; sy < 4u; ++sy) {
        const uint32_t sample_y8 = py * 8u + sy * 2u + 1u;
        for (uint32_t sx = 0u; sx < 4u; ++sx) {
            const uint32_t sample_x8 = px * 8u + sx * 2u + 1u;
            coverage += (uint32_t)rounded_sample_inside(
                sample_x8, sample_y8, width8, height8, radius8);
        }
    }
    return coverage;
}

static size_t workspace_bytes_for(uint32_t output_width,
                                  uint32_t input_height)
{
    const uint64_t pixels = (uint64_t)output_width * input_height;
    if (pixels > HIOS_GFX_MAX_SURFACE_PIXELS ||
        pixels > SIZE_MAX / sizeof(uint32_t)) return 0u;
    return (size_t)pixels * sizeof(uint32_t);
}

static int clipped_rect(const hios_gfx_surface_t *surface,
                        int32_t x, int32_t y, int32_t width, int32_t height,
                        int64_t *left, int64_t *top,
                        int64_t *right, int64_t *bottom)
{
    if (width < 0 || height < 0) return -1;
    *left = x < 0 ? 0 : x;
    *top = y < 0 ? 0 : y;
    *right = (int64_t)x + width;
    *bottom = (int64_t)y + height;
    if (*right > surface->width) *right = surface->width;
    if (*bottom > surface->height) *bottom = surface->height;
    return (*left >= *right || *top >= *bottom) ? 0 : 1;
}

size_t hios_gfx_blur_workspace_bytes(const hios_gfx_surface_t *surface,
                                    int32_t x, int32_t y,
                                    int32_t width, int32_t height,
                                    uint32_t radius)
{
    if (validate_surface(surface) != HIOS_GFX_OK ||
        radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS || width < 0 || height < 0)
        return 0u;
    int64_t left, top, right, bottom;
    if (clipped_rect(surface, x, y, width, height,
                     &left, &top, &right, &bottom) <= 0) return 0u;
    const uint64_t sample_top = top > radius ? (uint64_t)top - radius : 0u;
    uint64_t sample_bottom = (uint64_t)(bottom - 1) + radius;
    if (sample_bottom >= surface->height) sample_bottom = surface->height - 1u;
    const uint64_t input_height = sample_bottom - sample_top + 1u;
    return workspace_bytes_for((uint32_t)(right - left),
                               (uint32_t)input_height);
}

hios_gfx_status_t hios_gfx_blur_rect(hios_gfx_surface_t *surface,
                                     int32_t x, int32_t y,
                                     int32_t width, int32_t height,
                                     uint32_t radius,
                                     void *workspace,
                                     size_t workspace_bytes)
{
    hios_gfx_status_t status = validate_surface(surface);
    if (status != HIOS_GFX_OK) return status;
    if (width < 0 || height < 0) return HIOS_GFX_BAD_GEOMETRY;
    if (radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS) return HIOS_GFX_BAD_ARGUMENT;
    if (width == 0 || height == 0 || radius == 0u) return HIOS_GFX_OK;

    int64_t left, top, right, bottom;
    const int clipped = clipped_rect(surface, x, y, width, height,
                                      &left, &top, &right, &bottom);
    if (clipped < 0) return HIOS_GFX_BAD_GEOMETRY;
    if (clipped == 0) return HIOS_GFX_OK;

    const size_t required = hios_gfx_blur_workspace_bytes(
        surface, x, y, width, height, radius);
    if (required == 0u || workspace == NULL) return HIOS_GFX_BAD_ARGUMENT;
    if (workspace_bytes < required) return HIOS_GFX_BUFFER_TOO_SMALL;
    if (((uintptr_t)workspace % _Alignof(uint32_t)) != 0u)
        return HIOS_GFX_BAD_ARGUMENT;
    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (ranges_overlap(surface->pixels, surface_bytes, workspace, required))
        return HIOS_GFX_BAD_ARGUMENT;

    const uint32_t output_width = (uint32_t)(right - left);
    const uint32_t sample_top = top > radius ? (uint32_t)top - radius : 0u;
    uint64_t sample_bottom64 = (uint64_t)(bottom - 1) + radius;
    if (sample_bottom64 >= surface->height)
        sample_bottom64 = surface->height - 1u;
    const uint32_t sample_bottom = (uint32_t)sample_bottom64;
    const uint32_t input_height = sample_bottom - sample_top + 1u;
    uint32_t *temporary = (uint32_t *)workspace;

    /* Horizontal pass reads the untouched source surface into caller memory. */
    for (uint32_t row = 0u; row < input_height; ++row) {
        const uint32_t sy = sample_top + row;
        const uint32_t *source = surface->pixels +
                                 (size_t)sy * surface->stride_pixels;
        for (uint32_t column = 0u; column < output_width; ++column) {
            const int64_t sx = left + column;
            const uint32_t x0 = sx > radius ? (uint32_t)(sx - radius) : 0u;
            uint64_t x1_64 = (uint64_t)sx + radius;
            if (x1_64 >= surface->width) x1_64 = surface->width - 1u;
            const uint32_t x1 = (uint32_t)x1_64;
            temporary[(size_t)row * output_width + column] =
                average_pixels(source + x0, 1u, (size_t)(x1 - x0 + 1u));
        }
    }

    /* Vertical pass writes only after every source row has been captured. */
    for (int64_t dy = top; dy < bottom; ++dy) {
        const uint32_t y0 = (uint32_t)(dy > radius ? dy - radius : 0);
        uint64_t y1_64 = (uint64_t)dy + radius;
        if (y1_64 >= surface->height) y1_64 = surface->height - 1u;
        const uint32_t row0 = y0 > sample_top ? y0 - sample_top : 0u;
        const uint32_t row1 = (uint32_t)y1_64 - sample_top;
        uint32_t *destination = surface->pixels +
            (size_t)dy * surface->stride_pixels + (size_t)left;
        for (uint32_t column = 0u; column < output_width; ++column) {
            destination[column] = average_pixels(
                temporary + (size_t)row0 * output_width + column,
                output_width, (size_t)(row1 - row0 + 1u));
        }
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_draw_glass_panel(
    hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t width, int32_t height,
    const hios_gfx_glass_style_t *style,
    void *workspace, size_t workspace_bytes)
{
    hios_gfx_status_t status = validate_surface(surface);
    if (status != HIOS_GFX_OK) return status;
    if (style == NULL) return HIOS_GFX_BAD_ARGUMENT;
    if (width <= 0 || height <= 0 ||
        width > (int32_t)HIOS_GFX_MAX_DIMENSION ||
        height > (int32_t)HIOS_GFX_MAX_DIMENSION)
        return HIOS_GFX_BAD_GEOMETRY;
    if (style->blur_radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS ||
        style->corner_radius > (uint32_t)(width < height ? width : height) / 2u ||
        style->reflection_height > (uint32_t)height ||
        style->reserved[0] != 0u || style->reserved[1] != 0u ||
        style->reserved[2] != 0u) return HIOS_GFX_BAD_GEOMETRY;
    if (!color_valid(style->tint) || !color_valid(style->border) ||
        !color_valid(style->reflection)) return HIOS_GFX_BAD_COLOR;

    int64_t left, top, right, bottom;
    const int clipped = clipped_rect(surface, x, y, width, height,
                                      &left, &top, &right, &bottom);
    if (clipped < 0) return HIOS_GFX_BAD_GEOMETRY;
    if (clipped == 0) return HIOS_GFX_OK;

    status = hios_gfx_blur_rect(surface, x, y, width, height,
                                style->blur_radius, workspace, workspace_bytes);
    if (status != HIOS_GFX_OK) return status;

    const uint32_t panel_width = (uint32_t)width;
    const uint32_t panel_height = (uint32_t)height;
    const uint32_t radius = style->corner_radius;
    for (int64_t dy = top; dy < bottom; ++dy) {
        const uint32_t py = (uint32_t)(dy - y);
        uint32_t *row = surface->pixels +
                        (size_t)dy * surface->stride_pixels;
        for (int64_t dx = left; dx < right; ++dx) {
            const uint32_t px = (uint32_t)(dx - x);
            const uint32_t coverage = rounded_coverage(
                px, py, panel_width, panel_height, radius);
            if (coverage == 0u) continue;
            blend(&row[dx], scale_color(style->tint, coverage, 16u));
            if (py < style->reflection_height &&
                style->reflection_height != 0u) {
                const uint32_t strength = style->reflection_height - py;
                const uint32_t reflection = scale_color(
                    style->reflection, strength, style->reflection_height);
                blend(&row[dx], scale_color(reflection, coverage, 16u));
            }
            if (px == 0u || py == 0u || px + 1u == panel_width ||
                py + 1u == panel_height ||
                (radius > 0u && !rounded_inside(
                    px, py, panel_width, panel_height, radius - 1u))) {
                blend(&row[dx], scale_color(style->border, coverage, 16u));
            }
        }
    }
    return HIOS_GFX_OK;
}
