/* HIOS local application launcher. SPDX-License-Identifier: MIT. */
#include "hios_gfx_launcher.h"
#include "hios_gfx_icon.h"

#include <limits.h>
#include <string.h>

static const hios_gfx_glass_style_t HIOS_GFX_LAUNCHER_GLASS_DARK = {
    .tint = HIOS_GFX_THEME_LAUNCHER_GLASS_TINT,
    .border = HIOS_GFX_THEME_LAUNCHER_GLASS_BORDER,
    .reflection = HIOS_GFX_THEME_LAUNCHER_GLASS_REFLECTION,
    .corner_radius = HIOS_GFX_THEME_LAUNCHER_GLASS_RADIUS,
    .reflection_height = HIOS_GFX_THEME_LAUNCHER_GLASS_REFLECTION_HEIGHT,
    .blur_radius = HIOS_GFX_THEME_LAUNCHER_GLASS_BLUR_RADIUS,
    .reserved = { 0u, 0u, 0u }
};

const hios_gfx_launcher_style_t HIOS_GFX_LAUNCHER_DARK = {
    .background = &HIOS_GFX_LAUNCHER_GLASS_DARK,
    .width = HIOS_GFX_THEME_LAUNCHER_WIDTH,
    .max_width = HIOS_GFX_THEME_LAUNCHER_MAX_WIDTH,
    .screen_margin = HIOS_GFX_THEME_LAUNCHER_SCREEN_MARGIN,
    .top_padding = HIOS_GFX_THEME_LAUNCHER_TOP_PADDING,
    .bottom_padding = HIOS_GFX_THEME_LAUNCHER_BOTTOM_PADDING,
    .search_height = HIOS_GFX_THEME_LAUNCHER_SEARCH_HEIGHT,
    .search_gap = HIOS_GFX_THEME_LAUNCHER_SEARCH_GAP,
    .row_height = HIOS_GFX_THEME_LAUNCHER_ROW_HEIGHT,
    .row_gap = HIOS_GFX_THEME_LAUNCHER_ROW_GAP,
    .icon_size = HIOS_GFX_THEME_LAUNCHER_ICON_SIZE,
    .icon_gap = HIOS_GFX_THEME_LAUNCHER_ICON_GAP,
    .label_baseline = HIOS_GFX_THEME_LAUNCHER_LABEL_BASELINE,
    .detail_baseline = HIOS_GFX_THEME_LAUNCHER_DETAIL_BASELINE,
    .tile_radius = HIOS_GFX_THEME_LAUNCHER_TILE_RADIUS,
    .highlight_radius = HIOS_GFX_THEME_LAUNCHER_HIGHLIGHT_RADIUS,
    .search_tint = HIOS_GFX_THEME_LAUNCHER_SEARCH_TINT,
    .search_border = HIOS_GFX_THEME_LAUNCHER_SEARCH_BORDER,
    .row_highlight_tint = HIOS_GFX_THEME_LAUNCHER_ROW_HIGHLIGHT_TINT,
    .row_highlight_border = HIOS_GFX_THEME_LAUNCHER_ROW_HIGHLIGHT_BORDER,
    .label_color = HIOS_GFX_THEME_LAUNCHER_LABEL_COLOR,
    .detail_color = HIOS_GFX_THEME_LAUNCHER_DETAIL_COLOR,
    .disabled_color = HIOS_GFX_THEME_LAUNCHER_DISABLED_COLOR,
    .icon_border = HIOS_GFX_THEME_LAUNCHER_ICON_BORDER,
    .running_color = HIOS_GFX_THEME_LAUNCHER_RUNNING_COLOR,
    .favorite_color = HIOS_GFX_THEME_LAUNCHER_FAVORITE_COLOR
};

static int color_valid(uint32_t color)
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

static int codepoints_valid(const uint32_t *text, size_t count, size_t maximum)
{
    if (count > maximum || (count != 0u && text == NULL)) return 0;
    for (size_t i = 0u; i < count; ++i) {
        const uint32_t cp = text[i];
        if (cp == 0u || cp > UINT32_C(0x10ffff) ||
            (cp >= UINT32_C(0xd800) && cp <= UINT32_C(0xdfff)) ||
            cp == UINT32_C(0x0a))
            return 0;
    }
    return 1;
}

static uint32_t fold_codepoint(uint32_t cp)
{
    if (cp >= (uint32_t)'A' && cp <= (uint32_t)'Z')
        return cp + ((uint32_t)'a' - (uint32_t)'A');
    return cp;
}

static int contains_query(
    const uint32_t *text, size_t text_length,
    const uint32_t *query, size_t query_length)
{
    if (query_length == 0u) return 1;
    if (query_length > text_length) return 0;
    for (size_t start = 0u; start + query_length <= text_length; ++start) {
        size_t j = 0u;
        while (j < query_length &&
               fold_codepoint(text[start + j]) ==
               fold_codepoint(query[j]))
            ++j;
        if (j == query_length) return 1;
    }
    return 0;
}

static int icon_kind_valid(uint8_t icon)
{
    return (icon >= HIOS_GFX_ICON_GRID && icon <= HIOS_GFX_ICON_TRASH) ||
        icon == HIOS_GFX_ICON_ACTIVITY;
}

static hios_gfx_status_t launcher_validate(
    const hios_gfx_launcher_t *launcher)
{
    if (launcher == NULL || launcher->magic != HIOS_GFX_LAUNCHER_MAGIC ||
        launcher->open > 1u || launcher->reserved[0] != 0u ||
        launcher->reserved[1] != 0u || launcher->reserved[2] != 0u ||
        launcher->reserved2 != 0u ||
        launcher->app_count == 0u ||
        launcher->app_count > HIOS_GFX_LAUNCHER_MAX_APPS ||
        !codepoints_valid(launcher->query, launcher->query_length,
                          HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS) ||
        launcher->result_count > launcher->app_count ||
        (launcher->result_count == 0u
            ? launcher->selected_result != UINT32_MAX
            : (launcher->selected_result != UINT32_MAX &&
               launcher->selected_result >= launcher->result_count)) ||
        launcher->first_visible_result > launcher->result_count)
        return HIOS_GFX_BAD_ARGUMENT;

    for (uint32_t i = 0u; i < launcher->app_count; ++i) {
        const hios_gfx_launcher_app_t *app = &launcher->apps[i];
        if (app->app_id == 0u ||
            (app->flags & ~(HIOS_GFX_LAUNCHER_APP_DISABLED |
                            HIOS_GFX_LAUNCHER_APP_RUNNING |
                            HIOS_GFX_LAUNCHER_APP_FAVORITE)) != 0u ||
            !icon_kind_valid(app->icon_kind) ||
            app->reserved[0] != 0u || app->reserved[1] != 0u ||
            app->reserved[2] != 0u ||
            app->label_length == 0u ||
            !codepoints_valid(app->label, app->label_length,
                              HIOS_GFX_LAUNCHER_LABEL_CODEPOINTS) ||
            !codepoints_valid(app->detail, app->detail_length,
                              HIOS_GFX_LAUNCHER_DETAIL_CODEPOINTS) ||
            !color_valid(app->tile_color) ||
            !color_valid(app->glyph_color))
            return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t j = 0u; j < i; ++j)
            if (launcher->apps[j].app_id == app->app_id)
                return HIOS_GFX_CORRUPT_STATE;
    }

    for (uint32_t i = 0u; i < launcher->result_count; ++i) {
        if (launcher->result_indices[i] >= launcher->app_count)
            return HIOS_GFX_CORRUPT_STATE;
    }
    return HIOS_GFX_OK;
}

static hios_gfx_status_t style_validate(
    const hios_gfx_launcher_style_t *style)
{
    if (style == NULL || style->background == NULL ||
        style->width < 240u || style->max_width < style->width ||
        style->screen_margin == 0u || style->top_padding == 0u ||
        style->bottom_padding == 0u || style->search_height < 28u ||
        style->search_gap == 0u || style->row_height < 32u ||
        style->row_gap == 0u || style->icon_size < 16u ||
        style->icon_size >= style->row_height ||
        style->icon_gap == 0u || style->label_baseline == 0u ||
        style->detail_baseline <= style->label_baseline ||
        style->detail_baseline >= style->row_height ||
        style->tile_radius == 0u ||
        style->highlight_radius == 0u ||
        style->background->blur_radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS ||
        style->background->corner_radius == 0u ||
        style->background->reserved[0] != 0u ||
        style->background->reserved[1] != 0u ||
        style->background->reserved[2] != 0u ||
        !color_valid(style->background->tint) ||
        !color_valid(style->background->border) ||
        !color_valid(style->background->reflection) ||
        !color_valid(style->search_tint) ||
        !color_valid(style->search_border) ||
        !color_valid(style->row_highlight_tint) ||
        !color_valid(style->row_highlight_border) ||
        !color_valid(style->label_color) ||
        !color_valid(style->detail_color) ||
        !color_valid(style->disabled_color) ||
        !color_valid(style->icon_border) ||
        !color_valid(style->running_color) ||
        !color_valid(style->favorite_color))
        return HIOS_GFX_BAD_ARGUMENT;
    return HIOS_GFX_OK;
}

static hios_gfx_status_t measure_text(
    const hios_gfx_font_t *font, const uint32_t *text,
    size_t count, uint32_t color, int32_t *width_out)
{
    if (width_out == NULL || count > HIOS_GFX_LAUNCHER_DETAIL_CODEPOINTS ||
        (count != 0u && (font == NULL || text == NULL)))
        return HIOS_GFX_BAD_ARGUMENT;
    *width_out = 0;
    if (count == 0u) return HIOS_GFX_OK;
    uint32_t pixel = 0u;
    hios_gfx_surface_t scratch;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &scratch, 1u, 1u, 1u, HIOS_GFX_ARGB8888_PREMULTIPLIED,
        &pixel, sizeof(pixel));
    if (status != HIOS_GFX_OK) return status;
    int32_t final_x = 0, final_y = 0;
    status = hios_gfx_draw_text(
        &scratch, font, text, count, 100000, 100000,
        color, &final_x, &final_y);
    if (status != HIOS_GFX_OK) return status;
    if (final_x < 100000) return HIOS_GFX_BAD_GEOMETRY;
    *width_out = final_x - 100000;
    return HIOS_GFX_OK;
}

static void recompute_results(hios_gfx_launcher_t *launcher)
{
    launcher->result_count = 0u;
    for (uint32_t i = 0u; i < launcher->app_count; ++i) {
        const hios_gfx_launcher_app_t *app = &launcher->apps[i];
        if (contains_query(app->label, app->label_length,
                           launcher->query, launcher->query_length) ||
            contains_query(app->detail, app->detail_length,
                           launcher->query, launcher->query_length)) {
            launcher->result_indices[launcher->result_count++] = (uint8_t)i;
        }
    }
    launcher->selected_result = UINT32_MAX;
    launcher->first_visible_result = 0u;
    for (uint32_t i = 0u; i < launcher->result_count; ++i) {
        const uint8_t app_index = launcher->result_indices[i];
        if ((launcher->apps[app_index].flags &
             HIOS_GFX_LAUNCHER_APP_DISABLED) == 0u) {
            launcher->selected_result = i;
            break;
        }
    }
}

hios_gfx_status_t hios_gfx_launcher_init(
    hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_config_t *config)
{
    if (launcher == NULL || config == NULL ||
        config->app_count == 0u ||
        config->app_count > HIOS_GFX_LAUNCHER_MAX_APPS ||
        ranges_overlap(launcher, sizeof(*launcher), config, sizeof(*config)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_launcher_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = HIOS_GFX_LAUNCHER_MAGIC;
    candidate.app_count = config->app_count;
    memcpy(candidate.apps, config->apps, sizeof(candidate.apps));
    recompute_results(&candidate);
    const hios_gfx_status_t status = launcher_validate(&candidate);
    if (status != HIOS_GFX_OK) return status;
    *launcher = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_launcher_set_open(
    hios_gfx_launcher_t *launcher, int open)
{
    const hios_gfx_status_t status = launcher_validate(launcher);
    if (status != HIOS_GFX_OK || (open != 0 && open != 1))
        return HIOS_GFX_BAD_ARGUMENT;
    launcher->open = (uint8_t)open;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_launcher_set_query(
    hios_gfx_launcher_t *launcher, const uint32_t *query, size_t query_length)
{
    if (launcher_validate(launcher) != HIOS_GFX_OK ||
        query_length > HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS ||
        !codepoints_valid(query, query_length,
                          HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS) ||
        ranges_overlap(launcher, sizeof(*launcher), query,
                       query_length * sizeof(uint32_t)))
        return HIOS_GFX_BAD_ARGUMENT;

    uint32_t candidate_query[HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS];
    memset(candidate_query, 0, sizeof(candidate_query));
    if (query_length != 0u)
        memcpy(candidate_query, query, query_length * sizeof(uint32_t));
    memcpy(launcher->query, candidate_query, sizeof(candidate_query));
    launcher->query_length = (uint16_t)query_length;
    recompute_results(launcher);
    return launcher_validate(launcher);
}

hios_gfx_status_t hios_gfx_launcher_move_selection(
    hios_gfx_launcher_t *launcher, int direction)
{
    if (launcher_validate(launcher) != HIOS_GFX_OK ||
        (direction != -1 && direction != 1))
        return HIOS_GFX_BAD_ARGUMENT;
    if (!launcher->open || launcher->result_count == 0u)
        return HIOS_GFX_NOT_FOUND;

    uint32_t selected = UINT32_MAX;
    for (uint32_t step = 1u; step <= launcher->result_count; ++step) {
        uint32_t candidate;
        if (direction > 0) {
            candidate = launcher->selected_result == UINT32_MAX
                ? step - 1u
                : (launcher->selected_result + step) % launcher->result_count;
        } else {
            candidate = launcher->selected_result == UINT32_MAX
                ? (launcher->result_count - step % launcher->result_count) %
                    launcher->result_count
                : (launcher->selected_result + launcher->result_count -
                   step % launcher->result_count) % launcher->result_count;
        }
        const uint8_t app_index = launcher->result_indices[candidate];
        if ((launcher->apps[app_index].flags &
             HIOS_GFX_LAUNCHER_APP_DISABLED) == 0u) {
            selected = candidate;
            break;
        }
    }
    if (selected == UINT32_MAX) return HIOS_GFX_NOT_FOUND;
    launcher->selected_result = selected;

    if (launcher->selected_result < launcher->first_visible_result)
        launcher->first_visible_result = launcher->selected_result;
    else if (launcher->selected_result >=
             launcher->first_visible_result + HIOS_GFX_LAUNCHER_VISIBLE_ROWS)
        launcher->first_visible_result =
            launcher->selected_result - HIOS_GFX_LAUNCHER_VISIBLE_ROWS + 1u;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_launcher_accept_selection(
    const hios_gfx_launcher_t *launcher, uint32_t *app_id_out)
{
    if (app_id_out == NULL ||
        ranges_overlap(app_id_out, sizeof(*app_id_out), launcher, sizeof(*launcher)))
        return HIOS_GFX_BAD_ARGUMENT;
    const hios_gfx_status_t status = launcher_validate(launcher);
    if (status != HIOS_GFX_OK) return status;
    if (!launcher->open || launcher->result_count == 0u ||
        launcher->selected_result == UINT32_MAX)
        return HIOS_GFX_NOT_FOUND;
    const uint8_t index = launcher->result_indices[launcher->selected_result];
    if (index >= launcher->app_count) return HIOS_GFX_CORRUPT_STATE;
    if ((launcher->apps[index].flags & HIOS_GFX_LAUNCHER_APP_DISABLED) != 0u)
        return HIOS_GFX_BAD_ARGUMENT;
    *app_id_out = launcher->apps[index].app_id;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_launcher_layout(
    const hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_launcher_layout_t *layout_out)
{
    if (layout_out == NULL ||
        ranges_overlap(layout_out, sizeof(*layout_out), launcher, sizeof(*launcher)) ||
        ranges_overlap(layout_out, sizeof(*layout_out), style, sizeof(*style)) ||
        (style != NULL && style->background != NULL &&
         ranges_overlap(layout_out, sizeof(*layout_out),
                        style->background, sizeof(*style->background))) ||
        ranges_overlap(layout_out, sizeof(*layout_out), font, sizeof(*font)) ||
        (font != NULL && (font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
         ranges_overlap(layout_out, sizeof(*layout_out),
            font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0])))))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = launcher_validate(launcher);
    if (status != HIOS_GFX_OK) return status;
    if (font != NULL) {
        if (font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
            (font->glyph_count != 0u && font->glyphs == NULL))
            return HIOS_GFX_BAD_ARGUMENT;
        for (uint32_t i = 0u; i < font->glyph_count; ++i)
            if (font->glyphs[i].bitmap != NULL &&
                ranges_overlap(layout_out, sizeof(*layout_out),
                               font->glyphs[i].bitmap,
                               font->glyphs[i].bitmap_bytes))
                return HIOS_GFX_BAD_ARGUMENT;
    }
    status = style_validate(style);
    if (status != HIOS_GFX_OK) return status;
    if (!launcher->open) return HIOS_GFX_NOT_FOUND;
    if (font == NULL || font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
        (font->glyph_count != 0u && font->glyphs == NULL) ||
        screen_width <= 2u * style->screen_margin ||
        screen_width > HIOS_GFX_MAX_DIMENSION ||
        screen_height > HIOS_GFX_MAX_DIMENSION ||
        screen_height < (uint32_t)style->search_height +
            (uint32_t)style->top_padding + (uint32_t)style->bottom_padding +
            (uint32_t)style->row_height)
        return HIOS_GFX_BAD_GEOMETRY;

    uint32_t width = style->width;
    if (width > style->max_width) width = style->max_width;
    if (width > screen_width - 2u * style->screen_margin)
        width = screen_width - 2u * style->screen_margin;
    int32_t query_width = 0;
    status = measure_text(font, launcher->query, launcher->query_length,
                          style->label_color, &query_width);
    if (status != HIOS_GFX_OK) return status;

    const uint32_t visible = launcher->result_count -
        launcher->first_visible_result < HIOS_GFX_LAUNCHER_VISIBLE_ROWS
        ? launcher->result_count - launcher->first_visible_result
        : HIOS_GFX_LAUNCHER_VISIBLE_ROWS;
    uint64_t height = style->top_padding + style->search_height +
        style->search_gap + style->bottom_padding;
    if (visible != 0u)
        height += (uint64_t)visible * style->row_height +
            (uint64_t)(visible - 1u) * style->row_gap;
    else
        height += style->row_height;

    if (height > screen_height || height > HIOS_GFX_MAX_DIMENSION ||
        style->background->corner_radius > (width < height ? width : height) / 2u ||
        style->background->reflection_height > height)
        return HIOS_GFX_BAD_GEOMETRY;

    hios_gfx_launcher_layout_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.width = (int32_t)width;
    candidate.height = (int32_t)height;
    candidate.x = ((int32_t)screen_width - candidate.width) / 2;
    candidate.y = ((int32_t)screen_height - candidate.height) / 2;
    candidate.search_x = candidate.x + style->top_padding;
    candidate.search_y = candidate.y + style->top_padding;
    candidate.search_width = candidate.width - 2 * style->top_padding;
    candidate.search_height = style->search_height;
    if (query_width > candidate.search_width - 52)
        return HIOS_GFX_BAD_GEOMETRY;
    candidate.visible_count = visible;

    int32_t y = candidate.search_y + style->search_height + style->search_gap;
    for (uint32_t i = 0u; i < visible; ++i) {
        const uint32_t result = launcher->first_visible_result + i;
        const uint32_t app_index = launcher->result_indices[result];
        const hios_gfx_launcher_app_t *app = &launcher->apps[app_index];
        int32_t label_width = 0, detail_width = 0;
        const uint32_t label_color =
            (app->flags & HIOS_GFX_LAUNCHER_APP_DISABLED) != 0u
            ? style->disabled_color : style->label_color;
        status = measure_text(font, app->label, app->label_length,
                              label_color, &label_width);
        if (status != HIOS_GFX_OK) return status;
        status = measure_text(font, app->detail, app->detail_length,
                              style->detail_color, &detail_width);
        if (status != HIOS_GFX_OK) return status;
        const int32_t max_text = candidate.width - 2 * style->top_padding -
            style->icon_size - style->icon_gap;
        if (label_width > max_text || detail_width > max_text)
            return HIOS_GFX_BAD_GEOMETRY;
        candidate.rows[i].x = candidate.x + style->top_padding;
        candidate.rows[i].y = y;
        candidate.rows[i].width = candidate.width - 2 * style->top_padding;
        candidate.rows[i].height = style->row_height;
        candidate.rows[i].app_id = app->app_id;
        candidate.rows[i].app_index = app_index;
        y += style->row_height + style->row_gap;
    }
    *layout_out = candidate;
    return HIOS_GFX_OK;
}

static hios_gfx_status_t draw_app_icon(
    hios_gfx_surface_t *surface, const hios_gfx_launcher_app_t *app,
    const hios_gfx_launcher_style_t *style, int32_t x, int32_t y)
{
    const hios_gfx_glass_style_t tile = {
        .tint = app->tile_color,
        .border = style->icon_border,
        .reflection = 0u,
        .corner_radius = style->tile_radius,
        .reflection_height = 0u,
        .blur_radius = 0u,
        .reserved = { 0u, 0u, 0u }
    };
    hios_gfx_status_t status = hios_gfx_draw_glass_panel(
        surface, x, y, style->icon_size, style->icon_size,
        &tile, NULL, 0u);
    if (status != HIOS_GFX_OK) return status;
    hios_gfx_icon_palette_t icon_palette;
    status = hios_gfx_icon_palette_for_kind(
        app->icon_kind, app->tile_color, &icon_palette);
    if (status != HIOS_GFX_OK) return status;
    icon_palette.foreground = app->glyph_color;
    return hios_gfx_icon_render_layered(
        surface, x, y, style->icon_size, app->icon_kind, &icon_palette);
}

static int font_contains_all(
    const hios_gfx_font_t *font, const uint32_t *codepoints, size_t count)
{
    if (font == NULL || font->glyphs == NULL || codepoints == NULL)
        return 0;
    for (size_t codepoint_index = 0u;
         codepoint_index < count; ++codepoint_index) {
        int found = 0;
        for (uint32_t glyph_index = 0u;
             glyph_index < font->glyph_count; ++glyph_index) {
            if (font->glyphs[glyph_index].codepoint ==
                codepoints[codepoint_index]) {
                found = 1;
                break;
            }
        }
        if (!found) return 0;
    }
    return 1;
}

hios_gfx_status_t hios_gfx_launcher_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_style_t *style,
    const hios_gfx_font_t *font,
    void *workspace, size_t workspace_bytes)
{
    if (surface == NULL || surface->pixels == NULL ||
        ranges_overlap(surface, sizeof(*surface), launcher, sizeof(*launcher)) ||
        ranges_overlap(surface, sizeof(*surface), style, sizeof(*style)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_surface_t checked;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &checked, surface->width, surface->height,
        surface->stride_pixels, surface->format,
        surface->pixels, surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_launcher_layout_t layout;
    status = hios_gfx_launcher_layout(
        launcher, style, font, surface->width, surface->height, &layout);
    if (status != HIOS_GFX_OK) return status;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (ranges_overlap(surface, sizeof(*surface), surface->pixels, surface_bytes) ||
        ranges_overlap(surface->pixels, surface_bytes, launcher, sizeof(*launcher)) ||
        ranges_overlap(surface->pixels, surface_bytes, style, sizeof(*style)) ||
        ranges_overlap(surface->pixels, surface_bytes,
                       style->background, sizeof(*style->background)) ||
        ranges_overlap(surface->pixels, surface_bytes, font, sizeof(*font)) ||
        ranges_overlap(surface->pixels, surface_bytes, font->glyphs,
                       (size_t)font->glyph_count * sizeof(font->glyphs[0])))
        return HIOS_GFX_BAD_ARGUMENT;

    const size_t required = hios_gfx_blur_workspace_bytes(
        surface, layout.x, layout.y, layout.width, layout.height,
        style->background->blur_radius);
    if (required != 0u &&
        (workspace == NULL || workspace_bytes < required))
        return HIOS_GFX_BUFFER_TOO_SMALL;
    if (required != 0u &&
        (((uintptr_t)workspace % _Alignof(uint32_t)) != 0u ||
         ranges_overlap(workspace, required, surface, sizeof(*surface)) ||
         ranges_overlap(workspace, required, surface->pixels, surface_bytes) ||
         ranges_overlap(workspace, required, launcher, sizeof(*launcher)) ||
         ranges_overlap(workspace, required, style, sizeof(*style)) ||
         ranges_overlap(workspace, required, style->background,
                        sizeof(*style->background)) ||
         ranges_overlap(workspace, required, font, sizeof(*font)) ||
         ranges_overlap(workspace, required, font->glyphs,
                        (size_t)font->glyph_count * sizeof(font->glyphs[0]))))
        return HIOS_GFX_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < font->glyph_count; ++i) {
        const hios_gfx_glyph_t *glyph = &font->glyphs[i];
        if (glyph->bitmap != NULL &&
            (ranges_overlap(workspace, required, glyph->bitmap, glyph->bitmap_bytes) ||
             ranges_overlap(surface->pixels, surface_bytes,
                            glyph->bitmap, glyph->bitmap_bytes)))
            return HIOS_GFX_BAD_ARGUMENT;
    }

    status = hios_gfx_draw_glass_panel(
        surface, layout.x, layout.y, layout.width, layout.height,
        style->background, workspace, workspace_bytes);
    if (status != HIOS_GFX_OK) return status;

    const hios_gfx_glass_style_t search = {
        .tint = style->search_tint,
        .border = style->search_border,
        .reflection = 0u,
        .corner_radius = (uint16_t)(style->search_height / 2u),
        .reflection_height = 0u,
        .blur_radius = 0u,
        .reserved = { 0u, 0u, 0u }
    };
    status = hios_gfx_draw_glass_panel(
        surface, layout.search_x, layout.search_y,
        layout.search_width, layout.search_height, &search, NULL, 0u);
    if (status != HIOS_GFX_OK) return status;

    int32_t search_icon_size = style->search_height / 2;
    if (search_icon_size < 16) search_icon_size = 16;
    if (search_icon_size > style->search_height)
        search_icon_size = style->search_height;
    const int32_t search_icon_x = layout.search_x + 10;
    const int32_t search_icon_y = layout.search_y +
        ((int32_t)style->search_height - search_icon_size) / 2;
    status = hios_gfx_icon_render(
        surface, search_icon_x, search_icon_y, search_icon_size,
        HIOS_GFX_ICON_SEARCH, style->detail_color, style->search_tint);
    if (status != HIOS_GFX_OK) return status;

    static const uint32_t search_placeholder[] = {
        'S', 'e', 'a', 'r', 'c', 'h', ' ', 'a', 'p', 'p', 's'
    };
    const size_t placeholder_length =
        sizeof(search_placeholder) / sizeof(search_placeholder[0]);
    const int placeholder_available = font_contains_all(
        font, search_placeholder, placeholder_length);
    const int has_search_text =
        launcher->query_length != 0u || placeholder_available;
    int32_t final_x = 0, final_y = 0;
    if (has_search_text) {
        const uint32_t *search_text = launcher->query_length != 0u
            ? launcher->query : search_placeholder;
        const size_t search_length = launcher->query_length != 0u
            ? launcher->query_length : placeholder_length;
        const uint32_t search_color = launcher->query_length != 0u
            ? style->label_color : style->detail_color;
        status = hios_gfx_draw_text(
            surface, font, search_text, search_length,
            layout.search_x + 40, layout.search_y + style->label_baseline,
            search_color, &final_x, &final_y);
        if (status != HIOS_GFX_OK) return status;
    }

    for (uint32_t i = 0u; i < layout.visible_count; ++i) {
        const uint32_t result_index = launcher->first_visible_result + i;
        const uint32_t app_index = layout.rows[i].app_index;
        const hios_gfx_launcher_app_t *app = &launcher->apps[app_index];
        const int32_t row_x = layout.rows[i].x;
        const int32_t row_y = layout.rows[i].y;
        if (result_index == launcher->selected_result) {
            const hios_gfx_glass_style_t highlight = {
                .tint = style->row_highlight_tint,
                .border = style->row_highlight_border,
                .reflection = 0u,
                .corner_radius = style->highlight_radius,
                .reflection_height = 0u,
                .blur_radius = 0u,
                .reserved = { 0u, 0u, 0u }
            };
            status = hios_gfx_draw_glass_panel(
                surface, row_x, row_y, layout.rows[i].width,
                layout.rows[i].height, &highlight, NULL, 0u);
            if (status != HIOS_GFX_OK) return status;
        }

        status = draw_app_icon(
            surface, app, style,
            row_x + 6, row_y + (layout.rows[i].height - style->icon_size) / 2);
        if (status != HIOS_GFX_OK) return status;

        const uint32_t color =
            (app->flags & HIOS_GFX_LAUNCHER_APP_DISABLED) != 0u
            ? style->disabled_color : style->label_color;
        const int32_t text_x = row_x + 6 + style->icon_size + style->icon_gap;
        status = hios_gfx_draw_text(
            surface, font, app->label, app->label_length,
            text_x, row_y + style->label_baseline,
            color, &final_x, &final_y);
        if (status != HIOS_GFX_OK) return status;
        if (app->detail_length != 0u) {
            status = hios_gfx_draw_text(
                surface, font, app->detail, app->detail_length,
                text_x, row_y + style->detail_baseline,
                style->detail_color, &final_x, &final_y);
            if (status != HIOS_GFX_OK) return status;
        }
        if ((app->flags & HIOS_GFX_LAUNCHER_APP_RUNNING) != 0u) {
            status = hios_gfx_fill_rect(
                surface, row_x + layout.rows[i].width - 20,
                row_y + layout.rows[i].height / 2, 5, 5,
                style->running_color);
            if (status != HIOS_GFX_OK) return status;
        }
        if ((app->flags & HIOS_GFX_LAUNCHER_APP_FAVORITE) != 0u) {
            status = hios_gfx_fill_rect(
                surface, row_x + layout.rows[i].width - 12,
                row_y + layout.rows[i].height / 2, 5, 5,
                style->favorite_color);
            if (status != HIOS_GFX_OK) return status;
        }
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_launcher_hit_test(
    const hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    uint32_t *app_id_out)
{
    if (app_id_out == NULL ||
        ranges_overlap(app_id_out, sizeof(*app_id_out), launcher, sizeof(*launcher)) ||
        ranges_overlap(app_id_out, sizeof(*app_id_out), style, sizeof(*style)) ||
        (style != NULL && style->background != NULL &&
         ranges_overlap(app_id_out, sizeof(*app_id_out),
                        style->background, sizeof(*style->background))) ||
        ranges_overlap(app_id_out, sizeof(*app_id_out), font, sizeof(*font)) ||
        (font != NULL && (font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
         ranges_overlap(app_id_out, sizeof(*app_id_out), font->glyphs,
             (size_t)font->glyph_count * sizeof(font->glyphs[0])))))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_launcher_layout_t layout;
    hios_gfx_status_t status = hios_gfx_launcher_layout(
        launcher, style, font, screen_width, screen_height, &layout);
    if (status != HIOS_GFX_OK) return status;
    if (font != NULL)
        for (uint32_t i = 0u; i < font->glyph_count; ++i)
            if (font->glyphs[i].bitmap != NULL &&
                ranges_overlap(app_id_out, sizeof(*app_id_out),
                               font->glyphs[i].bitmap,
                               font->glyphs[i].bitmap_bytes))
                return HIOS_GFX_BAD_ARGUMENT;

    for (uint32_t i = 0u; i < layout.visible_count; ++i) {
        const int64_t right = (int64_t)layout.rows[i].x + layout.rows[i].width;
        const int64_t bottom = (int64_t)layout.rows[i].y + layout.rows[i].height;
        if (screen_x >= layout.rows[i].x && (int64_t)screen_x < right &&
            screen_y >= layout.rows[i].y && (int64_t)screen_y < bottom) {
            const uint32_t app_index = layout.rows[i].app_index;
            const hios_gfx_launcher_app_t *app = &launcher->apps[app_index];
            if ((app->flags & HIOS_GFX_LAUNCHER_APP_DISABLED) != 0u)
                return HIOS_GFX_BAD_ARGUMENT;
            *app_id_out = app->app_id;
            return HIOS_GFX_OK;
        }
    }
    return HIOS_GFX_NOT_FOUND;
}
