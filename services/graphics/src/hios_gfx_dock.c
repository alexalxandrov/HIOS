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
    const hios_gfx_status_t validation_status = dock_validate(dock);
    if (validation_status != HIOS_GFX_OK) return validation_status;
    if (app_id == 0u || (running != 0 && running != 1))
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

static const uint8_t *icon_pattern(uint8_t icon_kind)
{
    static const uint8_t patterns[][7] = {
        { 0x7fu, 0x41u, 0x5du, 0x41u, 0x5du, 0x41u, 0x7fu }, /* grid */
        { 0x1cu, 0x22u, 0x41u, 0x49u, 0x55u, 0x22u, 0x1cu }, /* browser */
        { 0x00u, 0x46u, 0x2cu, 0x18u, 0x2cu, 0x46u, 0x00u }, /* terminal */
        { 0x00u, 0x18u, 0x3eu, 0x7fu, 0x7fu, 0x7fu, 0x7fu }, /* files */
        { 0x08u, 0x2au, 0x1cu, 0x7fu, 0x1cu, 0x2au, 0x08u }, /* settings */
        { 0x1cu, 0x2au, 0x7fu, 0x49u, 0x49u, 0x49u, 0x7fu }  /* trash */
    };
    if (!icon_kind_valid(icon_kind)) return NULL;
    return patterns[icon_kind - 1u];
}

static hios_gfx_status_t draw_icon(
    hios_gfx_surface_t *surface, int32_t tile_x, int32_t tile_y,
    int32_t icon_size, uint8_t icon_kind, uint32_t color)
{
    const uint8_t *pattern = icon_pattern(icon_kind);
    if (pattern == NULL) return HIOS_GFX_CORRUPT_STATE;

    int32_t pixel_size = icon_size / 10;
    if (pixel_size < 2) pixel_size = 2;
    const int32_t glyph_size = 7 * pixel_size;
    const int32_t origin_x = tile_x + (icon_size - glyph_size) / 2;
    const int32_t origin_y = tile_y + (icon_size - glyph_size) / 2;

    for (int32_t row = 0; row < 7; ++row) {
        for (int32_t column = 0; column < 7; ++column) {
            if ((pattern[row] & (uint8_t)(1u << (6 - column))) == 0u)
                continue;
            const hios_gfx_status_t status = hios_gfx_fill_rect(
                surface,
                origin_x + column * pixel_size,
                origin_y + row * pixel_size,
                pixel_size, pixel_size, color);
            if (status != HIOS_GFX_OK) return status;
        }
    }
    return HIOS_GFX_OK;
}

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
            item->icon_kind, item->glyph_color);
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
                item->icon_kind, item->glyph_color);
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
