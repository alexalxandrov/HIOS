/* HIOS dark desktop Dock renderer. SPDX-License-Identifier: MIT. */
#include "hios_gfx_dock.h"

#include <limits.h>
#include <string.h>

static const hios_gfx_glass_style_t HIOS_GFX_DOCK_GLASS_DARK = {
    .tint = HIOS_GFX_THEME_DOCK_GLASS_TINT,
    .border = HIOS_GFX_THEME_DOCK_GLASS_BORDER,
    .reflection = HIOS_GFX_THEME_DOCK_GLASS_REFLECTION,
    .corner_radius = HIOS_GFX_THEME_DOCK_GLASS_CORNER_RADIUS,
    .reflection_height = HIOS_GFX_THEME_DOCK_GLASS_REFLECTION_HEIGHT,
    .blur_radius = HIOS_GFX_THEME_DOCK_GLASS_BLUR_RADIUS,
    .reserved = { 0u, 0u, 0u }
};

const hios_gfx_dock_style_t HIOS_GFX_DOCK_DARK = {
    .panel = &HIOS_GFX_DOCK_GLASS_DARK,
    .icon_size = HIOS_GFX_THEME_DOCK_ICON_SIZE,
    .min_icon_size = HIOS_GFX_THEME_DOCK_MIN_ICON_SIZE,
    .max_width = HIOS_GFX_THEME_DOCK_MAX_WIDTH,
    .gap = HIOS_GFX_THEME_DOCK_ITEM_GAP,
    .horizontal_padding = HIOS_GFX_THEME_DOCK_HORIZONTAL_PADDING,
    .vertical_padding = HIOS_GFX_THEME_DOCK_VERTICAL_PADDING,
    .bottom_margin = HIOS_GFX_THEME_DOCK_BOTTOM_MARGIN,
    .side_margin = HIOS_GFX_THEME_DOCK_SIDE_MARGIN,
    .tile_radius = HIOS_GFX_THEME_DOCK_TILE_RADIUS,
    .tile_reflection_height = HIOS_GFX_THEME_DOCK_TILE_REFLECTION_HEIGHT,
    .indicator_gap = HIOS_GFX_THEME_DOCK_INDICATOR_GAP,
    .indicator_width = HIOS_GFX_THEME_DOCK_INDICATOR_WIDTH,
    .indicator_height = HIOS_GFX_THEME_DOCK_INDICATOR_HEIGHT,
    .separator_width = HIOS_GFX_THEME_DOCK_SEPARATOR_WIDTH,
    .tile_border_color = HIOS_GFX_THEME_DOCK_TILE_BORDER,
    .tile_reflection_color = HIOS_GFX_THEME_DOCK_TILE_REFLECTION,
    .running_indicator_color = HIOS_GFX_THEME_DOCK_RUNNING_INDICATOR,
    .separator_color = HIOS_GFX_THEME_DOCK_SEPARATOR_COLOR
};

static int premultiplied_color_valid(uint32_t color)
{
    const uint32_t alpha = color >> 24;
    return ((color >> 16) & 0xffu) <= alpha &&
        ((color >> 8) & 0xffu) <= alpha &&
        (color & 0xffu) <= alpha;
}

static int ranges_overlap(
    const void *left, size_t left_bytes, const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b) return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static int icon_kind_valid(uint8_t icon_kind)
{
    return icon_kind >= HIOS_GFX_DOCK_ICON_GRID &&
        icon_kind <= HIOS_GFX_DOCK_ICON_TRASH;
}

static hios_gfx_status_t dock_validate(const hios_gfx_dock_t *dock)
{
    if (dock == NULL || dock->magic != HIOS_GFX_DOCK_MAGIC ||
        dock->count == 0u || dock->count > HIOS_GFX_DOCK_MAX_ITEMS)
        return HIOS_GFX_BAD_ARGUMENT;

    uint32_t app_count = 0u;
    for (uint32_t i = 0u; i < dock->count; ++i) {
        const hios_gfx_dock_item_t *item = &dock->items[i];
        if (item->reserved[0] != 0u || item->reserved[1] != 0u ||
            item->reserved[2] != 0u ||
            (item->flags & ~(HIOS_GFX_DOCK_ITEM_RUNNING |
                             HIOS_GFX_DOCK_ITEM_SEPARATOR)) != 0u)
            return HIOS_GFX_CORRUPT_STATE;

        if ((item->flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) != 0u) {
            if (item->flags != HIOS_GFX_DOCK_ITEM_SEPARATOR ||
                item->app_id != 0u || item->tile_color != 0u ||
                item->glyph_color != 0u || item->icon_kind != 0u ||
                i == 0u || i + 1u == dock->count ||
                (dock->items[i - 1u].flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) != 0u)
                return HIOS_GFX_CORRUPT_STATE;
            continue;
        }

        if (item->app_id == 0u || !icon_kind_valid(item->icon_kind) ||
            !premultiplied_color_valid(item->tile_color) ||
            !premultiplied_color_valid(item->glyph_color))
            return HIOS_GFX_CORRUPT_STATE;
        ++app_count;
        for (uint32_t j = 0u; j < i; ++j) {
            if ((dock->items[j].flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) == 0u &&
                dock->items[j].app_id == item->app_id)
                return HIOS_GFX_CORRUPT_STATE;
        }
    }
    if (dock->hovered_app_id != 0u) {
        int hovered_found = 0;
        for (uint32_t i = 0u; i < dock->count; ++i) {
            if ((dock->items[i].flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) == 0u &&
                dock->items[i].app_id == dock->hovered_app_id) {
                hovered_found = 1;
                break;
            }
        }
        if (!hovered_found) return HIOS_GFX_CORRUPT_STATE;
    }
    return app_count != 0u ? HIOS_GFX_OK : HIOS_GFX_CORRUPT_STATE;
}

static hios_gfx_status_t dock_style_validate(
    const hios_gfx_dock_style_t *style)
{
    if (style == NULL || style->panel == NULL ||
        style->icon_size < style->min_icon_size ||
        style->min_icon_size < 24u ||
        style->max_width == 0u ||
        style->horizontal_padding == 0u ||
        style->vertical_padding == 0u ||
        style->side_margin == 0u ||
        style->tile_radius == 0u ||
        style->tile_reflection_height == 0u ||
        style->indicator_gap == 0u ||
        style->indicator_width == 0u ||
        style->indicator_height == 0u ||
        style->separator_width == 0u ||
        style->tile_radius > style->min_icon_size / 2u ||
        style->indicator_width > style->min_icon_size ||
        style->tile_reflection_height > style->min_icon_size ||
        style->panel->blur_radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS ||
        style->panel->reflection_height == 0u ||
        style->panel->reserved[0] != 0u ||
        style->panel->reserved[1] != 0u ||
        style->panel->reserved[2] != 0u ||
        !premultiplied_color_valid(style->panel->tint) ||
        !premultiplied_color_valid(style->panel->border) ||
        !premultiplied_color_valid(style->panel->reflection) ||
        !premultiplied_color_valid(style->tile_border_color) ||
        !premultiplied_color_valid(style->tile_reflection_color) ||
        !premultiplied_color_valid(style->running_indicator_color) ||
        !premultiplied_color_valid(style->separator_color))
        return HIOS_GFX_BAD_ARGUMENT;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_dock_init(
    hios_gfx_dock_t *dock, const hios_gfx_dock_item_t *items,
    size_t item_count)
{
    if (dock == NULL || items == NULL || item_count == 0u ||
        item_count > HIOS_GFX_DOCK_MAX_ITEMS ||
        ranges_overlap(dock, sizeof(*dock), items,
                       item_count * sizeof(items[0])))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_dock_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = HIOS_GFX_DOCK_MAGIC;
    candidate.count = (uint32_t)item_count;
    memcpy(candidate.items, items, item_count * sizeof(items[0]));

    hios_gfx_status_t status = dock_validate(&candidate);
    if (status != HIOS_GFX_OK) return status;
    *dock = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_dock_set_running(
    hios_gfx_dock_t *dock, uint32_t app_id, int running)
{
    if (dock_validate(dock) != HIOS_GFX_OK || app_id == 0u ||
        (running != 0 && running != 1))
        return HIOS_GFX_BAD_ARGUMENT;

    for (uint32_t i = 0u; i < dock->count; ++i) {
        hios_gfx_dock_item_t *item = &dock->items[i];
        if ((item->flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) == 0u &&
            item->app_id == app_id) {
            if (running)
                item->flags |= HIOS_GFX_DOCK_ITEM_RUNNING;
            else
                item->flags &= ~HIOS_GFX_DOCK_ITEM_RUNNING;
            return HIOS_GFX_OK;
        }
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_dock_set_hovered(
    hios_gfx_dock_t *dock, uint32_t app_id)
{
    if (dock_validate(dock) != HIOS_GFX_OK)
        return HIOS_GFX_BAD_ARGUMENT;
    if (app_id != 0u) {
        int found = 0;
        for (uint32_t i = 0u; i < dock->count; ++i) {
            if ((dock->items[i].flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) == 0u &&
                dock->items[i].app_id == app_id) {
                found = 1;
                break;
            }
        }
        if (!found) return HIOS_GFX_NOT_FOUND;
    }
    dock->hovered_app_id = app_id;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_dock_layout(
    const hios_gfx_dock_t *dock, const hios_gfx_dock_style_t *style,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_dock_layout_t *layout_out)
{
    if (layout_out == NULL ||
        ranges_overlap(layout_out, sizeof(*layout_out), dock, sizeof(*dock)) ||
        ranges_overlap(layout_out, sizeof(*layout_out), style, sizeof(*style)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_status_t status = dock_validate(dock);
    if (status != HIOS_GFX_OK) return status;
    status = dock_style_validate(style);
    if (status != HIOS_GFX_OK) return status;
    if (screen_width == 0u || screen_height == 0u ||
        screen_width > HIOS_GFX_MAX_DIMENSION ||
        screen_height > HIOS_GFX_MAX_DIMENSION ||
        screen_width <= 2u * style->side_margin)
        return HIOS_GFX_BAD_GEOMETRY;

    uint32_t app_count = 0u, separator_count = 0u;
    for (uint32_t i = 0u; i < dock->count; ++i) {
        if ((dock->items[i].flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) != 0u)
            ++separator_count;
        else
            ++app_count;
    }

    const uint32_t available_width =
        screen_width - 2u * style->side_margin < style->max_width
        ? screen_width - 2u * style->side_margin : style->max_width;
    const uint64_t fixed_width =
        2u * (uint64_t)style->horizontal_padding +
        (uint64_t)separator_count * style->separator_width +
        (uint64_t)(dock->count - 1u) * style->gap;
    if (fixed_width >= available_width) return HIOS_GFX_BAD_GEOMETRY;

    uint32_t icon_size = style->icon_size;
    uint64_t required_width = fixed_width + (uint64_t)app_count * icon_size;
    if (required_width > available_width) {
        icon_size = (uint32_t)((available_width - fixed_width) / app_count);
        if (icon_size < style->min_icon_size)
            return HIOS_GFX_BAD_GEOMETRY;
        required_width = fixed_width + (uint64_t)app_count * icon_size;
    }

    const uint64_t dock_height =
        2u * (uint64_t)style->vertical_padding + icon_size +
        style->indicator_gap + style->indicator_height;
    if (dock_height > screen_height ||
        dock_height > HIOS_GFX_MAX_DIMENSION ||
        required_width > INT32_MAX)
        return HIOS_GFX_BAD_GEOMETRY;

    hios_gfx_dock_layout_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.width = (int32_t)required_width;
    candidate.height = (int32_t)dock_height;
    candidate.x = ((int32_t)screen_width - candidate.width) / 2;
    candidate.y = (int32_t)screen_height - (int32_t)style->bottom_margin -
        candidate.height;
    candidate.icon_size = (int32_t)icon_size;
    candidate.count = dock->count;
    if (candidate.x < (int32_t)style->side_margin || candidate.y < 0)
        return HIOS_GFX_BAD_GEOMETRY;

    int32_t cursor = candidate.x + (int32_t)style->horizontal_padding;
    const int32_t icon_y = candidate.y + (int32_t)style->vertical_padding;
    for (uint32_t i = 0u; i < dock->count; ++i) {
        const hios_gfx_dock_item_t *item = &dock->items[i];
        const int32_t item_width =
            (item->flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) != 0u
            ? (int32_t)style->separator_width : (int32_t)icon_size;
        candidate.items[i].x = cursor;
        candidate.items[i].y = icon_y;
        candidate.items[i].width = item_width;
        candidate.items[i].height = (int32_t)icon_size;
        candidate.items[i].app_id = item->app_id;
        candidate.items[i].flags = item->flags;
        cursor += item_width + (int32_t)style->gap;
    }

    *layout_out = candidate;
    return HIOS_GFX_OK;
}

typedef struct {
    int16_t x;
    int16_t y;
} hios_gfx_icon_point_t;

static hios_gfx_status_t draw_icon_polygon(
    hios_gfx_surface_t *surface, int32_t tile_x, int32_t tile_y,
    int32_t icon_size, const hios_gfx_icon_point_t *local_points,
    size_t point_count, uint32_t color,
    void *workspace, size_t workspace_bytes)
{
    if (surface == NULL || local_points == NULL || workspace == NULL ||
        point_count < 3u || point_count > HIOS_GFX_MAX_PATH_POINTS)
        return HIOS_GFX_BAD_ARGUMENT;
    const size_t required = hios_gfx_polygon_workspace_bytes(point_count);
    if (required == 0u || workspace_bytes < required)
        return HIOS_GFX_BUFFER_TOO_SMALL;

    hios_gfx_point_16_16_t points[HIOS_GFX_MAX_PATH_POINTS];
    for (size_t i = 0u; i < point_count; ++i) {
        const int64_t x = ((int64_t)tile_x << 16) +
            ((int64_t)local_points[i].x * icon_size * 65536) / 56;
        const int64_t y = ((int64_t)tile_y << 16) +
            ((int64_t)local_points[i].y * icon_size * 65536) / 56;
        if (x < INT32_MIN || x > INT32_MAX ||
            y < INT32_MIN || y > INT32_MAX)
            return HIOS_GFX_BAD_GEOMETRY;
        points[i].x_16_16 = (int32_t)x;
        points[i].y_16_16 = (int32_t)y;
    }
    return hios_gfx_fill_polygon_aa(
        surface, points, point_count, color, workspace, workspace_bytes);
}

static hios_gfx_status_t draw_icon_round_rect(
    hios_gfx_surface_t *surface, int32_t tile_x, int32_t tile_y,
    int32_t icon_size, int16_t x, int16_t y, int16_t width,
    int16_t height, int16_t radius, uint32_t color,
    void *workspace, size_t workspace_bytes)
{
    if (width <= 0 || height <= 0 || radius < 0 ||
        radius * 2 > width || radius * 2 > height)
        return HIOS_GFX_BAD_GEOMETRY;
    const int16_t points[16][2] = {
        { (int16_t)(x + radius), y },
        { (int16_t)(x + width - radius), y },
        { (int16_t)(x + width - radius / 2), (int16_t)(y + radius / 3) },
        { (int16_t)(x + width), (int16_t)(y + radius) },
        { (int16_t)(x + width), (int16_t)(y + height - radius) },
        { (int16_t)(x + width - radius / 2), (int16_t)(y + height - radius / 3) },
        { (int16_t)(x + width - radius), (int16_t)(y + height) },
        { (int16_t)(x + radius), (int16_t)(y + height) },
        { (int16_t)(x + radius / 2), (int16_t)(y + height - radius / 3) },
        { x, (int16_t)(y + height - radius) },
        { x, (int16_t)(y + radius) },
        { (int16_t)(x + radius / 2), (int16_t)(y + radius / 3) },
        { (int16_t)(x + radius), y },
        { (int16_t)(x + width - radius), y },
        { (int16_t)(x + width), (int16_t)(y + radius) },
        { x, (int16_t)(y + height - radius) }
    };
    hios_gfx_icon_point_t polygon[12];
    for (size_t i = 0u; i < 12u; ++i) {
        polygon[i].x = points[i][0];
        polygon[i].y = points[i][1];
    }
    return draw_icon_polygon(
        surface, tile_x, tile_y, icon_size, polygon, 12u,
        color, workspace, workspace_bytes);
}

static hios_gfx_status_t draw_icon_ellipse(
    hios_gfx_surface_t *surface, int32_t tile_x, int32_t tile_y,
    int32_t icon_size, int16_t center_x, int16_t center_y,
    int16_t radius_x, int16_t radius_y, uint32_t color,
    void *workspace, size_t workspace_bytes)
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
    return draw_icon_polygon(
        surface, tile_x, tile_y, icon_size, points, 16u,
        color, workspace, workspace_bytes);
}

static hios_gfx_status_t draw_icon(
    hios_gfx_surface_t *surface, int32_t tile_x, int32_t tile_y,
    int32_t icon_size, uint8_t icon_kind, uint32_t color,
    uint32_t tile_color, void *workspace, size_t workspace_bytes)
{
    hios_gfx_status_t status = HIOS_GFX_OK;
    switch (icon_kind) {
    case HIOS_GFX_DOCK_ICON_GRID:
        for (int16_t row = 0; row < 3; ++row) {
            for (int16_t column = 0; column < 3; ++column) {
                status = draw_icon_round_rect(
                    surface, tile_x, tile_y, icon_size,
                    (int16_t)(10 + column * 13),
                    (int16_t)(10 + row * 13), 8, 8, 2,
                    color, workspace, workspace_bytes);
                if (status != HIOS_GFX_OK) return status;
            }
        }
        return HIOS_GFX_OK;

    case HIOS_GFX_DOCK_ICON_FILES: {
        const hios_gfx_icon_point_t folder[] = {
            { 7, 15 }, { 7, 12 }, { 10, 9 }, { 23, 9 },
            { 29, 14 }, { 46, 14 }, { 49, 17 }, { 49, 42 },
            { 46, 47 }, { 10, 47 }, { 7, 43 }
        };
        status = draw_icon_polygon(
            surface, tile_x, tile_y, icon_size, folder,
            sizeof(folder) / sizeof(folder[0]), color,
            workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        return draw_icon_round_rect(
            surface, tile_x, tile_y, icon_size,
            14, 32, 28, 3, 1, tile_color, workspace, workspace_bytes);
    }

    case HIOS_GFX_DOCK_ICON_BROWSER:
        status = draw_icon_ellipse(
            surface, tile_x, tile_y, icon_size,
            28, 28, 21, 21, color, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        status = draw_icon_ellipse(
            surface, tile_x, tile_y, icon_size,
            28, 28, 17, 17, tile_color, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        status = draw_icon_ellipse(
            surface, tile_x, tile_y, icon_size,
            28, 28, 8, 17, color, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        status = draw_icon_ellipse(
            surface, tile_x, tile_y, icon_size,
            28, 28, 5, 14, tile_color, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        return draw_icon_round_rect(
            surface, tile_x, tile_y, icon_size,
            9, 26, 38, 4, 2, color, workspace, workspace_bytes);

    case HIOS_GFX_DOCK_ICON_TERMINAL: {
        const hios_gfx_icon_point_t chevron[] = {
            { 16, 20 }, { 20, 17 }, { 29, 28 },
            { 20, 39 }, { 16, 36 }, { 23, 28 }
        };
        status = draw_icon_round_rect(
            surface, tile_x, tile_y, icon_size,
            6, 8, 44, 40, 6, color, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        status = draw_icon_round_rect(
            surface, tile_x, tile_y, icon_size,
            10, 12, 36, 32, 3, tile_color, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        status = draw_icon_polygon(
            surface, tile_x, tile_y, icon_size, chevron,
            sizeof(chevron) / sizeof(chevron[0]), color,
            workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        return draw_icon_round_rect(
            surface, tile_x, tile_y, icon_size,
            31, 34, 12, 4, 2, color, workspace, workspace_bytes);
    }

    case HIOS_GFX_DOCK_ICON_SETTINGS: {
        const hios_gfx_icon_point_t gear[] = {
            { 28, 4 }, { 33, 11 }, { 40, 8 }, { 43, 16 },
            { 51, 18 }, { 46, 25 }, { 52, 31 }, { 44, 35 },
            { 47, 43 }, { 38, 43 }, { 34, 51 }, { 28, 45 },
            { 21, 51 }, { 18, 43 }, { 9, 44 }, { 12, 35 },
            { 4, 31 }, { 10, 25 }, { 5, 18 }, { 14, 16 },
            { 17, 8 }, { 24, 11 }
        };
        status = draw_icon_polygon(
            surface, tile_x, tile_y, icon_size, gear,
            sizeof(gear) / sizeof(gear[0]), color,
            workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        return draw_icon_ellipse(
            surface, tile_x, tile_y, icon_size,
            28, 28, 8, 8, tile_color, workspace, workspace_bytes);
    }

    case HIOS_GFX_DOCK_ICON_TRASH: {
        const hios_gfx_icon_point_t body[] = {
            { 14, 19 }, { 42, 19 }, { 38, 48 }, { 18, 48 }
        };
        status = draw_icon_round_rect(
            surface, tile_x, tile_y, icon_size,
            23, 7, 10, 4, 2, color, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        status = draw_icon_round_rect(
            surface, tile_x, tile_y, icon_size,
            11, 13, 34, 4, 2, color, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        status = draw_icon_polygon(
            surface, tile_x, tile_y, icon_size, body,
            sizeof(body) / sizeof(body[0]), color,
            workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        for (int16_t slot = 0; slot < 3; ++slot) {
            status = draw_icon_round_rect(
                surface, tile_x, tile_y, icon_size,
                (int16_t)(21 + slot * 7), 23, 3, 18, 1,
                tile_color, workspace, workspace_bytes);
            if (status != HIOS_GFX_OK) return status;
        }
        return HIOS_GFX_OK;
    }

    default:
        return HIOS_GFX_CORRUPT_STATE;
    }
}

hios_gfx_status_t hios_gfx_dock_render(
    hios_gfx_surface_t *surface, const hios_gfx_dock_t *dock,
    const hios_gfx_dock_style_t *style,
    void *workspace, size_t workspace_bytes)
{
    int64_t icon_workspace[HIOS_GFX_MAX_PATH_POINTS];
    if (surface == NULL || surface->pixels == NULL ||
        ranges_overlap(surface, sizeof(*surface), dock, sizeof(*dock)) ||
        ranges_overlap(surface, sizeof(*surface), style, sizeof(*style)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_surface_t checked_surface;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &checked_surface, surface->width, surface->height,
        surface->stride_pixels, surface->format,
        surface->pixels, surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_dock_layout_t layout;
    status = hios_gfx_dock_layout(
        dock, style, surface->width, surface->height, &layout);
    if (status != HIOS_GFX_OK) return status;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (ranges_overlap(surface->pixels, surface_bytes, dock, sizeof(*dock)) ||
        ranges_overlap(surface->pixels, surface_bytes, style, sizeof(*style)) ||
        ranges_overlap(surface->pixels, surface_bytes,
                       style->panel, sizeof(*style->panel)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_glass_style_t panel = *style->panel;
    panel.corner_radius = (uint16_t)(layout.height / 2);
    if (panel.corner_radius > (uint32_t)(layout.height / 2) ||
        panel.reflection_height > (uint32_t)layout.height)
        return HIOS_GFX_BAD_GEOMETRY;

    const size_t required = hios_gfx_blur_workspace_bytes(
        surface, layout.x, layout.y, layout.width, layout.height,
        panel.blur_radius);
    if (required != 0u &&
        (workspace == NULL || workspace_bytes < required))
        return HIOS_GFX_BUFFER_TOO_SMALL;
    if (required != 0u &&
        (((uintptr_t)workspace % _Alignof(uint32_t)) != 0u ||
         ranges_overlap(workspace, required, surface, sizeof(*surface)) ||
         ranges_overlap(workspace, required, surface->pixels, surface_bytes) ||
         ranges_overlap(workspace, required, dock, sizeof(*dock)) ||
         ranges_overlap(workspace, required, style, sizeof(*style)) ||
         ranges_overlap(workspace, required, style->panel, sizeof(*style->panel))))
        return HIOS_GFX_BAD_ARGUMENT;

    status = hios_gfx_draw_glass_panel(
        surface, layout.x, layout.y, layout.width, layout.height,
        &panel, workspace, workspace_bytes);
    if (status != HIOS_GFX_OK) return status;

    for (uint32_t i = 0u; i < dock->count; ++i) {
        const hios_gfx_dock_item_t *item = &dock->items[i];
        const int32_t x = layout.items[i].x;
        const int32_t y = layout.items[i].y;
        if ((item->flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) != 0u) {
            const int32_t line_y = y + layout.icon_size / 4;
            const int32_t line_height = layout.icon_size / 2;
            status = hios_gfx_fill_rect(
                surface, x + layout.items[i].width / 2, line_y,
                1, line_height, style->separator_color);
            if (status != HIOS_GFX_OK) return status;
            continue;
        }

        const hios_gfx_glass_style_t tile = {
            .tint = item->tile_color,
            .border = style->tile_border_color,
            .reflection = style->tile_reflection_color,
            .corner_radius = style->tile_radius,
            .reflection_height = style->tile_reflection_height,
            .blur_radius = 0u,
            .reserved = { 0u, 0u, 0u }
        };
        status = hios_gfx_draw_glass_panel(
            surface, x, y, layout.icon_size, layout.icon_size,
            &tile, NULL, 0u);
        if (status != HIOS_GFX_OK) return status;

        status = draw_icon(
            surface, x, y, layout.icon_size,
            item->icon_kind, item->glyph_color, item->tile_color,
            icon_workspace, sizeof(icon_workspace));
        if (status != HIOS_GFX_OK) return status;

        if ((item->flags & HIOS_GFX_DOCK_ITEM_RUNNING) != 0u) {
            const int32_t indicator_x = x +
                (layout.icon_size - style->indicator_width) / 2;
            const int32_t indicator_y = y + layout.icon_size +
                style->indicator_gap;
            status = hios_gfx_fill_rect(
                surface, indicator_x, indicator_y,
                style->indicator_width, style->indicator_height,
                style->running_indicator_color);
            if (status != HIOS_GFX_OK) return status;
        }
    }

    if (dock->hovered_app_id != 0u) {
        for (uint32_t i = 0u; i < dock->count; ++i) {
            const hios_gfx_dock_item_t *item = &dock->items[i];
            if (item->app_id != dock->hovered_app_id ||
                (item->flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) != 0u)
                continue;

            /* Draw the focused icon last so magnification floats above neighbors. */
            const int32_t hover_size = layout.icon_size + 8;
            const int32_t hover_x = layout.items[i].x - 4;
            const int32_t hover_y = layout.items[i].y - 4;
            const hios_gfx_glass_style_t hover_tile = {
                .tint = item->tile_color,
                .border = style->tile_border_color,
                .reflection = style->tile_reflection_color,
                .corner_radius = (uint16_t)(style->tile_radius + 2u),
                .reflection_height = style->tile_reflection_height,
                .blur_radius = 0u,
                .reserved = { 0u, 0u, 0u }
            };
            status = hios_gfx_draw_glass_panel(
                surface, hover_x, hover_y, hover_size, hover_size,
                &hover_tile, NULL, 0u);
            if (status != HIOS_GFX_OK) return status;
            status = draw_icon(
                surface, hover_x, hover_y, hover_size,
                item->icon_kind, item->glyph_color, item->tile_color,
                icon_workspace, sizeof(icon_workspace));
            if (status != HIOS_GFX_OK) return status;
            if ((item->flags & HIOS_GFX_DOCK_ITEM_RUNNING) != 0u) {
                const int32_t indicator_x = hover_x +
                    (hover_size - style->indicator_width) / 2;
                const int32_t indicator_y = hover_y + hover_size +
                    style->indicator_gap;
                status = hios_gfx_fill_rect(
                    surface, indicator_x, indicator_y,
                    style->indicator_width, style->indicator_height,
                    style->running_indicator_color);
                if (status != HIOS_GFX_OK) return status;
            }
            break;
        }
    }

    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_dock_hit_test(
    const hios_gfx_dock_t *dock, const hios_gfx_dock_style_t *style,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y, uint32_t *item_index_out)
{
    if (item_index_out == NULL ||
        ranges_overlap(item_index_out, sizeof(*item_index_out),
                       dock, sizeof(*dock)) ||
        ranges_overlap(item_index_out, sizeof(*item_index_out),
                       style, sizeof(*style)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_dock_layout_t layout;
    hios_gfx_status_t status = hios_gfx_dock_layout(
        dock, style, screen_width, screen_height, &layout);
    if (status != HIOS_GFX_OK) return status;

    *item_index_out = HIOS_GFX_DOCK_NO_ITEM;
    for (uint32_t i = 0u; i < layout.count; ++i) {
        const int64_t left = layout.items[i].x;
        const int64_t top = layout.items[i].y;
        const int64_t right = left + layout.items[i].width;
        const int64_t bottom = top + layout.items[i].height;
        if ((int64_t)screen_x >= left && (int64_t)screen_x < right &&
            (int64_t)screen_y >= top && (int64_t)screen_y < bottom) {
            *item_index_out = i;
            return HIOS_GFX_OK;
        }
    }
    return HIOS_GFX_NOT_FOUND;
}
