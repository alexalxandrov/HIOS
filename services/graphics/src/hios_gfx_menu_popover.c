/* HIOS desktop application-menu popover. SPDX-License-Identifier: MIT. */
#include "hios_gfx_menu_popover.h"

#include <limits.h>
#include <string.h>

static const hios_gfx_glass_style_t HIOS_GFX_MENU_POPOVER_GLASS_DARK = {
    .tint = HIOS_GFX_THEME_MENU_POPOVER_GLASS_TINT,
    .border = HIOS_GFX_THEME_MENU_POPOVER_GLASS_BORDER,
    .reflection = HIOS_GFX_THEME_MENU_POPOVER_GLASS_REFLECTION,
    .corner_radius = HIOS_GFX_THEME_MENU_POPOVER_GLASS_RADIUS,
    .reflection_height = HIOS_GFX_THEME_MENU_POPOVER_GLASS_REFLECTION_HEIGHT,
    .blur_radius = HIOS_GFX_THEME_MENU_POPOVER_GLASS_BLUR_RADIUS,
    .reserved = { 0u, 0u, 0u }
};

const hios_gfx_menu_popover_style_t HIOS_GFX_MENU_POPOVER_DARK = {
    .background = &HIOS_GFX_MENU_POPOVER_GLASS_DARK,
    .width = HIOS_GFX_THEME_MENU_POPOVER_WIDTH,
    .screen_margin = HIOS_GFX_THEME_MENU_POPOVER_SCREEN_MARGIN,
    .row_height = HIOS_GFX_THEME_MENU_POPOVER_ROW_HEIGHT,
    .separator_height = HIOS_GFX_THEME_MENU_POPOVER_SEPARATOR_HEIGHT,
    .padding = HIOS_GFX_THEME_MENU_POPOVER_PADDING,
    .label_left_padding = HIOS_GFX_THEME_MENU_POPOVER_LABEL_LEFT_PADDING,
    .shortcut_gap = HIOS_GFX_THEME_MENU_POPOVER_SHORTCUT_GAP,
    .checkmark_width = HIOS_GFX_THEME_MENU_POPOVER_CHECKMARK_WIDTH,
    .text_baseline = HIOS_GFX_THEME_MENU_POPOVER_TEXT_BASELINE,
    .label_color = HIOS_GFX_THEME_MENU_POPOVER_LABEL_COLOR,
    .shortcut_color = HIOS_GFX_THEME_MENU_POPOVER_SHORTCUT_COLOR,
    .disabled_color = HIOS_GFX_THEME_MENU_POPOVER_DISABLED_COLOR,
    .highlight_tint = HIOS_GFX_THEME_MENU_POPOVER_HIGHLIGHT_TINT,
    .highlight_border = HIOS_GFX_THEME_MENU_POPOVER_HIGHLIGHT_BORDER,
    .checkmark_color = HIOS_GFX_THEME_MENU_POPOVER_CHECKMARK_COLOR,
    .separator_color = HIOS_GFX_THEME_MENU_POPOVER_SEPARATOR_COLOR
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
            cp == 0x0au) return 0;
    }
    return 1;
}

static hios_gfx_status_t popover_validate(
    const hios_gfx_menu_popover_t *popover)
{
    if (popover == NULL || popover->magic != HIOS_GFX_MENU_POPOVER_MAGIC ||
        popover->menu_id == 0u || popover->open > 1u ||
        popover->reserved[0] != 0u || popover->reserved[1] != 0u ||
        popover->reserved[2] != 0u || popover->item_count == 0u ||
        popover->item_count > HIOS_GFX_MENU_POPOVER_MAX_ITEMS)
        return HIOS_GFX_BAD_ARGUMENT;

    for (uint32_t i = 0u; i < popover->item_count; ++i) {
        const hios_gfx_menu_popover_item_t *item = &popover->items[i];
        if ((item->flags & ~(HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR |
                             HIOS_GFX_MENU_POPOVER_ITEM_DISABLED |
                             HIOS_GFX_MENU_POPOVER_ITEM_CHECKED)) != 0u)
            return HIOS_GFX_CORRUPT_STATE;
        if ((item->flags & HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR) != 0u) {
            if (item->flags != HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR ||
                item->item_id != 0u || item->label_length != 0u ||
                item->shortcut_length != 0u ||
                i == 0u || i + 1u == popover->item_count ||
                (popover->items[i - 1u].flags &
                 HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR) != 0u)
                return HIOS_GFX_CORRUPT_STATE;
            continue;
        }
        if (item->item_id == 0u || item->label_length == 0u ||
            !codepoints_valid(item->label, item->label_length,
                              HIOS_GFX_MENU_POPOVER_LABEL_CODEPOINTS) ||
            !codepoints_valid(item->shortcut, item->shortcut_length,
                              HIOS_GFX_MENU_POPOVER_SHORTCUT_CODEPOINTS))
            return HIOS_GFX_CORRUPT_STATE;
        if ((item->flags & HIOS_GFX_MENU_POPOVER_ITEM_DISABLED) != 0u &&
            (item->flags & HIOS_GFX_MENU_POPOVER_ITEM_CHECKED) != 0u)
            return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t j = 0u; j < i; ++j)
            if ((popover->items[j].flags &
                 HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR) == 0u &&
                popover->items[j].item_id == item->item_id)
                return HIOS_GFX_CORRUPT_STATE;
    }

    if (popover->highlighted_item_id != 0u) {
        int found = 0;
        for (uint32_t i = 0u; i < popover->item_count; ++i) {
            const hios_gfx_menu_popover_item_t *item = &popover->items[i];
            if (item->item_id == popover->highlighted_item_id &&
                (item->flags & (HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR |
                                HIOS_GFX_MENU_POPOVER_ITEM_DISABLED)) == 0u)
                found = 1;
        }
        if (!found) return HIOS_GFX_CORRUPT_STATE;
    }
    return HIOS_GFX_OK;
}

static hios_gfx_status_t style_validate(
    const hios_gfx_menu_popover_style_t *style)
{
    if (style == NULL || style->background == NULL ||
        style->width < 160u || style->screen_margin == 0u ||
        style->row_height < 20u || style->separator_height == 0u ||
        style->padding == 0u || style->label_left_padding == 0u ||
        style->shortcut_gap == 0u || style->checkmark_width < 8u ||
        style->text_baseline == 0u || style->text_baseline >= style->row_height ||
        style->background->blur_radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS ||
        style->background->corner_radius == 0u ||
        style->background->reflection_height > style->row_height ||
        style->background->reserved[0] != 0u ||
        style->background->reserved[1] != 0u ||
        style->background->reserved[2] != 0u ||
        style->background->reserved[0] != 0u ||
        style->background->reserved[1] != 0u ||
        style->background->reserved[2] != 0u ||
        !color_valid(style->background->tint) ||
        !color_valid(style->background->border) ||
        !color_valid(style->background->reflection) ||
        !color_valid(style->label_color) ||
        !color_valid(style->shortcut_color) ||
        !color_valid(style->disabled_color) ||
        !color_valid(style->highlight_tint) ||
        !color_valid(style->highlight_border) ||
        !color_valid(style->checkmark_color) ||
        !color_valid(style->separator_color))
        return HIOS_GFX_BAD_ARGUMENT;
    return HIOS_GFX_OK;
}

static hios_gfx_status_t measure_text(
    const hios_gfx_font_t *font, const uint32_t *text, size_t count,
    uint32_t color, int32_t *width_out)
{
    if (width_out == NULL ||
        count > HIOS_GFX_MENU_POPOVER_LABEL_CODEPOINTS ||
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

hios_gfx_status_t hios_gfx_menu_popover_init(
    hios_gfx_menu_popover_t *popover,
    const hios_gfx_menu_popover_config_t *config)
{
    if (popover == NULL || config == NULL || config->menu_id == 0u ||
        config->item_count == 0u ||
        config->item_count > HIOS_GFX_MENU_POPOVER_MAX_ITEMS ||
        ranges_overlap(popover, sizeof(*popover), config, sizeof(*config)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_menu_popover_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = HIOS_GFX_MENU_POPOVER_MAGIC;
    candidate.menu_id = config->menu_id;
    candidate.item_count = config->item_count;
    memcpy(candidate.items, config->items, sizeof(candidate.items));
    const hios_gfx_status_t status = popover_validate(&candidate);
    if (status != HIOS_GFX_OK) return status;
    *popover = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menu_popover_set_open(
    hios_gfx_menu_popover_t *popover, int open)
{
    const hios_gfx_status_t status = popover_validate(popover);
    if (status != HIOS_GFX_OK || (open != 0 && open != 1))
        return HIOS_GFX_BAD_ARGUMENT;
    popover->open = (uint8_t)open;
    if (!open) popover->highlighted_item_id = 0u;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menu_popover_set_highlight(
    hios_gfx_menu_popover_t *popover, uint32_t item_id)
{
    const hios_gfx_status_t status = popover_validate(popover);
    if (status != HIOS_GFX_OK) return status;
    if (item_id == 0u) {
        popover->highlighted_item_id = 0u;
        return HIOS_GFX_OK;
    }
    for (uint32_t i = 0u; i < popover->item_count; ++i) {
        const hios_gfx_menu_popover_item_t *item = &popover->items[i];
        if (item->item_id == item_id) {
            if ((item->flags & (HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR |
                                HIOS_GFX_MENU_POPOVER_ITEM_DISABLED)) != 0u)
                return HIOS_GFX_BAD_ARGUMENT;
            popover->highlighted_item_id = item_id;
            return HIOS_GFX_OK;
        }
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_menu_popover_set_checked(
    hios_gfx_menu_popover_t *popover, uint32_t item_id, int checked)
{
    if (popover_validate(popover) != HIOS_GFX_OK ||
        item_id == 0u || (checked != 0 && checked != 1))
        return HIOS_GFX_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < popover->item_count; ++i) {
        hios_gfx_menu_popover_item_t *item = &popover->items[i];
        if (item->item_id == item_id) {
            if ((item->flags & (HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR |
                                HIOS_GFX_MENU_POPOVER_ITEM_DISABLED)) != 0u)
                return HIOS_GFX_BAD_ARGUMENT;
            if (checked)
                item->flags |= HIOS_GFX_MENU_POPOVER_ITEM_CHECKED;
            else
                item->flags &= ~HIOS_GFX_MENU_POPOVER_ITEM_CHECKED;
            return HIOS_GFX_OK;
        }
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_menu_popover_layout(
    const hios_gfx_menu_popover_t *popover,
    const hios_gfx_menu_popover_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t anchor_x, int32_t anchor_y,
    hios_gfx_menu_popover_layout_t *layout_out)
{
    if (layout_out == NULL ||
        ranges_overlap(layout_out, sizeof(*layout_out), popover, sizeof(*popover)) ||
        ranges_overlap(layout_out, sizeof(*layout_out), style, sizeof(*style)) ||
        (style != NULL && style->background != NULL &&
         ranges_overlap(layout_out, sizeof(*layout_out),
                        style->background, sizeof(*style->background))) ||
        ranges_overlap(layout_out, sizeof(*layout_out), font, sizeof(*font)) ||
        (font != NULL && (font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
         ranges_overlap(layout_out, sizeof(*layout_out),
            font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0])))))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_status_t status = popover_validate(popover);
    if (status != HIOS_GFX_OK) return status;
    status = style_validate(style);
    if (status != HIOS_GFX_OK) return status;
    if (font != NULL) {
        if (font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
            (font->glyph_count != 0u && font->glyphs == NULL))
            return HIOS_GFX_BAD_ARGUMENT;
        for (uint32_t i = 0u; i < font->glyph_count; ++i) {
            const hios_gfx_glyph_t *glyph = &font->glyphs[i];
            if (glyph->bitmap != NULL &&
                ranges_overlap(layout_out, sizeof(*layout_out),
                               glyph->bitmap, glyph->bitmap_bytes))
                return HIOS_GFX_BAD_ARGUMENT;
        }
    }
    if (!popover->open) return HIOS_GFX_NOT_FOUND;
    if (font == NULL || font->line_height > style->row_height ||
        screen_width == 0u || screen_width > HIOS_GFX_MAX_DIMENSION ||
        screen_height == 0u || screen_height > HIOS_GFX_MAX_DIMENSION ||
        screen_width <= 2u * style->screen_margin ||
        style->width > screen_width - 2u * style->screen_margin ||
        anchor_y < 0 || (uint32_t)anchor_y > screen_height)
        return HIOS_GFX_BAD_GEOMETRY;

    uint64_t height = 2u * (uint64_t)style->padding;
    for (uint32_t i = 0u; i < popover->item_count; ++i) {
        const hios_gfx_menu_popover_item_t *item = &popover->items[i];
        if ((item->flags & HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR) != 0u) {
            height += style->separator_height;
            continue;
        }
        int32_t label_width = 0, shortcut_width = 0;
        const uint32_t color =
            (item->flags & HIOS_GFX_MENU_POPOVER_ITEM_DISABLED) != 0u
            ? style->disabled_color : style->label_color;
        status = measure_text(font, item->label, item->label_length,
                              color, &label_width);
        if (status != HIOS_GFX_OK) return status;
        status = measure_text(font, item->shortcut, item->shortcut_length,
                              style->shortcut_color, &shortcut_width);
        if (status != HIOS_GFX_OK) return status;
        const int32_t max_label = (int32_t)style->width -
            2 * (int32_t)style->padding - style->label_left_padding -
            style->checkmark_width - style->shortcut_gap - shortcut_width;
        if (max_label <= 0 || label_width > max_label)
            return HIOS_GFX_BAD_GEOMETRY;
        height += style->row_height;
    }

    if (height > screen_height || height > HIOS_GFX_MAX_DIMENSION ||
        style->background->corner_radius >
            (style->width < height ? style->width : height) / 2u ||
        style->background->reflection_height > height)
        return HIOS_GFX_BAD_GEOMETRY;

    hios_gfx_menu_popover_layout_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.width = style->width;
    candidate.height = (int32_t)height;
    candidate.x = anchor_x;
    if (candidate.x < (int32_t)style->screen_margin)
        candidate.x = style->screen_margin;
    if ((int64_t)candidate.x + candidate.width >
        (int64_t)screen_width - style->screen_margin)
        candidate.x = (int32_t)screen_width - style->screen_margin -
            candidate.width;
    candidate.y = anchor_y;
    if ((int64_t)candidate.y + candidate.height >
        (int64_t)screen_height - style->screen_margin)
        candidate.y = anchor_y - candidate.height;
    if (candidate.y < 0) return HIOS_GFX_BAD_GEOMETRY;

    candidate.item_count = popover->item_count;
    int32_t cursor_y = candidate.y + style->padding;
    for (uint32_t i = 0u; i < popover->item_count; ++i) {
        const hios_gfx_menu_popover_item_t *item = &popover->items[i];
        const int32_t row_height =
            (item->flags & HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR) != 0u
            ? style->separator_height : style->row_height;
        candidate.items[i].x = candidate.x + style->padding / 2;
        candidate.items[i].y = cursor_y;
        candidate.items[i].width = candidate.width - style->padding;
        candidate.items[i].height = row_height;
        candidate.items[i].id = item->item_id;
        candidate.items[i].flags = item->flags;
        cursor_y += row_height;
    }
    *layout_out = candidate;
    return HIOS_GFX_OK;
}

static hios_gfx_status_t draw_checkmark(
    hios_gfx_surface_t *surface, int32_t x, int32_t y,
    uint32_t color)
{
    for (int32_t i = 0; i < 4; ++i) {
        hios_gfx_status_t status = hios_gfx_fill_rect(
            surface, x + i, y + 6 - i, 2, 2, color);
        if (status != HIOS_GFX_OK) return status;
    }
    for (int32_t i = 0; i < 6; ++i) {
        hios_gfx_status_t status = hios_gfx_fill_rect(
            surface, x + 3 + i, y + 3 - i, 2, 2, color);
        if (status != HIOS_GFX_OK) return status;
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menu_popover_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_menu_popover_t *popover,
    const hios_gfx_menu_popover_style_t *style,
    const hios_gfx_font_t *font,
    int32_t anchor_x, int32_t anchor_y,
    void *workspace, size_t workspace_bytes)
{
    if (surface == NULL || surface->pixels == NULL ||
        ranges_overlap(surface, sizeof(*surface), popover, sizeof(*popover)) ||
        ranges_overlap(surface, sizeof(*surface), style, sizeof(*style)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_surface_t checked_surface;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &checked_surface, surface->width, surface->height,
        surface->stride_pixels, surface->format,
        surface->pixels, surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_menu_popover_layout_t layout;
    status = hios_gfx_menu_popover_layout(
        popover, style, font, surface->width, surface->height,
        anchor_x, anchor_y, &layout);
    if (status != HIOS_GFX_OK) return status;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (ranges_overlap(surface, sizeof(*surface), surface->pixels, surface_bytes) ||
        ranges_overlap(surface->pixels, surface_bytes, popover, sizeof(*popover)) ||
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
         ranges_overlap(workspace, required, popover, sizeof(*popover)) ||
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

    int32_t final_x = 0, final_y = 0;
    int32_t y = layout.y + style->padding;
    for (uint32_t i = 0u; i < popover->item_count; ++i) {
        const hios_gfx_menu_popover_item_t *item = &popover->items[i];
        if ((item->flags & HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR) != 0u) {
            const int32_t line_y = y + style->separator_height / 2;
            status = hios_gfx_fill_rect(
                surface, layout.x + style->padding, line_y,
                layout.width - 2 * style->padding, 1,
                style->separator_color);
            if (status != HIOS_GFX_OK) return status;
            y += style->separator_height;
            continue;
        }

        const int32_t row_x = layout.items[i].x;
        const int32_t row_y = layout.items[i].y;
        if (item->item_id == popover->highlighted_item_id) {
            const hios_gfx_glass_style_t highlight = {
                .tint = style->highlight_tint,
                .border = style->highlight_border,
                .reflection = 0u,
                .corner_radius = (uint16_t)(style->row_height / 2u),
                .reflection_height = 0u,
                .blur_radius = 0u,
                .reserved = { 0u, 0u, 0u }
            };
            status = hios_gfx_draw_glass_panel(
                surface, row_x, row_y, layout.items[i].width,
                layout.items[i].height, &highlight, NULL, 0u);
            if (status != HIOS_GFX_OK) return status;
        }

        const uint32_t label_color =
            (item->flags & HIOS_GFX_MENU_POPOVER_ITEM_DISABLED) != 0u
            ? style->disabled_color : style->label_color;
        if ((item->flags & HIOS_GFX_MENU_POPOVER_ITEM_CHECKED) != 0u) {
            status = draw_checkmark(
                surface, row_x + style->padding / 2,
                row_y + (style->row_height - 12) / 2,
                style->checkmark_color);
            if (status != HIOS_GFX_OK) return status;
        }
        const int32_t label_x = row_x + style->label_left_padding +
            style->checkmark_width;
        const int32_t baseline = row_y + style->text_baseline;
        status = hios_gfx_draw_text(
            surface, font, item->label, item->label_length,
            label_x, baseline, label_color, &final_x, &final_y);
        if (status != HIOS_GFX_OK) return status;

        if (item->shortcut_length != 0u) {
            int32_t shortcut_width = 0;
            status = measure_text(font, item->shortcut, item->shortcut_length,
                                  style->shortcut_color, &shortcut_width);
            if (status != HIOS_GFX_OK) return status;
            const int32_t shortcut_x = layout.x + layout.width -
                style->padding - shortcut_width;
            status = hios_gfx_draw_text(
                surface, font, item->shortcut, item->shortcut_length,
                shortcut_x, baseline, style->shortcut_color,
                &final_x, &final_y);
            if (status != HIOS_GFX_OK) return status;
        }
        y += style->row_height;
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menu_popover_hit_test(
    const hios_gfx_menu_popover_t *popover,
    const hios_gfx_menu_popover_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t anchor_x, int32_t anchor_y,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_menu_popover_hit_t *hit_out)
{
    if (hit_out == NULL ||
        ranges_overlap(hit_out, sizeof(*hit_out), popover, sizeof(*popover)) ||
        ranges_overlap(hit_out, sizeof(*hit_out), style, sizeof(*style)) ||
        (style != NULL && style->background != NULL &&
         ranges_overlap(hit_out, sizeof(*hit_out),
                        style->background, sizeof(*style->background))) ||
        ranges_overlap(hit_out, sizeof(*hit_out), font, sizeof(*font)) ||
        (font != NULL && (font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
         ranges_overlap(hit_out, sizeof(*hit_out),
            font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0])))))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_menu_popover_layout_t layout;
    if (font != NULL) {
        if (font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
            (font->glyph_count != 0u && font->glyphs == NULL))
            return HIOS_GFX_BAD_ARGUMENT;
        for (uint32_t i = 0u; i < font->glyph_count; ++i) {
            const hios_gfx_glyph_t *glyph = &font->glyphs[i];
            if (glyph->bitmap != NULL &&
                ranges_overlap(hit_out, sizeof(*hit_out),
                               glyph->bitmap, glyph->bitmap_bytes))
                return HIOS_GFX_BAD_ARGUMENT;
        }
    }
    hios_gfx_status_t status = hios_gfx_menu_popover_layout(
        popover, style, font, screen_width, screen_height,
        anchor_x, anchor_y, &layout);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_menu_popover_hit_t candidate = {
        .kind = HIOS_GFX_MENU_POPOVER_HIT_NONE,
        .menu_id = popover->menu_id,
        .item_id = 0u,
        .item_index = UINT32_MAX
    };
    for (uint32_t i = 0u; i < layout.item_count; ++i) {
        const int64_t right = (int64_t)layout.items[i].x +
            layout.items[i].width;
        const int64_t bottom = (int64_t)layout.items[i].y +
            layout.items[i].height;
        if (screen_x >= layout.items[i].x &&
            (int64_t)screen_x < right &&
            screen_y >= layout.items[i].y &&
            (int64_t)screen_y < bottom) {
            const hios_gfx_menu_popover_item_t *item = &popover->items[i];
            candidate.item_id = item->item_id;
            candidate.item_index = i;
            if ((item->flags & HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR) != 0u)
                break;
            candidate.kind =
                (item->flags & HIOS_GFX_MENU_POPOVER_ITEM_DISABLED) != 0u
                ? HIOS_GFX_MENU_POPOVER_HIT_DISABLED
                : HIOS_GFX_MENU_POPOVER_HIT_ITEM;
            *hit_out = candidate;
            return HIOS_GFX_OK;
        }
    }
    *hit_out = candidate;
    return HIOS_GFX_NOT_FOUND;
}
