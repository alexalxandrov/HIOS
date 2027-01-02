/* HIOS transparent desktop menu bar renderer. SPDX-License-Identifier: MIT. */
#include "hios_gfx_menubar.h"

#include <limits.h>
#include <string.h>

static const hios_gfx_glass_style_t HIOS_GFX_MENUBAR_GLASS_DARK = {
    .tint = HIOS_GFX_THEME_MENUBAR_GLASS_TINT,
    .border = HIOS_GFX_THEME_MENUBAR_GLASS_BORDER,
    .reflection = HIOS_GFX_THEME_MENUBAR_GLASS_REFLECTION,
    .corner_radius = 0u,
    .reflection_height = HIOS_GFX_THEME_MENUBAR_GLASS_REFLECTION_HEIGHT,
    .blur_radius = HIOS_GFX_THEME_MENUBAR_GLASS_BLUR_RADIUS,
    .reserved = { 0u, 0u, 0u }
};

const hios_gfx_menubar_style_t HIOS_GFX_MENUBAR_DARK = {
    .background = &HIOS_GFX_MENUBAR_GLASS_DARK,
    .height = HIOS_GFX_THEME_MENUBAR_HEIGHT,
    .left_margin = HIOS_GFX_THEME_MENUBAR_LEFT_MARGIN,
    .right_margin = HIOS_GFX_THEME_MENUBAR_RIGHT_MARGIN,
    .brand_size = HIOS_GFX_THEME_MENUBAR_BRAND_SIZE,
    .brand_right_gap = HIOS_GFX_THEME_MENUBAR_BRAND_GAP,
    .active_app_gap = HIOS_GFX_THEME_MENUBAR_ACTIVE_APP_GAP,
    .menu_gap = HIOS_GFX_THEME_MENUBAR_MENU_GAP,
    .menu_horizontal_padding = HIOS_GFX_THEME_MENUBAR_MENU_HPAD,
    .menu_vertical_padding = HIOS_GFX_THEME_MENUBAR_MENU_VPAD,
    .status_gap = HIOS_GFX_THEME_MENUBAR_STATUS_GAP,
    .status_icon_size = HIOS_GFX_THEME_MENUBAR_STATUS_ICON_SIZE,
    .status_label_gap = HIOS_GFX_THEME_MENUBAR_STATUS_LABEL_GAP,
    .text_baseline = HIOS_GFX_THEME_MENUBAR_TEXT_BASELINE,
    .separator_height = HIOS_GFX_THEME_MENUBAR_SEPARATOR_HEIGHT,
    .text_color = HIOS_GFX_THEME_MENUBAR_TEXT_COLOR,
    .active_app_color = HIOS_GFX_THEME_MENUBAR_ACTIVE_APP_COLOR,
    .selected_menu_color = HIOS_GFX_THEME_MENUBAR_SELECTED_MENU_COLOR,
    .selected_menu_border = HIOS_GFX_THEME_MENUBAR_SELECTED_MENU_BORDER,
    .brand_color = HIOS_GFX_THEME_MENUBAR_BRAND_COLOR,
    .status_color = HIOS_GFX_THEME_MENUBAR_STATUS_COLOR,
    .status_active_color = HIOS_GFX_THEME_MENUBAR_STATUS_ACTIVE_COLOR,
    .separator_color = HIOS_GFX_THEME_MENUBAR_SEPARATOR_COLOR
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

static int icon_valid(uint8_t icon)
{
    return icon >= HIOS_GFX_MENUBAR_ICON_WIFI &&
        icon <= HIOS_GFX_MENUBAR_ICON_CONTROL_CENTER;
}

static int codepoints_valid(const uint32_t *codepoints, size_t count)
{
    if (count > HIOS_GFX_MENUBAR_LABEL_CODEPOINTS ||
        (count != 0u && codepoints == NULL))
        return 0;
    for (size_t i = 0u; i < count; ++i) {
        const uint32_t cp = codepoints[i];
        if (cp == 0u || cp > UINT32_C(0x10ffff) ||
            (cp >= UINT32_C(0xd800) && cp <= UINT32_C(0xdfff)) ||
            cp == UINT32_C(0x0a))
            return 0;
    }
    return 1;
}

static hios_gfx_status_t menubar_validate(const hios_gfx_menubar_t *menubar)
{
    if (menubar == NULL || menubar->magic != HIOS_GFX_MENUBAR_MAGIC ||
        menubar->active_app_id == 0u ||
        menubar->menu_count > HIOS_GFX_MENUBAR_MAX_MENUS ||
        menubar->status_count > HIOS_GFX_MENUBAR_MAX_STATUS_ITEMS ||
        menubar->reserved != 0u ||
        !codepoints_valid(menubar->active_app_label,
                          menubar->active_app_label_length) ||
        menubar->active_app_label_length == 0u)
        return HIOS_GFX_BAD_ARGUMENT;

    for (uint32_t i = 0u; i < menubar->menu_count; ++i) {
        const hios_gfx_menubar_menu_t *menu = &menubar->menus[i];
        if (menu->menu_id == 0u || menu->reserved != 0u ||
            menu->label_length == 0u ||
            !codepoints_valid(menu->label, menu->label_length))
            return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t j = 0u; j < i; ++j)
            if (menubar->menus[j].menu_id == menu->menu_id)
                return HIOS_GFX_CORRUPT_STATE;
    }

    for (uint32_t i = 0u; i < menubar->status_count; ++i) {
        const hios_gfx_menubar_status_item_t *item = &menubar->status[i];
        if (item->item_id == 0u || item->reserved != 0u ||
            (item->flags & ~HIOS_GFX_MENUBAR_STATUS_ACTIVE) != 0u ||
            !icon_valid(item->icon_kind) ||
            item->label_length > HIOS_GFX_MENUBAR_STATUS_CODEPOINTS ||
            !codepoints_valid(item->label, item->label_length))
            return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t j = 0u; j < i; ++j)
            if (menubar->status[j].item_id == item->item_id)
                return HIOS_GFX_CORRUPT_STATE;
    }

    if (menubar->open_menu_id != 0u) {
        int found = 0;
        for (uint32_t i = 0u; i < menubar->menu_count; ++i)
            if (menubar->menus[i].menu_id == menubar->open_menu_id) found = 1;
        if (!found) return HIOS_GFX_CORRUPT_STATE;
    }
    return HIOS_GFX_OK;
}

static hios_gfx_status_t style_validate(
    const hios_gfx_menubar_style_t *style)
{
    if (style == NULL || style->background == NULL ||
        style->height < 24u || style->height > 96u ||
        style->left_margin == 0u || style->right_margin == 0u ||
        style->brand_size < 8u || style->brand_right_gap == 0u ||
        style->menu_gap == 0u || style->menu_horizontal_padding == 0u ||
        style->menu_vertical_padding == 0u || style->status_gap == 0u ||
        style->status_icon_size < 8u || style->status_icon_size > 24u ||
        style->brand_size > style->height ||
        2u * style->menu_vertical_padding >= style->height ||
        style->status_icon_size > style->height ||
        style->text_baseline >= style->height ||
        style->separator_height == 0u ||
        style->separator_height >= style->height ||
        style->background->blur_radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS ||
        style->background->corner_radius != 0u ||
        style->background->reflection_height > style->height ||
        style->background->reserved[0] != 0u ||
        style->background->reserved[1] != 0u ||
        style->background->reserved[2] != 0u ||
        !color_valid(style->background->tint) ||
        !color_valid(style->background->border) ||
        !color_valid(style->background->reflection) ||
        !color_valid(style->text_color) ||
        !color_valid(style->active_app_color) ||
        !color_valid(style->selected_menu_color) ||
        !color_valid(style->selected_menu_border) ||
        !color_valid(style->brand_color) ||
        !color_valid(style->status_color) ||
        !color_valid(style->status_active_color) ||
        !color_valid(style->separator_color))
        return HIOS_GFX_BAD_ARGUMENT;
    return HIOS_GFX_OK;
}

static hios_gfx_status_t measure_text(
    const hios_gfx_font_t *font, const uint32_t *text, size_t count,
    uint32_t color, int32_t *width_out)
{
    if (width_out == NULL || count > HIOS_GFX_MENUBAR_LABEL_CODEPOINTS ||
        (count != 0u && (font == NULL || text == NULL)))
        return HIOS_GFX_BAD_ARGUMENT;
    *width_out = 0;
    if (count == 0u) return HIOS_GFX_OK;

    uint32_t scratch_pixel = 0u;
    hios_gfx_surface_t scratch;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &scratch, 1u, 1u, 1u, HIOS_GFX_ARGB8888_PREMULTIPLIED,
        &scratch_pixel, sizeof(scratch_pixel));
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

static const uint8_t *status_pattern(uint8_t icon)
{
    static const uint8_t patterns[][7] = {
        { 0x08u, 0x22u, 0x55u, 0x08u, 0x22u, 0x00u, 0x08u }, /* Wi-Fi */
        { 0x10u, 0x18u, 0x1cu, 0x7fu, 0x1cu, 0x18u, 0x10u }, /* volume */
        { 0x7fu, 0x41u, 0x5du, 0x5du, 0x5du, 0x41u, 0x7fu }, /* battery */
        { 0x00u, 0x7fu, 0x30u, 0x7fu, 0x0cu, 0x7fu, 0x00u }  /* control center sliders */
    };
    if (!icon_valid(icon)) return NULL;
    return patterns[icon - 1u];
}

static hios_gfx_status_t draw_status_icon(
    hios_gfx_surface_t *surface, int32_t x, int32_t y,
    uint32_t size, uint8_t icon, uint32_t color)
{
    const uint8_t *pattern = status_pattern(icon);
    if (pattern == NULL) return HIOS_GFX_CORRUPT_STATE;
    uint32_t pixel = size / 7u;
    if (pixel == 0u) pixel = 1u;
    const int32_t glyph_width = (int32_t)(pixel * 7u);
    const int32_t left = x + ((int32_t)size - glyph_width) / 2;
    const int32_t top = y + ((int32_t)size - glyph_width) / 2;
    for (uint32_t row = 0u; row < 7u; ++row)
        for (uint32_t column = 0u; column < 7u; ++column)
            if ((pattern[row] & (uint8_t)(1u << (6u - column))) != 0u) {
                const hios_gfx_status_t status = hios_gfx_fill_rect(
                    surface, left + (int32_t)(column * pixel),
                    top + (int32_t)(row * pixel),
                    (int32_t)pixel, (int32_t)pixel, color);
                if (status != HIOS_GFX_OK) return status;
            }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menubar_init(
    hios_gfx_menubar_t *menubar, const hios_gfx_menubar_config_t *config)
{
    if (menubar == NULL || config == NULL ||
        ranges_overlap(menubar, sizeof(*menubar), config, sizeof(*config)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_menubar_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = HIOS_GFX_MENUBAR_MAGIC;
    candidate.reserved = config->reserved;
    candidate.active_app_id = config->active_app_id;
    candidate.active_app_label_length = config->active_app_label_length;
    memcpy(candidate.active_app_label, config->active_app_label,
           sizeof(candidate.active_app_label));
    candidate.menu_count = config->menu_count;
    candidate.status_count = config->status_count;
    if (candidate.menu_count > HIOS_GFX_MENUBAR_MAX_MENUS ||
        candidate.status_count > HIOS_GFX_MENUBAR_MAX_STATUS_ITEMS)
        return HIOS_GFX_BAD_ARGUMENT;
    memcpy(candidate.menus, config->menus, sizeof(candidate.menus));
    memcpy(candidate.status, config->status, sizeof(candidate.status));

    const hios_gfx_status_t status = menubar_validate(&candidate);
    if (status != HIOS_GFX_OK) return status;
    *menubar = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menubar_set_open_menu(
    hios_gfx_menubar_t *menubar, uint32_t menu_id)
{
    hios_gfx_status_t status = menubar_validate(menubar);
    if (status != HIOS_GFX_OK) return status;
    if (menu_id == 0u) {
        menubar->open_menu_id = 0u;
        return HIOS_GFX_OK;
    }
    for (uint32_t i = 0u; i < menubar->menu_count; ++i) {
        if (menubar->menus[i].menu_id == menu_id) {
            menubar->open_menu_id = menu_id;
            return HIOS_GFX_OK;
        }
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_menubar_layout(
    const hios_gfx_menubar_t *menubar,
    const hios_gfx_menubar_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_menubar_layout_t *layout_out)
{
    if (layout_out == NULL ||
        ranges_overlap(layout_out, sizeof(*layout_out), menubar, sizeof(*menubar)) ||
        ranges_overlap(layout_out, sizeof(*layout_out), style, sizeof(*style)) ||
        ranges_overlap(layout_out, sizeof(*layout_out), font, sizeof(*font)) ||
        (font != NULL && ranges_overlap(layout_out, sizeof(*layout_out),
            font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0]))))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = menubar_validate(menubar);
    if (status != HIOS_GFX_OK) return status;
    status = style_validate(style);
    if (status != HIOS_GFX_OK) return status;
    if (font == NULL || font->line_height > style->height)
        return HIOS_GFX_BAD_GEOMETRY;
    if (screen_width == 0u || screen_width > HIOS_GFX_MAX_DIMENSION ||
        screen_height < style->height ||
        screen_height > HIOS_GFX_MAX_DIMENSION ||
        screen_height > HIOS_GFX_MAX_DIMENSION)
        return HIOS_GFX_BAD_GEOMETRY;

    hios_gfx_menubar_layout_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.x = 0;
    candidate.y = 0;
    candidate.width = (int32_t)screen_width;
    candidate.height = style->height;
    candidate.brand_size = style->brand_size;
    candidate.brand_x = style->left_margin;
    candidate.brand_y = ((int32_t)style->height - style->brand_size) / 2;

    int32_t active_width = 0;
    status = measure_text(font, menubar->active_app_label,
        menubar->active_app_label_length, style->active_app_color, &active_width);
    if (status != HIOS_GFX_OK) return status;

    int64_t cursor = (int64_t)candidate.brand_x + candidate.brand_size +
        style->brand_right_gap + style->active_app_gap;
    const int64_t left_limit = screen_width - style->right_margin;
    if (cursor + active_width > left_limit) return HIOS_GFX_BAD_GEOMETRY;
    cursor += active_width;
    if (menubar->menu_count != 0u) cursor += style->menu_gap;

    for (uint32_t i = 0u; i < menubar->menu_count; ++i) {
        int32_t text_width = 0;
        status = measure_text(font, menubar->menus[i].label,
            menubar->menus[i].label_length, style->text_color, &text_width);
        if (status != HIOS_GFX_OK) return status;
        const int64_t item_width = (int64_t)text_width +
            2u * style->menu_horizontal_padding;
        const int64_t x = cursor;
        if (x + item_width > left_limit) return HIOS_GFX_BAD_GEOMETRY;
        candidate.menus[i].x = (int32_t)x;
        candidate.menus[i].y = style->menu_vertical_padding;
        candidate.menus[i].width = (int32_t)item_width;
        candidate.menus[i].height = (int32_t)style->height -
            2 * (int32_t)style->menu_vertical_padding;
        candidate.menus[i].id = menubar->menus[i].menu_id;
        cursor = x + item_width + style->menu_gap;
        candidate.menu_count++;
    }

    int64_t right_cursor = (int64_t)screen_width - style->right_margin;
    for (uint32_t reverse = menubar->status_count; reverse > 0u; --reverse) {
        const uint32_t i = reverse - 1u;
        int32_t text_width = 0;
        const hios_gfx_menubar_status_item_t *item = &menubar->status[i];
        status = measure_text(font, item->label, item->label_length,
                              style->text_color, &text_width);
        if (status != HIOS_GFX_OK) return status;
        const int64_t item_width = (int64_t)style->status_icon_size +
            (item->label_length != 0u
                ? (int64_t)style->status_label_gap + text_width : 0);
        right_cursor -= item_width;
        if (right_cursor < cursor) return HIOS_GFX_BAD_GEOMETRY;
        candidate.status[i].x = (int32_t)right_cursor;
        candidate.status[i].y = ((int32_t)style->height -
            (int32_t)style->status_icon_size) / 2;
        candidate.status[i].width = (int32_t)item_width;
        candidate.status[i].height = (int32_t)style->status_icon_size;
        candidate.status[i].id = item->item_id;
        candidate.status_count++;
        right_cursor -= style->status_gap;
    }

    *layout_out = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menubar_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_menubar_t *menubar,
    const hios_gfx_menubar_style_t *style,
    const hios_gfx_font_t *font,
    void *workspace, size_t workspace_bytes)
{
    if (surface == NULL || surface->pixels == NULL ||
        ranges_overlap(surface, sizeof(*surface), menubar, sizeof(*menubar)) ||
        ranges_overlap(surface, sizeof(*surface), style, sizeof(*style)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_surface_t checked_surface;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &checked_surface, surface->width, surface->height,
        surface->stride_pixels, surface->format,
        surface->pixels, surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_menubar_layout_t layout;
    status = hios_gfx_menubar_layout(
        menubar, style, font, surface->width, surface->height, &layout);
    if (status != HIOS_GFX_OK) return status;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (ranges_overlap(surface->pixels, surface_bytes, menubar, sizeof(*menubar)) ||
        ranges_overlap(surface->pixels, surface_bytes, style, sizeof(*style)) ||
        ranges_overlap(surface->pixels, surface_bytes,
                       style->background, sizeof(*style->background)) ||
        ranges_overlap(surface, sizeof(*surface), surface->pixels, surface_bytes) ||
        ranges_overlap(surface->pixels, surface_bytes, font, sizeof(*font)) ||
        ranges_overlap(surface->pixels, surface_bytes, font->glyphs,
                       (size_t)font->glyph_count * sizeof(font->glyphs[0])))
        return HIOS_GFX_BAD_ARGUMENT;

    const size_t required = hios_gfx_blur_workspace_bytes(
        surface, 0, 0, layout.width, layout.height,
        style->background->blur_radius);
    if (required != 0u &&
        (workspace == NULL || workspace_bytes < required))
        return HIOS_GFX_BUFFER_TOO_SMALL;
    if (required != 0u &&
        (((uintptr_t)workspace % _Alignof(uint32_t)) != 0u ||
         ranges_overlap(workspace, required, surface, sizeof(*surface)) ||
         ranges_overlap(workspace, required, surface->pixels, surface_bytes) ||
         ranges_overlap(workspace, required, menubar, sizeof(*menubar)) ||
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

    /* Every title has been measured and glyph-validated before the first write. */
    status = hios_gfx_draw_glass_panel(
        surface, 0, 0, layout.width, layout.height,
        style->background, workspace, workspace_bytes);
    if (status != HIOS_GFX_OK) return status;

    const int32_t brand_pixel = (int32_t)style->brand_size / 4;
    for (int32_t row = 0; row < 2; ++row)
        for (int32_t column = 0; column < 2; ++column) {
            status = hios_gfx_fill_rect(
                surface,
                layout.brand_x + column * (brand_pixel + brand_pixel / 2),
                layout.brand_y + row * (brand_pixel + brand_pixel / 2),
                brand_pixel, brand_pixel, style->brand_color);
            if (status != HIOS_GFX_OK) return status;
        }

    int32_t pen_x = 0, pen_y = 0;
    const int32_t active_x = layout.brand_x + layout.brand_size +
        style->brand_right_gap + style->active_app_gap;
    status = hios_gfx_draw_text(
        surface, font, menubar->active_app_label,
        menubar->active_app_label_length, active_x,
        style->text_baseline, style->active_app_color, &pen_x, &pen_y);
    if (status != HIOS_GFX_OK) return status;

    for (uint32_t i = 0u; i < menubar->menu_count; ++i) {
        const hios_gfx_menubar_menu_t *menu = &menubar->menus[i];
        const int32_t x = layout.menus[i].x;
        if (menubar->open_menu_id == menu->menu_id) {
            const hios_gfx_glass_style_t selected = {
                .tint = style->selected_menu_color,
                .border = style->selected_menu_border,
                .reflection = 0u,
                .corner_radius = (uint16_t)(layout.menus[i].height / 2),
                .reflection_height = 0u,
                .blur_radius = 0u,
                .reserved = { 0u, 0u, 0u }
            };
            status = hios_gfx_draw_glass_panel(
                surface, x, layout.menus[i].y,
                layout.menus[i].width, layout.menus[i].height,
                &selected, NULL, 0u);
            if (status != HIOS_GFX_OK) return status;
        }
        status = hios_gfx_draw_text(
            surface, font, menu->label, menu->label_length,
            x + style->menu_horizontal_padding, style->text_baseline,
            style->text_color, &pen_x, &pen_y);
        if (status != HIOS_GFX_OK) return status;
    }

    for (uint32_t i = 0u; i < menubar->status_count; ++i) {
        const hios_gfx_menubar_status_item_t *item = &menubar->status[i];
        const int32_t icon_x = layout.status[i].x;
        const int32_t icon_y = layout.status[i].y;
        const uint32_t color =
            (item->flags & HIOS_GFX_MENUBAR_STATUS_ACTIVE) != 0u
            ? style->status_active_color : style->status_color;
        status = draw_status_icon(
            surface, icon_x, icon_y, style->status_icon_size,
            item->icon_kind, color);
        if (status != HIOS_GFX_OK) return status;
        if (item->label_length != 0u) {
            status = hios_gfx_draw_text(
                surface, font, item->label, item->label_length,
                icon_x + style->status_icon_size + style->status_label_gap,
                style->text_baseline, style->text_color, &pen_x, &pen_y);
            if (status != HIOS_GFX_OK) return status;
        }
    }

    if ((style->separator_color >> 24) == 0u)
        return HIOS_GFX_OK;
    return hios_gfx_fill_rect(
        surface, 0, layout.height - style->separator_height,
        layout.width, style->separator_height, style->separator_color);
}

hios_gfx_status_t hios_gfx_menubar_hit_test(
    const hios_gfx_menubar_t *menubar,
    const hios_gfx_menubar_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_menubar_hit_t *hit_out)
{
    if (hit_out == NULL ||
        ranges_overlap(hit_out, sizeof(*hit_out), menubar, sizeof(*menubar)) ||
        ranges_overlap(hit_out, sizeof(*hit_out), style, sizeof(*style)) ||
        ranges_overlap(hit_out, sizeof(*hit_out), font, sizeof(*font)) ||
        (font != NULL && ranges_overlap(hit_out, sizeof(*hit_out),
            font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0]))))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_menubar_layout_t layout;
    hios_gfx_status_t status = hios_gfx_menubar_layout(
        menubar, style, font, screen_width, screen_height, &layout);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_menubar_hit_t candidate = {
        .kind = HIOS_GFX_MENUBAR_HIT_NONE,
        .item_id = 0u,
        .item_index = HIOS_GFX_MENUBAR_NO_ITEM
    };
    if (screen_y >= 0 && screen_y < layout.height &&
        screen_x >= layout.brand_x &&
        screen_x < layout.brand_x + layout.brand_size) {
        candidate.kind = HIOS_GFX_MENUBAR_HIT_BRAND;
    } else if (screen_y >= 0 && screen_y < layout.height) {
        for (uint32_t i = 0u; i < layout.menu_count; ++i) {
            const int64_t right = (int64_t)layout.menus[i].x +
                layout.menus[i].width;
            const int64_t bottom = (int64_t)layout.menus[i].y +
                layout.menus[i].height;
            if (screen_x >= layout.menus[i].x &&
                (int64_t)screen_x < right &&
                screen_y >= layout.menus[i].y &&
                (int64_t)screen_y < bottom) {
                candidate.kind = HIOS_GFX_MENUBAR_HIT_APP_MENU;
                candidate.item_id = layout.menus[i].id;
                candidate.item_index = i;
                break;
            }
        }
        if (candidate.kind == HIOS_GFX_MENUBAR_HIT_NONE) {
            for (uint32_t i = 0u; i < layout.status_count; ++i) {
                const int64_t right = (int64_t)layout.status[i].x +
                    layout.status[i].width;
                const int64_t bottom = (int64_t)layout.status[i].y +
                    layout.status[i].height;
                if (screen_x >= layout.status[i].x &&
                    (int64_t)screen_x < right &&
                    screen_y >= layout.status[i].y &&
                    (int64_t)screen_y < bottom) {
                    candidate.kind = HIOS_GFX_MENUBAR_HIT_STATUS;
                    candidate.item_id = layout.status[i].id;
                    candidate.item_index = i;
                    break;
                }
            }
        }
    }
    *hit_out = candidate;
    return candidate.kind != HIOS_GFX_MENUBAR_HIT_NONE
        ? HIOS_GFX_OK : HIOS_GFX_NOT_FOUND;
}
