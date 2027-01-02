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

#define HIOS_GFX_DOCK_ICON_PATH_MAX_COMMANDS 12u

#define ICON_MOVE(x, y) { \
    HIOS_GFX_PATH_MOVE_TO, (x) * 65536, (y) * 65536, 0, 0, 0, 0 }
#define ICON_LINE(x, y) { \
    HIOS_GFX_PATH_LINE_TO, (x) * 65536, (y) * 65536, 0, 0, 0, 0 }
#define ICON_CUBIC(x1, y1, x2, y2, x3, y3) { \
    HIOS_GFX_PATH_CUBIC_TO, (x1) * 65536, (y1) * 65536, \
    (x2) * 65536, (y2) * 65536, (x3) * 65536, (y3) * 65536 }
#define ICON_CLOSE { HIOS_GFX_PATH_CLOSE, 0, 0, 0, 0, 0, 0 }

static hios_gfx_status_t draw_icon_shape(
    hios_gfx_surface_t *surface, int32_t tile_x, int32_t tile_y,
    int32_t icon_size, const hios_gfx_path_command_t *source,
    size_t command_count, uint32_t color, void *workspace,
    size_t workspace_bytes)
{
    if (source == NULL || command_count < 3u ||
        command_count > HIOS_GFX_DOCK_ICON_PATH_MAX_COMMANDS)
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_path_command_t commands[HIOS_GFX_DOCK_ICON_PATH_MAX_COMMANDS];
    for (size_t i = 0u; i < command_count; ++i) {
        commands[i] = source[i];
        if (source[i].type == HIOS_GFX_PATH_MOVE_TO ||
            source[i].type == HIOS_GFX_PATH_LINE_TO) {
            commands[i].x1_16_16 = (int32_t)(
                ((int64_t)tile_x << 16) +
                (int64_t)source[i].x1_16_16 * icon_size / 64);
            commands[i].y1_16_16 = (int32_t)(
                ((int64_t)tile_y << 16) +
                (int64_t)source[i].y1_16_16 * icon_size / 64);
        } else if (source[i].type == HIOS_GFX_PATH_CUBIC_TO) {
            commands[i].x1_16_16 = (int32_t)(
                ((int64_t)tile_x << 16) +
                (int64_t)source[i].x1_16_16 * icon_size / 64);
            commands[i].y1_16_16 = (int32_t)(
                ((int64_t)tile_y << 16) +
                (int64_t)source[i].y1_16_16 * icon_size / 64);
            commands[i].x2_16_16 = (int32_t)(
                ((int64_t)tile_x << 16) +
                (int64_t)source[i].x2_16_16 * icon_size / 64);
            commands[i].y2_16_16 = (int32_t)(
                ((int64_t)tile_y << 16) +
                (int64_t)source[i].y2_16_16 * icon_size / 64);
            commands[i].x3_16_16 = (int32_t)(
                ((int64_t)tile_x << 16) +
                (int64_t)source[i].x3_16_16 * icon_size / 64);
            commands[i].y3_16_16 = (int32_t)(
                ((int64_t)tile_y << 16) +
                (int64_t)source[i].y3_16_16 * icon_size / 64);
        }
    }
    return hios_gfx_fill_path_aa(
        surface, commands, command_count, color, workspace, workspace_bytes);
}

static hios_gfx_status_t draw_icon(
    hios_gfx_surface_t *surface, int32_t tile_x, int32_t tile_y,
    int32_t icon_size, uint8_t icon_kind, uint32_t color,
    uint32_t tile_color, void *workspace, size_t workspace_bytes)
{
    static const hios_gfx_path_command_t rounded_square[] = {
        ICON_MOVE(18, 8), ICON_CUBIC(12, 8, 8, 12, 8, 18),
        ICON_LINE(8, 46), ICON_CUBIC(8, 52, 12, 56, 18, 56),
        ICON_LINE(46, 56), ICON_CUBIC(52, 56, 56, 52, 56, 46),
        ICON_LINE(56, 18), ICON_CUBIC(56, 12, 52, 8, 46, 8),
        ICON_LINE(18, 8), ICON_CLOSE
    };
    static const hios_gfx_path_command_t circle[] = {
        ICON_MOVE(32, 8), ICON_CUBIC(45, 8, 56, 19, 56, 32),
        ICON_CUBIC(56, 45, 45, 56, 32, 56),
        ICON_CUBIC(19, 56, 8, 45, 8, 32),
        ICON_CUBIC(8, 19, 19, 8, 32, 8), ICON_CLOSE
    };
    static const hios_gfx_path_command_t small_circle[] = {
        ICON_MOVE(32, 23), ICON_CUBIC(37, 23, 41, 27, 41, 32),
        ICON_CUBIC(41, 37, 37, 41, 32, 41),
        ICON_CUBIC(27, 41, 23, 37, 23, 32),
        ICON_CUBIC(23, 27, 27, 23, 32, 23), ICON_CLOSE
    };
    static const hios_gfx_path_command_t folder[] = {
        ICON_MOVE(7, 17), ICON_CUBIC(7, 13, 10, 10, 14, 10),
        ICON_LINE(27, 10), ICON_LINE(33, 17), ICON_LINE(50, 17),
        ICON_CUBIC(54, 17, 57, 20, 57, 24),
        ICON_LINE(53, 48), ICON_CUBIC(52, 52, 49, 55, 45, 55),
        ICON_LINE(13, 55), ICON_CUBIC(9, 55, 6, 52, 7, 48),
        ICON_LINE(7, 17), ICON_CLOSE
    };
    static const hios_gfx_path_command_t gear[] = {
        ICON_MOVE(27, 5), ICON_LINE(37, 5), ICON_LINE(40, 14),
        ICON_LINE(46, 17), ICON_LINE(55, 13), ICON_LINE(60, 22),
        ICON_LINE(53, 29), ICON_LINE(53, 36), ICON_LINE(60, 43),
        ICON_LINE(55, 52), ICON_LINE(45, 49), ICON_LINE(39, 53),
        ICON_LINE(36, 62), ICON_LINE(26, 62), ICON_LINE(23, 53),
        ICON_LINE(17, 49), ICON_LINE(8, 52), ICON_LINE(3, 43),
        ICON_LINE(10, 36), ICON_LINE(10, 29), ICON_LINE(3, 22),
        ICON_LINE(8, 13), ICON_LINE(18, 17), ICON_LINE(23, 14),
        ICON_LINE(27, 5), ICON_CLOSE
    };
    static const hios_gfx_path_command_t trash_body[] = {
        ICON_MOVE(15, 19), ICON_LINE(49, 19), ICON_LINE(45, 55),
        ICON_CUBIC(45, 58, 42, 60, 39, 60), ICON_LINE(25, 60),
        ICON_CUBIC(22, 60, 19, 58, 19, 55), ICON_LINE(15, 19),
        ICON_CLOSE
    };
    static const hios_gfx_path_command_t trash_lid[] = {
        ICON_MOVE(10, 13), ICON_LINE(54, 13), ICON_LINE(54, 18),
        ICON_LINE(10, 18), ICON_CLOSE
    };
    static const hios_gfx_path_command_t trash_handle[] = {
        ICON_MOVE(24, 6), ICON_LINE(40, 6), ICON_LINE(43, 11),
        ICON_LINE(21, 11), ICON_CLOSE
    };

    hios_gfx_status_t status = HIOS_GFX_OK;
    const hios_gfx_path_command_t *path = NULL;
    size_t count = 0u;

#define DRAW_SHAPE(shape, shape_color) do { \
    status = draw_icon_shape(surface, tile_x, tile_y, icon_size, \
        (shape), sizeof(shape) / sizeof((shape)[0]), (shape_color), \
        workspace, workspace_bytes); \
    if (status != HIOS_GFX_OK) return status; \
} while (0)

    switch (icon_kind) {
    case HIOS_GFX_DOCK_ICON_GRID:
        for (uint32_t row = 0u; row < 2u; ++row) {
            for (uint32_t column = 0u; column < 2u; ++column) {
                hios_gfx_path_command_t tile[10];
                memcpy(tile, rounded_square, sizeof(rounded_square));
                const int32_t offset_x = column == 0u ? -5 : 5;
                const int32_t offset_y = row == 0u ? -5 : 5;
                for (size_t i = 0u; i < sizeof(tile) / sizeof(tile[0]); ++i) {
                    if (tile[i].type == HIOS_GFX_PATH_MOVE_TO ||
                        tile[i].type == HIOS_GFX_PATH_LINE_TO) {
                        tile[i].x1_16_16 += offset_x * 65536;
                        tile[i].y1_16_16 += offset_y * 65536;
                    } else if (tile[i].type == HIOS_GFX_PATH_CUBIC_TO) {
                        tile[i].x1_16_16 += offset_x * 65536;
                        tile[i].y1_16_16 += offset_y * 65536;
                        tile[i].x2_16_16 += offset_x * 65536;
                        tile[i].y2_16_16 += offset_y * 65536;
                        tile[i].x3_16_16 += offset_x * 65536;
                        tile[i].y3_16_16 += offset_y * 65536;
                    }
                }
                status = draw_icon_shape(surface, tile_x, tile_y, icon_size,
                    tile, sizeof(tile) / sizeof(tile[0]), color,
                    workspace, workspace_bytes);
                if (status != HIOS_GFX_OK) return status;
            }
        }
        return HIOS_GFX_OK;
    case HIOS_GFX_DOCK_ICON_BROWSER:
        DRAW_SHAPE(circle, color);
        /* A dark meridian and equator carve a clear globe silhouette. */
        {
            static const hios_gfx_path_command_t meridian[] = {
                ICON_MOVE(32, 9), ICON_CUBIC(19, 18, 19, 46, 32, 55),
                ICON_CUBIC(45, 46, 45, 18, 32, 9), ICON_CLOSE
            };
            static const hios_gfx_path_command_t equator[] = {
                ICON_MOVE(10, 32), ICON_CUBIC(20, 25, 44, 25, 54, 32),
                ICON_CUBIC(44, 39, 20, 39, 10, 32), ICON_CLOSE
            };
            DRAW_SHAPE(meridian, tile_color);
            DRAW_SHAPE(equator, tile_color);
        }
        return HIOS_GFX_OK;
    case HIOS_GFX_DOCK_ICON_TERMINAL:
        DRAW_SHAPE(rounded_square, color);
        {
            static const hios_gfx_path_command_t inset[] = {
                ICON_MOVE(13, 13), ICON_LINE(51, 13), ICON_LINE(51, 51),
                ICON_LINE(13, 51), ICON_CLOSE
            };
            static const hios_gfx_path_command_t prompt[] = {
                ICON_MOVE(20, 24), ICON_LINE(29, 32), ICON_LINE(20, 40),
                ICON_LINE(24, 44), ICON_LINE(37, 32), ICON_LINE(24, 20),
                ICON_CLOSE
            };
            static const hios_gfx_path_command_t cursor[] = {
                ICON_MOVE(35, 40), ICON_LINE(45, 40), ICON_LINE(45, 44),
                ICON_LINE(35, 44), ICON_CLOSE
            };
            DRAW_SHAPE(inset, tile_color);
            DRAW_SHAPE(prompt, color);
            DRAW_SHAPE(cursor, color);
        }
        return HIOS_GFX_OK;
    case HIOS_GFX_DOCK_ICON_FILES:
        DRAW_SHAPE(folder, color);
        {
            static const hios_gfx_path_command_t folder_front[] = {
                ICON_MOVE(10, 29), ICON_LINE(54, 29), ICON_LINE(50, 48),
                ICON_CUBIC(50, 51, 47, 53, 44, 53),
                ICON_LINE(14, 53), ICON_CUBIC(11, 53, 9, 50, 9, 47),
                ICON_LINE(10, 29), ICON_CLOSE
            };
            DRAW_SHAPE(folder_front, tile_color);
            /* A short, quiet highlight keeps the folder readable at 32 px. */
            status = hios_gfx_fill_rect(
                surface,
                tile_x + icon_size * 12 / 64,
                tile_y + icon_size * 30 / 64,
                icon_size * 40 / 64,
                icon_size > 40 ? 2 : 1,
                color);
            if (status != HIOS_GFX_OK) return status;
        }
        return HIOS_GFX_OK;
    case HIOS_GFX_DOCK_ICON_SETTINGS:
        DRAW_SHAPE(gear, color);
        DRAW_SHAPE(small_circle, tile_color);
        {
            static const hios_gfx_path_command_t hub[] = {
                ICON_MOVE(32, 27), ICON_CUBIC(35, 27, 37, 29, 37, 32),
                ICON_CUBIC(37, 35, 35, 37, 32, 37),
                ICON_CUBIC(29, 37, 27, 35, 27, 32),
                ICON_CUBIC(27, 29, 29, 27, 32, 27), ICON_CLOSE
            };
            DRAW_SHAPE(hub, color);
        }
        return HIOS_GFX_OK;
    case HIOS_GFX_DOCK_ICON_TRASH:
        DRAW_SHAPE(trash_body, color);
        DRAW_SHAPE(trash_lid, color);
        DRAW_SHAPE(trash_handle, color);
        {
            static const hios_gfx_path_command_t slot[] = {
                ICON_MOVE(25, 27), ICON_LINE(27, 49),
                ICON_MOVE(37, 27), ICON_LINE(39, 49)
            };
            /* Two narrow strokes are rendered as separate closed paths. */
            static const hios_gfx_path_command_t slot_left[] = {
                ICON_MOVE(24, 27), ICON_LINE(27, 27),
                ICON_LINE(28, 49), ICON_LINE(25, 49), ICON_CLOSE
            };
            static const hios_gfx_path_command_t slot_right[] = {
                ICON_MOVE(37, 27), ICON_LINE(40, 27),
                ICON_LINE(39, 49), ICON_LINE(36, 49), ICON_CLOSE
            };
            (void)slot;
            DRAW_SHAPE(slot_left, tile_color);
            DRAW_SHAPE(slot_right, tile_color);
        }
        return HIOS_GFX_OK;
    default:
        path = NULL;
        count = 0u;
        break;
    }
#undef DRAW_SHAPE
    return path == NULL || count == 0u
        ? HIOS_GFX_CORRUPT_STATE : HIOS_GFX_OK;
}

#undef ICON_MOVE
#undef ICON_LINE
#undef ICON_CUBIC
#undef ICON_CLOSE

hios_gfx_status_t hios_gfx_dock_render(
    hios_gfx_surface_t *surface, const hios_gfx_dock_t *dock,
    const hios_gfx_dock_style_t *style,
    void *workspace, size_t workspace_bytes)
{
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

    const size_t blur_required = hios_gfx_blur_workspace_bytes(
        surface, layout.x, layout.y, layout.width, layout.height,
        panel.blur_radius);
    const size_t icon_required = hios_gfx_path_workspace_bytes(
        HIOS_GFX_DOCK_ICON_PATH_MAX_COMMANDS);
    const size_t required = blur_required > icon_required
        ? blur_required : icon_required;
    if (workspace == NULL || workspace_bytes < required)
        return HIOS_GFX_BUFFER_TOO_SMALL;
    if (((uintptr_t)workspace % _Alignof(int64_t)) != 0u ||
        ranges_overlap(workspace, required, surface, sizeof(*surface)) ||
        ranges_overlap(workspace, required, surface->pixels, surface_bytes) ||
        ranges_overlap(workspace, required, dock, sizeof(*dock)) ||
        ranges_overlap(workspace, required, style, sizeof(*style)) ||
        ranges_overlap(workspace, required, style->panel, sizeof(*style->panel)))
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
            workspace, workspace_bytes);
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
                workspace, workspace_bytes);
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
