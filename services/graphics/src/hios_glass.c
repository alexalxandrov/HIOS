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

static void blend_covered(uint32_t *destination, uint32_t source,
                          uint32_t coverage)
{
    if (coverage == 0u) return;
    blend(destination, scale_color(source, coverage, 255u));
}

static uint32_t rounded_coverage(uint32_t px, uint32_t py,
                                 uint32_t width, uint32_t height,
                                 uint32_t radius)
{
    if (px >= width || py >= height) return 0u;
    if (radius == 0u) return 255u;
    const int64_t radius8 = (int64_t)radius * 8;
    const int64_t right8 = ((int64_t)width - radius) * 8;
    const int64_t bottom8 = ((int64_t)height - radius) * 8;
    uint32_t covered = 0u;
    for (uint32_t sy = 0u; sy < 4u; ++sy) {
        for (uint32_t sx = 0u; sx < 4u; ++sx) {
            const int64_t sample_x = (int64_t)px * 8 + (int64_t)sx * 2 + 1;
            const int64_t sample_y = (int64_t)py * 8 + (int64_t)sy * 2 + 1;
            int inside = 1;
            int64_t center_x = 0, center_y = 0;
            int corner = 0;
            if (sample_x < radius8 && sample_y < radius8) {
                center_x = radius8; center_y = radius8; corner = 1;
            } else if (sample_x >= right8 && sample_y < radius8) {
                center_x = right8; center_y = radius8; corner = 1;
            } else if (sample_x < radius8 && sample_y >= bottom8) {
                center_x = radius8; center_y = bottom8; corner = 1;
            } else if (sample_x >= right8 && sample_y >= bottom8) {
                center_x = right8; center_y = bottom8; corner = 1;
            }
            if (corner) {
                const int64_t dx = sample_x - center_x;
                const int64_t dy = sample_y - center_y;
                inside = dx * dx + dy * dy <= radius8 * radius8;
            }
            if (inside) ++covered;
        }
    }
    return (covered * 255u + 8u) / 16u;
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
    if (radius == 0u) return 0u;

    int64_t left, top, right, bottom;
    if (clipped_rect(surface, x, y, width, height,
                     &left, &top, &right, &bottom) <= 0)
        return 0u;

    /*
     * A separable blur only needs the horizontal results for the current
     * vertical kernel. Keep a circular band of at most 2r+1 rows rather than
     * copying the entire panel into scratch memory.
     */
    const uint32_t kernel_rows = radius * 2u + 1u;
    const uint32_t ring_rows = surface->height < kernel_rows
        ? surface->height : kernel_rows;
    return workspace_bytes_for((uint32_t)(right - left), ring_rows);
}

static void blur_horizontal_row(
    const hios_gfx_surface_t *surface, int64_t left,
    uint32_t output_width, uint32_t source_y,
    uint32_t radius, uint32_t *destination)
{
    const uint32_t *source = surface->pixels +
        (size_t)source_y * surface->stride_pixels;
    for (uint32_t column = 0u; column < output_width; ++column) {
        const int64_t sx = left + column;
        const uint32_t x0 = sx > radius ? (uint32_t)(sx - radius) : 0u;
        uint64_t x1_64 = (uint64_t)sx + radius;
        if (x1_64 >= surface->width) x1_64 = surface->width - 1u;
        destination[column] = average_pixels(
            source + x0, 1u, (size_t)(x1_64 - x0 + 1u));
    }
}

static uint32_t average_ring_pixel(
    const uint32_t *ring, uint32_t ring_rows, uint32_t ring_head,
    uint32_t ring_count, uint32_t output_width, uint32_t column)
{
    uint64_t a = 0u, r = 0u, g = 0u, b = 0u;
    for (uint32_t row = 0u; row < ring_count; ++row) {
        const uint32_t slot = (ring_head + row) % ring_rows;
        const uint32_t pixel = ring[(size_t)slot * output_width + column];
        a += channel(pixel, 24u);
        r += channel(pixel, 16u);
        g += channel(pixel, 8u);
        b += channel(pixel, 0u);
    }
    const uint32_t divisor = ring_count;
    return (((uint32_t)((a + divisor / 2u) / divisor)) << 24) |
           (((uint32_t)((r + divisor / 2u) / divisor)) << 16) |
           (((uint32_t)((g + divisor / 2u) / divisor)) << 8) |
           ((uint32_t)((b + divisor / 2u) / divisor));
}

static hios_gfx_status_t blur_rect_internal(hios_gfx_surface_t *surface,
                                     int32_t x, int32_t y,
                                     int32_t width, int32_t height,
                                     uint32_t radius,
                                     uint32_t corner_radius,
                                     void *workspace,
                                     size_t workspace_bytes)
{
    hios_gfx_status_t status = validate_surface(surface);
    if (status != HIOS_GFX_OK) return status;
    if (width < 0 || height < 0) return HIOS_GFX_BAD_GEOMETRY;
    if (radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS) return HIOS_GFX_BAD_ARGUMENT;
    if (corner_radius > (uint32_t)(width < height ? width : height) / 2u)
        return HIOS_GFX_BAD_GEOMETRY;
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
    const uint32_t kernel_rows = radius * 2u + 1u;
    const uint32_t ring_rows = surface->height < kernel_rows
        ? surface->height : kernel_rows;
    uint32_t *ring = (uint32_t *)workspace;

    uint32_t current_y0 = top > radius ? (uint32_t)top - radius : 0u;
    uint64_t current_y1_64 = (uint64_t)top + radius;
    if (current_y1_64 >= surface->height)
        current_y1_64 = surface->height - 1u;
    uint32_t current_y1 = (uint32_t)current_y1_64;
    uint32_t ring_head = 0u;
    uint32_t ring_count = 0u;

    /* Prime the ring with the first output row's vertical sample window. */
    for (uint32_t source_y = current_y0;
         source_y <= current_y1; ++source_y) {
        const uint32_t slot = (ring_head + ring_count) % ring_rows;
        blur_horizontal_row(
            surface, left, output_width, source_y, radius,
            ring + (size_t)slot * output_width);
        ++ring_count;
    }

    for (int64_t dy = top; dy < bottom; ++dy) {
        if (dy != top) {
            const uint32_t next_y0 =
                dy > (int64_t)radius ? (uint32_t)(dy - radius) : 0u;
            uint64_t next_y1_64 = (uint64_t)dy + radius;
            if (next_y1_64 >= surface->height)
                next_y1_64 = surface->height - 1u;
            const uint32_t next_y1 = (uint32_t)next_y1_64;

            /* Retire rows that have left the vertical kernel. */
            while (current_y0 < next_y0) {
                ring_head = (ring_head + 1u) % ring_rows;
                --ring_count;
                ++current_y0;
            }

            /* Only the newly exposed bottom row needs another source read. */
            while (current_y1 < next_y1) {
                ++current_y1;
                const uint32_t slot =
                    (ring_head + ring_count) % ring_rows;
                blur_horizontal_row(
                    surface, left, output_width, current_y1, radius,
                    ring + (size_t)slot * output_width);
                ++ring_count;
            }
        }

        uint32_t *destination = surface->pixels +
            (size_t)dy * surface->stride_pixels + (size_t)left;
        for (uint32_t column = 0u; column < output_width; ++column) {
            const uint32_t blurred = average_ring_pixel(
                ring, ring_rows, ring_head, ring_count,
                output_width, column);
            if (corner_radius == 0u) {
                destination[column] = blurred;
            } else {
                const uint32_t px = (uint32_t)(left + column - x);
                const uint32_t py = (uint32_t)(dy - y);
                blend_covered(&destination[column], blurred,
                    rounded_coverage(px, py, (uint32_t)width,
                                     (uint32_t)height, corner_radius));
            }
        }
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_blur_rect(hios_gfx_surface_t *surface,
                                     int32_t x, int32_t y,
                                     int32_t width, int32_t height,
                                     uint32_t radius,
                                     void *workspace,
                                     size_t workspace_bytes)
{
    return blur_rect_internal(surface, x, y, width, height, radius, 0u,
                              workspace, workspace_bytes);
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
    if (width <= 0 || height <= 0) return HIOS_GFX_BAD_GEOMETRY;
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

    status = blur_rect_internal(surface, x, y, width, height,
                                style->blur_radius, style->corner_radius,
                                workspace, workspace_bytes);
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
            blend_covered(&row[dx], style->tint, coverage);
            if (py < style->reflection_height &&
                style->reflection_height != 0u) {
                const uint32_t strength = style->reflection_height - py;
                const uint32_t reflection = scale_color(
                    style->reflection, strength, style->reflection_height);
                blend_covered(&row[dx], reflection, coverage);
            }
            uint32_t inner_coverage = 0u;
            if (panel_width > 2u && panel_height > 2u &&
                px > 0u && py > 0u &&
                px + 1u < panel_width && py + 1u < panel_height) {
                inner_coverage = rounded_coverage(
                    px - 1u, py - 1u, panel_width - 2u, panel_height - 2u,
                    radius == 0u ? 0u : radius - 1u);
            }
            const uint32_t border_coverage =
                coverage > inner_coverage ? coverage - inner_coverage : 0u;
            blend_covered(&row[dx], style->border, border_coverage);
        }
    }
    return HIOS_GFX_OK;
}
