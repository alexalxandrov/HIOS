/* Shared HIOS vector icon renderer. SPDX-License-Identifier: MIT. */
#include "hios_gfx_icon.h"

#include <limits.h>
#include <stdint.h>

#define HIOS_GFX_ICON_MAX_POINTS 24u

typedef struct {
    int16_t x;
    int16_t y;
} hios_gfx_icon_point_t;

static int color_valid(uint32_t color)
{
    const uint32_t alpha = color >> 24;
    return ((color >> 16) & 0xffu) <= alpha &&
        ((color >> 8) & 0xffu) <= alpha &&
        (color & 0xffu) <= alpha;
}

static hios_gfx_status_t draw_polygon(
    hios_gfx_surface_t *surface, int32_t tile_x, int32_t tile_y,
    int32_t size, const hios_gfx_icon_point_t *local_points,
    size_t point_count, uint32_t color,
    int64_t *workspace, size_t workspace_bytes)
{
    if (surface == NULL || local_points == NULL || workspace == NULL ||
        point_count < 3u || point_count > HIOS_GFX_ICON_MAX_POINTS)
        return HIOS_GFX_BAD_ARGUMENT;
    const size_t required = hios_gfx_polygon_workspace_bytes(point_count);
    if (required == 0u || workspace_bytes < required)
        return HIOS_GFX_BUFFER_TOO_SMALL;

    hios_gfx_point_16_16_t points[HIOS_GFX_ICON_MAX_POINTS];
    for (size_t i = 0u; i < point_count; ++i) {
        const int64_t x = (int64_t)tile_x * 65536 +
            ((int64_t)local_points[i].x * size * 65536) / 56;
        const int64_t y = (int64_t)tile_y * 65536 +
            ((int64_t)local_points[i].y * size * 65536) / 56;
        if (x < INT32_MIN || x > INT32_MAX ||
            y < INT32_MIN || y > INT32_MAX)
            return HIOS_GFX_BAD_GEOMETRY;
        points[i].x_16_16 = (int32_t)x;
        points[i].y_16_16 = (int32_t)y;
    }
    return hios_gfx_fill_polygon_aa(
        surface, points, point_count, color,
        workspace, workspace_bytes);
}

static hios_gfx_status_t draw_round_rect(
    hios_gfx_surface_t *surface, int32_t x, int32_t y, int32_t size,
    int16_t left, int16_t top, int16_t width, int16_t height,
    int16_t radius, uint32_t color,
    int64_t *workspace, size_t workspace_bytes)
{
    if (width <= 0 || height <= 0 || radius <= 0 ||
        radius * 2 > width || radius * 2 > height)
        return HIOS_GFX_BAD_GEOMETRY;
    const hios_gfx_icon_point_t points[8] = {
        { (int16_t)(left + radius), top },
        { (int16_t)(left + width - radius), top },
        { (int16_t)(left + width), (int16_t)(top + radius) },
        { (int16_t)(left + width), (int16_t)(top + height - radius) },
        { (int16_t)(left + width - radius), (int16_t)(top + height) },
        { (int16_t)(left + radius), (int16_t)(top + height) },
        { left, (int16_t)(top + height - radius) },
        { left, (int16_t)(top + radius) }
    };
    return draw_polygon(
        surface, x, y, size, points, 8u, color,
        workspace, workspace_bytes);
}

static hios_gfx_status_t draw_ellipse(
    hios_gfx_surface_t *surface, int32_t x, int32_t y, int32_t size,
    int16_t center_x, int16_t center_y,
    int16_t radius_x, int16_t radius_y, uint32_t color,
    int64_t *workspace, size_t workspace_bytes)
{
    static const int16_t unit_circle[16][2] = {
        { 256, 0 }, { 237, 98 }, { 181, 181 }, { 98, 237 },
        { 0, 256 }, { -98, 237 }, { -181, 181 }, { -237, 98 },
        { -256, 0 }, { -237, -98 }, { -181, -181 }, { -98, -237 },
        { 0, -256 }, { 98, -237 }, { 181, -181 }, { 237, -98 }
    };
    hios_gfx_icon_point_t points[16];
    for (size_t i = 0u; i < 16u; ++i) {
        points[i].x = (int16_t)(center_x +
            ((int32_t)unit_circle[i][0] * radius_x) / 256);
        points[i].y = (int16_t)(center_y +
            ((int32_t)unit_circle[i][1] * radius_y) / 256);
    }
    return draw_polygon(
        surface, x, y, size, points, 16u, color,
        workspace, workspace_bytes);
}

hios_gfx_status_t hios_gfx_icon_render(
    hios_gfx_surface_t *surface, int32_t x, int32_t y, int32_t size,
    uint8_t icon_kind, uint32_t foreground, uint32_t background)
{
    if (surface == NULL || surface->pixels == NULL ||
        size < 16 || size > 256 ||
        icon_kind < HIOS_GFX_ICON_GRID ||
        icon_kind > HIOS_GFX_ICON_ACTIVITY ||
        !color_valid(foreground) || !color_valid(background))
        return HIOS_GFX_BAD_ARGUMENT;

    int64_t workspace[HIOS_GFX_ICON_MAX_POINTS];
    hios_gfx_status_t status = HIOS_GFX_OK;

    switch (icon_kind) {
    case HIOS_GFX_ICON_GRID:
        for (int16_t row = 0; row < 3; ++row) {
            for (int16_t column = 0; column < 3; ++column) {
                status = draw_round_rect(
                    surface, x, y, size,
                    (int16_t)(10 + column * 13),
                    (int16_t)(10 + row * 13), 8, 8, 2,
                    foreground, workspace, sizeof(workspace));
                if (status != HIOS_GFX_OK) return status;
            }
        }
        return HIOS_GFX_OK;

    case HIOS_GFX_ICON_FILES:
        status = draw_round_rect(
            surface, x, y, size, 8, 10, 23, 13, 3,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_round_rect(
            surface, x, y, size, 7, 17, 42, 30, 4,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        return draw_round_rect(
            surface, x, y, size, 14, 34, 28, 3, 1,
            background, workspace, sizeof(workspace));

    case HIOS_GFX_ICON_BROWSER:
        status = draw_ellipse(
            surface, x, y, size, 28, 28, 21, 21,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_ellipse(
            surface, x, y, size, 28, 28, 17, 17,
            background, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_ellipse(
            surface, x, y, size, 28, 28, 8, 17,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_ellipse(
            surface, x, y, size, 28, 28, 5, 14,
            background, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        return draw_round_rect(
            surface, x, y, size, 9, 26, 38, 4, 2,
            foreground, workspace, sizeof(workspace));

    case HIOS_GFX_ICON_TERMINAL: {
        const hios_gfx_icon_point_t chevron[] = {
            { 16, 20 }, { 20, 17 }, { 29, 28 },
            { 20, 39 }, { 16, 36 }, { 23, 28 }
        };
        status = draw_round_rect(
            surface, x, y, size, 6, 8, 44, 40, 6,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_round_rect(
            surface, x, y, size, 10, 12, 36, 32, 3,
            background, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_polygon(
            surface, x, y, size, chevron,
            sizeof(chevron) / sizeof(chevron[0]), foreground,
            workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        return draw_round_rect(
            surface, x, y, size, 31, 34, 12, 4, 2,
            foreground, workspace, sizeof(workspace));
    }

    case HIOS_GFX_ICON_SETTINGS: {
        const hios_gfx_icon_point_t gear[] = {
            { 28, 4 }, { 33, 11 }, { 40, 8 }, { 43, 16 },
            { 51, 18 }, { 46, 25 }, { 52, 31 }, { 44, 35 },
            { 47, 43 }, { 38, 43 }, { 34, 51 }, { 28, 45 },
            { 21, 51 }, { 18, 43 }, { 9, 44 }, { 12, 35 },
            { 4, 31 }, { 10, 25 }, { 5, 18 }, { 14, 16 },
            { 17, 8 }, { 24, 11 }
        };
        status = draw_polygon(
            surface, x, y, size, gear,
            sizeof(gear) / sizeof(gear[0]), foreground,
            workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        return draw_ellipse(
            surface, x, y, size, 28, 28, 8, 8,
            background, workspace, sizeof(workspace));
    }

    case HIOS_GFX_ICON_TRASH: {
        const hios_gfx_icon_point_t body[] = {
            { 14, 19 }, { 42, 19 }, { 38, 48 }, { 18, 48 }
        };
        status = draw_round_rect(
            surface, x, y, size, 23, 7, 10, 4, 2,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_round_rect(
            surface, x, y, size, 11, 13, 34, 4, 2,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_polygon(
            surface, x, y, size, body,
            sizeof(body) / sizeof(body[0]), foreground,
            workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        for (int16_t slot = 0; slot < 3; ++slot) {
            status = draw_round_rect(
                surface, x, y, size, (int16_t)(21 + slot * 7),
                23, 3, 18, 1, background,
                workspace, sizeof(workspace));
            if (status != HIOS_GFX_OK) return status;
        }
        return HIOS_GFX_OK;
    }

    case HIOS_GFX_ICON_SEARCH: {
        const hios_gfx_icon_point_t handle[] = {
            { 31, 31 }, { 35, 31 }, { 47, 43 },
            { 43, 47 }, { 31, 35 }
        };
        status = draw_ellipse(
            surface, x, y, size, 23, 23, 15, 15,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_ellipse(
            surface, x, y, size, 23, 23, 11, 11,
            background, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        return draw_polygon(
            surface, x, y, size, handle,
            sizeof(handle) / sizeof(handle[0]), foreground,
            workspace, sizeof(workspace));
    }

    case HIOS_GFX_ICON_ACTIVITY: {
        const hios_gfx_icon_point_t pulse[] = {
            { 8, 28 }, { 17, 28 }, { 22, 15 }, { 27, 40 },
            { 32, 22 }, { 37, 28 }, { 48, 28 }, { 48, 34 },
            { 34, 34 }, { 32, 29 }, { 27, 49 }, { 22, 27 },
            { 19, 34 }, { 8, 34 }
        };
        status = draw_round_rect(
            surface, x, y, size, 6, 8, 44, 40, 6,
            foreground, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        status = draw_round_rect(
            surface, x, y, size, 10, 12, 36, 32, 3,
            background, workspace, sizeof(workspace));
        if (status != HIOS_GFX_OK) return status;
        return draw_polygon(
            surface, x, y, size, pulse,
            sizeof(pulse) / sizeof(pulse[0]), foreground,
            workspace, sizeof(workspace));
    }

    default:
        return HIOS_GFX_BAD_ARGUMENT;
    }
}


hios_gfx_status_t hios_gfx_icon_palette_for_kind(
    uint8_t icon_kind, uint32_t cutout,
    hios_gfx_icon_palette_t *palette_out)
{
    if (palette_out == NULL || !color_valid(cutout) ||
        icon_kind < HIOS_GFX_ICON_GRID ||
        icon_kind > HIOS_GFX_ICON_ACTIVITY)
        return HIOS_GFX_BAD_ARGUMENT;

    static const uint32_t foregrounds[] = {
        0u, UINT32_C(0xfff4f7ff), UINT32_C(0xfff7fbff),
        UINT32_C(0xffe8f1ff), UINT32_C(0xffffd66b),
        UINT32_C(0xffe8efff), UINT32_C(0xffe7edf5),
        UINT32_C(0xfff5f8ff), UINT32_C(0xffe8fff6)
    };
    static const uint32_t accents[] = {
        0u, UINT32_C(0xff70b7ff), UINT32_C(0xff63d5ff),
        UINT32_C(0xff71e0b2), UINT32_C(0xffffa94d),
        UINT32_C(0xff8db7ff), UINT32_C(0xffaab7c9),
        UINT32_C(0xff8ac8ff), UINT32_C(0xff61dfc0)
    };
    hios_gfx_icon_palette_t candidate = {
        .foreground = foregrounds[icon_kind],
        .cutout = cutout,
        .accent = accents[icon_kind]
    };
    *palette_out = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_icon_render_layered(
    hios_gfx_surface_t *surface, int32_t x, int32_t y, int32_t size,
    uint8_t icon_kind, const hios_gfx_icon_palette_t *palette)
{
    if (palette == NULL || !color_valid(palette->foreground) ||
        !color_valid(palette->cutout) || !color_valid(palette->accent))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_status_t status = hios_gfx_icon_render(
        surface, x, y, size, icon_kind,
        palette->foreground, palette->cutout);
    if (status != HIOS_GFX_OK) return status;

    /*
     * Each glyph gets a highlight that follows its own silhouette.  Keep
     * these small, opaque accents inside the existing vector geometry: this
     * adds material separation without gradients, heap use or extra passes
     * over the full icon tile.
     */
    static const hios_gfx_icon_point_t grid_glint[] = {
        { 10, 10 }, { 18, 10 }, { 18, 12 }, { 10, 12 }
    };
    static const hios_gfx_icon_point_t browser_glint[] = {
        { 16, 13 }, { 21, 10 }, { 29, 9 }, { 35, 11 },
        { 29, 13 }, { 22, 13 }
    };
    static const hios_gfx_icon_point_t terminal_glint[] = {
        { 16, 20 }, { 19, 18 }, { 25, 25 }, { 22, 27 }
    };
    static const hios_gfx_icon_point_t files_glint[] = {
        { 12, 12 }, { 25, 12 }, { 23, 14 }, { 12, 14 }
    };
    static const hios_gfx_icon_point_t settings_glint[] = {
        { 24, 7 }, { 28, 5 }, { 32, 10 }, { 30, 15 },
        { 27, 13 }, { 25, 10 }
    };
    static const hios_gfx_icon_point_t trash_glint[] = {
        { 14, 15 }, { 42, 15 }, { 40, 17 }, { 15, 17 }
    };
    static const hios_gfx_icon_point_t search_glint[] = {
        { 15, 16 }, { 19, 12 }, { 24, 12 }, { 19, 14 }
    };
    static const hios_gfx_icon_point_t activity_glint[] = {
        { 22, 23 }, { 25, 22 }, { 29, 31 }, { 26, 33 }
    };

    const hios_gfx_icon_point_t *accent_points = NULL;
    size_t accent_count = 0u;
    switch (icon_kind) {
    case HIOS_GFX_ICON_GRID:
        accent_points = grid_glint;
        accent_count = sizeof(grid_glint) / sizeof(grid_glint[0]);
        break;
    case HIOS_GFX_ICON_BROWSER:
        accent_points = browser_glint;
        accent_count = sizeof(browser_glint) / sizeof(browser_glint[0]);
        break;
    case HIOS_GFX_ICON_TERMINAL:
        accent_points = terminal_glint;
        accent_count = sizeof(terminal_glint) / sizeof(terminal_glint[0]);
        break;
    case HIOS_GFX_ICON_FILES:
        accent_points = files_glint;
        accent_count = sizeof(files_glint) / sizeof(files_glint[0]);
        break;
    case HIOS_GFX_ICON_SETTINGS:
        accent_points = settings_glint;
        accent_count = sizeof(settings_glint) / sizeof(settings_glint[0]);
        break;
    case HIOS_GFX_ICON_TRASH:
        accent_points = trash_glint;
        accent_count = sizeof(trash_glint) / sizeof(trash_glint[0]);
        break;
    case HIOS_GFX_ICON_SEARCH:
        accent_points = search_glint;
        accent_count = sizeof(search_glint) / sizeof(search_glint[0]);
        break;
    case HIOS_GFX_ICON_ACTIVITY:
        accent_points = activity_glint;
        accent_count = sizeof(activity_glint) / sizeof(activity_glint[0]);
        break;
    default:
        return HIOS_GFX_BAD_ARGUMENT;
    }

    int64_t workspace[HIOS_GFX_ICON_MAX_POINTS];
    return draw_polygon(surface, x, y, size, accent_points,
        accent_count, palette->accent, workspace, sizeof(workspace));
}
