/* HIOS original dark desktop wallpaper renderer. SPDX-License-Identifier: MIT. */
#include "hios_gfx_wallpaper.h"

#include <limits.h>
#include <stdint.h>

const hios_gfx_wallpaper_style_t HIOS_GFX_WALLPAPER_DARK = {
    .top_color = HIOS_GFX_THEME_WALLPAPER_TOP,
    .middle_color = HIOS_GFX_THEME_WALLPAPER_MIDDLE,
    .bottom_color = HIOS_GFX_THEME_WALLPAPER_BOTTOM,
    .left_glow_color = HIOS_GFX_THEME_WALLPAPER_LEFT_GLOW,
    .right_glow_color = HIOS_GFX_THEME_WALLPAPER_RIGHT_GLOW,
    .horizon_glow_color = HIOS_GFX_THEME_WALLPAPER_HORIZON_GLOW,
    .upper_wave_color = HIOS_GFX_THEME_WALLPAPER_UPPER_WAVE,
    .lower_wave_color = HIOS_GFX_THEME_WALLPAPER_LOWER_WAVE,
    .wave_highlight_color = HIOS_GFX_THEME_WALLPAPER_HIGHLIGHT,
    .left_glow_strength = 56u,
    .right_glow_strength = 44u,
    .horizon_glow_strength = 36u,
    .upper_wave_strength = 44u,
    .lower_wave_strength = 38u,
    .highlight_strength = 50u,
    .reserved = 0u
};

static int ranges_overlap(
    const void *left, size_t left_bytes, const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b) return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static int color_valid_opaque(uint32_t color)
{
    return (color >> 24) == 0xffu;
}

static uint32_t interpolate_channel(uint32_t a, uint32_t b, uint32_t t)
{
    return (a * (1024u - t) + b * t + 512u) / 1024u;
}

static uint32_t interpolate_color(uint32_t a, uint32_t b, uint32_t t)
{
    const uint32_t alpha = UINT32_C(0xff000000);
    const uint32_t red = interpolate_channel((a >> 16) & 0xffu,
                                               (b >> 16) & 0xffu, t);
    const uint32_t green = interpolate_channel((a >> 8) & 0xffu,
                                                 (b >> 8) & 0xffu, t);
    const uint32_t blue = interpolate_channel(a & 0xffu, b & 0xffu, t);
    return alpha | (red << 16) | (green << 8) | blue;
}

static uint32_t blend_opaque(uint32_t base, uint32_t overlay, uint32_t alpha)
{
    const uint32_t inverse = 255u - alpha;
    const uint32_t red =
        ((((base >> 16) & 0xffu) * inverse) +
         (((overlay >> 16) & 0xffu) * alpha) + 127u) / 255u;
    const uint32_t green =
        ((((base >> 8) & 0xffu) * inverse) +
         (((overlay >> 8) & 0xffu) * alpha) + 127u) / 255u;
    const uint32_t blue =
        (((base & 0xffu) * inverse) +
         ((overlay & 0xffu) * alpha) + 127u) / 255u;
    return UINT32_C(0xff000000) | (red << 16) | (green << 8) | blue;
}

static uint32_t radial_coverage(
    int32_t x, int32_t y, int32_t center_x, int32_t center_y,
    int32_t radius_x, int32_t radius_y)
{
    const int64_t dx = x >= center_x
        ? (int64_t)x - center_x : (int64_t)center_x - x;
    const int64_t dy = y >= center_y
        ? (int64_t)y - center_y : (int64_t)center_y - y;
    const int64_t nx = dx * 1024 / radius_x;
    const int64_t ny = dy * 1024 / radius_y;
    const uint64_t metric =
        (uint64_t)(nx * nx + ny * ny) / 1024u;
    if (metric >= 1024u) return 0u;

    /*
     * Elliptical smoothstep falloff avoids the diamond-shaped edge produced
     * by a linear max/min metric. Keep the calculation integer-only and
     * deterministic across the freestanding and host renderers.
     */
    const uint64_t t = 1024u - metric;
    const uint64_t smooth = t * t * (3072u - 2u * t);
    return (uint32_t)(smooth / (1024u * 1024u));
}

static int32_t curve_y(
    int32_t x, int32_t width, int32_t height,
    uint32_t base_percent, uint32_t slope_divisor,
    uint32_t curve_divisor)
{
    const int64_t centered = (int64_t)2 * x - width;
    const int64_t width_squared = (int64_t)width * width;
    const int64_t curve = centered * centered * height /
        ((int64_t)curve_divisor * width_squared);
    const int64_t slope = (int64_t)x * height /
        ((int64_t)slope_divisor * width);
    return (int32_t)((int64_t)height * base_percent / 100 -
                     slope + curve);
}

static uint32_t band_alpha(
    int32_t distance, int32_t thickness, uint32_t strength)
{
    if (distance >= thickness || thickness <= 0) return 0u;

    /*
     * Fade each atmospheric ribbon with a smoothstep profile. The curve
     * remains fully opaque at its center and reaches zero without a hard edge.
     */
    const uint64_t t =
        (uint64_t)(thickness - distance) * 1024u / (uint32_t)thickness;
    const uint64_t smooth = t * t * (3072u - 2u * t);
    const uint32_t coverage =
        (uint32_t)(smooth / (1024u * 1024u));
    return strength * coverage / 1024u;
}

static hios_gfx_status_t style_validate(
    const hios_gfx_wallpaper_style_t *style)
{
    if (style == NULL || style->reserved != 0u ||
        style->left_glow_strength > 128u ||
        style->right_glow_strength > 128u ||
        style->horizon_glow_strength > 128u ||
        style->upper_wave_strength > 128u ||
        style->lower_wave_strength > 128u ||
        style->highlight_strength > 128u ||
        !color_valid_opaque(style->top_color) ||
        !color_valid_opaque(style->middle_color) ||
        !color_valid_opaque(style->bottom_color) ||
        !color_valid_opaque(style->left_glow_color) ||
        !color_valid_opaque(style->right_glow_color) ||
        !color_valid_opaque(style->horizon_glow_color) ||
        !color_valid_opaque(style->upper_wave_color) ||
        !color_valid_opaque(style->lower_wave_color) ||
        !color_valid_opaque(style->wave_highlight_color))
        return HIOS_GFX_BAD_ARGUMENT;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_wallpaper_render_region(
    hios_gfx_surface_t *surface,
    const hios_gfx_wallpaper_style_t *style,
    uint32_t region_x, uint32_t region_y,
    uint32_t region_width, uint32_t region_height)
{
    if (surface == NULL || surface->pixels == NULL || style == NULL)
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_surface_t checked;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &checked, surface->width, surface->height,
        surface->stride_pixels, surface->format,
        surface->pixels, surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;
    status = style_validate(style);
    if (status != HIOS_GFX_OK) return status;
    if (region_x > surface->width || region_y > surface->height ||
        region_width > surface->width - region_x ||
        region_height > surface->height - region_y)
        return HIOS_GFX_BAD_GEOMETRY;
    if (region_width == 0u || region_height == 0u) return HIOS_GFX_OK;
    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (ranges_overlap(surface, sizeof(*surface), surface->pixels, surface_bytes) ||
        ranges_overlap(surface, sizeof(*surface), style, sizeof(*style)) ||
        ranges_overlap(surface->pixels, surface_bytes, style, sizeof(*style)))
        return HIOS_GFX_BAD_ARGUMENT;
    if (surface->width < 32u || surface->height < 32u ||
        surface->width > HIOS_GFX_MAX_DIMENSION ||
        surface->height > HIOS_GFX_MAX_DIMENSION)
        return HIOS_GFX_BAD_GEOMETRY;

    const int32_t width = (int32_t)surface->width;
    const int32_t height = (int32_t)surface->height;
    const int32_t left_cx = width * 28 / 100;
    const int32_t left_cy = height * 66 / 100;
    const int32_t right_cx = width * 76 / 100;
    const int32_t right_cy = height * 60 / 100;
    const int32_t horizon_cx = width * 54 / 100;
    const int32_t horizon_cy = height * 74 / 100;
    const int32_t left_rx = width * 43 / 100 + 1;
    const int32_t left_ry = height * 42 / 100 + 1;
    const int32_t right_rx = width * 38 / 100 + 1;
    const int32_t right_ry = height * 38 / 100 + 1;
    const int32_t horizon_rx = width * 64 / 100 + 1;
    const int32_t horizon_ry = height * 24 / 100 + 1;
    const int32_t upper_thickness = height / 18 > 5 ? height / 18 : 5;
    const int32_t lower_thickness = height / 13 > 7 ? height / 13 : 7;
    const int32_t highlight_thickness =
        height / 120 > 1 ? height / 120 : 1;

    for (int32_t y = (int32_t)region_y;
         y < (int32_t)(region_y + region_height); ++y) {
        const uint32_t vertical = (uint32_t)((int64_t)y * 1024 /
                                              (height - 1));
        const uint32_t base = vertical < 512u
            ? interpolate_color(style->top_color, style->middle_color,
                                vertical * 2u)
            : interpolate_color(style->middle_color, style->bottom_color,
                                (vertical - 512u) * 2u);
        for (int32_t x = (int32_t)region_x;
             x < (int32_t)(region_x + region_width); ++x) {
            uint32_t pixel = base;
            const uint32_t left_coverage =
                radial_coverage(x, y, left_cx, left_cy, left_rx, left_ry);
            const uint32_t right_coverage =
                radial_coverage(x, y, right_cx, right_cy, right_rx, right_ry);
            const uint32_t horizon_coverage =
                radial_coverage(x, y, horizon_cx, horizon_cy,
                                horizon_rx, horizon_ry);
            const uint32_t left_alpha =
                style->left_glow_strength * left_coverage / 1024u;
            const uint32_t right_alpha =
                style->right_glow_strength * right_coverage / 1024u;
            const uint32_t horizon_alpha =
                style->horizon_glow_strength * horizon_coverage / 1024u;
            pixel = blend_opaque(pixel, style->left_glow_color, left_alpha);
            pixel = blend_opaque(pixel, style->right_glow_color, right_alpha);
            pixel = blend_opaque(pixel, style->horizon_glow_color, horizon_alpha);

            const int32_t upper_y = curve_y(
                x, width, height, 72u, 16u, 26u);
            const int32_t lower_y = curve_y(
                x, width, height, 88u, 11u, 34u);
            const int32_t upper_distance =
                y >= upper_y ? y - upper_y : upper_y - y;
            const int32_t lower_distance =
                y >= lower_y ? y - lower_y : lower_y - y;
            const int32_t highlight_distance = upper_distance;
            const uint32_t upper_alpha = band_alpha(
                upper_distance, upper_thickness,
                style->upper_wave_strength);
            const uint32_t lower_alpha = band_alpha(
                lower_distance, lower_thickness,
                style->lower_wave_strength);
            if (upper_alpha != 0u)
                pixel = blend_opaque(pixel, style->upper_wave_color, upper_alpha);
            if (lower_alpha != 0u)
                pixel = blend_opaque(pixel, style->lower_wave_color, lower_alpha);
            if (highlight_distance < highlight_thickness) {
                const uint32_t alpha = style->highlight_strength *
                    (uint32_t)(highlight_thickness - highlight_distance) /
                    (uint32_t)highlight_thickness;
                pixel = blend_opaque(
                    pixel, style->wave_highlight_color, alpha);
            }

            const size_t index =
                (size_t)(uint32_t)y * surface->stride_pixels + (uint32_t)x;
            surface->pixels[index] = pixel;
        }
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_wallpaper_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_wallpaper_style_t *style)
{
    if (surface == NULL) return HIOS_GFX_BAD_ARGUMENT;
    return hios_gfx_wallpaper_render_region(
        surface, style, 0u, 0u, surface->width, surface->height);
}
