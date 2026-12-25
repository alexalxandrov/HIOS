/* HIOS dark Liquid Glass window chrome. SPDX-License-Identifier: MIT. */
#include "hios_gfx_window_chrome.h"

#include <limits.h>
#include <stdint.h>

const hios_gfx_window_chrome_style_t HIOS_GFX_WINDOW_CHROME_DARK = {
    .glass = &HIOS_GFX_GLASS_DARK_PANEL,
    .close_color = HIOS_GFX_THEME_WINDOW_CLOSE_COLOR,
    .minimize_color = HIOS_GFX_THEME_WINDOW_MINIMIZE_COLOR,
    .maximize_color = HIOS_GFX_THEME_WINDOW_MAXIMIZE_COLOR,
    .control_border_color = HIOS_GFX_THEME_GLASS_BORDER,
    .title_color = HIOS_GFX_THEME_WINDOW_TITLE_COLOR,
    .separator_color = HIOS_GFX_THEME_WINDOW_SEPARATOR_COLOR,
    .titlebar_height = HIOS_GFX_THEME_WINDOW_TITLEBAR_HEIGHT,
    .control_diameter = HIOS_GFX_THEME_WINDOW_CONTROL_DIAMETER,
    .control_border_diameter = HIOS_GFX_THEME_WINDOW_CONTROL_BORDER_DIAMETER,
    .control_first_center_x = HIOS_GFX_THEME_WINDOW_CONTROL_FIRST_CENTER_X,
    .control_center_spacing = HIOS_GFX_THEME_WINDOW_CONTROL_CENTER_SPACING,
    .title_left = HIOS_GFX_THEME_WINDOW_TITLE_LEFT,
    .title_baseline = HIOS_GFX_THEME_WINDOW_TITLE_BASELINE,
    .title_right_padding = HIOS_GFX_THEME_WINDOW_TITLE_RIGHT_PADDING,
    .resize_hit_width = HIOS_GFX_THEME_WINDOW_RESIZE_HIT_WIDTH
};

const hios_gfx_window_chrome_style_t HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE = {
    .glass = &HIOS_GFX_GLASS_DARK_PANEL,
    .close_color = HIOS_GFX_THEME_WINDOW_INACTIVE_CONTROL_COLOR,
    .minimize_color = HIOS_GFX_THEME_WINDOW_INACTIVE_CONTROL_COLOR,
    .maximize_color = HIOS_GFX_THEME_WINDOW_INACTIVE_CONTROL_COLOR,
    .control_border_color = HIOS_GFX_THEME_GLASS_BORDER,
    .title_color = HIOS_GFX_THEME_WINDOW_INACTIVE_TITLE_COLOR,
    .separator_color = HIOS_GFX_THEME_WINDOW_SEPARATOR_COLOR,
    .titlebar_height = HIOS_GFX_THEME_WINDOW_TITLEBAR_HEIGHT,
    .control_diameter = HIOS_GFX_THEME_WINDOW_CONTROL_DIAMETER,
    .control_border_diameter = HIOS_GFX_THEME_WINDOW_CONTROL_BORDER_DIAMETER,
    .control_first_center_x = HIOS_GFX_THEME_WINDOW_CONTROL_FIRST_CENTER_X,
    .control_center_spacing = HIOS_GFX_THEME_WINDOW_CONTROL_CENTER_SPACING,
    .title_left = HIOS_GFX_THEME_WINDOW_TITLE_LEFT,
    .title_baseline = HIOS_GFX_THEME_WINDOW_TITLE_BASELINE,
    .title_right_padding = HIOS_GFX_THEME_WINDOW_TITLE_RIGHT_PADDING,
    .resize_hit_width = HIOS_GFX_THEME_WINDOW_RESIZE_HIT_WIDTH
};

static int premultiplied_color_valid(uint32_t color)
{
    const uint32_t alpha = color >> 24;
    return ((color >> 16) & 0xffu) <= alpha &&
        ((color >> 8) & 0xffu) <= alpha &&
        (color & 0xffu) <= alpha;
}

static int chrome_style_valid(const hios_gfx_window_chrome_style_t *style)
{
    if (style == NULL || style->glass == NULL ||
        style->titlebar_height < HIOS_GFX_WINDOW_CHROME_TITLEBAR_MIN_HEIGHT ||
        style->control_diameter < 4u ||
        style->control_border_diameter <= style->control_diameter ||
        style->control_border_diameter > style->titlebar_height - 4u ||
        style->control_center_spacing <= style->control_border_diameter ||
        style->title_baseline >= style->titlebar_height ||
        style->title_left <= (uint32_t)style->control_first_center_x +
            2u * style->control_center_spacing +
            style->control_border_diameter / 2u ||
        style->title_right_padding == 0u ||
        style->resize_hit_width == 0u ||
        style->resize_hit_width > 16u)
        return 0;
    return premultiplied_color_valid(style->close_color) &&
        premultiplied_color_valid(style->minimize_color) &&
        premultiplied_color_valid(style->maximize_color) &&
        premultiplied_color_valid(style->control_border_color) &&
        premultiplied_color_valid(style->title_color) &&
        premultiplied_color_valid(style->separator_color);
}

static uint32_t mul_255(uint32_t a, uint32_t b)
{
    return (a * b + 127u) / 255u;
}

static void blend_pixel(
    hios_gfx_surface_t *surface, int32_t x, int32_t y,
    uint32_t color, uint32_t coverage)
{
    if (coverage == 0u || x < 0 || y < 0 ||
        (uint32_t)x >= surface->width || (uint32_t)y >= surface->height)
        return;
    uint32_t *pixel = &surface->pixels[
        (size_t)(uint32_t)y * surface->stride_pixels + (uint32_t)x];
    const uint32_t source_alpha = mul_255(color >> 24, coverage);
    const uint32_t inverse = 255u - source_alpha;
    const uint32_t source_red = mul_255((color >> 16) & 0xffu, coverage);
    const uint32_t source_green = mul_255((color >> 8) & 0xffu, coverage);
    const uint32_t source_blue = mul_255(color & 0xffu, coverage);
    const uint32_t destination = *pixel;
    const uint32_t destination_alpha = destination >> 24;
    const uint32_t out_alpha = source_alpha +
        mul_255(destination_alpha, inverse);
    const uint32_t out_red = source_red +
        mul_255((destination >> 16) & 0xffu, inverse);
    const uint32_t out_green = source_green +
        mul_255((destination >> 8) & 0xffu, inverse);
    const uint32_t out_blue = source_blue +
        mul_255(destination & 0xffu, inverse);
    *pixel = (out_alpha << 24) | (out_red << 16) |
        (out_green << 8) | out_blue;
}

static void draw_antialiased_circle(
    hios_gfx_surface_t *surface, int32_t center_x, int32_t center_y,
    uint32_t diameter, uint32_t color)
{
    const int64_t radius8 = (int64_t)diameter * 4;
    const int64_t radius_squared = radius8 * radius8;
    const int32_t radius = (int32_t)((diameter + 1u) / 2u);
    const int32_t x0 = center_x - radius - 1;
    const int32_t y0 = center_y - radius - 1;
    const int32_t x1 = center_x + radius + 1;
    const int32_t y1 = center_y + radius + 1;
    for (int32_t y = y0; y <= y1; ++y) {
        for (int32_t x = x0; x <= x1; ++x) {
            uint32_t covered = 0u;
            for (uint32_t sy = 0u; sy < 4u; ++sy) {
                for (uint32_t sx = 0u; sx < 4u; ++sx) {
                    const int64_t sample_x8 = (int64_t)x * 8 + (int64_t)sx * 2 + 1;
                    const int64_t sample_y8 = (int64_t)y * 8 + (int64_t)sy * 2 + 1;
                    const int64_t center_x8 = (int64_t)center_x * 8 + 4;
                    const int64_t center_y8 = (int64_t)center_y * 8 + 4;
                    const int64_t dx = sample_x8 - center_x8;
                    const int64_t dy = sample_y8 - center_y8;
                    if (dx * dx + dy * dy <= radius_squared) ++covered;
                }
            }
            blend_pixel(surface, x, y, color, (covered * 255u + 8u) / 16u);
        }
    }
}

static int surface_valid(const hios_gfx_surface_t *surface)
{
    hios_gfx_surface_t check;
    if (surface == NULL) return 0;
    return hios_gfx_surface_init(
        &check, surface->width, surface->height, surface->stride_pixels,
        surface->format, surface->pixels, surface->buffer_bytes) == HIOS_GFX_OK;
}

size_t hios_gfx_window_chrome_workspace_bytes(
    const hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t width, int32_t height,
    const hios_gfx_window_chrome_style_t *style)
{
    if (!surface_valid(surface) || !chrome_style_valid(style) ||
        x < 0 || y < 0 || width <= 0 || height < (int32_t)style->titlebar_height ||
        (int64_t)x + width > surface->width ||
        (int64_t)y + style->titlebar_height > surface->height ||
        width < (int32_t)style->title_left + style->title_right_padding + 1)
        return 0u;
    return hios_gfx_blur_workspace_bytes(
        surface, x, y, width, style->titlebar_height,
        style->glass->blur_radius);
}

hios_gfx_status_t hios_gfx_window_chrome_hit_test(
    const hios_gfx_window_chrome_style_t *style,
    int32_t width, int32_t height, int32_t local_x, int32_t local_y,
    hios_gfx_window_chrome_hit_t *hit_out)
{
    if (!chrome_style_valid(style) || hit_out == NULL ||
        width <= 0 || height < (int32_t)style->titlebar_height ||
        width < (int32_t)style->title_left + style->title_right_padding + 1)
        return HIOS_GFX_BAD_ARGUMENT;

    *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_NONE;
    if (local_x < 0 || local_y < 0 ||
        local_x >= width || local_y >= height)
        return HIOS_GFX_OK;

    if (local_y >= (int32_t)style->titlebar_height) {
        const int left_edge = local_x < (int32_t)style->resize_hit_width;
        const int right_edge = local_x >= width - (int32_t)style->resize_hit_width;
        const int bottom_edge = local_y >= height - (int32_t)style->resize_hit_width;
        if (bottom_edge && left_edge)
            *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_LEFT;
        else if (bottom_edge && right_edge)
            *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_RIGHT;
        else if (bottom_edge)
            *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM;
        else if (left_edge)
            *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_LEFT;
        else if (right_edge)
            *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_RIGHT;
        return HIOS_GFX_OK;
    }

    const int64_t hit_radius =
        ((int64_t)style->control_border_diameter +
         2 * HIOS_GFX_THEME_WINDOW_CONTROL_HIT_PADDING) / 2;
    const int64_t hit_radius_squared = hit_radius * hit_radius;
    const int64_t center_y = style->titlebar_height / 2u;
    int64_t best_distance = INT64_MAX;
    int32_t best_control = -1;

    for (int32_t i = 0; i < 3; ++i) {
        const int64_t center_x = (int64_t)style->control_first_center_x +
            (int64_t)i * style->control_center_spacing;
        const int64_t dx = (int64_t)local_x - center_x;
        const int64_t dy = (int64_t)local_y - center_y;
        if (dx < -hit_radius || dx > hit_radius ||
            dy < -hit_radius || dy > hit_radius)
            continue;
        const int64_t distance = dx * dx + dy * dy;
        if (distance <= hit_radius_squared && distance < best_distance) {
            best_distance = distance;
            best_control = i;
        }
    }

    if (best_control == 0)
        *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_CLOSE;
    else if (best_control == 1)
        *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_MINIMIZE;
    else if (best_control == 2)
        *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_ZOOM;
    else
        *hit_out = HIOS_GFX_WINDOW_CHROME_HIT_TITLEBAR;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_draw_window_chrome(
    hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t width, int32_t height,
    const hios_gfx_font_t *font,
    const uint32_t *title_codepoints, size_t title_count,
    const hios_gfx_window_chrome_style_t *style,
    void *workspace, size_t workspace_bytes)
{
    if (!surface_valid(surface) || !chrome_style_valid(style) ||
        x < 0 || y < 0 || width <= 0 || height < (int32_t)style->titlebar_height ||
        (int64_t)x + width > surface->width ||
        (int64_t)y + style->titlebar_height > surface->height ||
        width < (int32_t)style->title_left + style->title_right_padding + 1 ||
        title_count > HIOS_GFX_MAX_TEXT_CODEPOINTS ||
        (title_count != 0u && (font == NULL || title_codepoints == NULL)))
        return HIOS_GFX_BAD_ARGUMENT;

    /*
     * Validate the complete title before touching the target surface. Drawing
     * into a one-pixel scratch surface at an off-screen pen position exercises
     * the shared font/codepoint validator without producing visible pixels.
     */
    if (title_count != 0u) {
        uint32_t scratch_pixel = 0u;
        hios_gfx_surface_t scratch_surface;
        hios_gfx_status_t title_status = hios_gfx_surface_init(
            &scratch_surface, 1u, 1u, 1u,
            HIOS_GFX_ARGB8888_PREMULTIPLIED,
            &scratch_pixel, sizeof(scratch_pixel));
        if (title_status != HIOS_GFX_OK) return title_status;
        int32_t scratch_pen_x = 0, scratch_pen_y = 0;
        title_status = hios_gfx_draw_text(
            &scratch_surface, font, title_codepoints, title_count,
            100000, 100000, style->title_color,
            &scratch_pen_x, &scratch_pen_y);
        if (title_status != HIOS_GFX_OK) return title_status;
    }

    const size_t required = hios_gfx_window_chrome_workspace_bytes(
        surface, x, y, width, height, style);
    if (required != 0u && (workspace == NULL || workspace_bytes < required))
        return HIOS_GFX_BUFFER_TOO_SMALL;
    if (required == 0u && style->glass->blur_radius != 0u)
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_status_t status = hios_gfx_draw_glass_panel(
        surface, x, y, width, style->titlebar_height, style->glass,
        workspace, workspace_bytes);
    if (status != HIOS_GFX_OK) return status;

    const int32_t center_y = y + style->titlebar_height / 2;
    const uint32_t colors[3] = {
        style->close_color, style->minimize_color, style->maximize_color
    };
    for (uint32_t i = 0u; i < 3u; ++i) {
        const int32_t center_x = x + style->control_first_center_x +
            (int32_t)(i * style->control_center_spacing);
        draw_antialiased_circle(surface, center_x, center_y,
            style->control_border_diameter, style->control_border_color);
        draw_antialiased_circle(surface, center_x, center_y,
            style->control_diameter, colors[i]);
    }

    status = hios_gfx_fill_rect(
        surface, x, y + style->titlebar_height - 1, width, 1,
        style->separator_color);
    if (status != HIOS_GFX_OK) return status;

    if (title_count != 0u) {
        const size_t offset_pixels = (size_t)(uint32_t)y *
            surface->stride_pixels + (uint32_t)(x + style->title_left);
        if (offset_pixels > SIZE_MAX / sizeof(uint32_t))
            return HIOS_GFX_BAD_GEOMETRY;
        const size_t offset_bytes = offset_pixels * sizeof(uint32_t);
        if (offset_bytes > surface->buffer_bytes)
            return HIOS_GFX_BUFFER_TOO_SMALL;
        hios_gfx_surface_t title_view;
        const uint32_t view_width = (uint32_t)(width -
            style->title_left - style->title_right_padding);
        status = hios_gfx_surface_init(
            &title_view, view_width, style->titlebar_height,
            surface->stride_pixels, surface->format,
            surface->pixels + offset_pixels,
            surface->buffer_bytes - offset_bytes);
        if (status != HIOS_GFX_OK) return status;
        int32_t pen_x = 0, pen_y = 0;
        status = hios_gfx_draw_text(
            &title_view, font, title_codepoints, title_count,
            0, style->title_baseline, style->title_color, &pen_x, &pen_y);
        if (status != HIOS_GFX_OK) return status;
    }
    return HIOS_GFX_OK;
}
