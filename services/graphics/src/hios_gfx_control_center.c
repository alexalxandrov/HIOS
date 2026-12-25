/* HIOS desktop Control Center panel renderer. SPDX-License-Identifier: MIT. */
#include "hios_gfx_control_center.h"

#include <limits.h>
#include <string.h>

static const hios_gfx_glass_style_t HIOS_GFX_CONTROL_CENTER_GLASS_DARK = {
    .tint = HIOS_GFX_THEME_CONTROL_CENTER_GLASS_TINT,
    .border = HIOS_GFX_THEME_CONTROL_CENTER_GLASS_BORDER,
    .reflection = HIOS_GFX_THEME_CONTROL_CENTER_GLASS_REFLECTION,
    .corner_radius = HIOS_GFX_THEME_CONTROL_CENTER_GLASS_RADIUS,
    .reflection_height = HIOS_GFX_THEME_CONTROL_CENTER_GLASS_REFLECTION_HEIGHT,
    .blur_radius = HIOS_GFX_THEME_CONTROL_CENTER_GLASS_BLUR_RADIUS,
    .reserved = { 0u, 0u, 0u }
};

const hios_gfx_control_center_style_t HIOS_GFX_CONTROL_CENTER_DARK = {
    .background = &HIOS_GFX_CONTROL_CENTER_GLASS_DARK,
    .width = HIOS_GFX_THEME_CONTROL_CENTER_WIDTH,
    .side_margin = HIOS_GFX_THEME_CONTROL_CENTER_SIDE_MARGIN,
    .top_gap = HIOS_GFX_THEME_CONTROL_CENTER_TOP_GAP,
    .padding = HIOS_GFX_THEME_CONTROL_CENTER_PADDING,
    .header_height = HIOS_GFX_THEME_CONTROL_CENTER_HEADER_HEIGHT,
    .header_baseline = HIOS_GFX_THEME_CONTROL_CENTER_HEADER_BASELINE,
    .section_gap = HIOS_GFX_THEME_CONTROL_CENTER_SECTION_GAP,
    .toggle_height = HIOS_GFX_THEME_CONTROL_CENTER_TOGGLE_HEIGHT,
    .toggle_gap = HIOS_GFX_THEME_CONTROL_CENTER_TOGGLE_GAP,
    .toggle_column_gap = HIOS_GFX_THEME_CONTROL_CENTER_TOGGLE_COLUMN_GAP,
    .toggle_icon_size = HIOS_GFX_THEME_CONTROL_CENTER_TOGGLE_ICON_SIZE,
    .toggle_icon_gap = HIOS_GFX_THEME_CONTROL_CENTER_TOGGLE_ICON_GAP,
    .switch_width = HIOS_GFX_THEME_CONTROL_CENTER_SWITCH_WIDTH,
    .switch_height = HIOS_GFX_THEME_CONTROL_CENTER_SWITCH_HEIGHT,
    .switch_knob_size = HIOS_GFX_THEME_CONTROL_CENTER_SWITCH_KNOB_SIZE,
    .slider_height = HIOS_GFX_THEME_CONTROL_CENTER_SLIDER_HEIGHT,
    .slider_track_height = HIOS_GFX_THEME_CONTROL_CENTER_SLIDER_TRACK_HEIGHT,
    .slider_thumb_size = HIOS_GFX_THEME_CONTROL_CENTER_SLIDER_THUMB_SIZE,
    .title_color = HIOS_GFX_THEME_CONTROL_CENTER_TITLE_COLOR,
    .label_color = HIOS_GFX_THEME_CONTROL_CENTER_LABEL_COLOR,
    .icon_color = HIOS_GFX_THEME_CONTROL_CENTER_ICON_COLOR,
    .toggle_on_tint = HIOS_GFX_THEME_CONTROL_CENTER_TOGGLE_ON_TINT,
    .toggle_off_tint = HIOS_GFX_THEME_CONTROL_CENTER_TOGGLE_OFF_TINT,
    .tile_border = HIOS_GFX_THEME_CONTROL_CENTER_TILE_BORDER,
    .switch_on_color = HIOS_GFX_THEME_CONTROL_CENTER_SWITCH_ON_COLOR,
    .switch_off_color = HIOS_GFX_THEME_CONTROL_CENTER_SWITCH_OFF_COLOR,
    .switch_knob_color = HIOS_GFX_THEME_CONTROL_CENTER_SWITCH_KNOB_COLOR,
    .slider_track_color = HIOS_GFX_THEME_CONTROL_CENTER_SLIDER_TRACK_COLOR,
    .slider_fill_color = HIOS_GFX_THEME_CONTROL_CENTER_SLIDER_FILL_COLOR,
    .slider_thumb_color = HIOS_GFX_THEME_CONTROL_CENTER_SLIDER_THUMB_COLOR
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
    return icon >= HIOS_GFX_CONTROL_CENTER_ICON_WIFI &&
        icon <= HIOS_GFX_CONTROL_CENTER_ICON_DISPLAY;
}

static int codepoints_valid(const uint32_t *text, size_t count)
{
    if (count > HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS ||
        (count != 0u && text == NULL)) return 0;
    for (size_t i = 0u; i < count; ++i) {
        const uint32_t cp = text[i];
        if (cp == 0u || cp > UINT32_C(0x10ffff) ||
            (cp >= UINT32_C(0xd800) && cp <= UINT32_C(0xdfff)) ||
            cp == 0x0au) return 0;
    }
    return 1;
}

static hios_gfx_status_t panel_validate(
    const hios_gfx_control_center_t *panel)
{
    if (panel == NULL || panel->magic != HIOS_GFX_CONTROL_CENTER_MAGIC ||
        panel->open > 1u || panel->reserved0[0] != 0u ||
        panel->reserved0[1] != 0u || panel->reserved0[2] != 0u ||
        panel->reserved1 != 0u ||
        panel->title_length == 0u ||
        !codepoints_valid(panel->title, panel->title_length) ||
        panel->toggle_count > HIOS_GFX_CONTROL_CENTER_MAX_TOGGLES ||
        panel->slider_count > HIOS_GFX_CONTROL_CENTER_MAX_SLIDERS)
        return HIOS_GFX_BAD_ARGUMENT;

    for (uint32_t i = 0u; i < panel->toggle_count; ++i) {
        const hios_gfx_control_center_toggle_t *toggle = &panel->toggles[i];
        if (toggle->id == 0u || !icon_valid(toggle->icon_kind) ||
            toggle->enabled > 1u || toggle->label_length == 0u ||
            !codepoints_valid(toggle->label, toggle->label_length))
            return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t j = 0u; j < i; ++j)
            if (panel->toggles[j].id == toggle->id)
                return HIOS_GFX_CORRUPT_STATE;
    }
    for (uint32_t i = 0u; i < panel->slider_count; ++i) {
        const hios_gfx_control_center_slider_t *slider = &panel->sliders[i];
        if (slider->id == 0u || slider->value_percent > 100u ||
            slider->reserved[0] != 0u || slider->reserved[1] != 0u ||
            slider->reserved[2] != 0u || slider->reserved2 != 0u ||
            slider->label_length == 0u ||
            !codepoints_valid(slider->label, slider->label_length))
            return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t j = 0u; j < i; ++j)
            if (panel->sliders[j].id == slider->id)
                return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t j = 0u; j < panel->toggle_count; ++j)
            if (panel->toggles[j].id == slider->id)
                return HIOS_GFX_CORRUPT_STATE;
    }
    return HIOS_GFX_OK;
}

static hios_gfx_status_t style_validate(
    const hios_gfx_control_center_style_t *style)
{
    if (style == NULL || style->background == NULL ||
        style->width < 240u || style->side_margin == 0u ||
        style->top_gap == 0u || style->padding == 0u ||
        style->header_height < 16u || style->header_baseline == 0u ||
        style->header_baseline >= style->header_height ||
        style->toggle_height < 40u || style->toggle_gap == 0u ||
        style->toggle_column_gap == 0u || style->toggle_icon_size < 8u ||
        style->toggle_icon_gap == 0u || style->switch_width < 24u ||
        style->switch_height < 12u ||
        style->switch_knob_size == 0u ||
        style->switch_knob_size + 4u > style->switch_width ||
        style->switch_knob_size > style->switch_height ||
        style->slider_height < 36u || style->slider_track_height == 0u ||
        style->slider_track_height + 8u > style->slider_height ||
        style->slider_thumb_size < style->slider_track_height ||
        style->background->blur_radius > HIOS_GFX_GLASS_MAX_BLUR_RADIUS ||
        style->background->corner_radius == 0u ||
        !color_valid(style->background->tint) ||
        !color_valid(style->background->border) ||
        !color_valid(style->background->reflection) ||
        !color_valid(style->title_color) || !color_valid(style->label_color) ||
        !color_valid(style->icon_color) ||
        !color_valid(style->toggle_on_tint) ||
        !color_valid(style->toggle_off_tint) ||
        !color_valid(style->tile_border) ||
        !color_valid(style->switch_on_color) ||
        !color_valid(style->switch_off_color) ||
        !color_valid(style->switch_knob_color) ||
        !color_valid(style->slider_track_color) ||
        !color_valid(style->slider_fill_color) ||
        !color_valid(style->slider_thumb_color))
        return HIOS_GFX_BAD_ARGUMENT;
    return HIOS_GFX_OK;
}

static hios_gfx_status_t measure_text(
    const hios_gfx_font_t *font, const uint32_t *text,
    size_t count, uint32_t color, int32_t *width_out)
{
    if (width_out == NULL || count > HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS ||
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

static const uint8_t *icon_pattern(uint8_t icon)
{
    static const uint8_t patterns[][7] = {
        { 0x08u, 0x22u, 0x55u, 0x08u, 0x22u, 0x00u, 0x08u }, /* Wi-Fi */
        { 0x08u, 0x18u, 0x28u, 0x7fu, 0x28u, 0x18u, 0x08u }, /* Bluetooth */
        { 0x1cu, 0x22u, 0x41u, 0x41u, 0x22u, 0x1cu, 0x00u }, /* Focus */
        { 0x08u, 0x18u, 0x3eu, 0x7fu, 0x3eu, 0x18u, 0x08u }, /* Airplane */
        { 0x10u, 0x18u, 0x1cu, 0x7fu, 0x1cu, 0x18u, 0x10u }, /* Sound */
        { 0x7fu, 0x41u, 0x5du, 0x41u, 0x5du, 0x41u, 0x7fu }  /* Display */
    };
    return icon_valid(icon) ? patterns[icon - 1u] : NULL;
}

static hios_gfx_status_t draw_icon(
    hios_gfx_surface_t *surface, int32_t x, int32_t y,
    int32_t size, uint8_t icon, uint32_t color)
{
    const uint8_t *pattern = icon_pattern(icon);
    if (pattern == NULL) return HIOS_GFX_CORRUPT_STATE;
    int32_t pixel = size / 7;
    if (pixel < 1) pixel = 1;
    const int32_t glyph_size = pixel * 7;
    const int32_t left = x + (size - glyph_size) / 2;
    const int32_t top = y + (size - glyph_size) / 2;
    for (int32_t row = 0; row < 7; ++row)
        for (int32_t column = 0; column < 7; ++column)
            if ((pattern[row] & (uint8_t)(1u << (6 - column))) != 0u) {
                const hios_gfx_status_t status = hios_gfx_fill_rect(
                    surface, left + column * pixel, top + row * pixel,
                    pixel, pixel, color);
                if (status != HIOS_GFX_OK) return status;
            }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_control_center_init(
    hios_gfx_control_center_t *panel,
    const hios_gfx_control_center_config_t *config)
{
    if (panel == NULL || config == NULL ||
        ranges_overlap(panel, sizeof(*panel), config, sizeof(*config)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_control_center_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = HIOS_GFX_CONTROL_CENTER_MAGIC;
    candidate.title_length = config->title_length;
    candidate.reserved1 = config->reserved;
    memcpy(candidate.title, config->title, sizeof(candidate.title));
    candidate.toggle_count = config->toggle_count;
    candidate.slider_count = config->slider_count;
    if (candidate.toggle_count > HIOS_GFX_CONTROL_CENTER_MAX_TOGGLES ||
        candidate.slider_count > HIOS_GFX_CONTROL_CENTER_MAX_SLIDERS)
        return HIOS_GFX_BAD_ARGUMENT;
    memcpy(candidate.toggles, config->toggles, sizeof(candidate.toggles));
    memcpy(candidate.sliders, config->sliders, sizeof(candidate.sliders));

    const hios_gfx_status_t status = panel_validate(&candidate);
    if (status != HIOS_GFX_OK) return status;
    *panel = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_control_center_set_open(
    hios_gfx_control_center_t *panel, int open)
{
    const hios_gfx_status_t status = panel_validate(panel);
    if (status != HIOS_GFX_OK || (open != 0 && open != 1))
        return HIOS_GFX_BAD_ARGUMENT;
    panel->open = (uint8_t)open;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_control_center_set_toggle(
    hios_gfx_control_center_t *panel, uint32_t id, int enabled)
{
    if (panel_validate(panel) != HIOS_GFX_OK || id == 0u ||
        (enabled != 0 && enabled != 1))
        return HIOS_GFX_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < panel->toggle_count; ++i)
        if (panel->toggles[i].id == id) {
            panel->toggles[i].enabled = (uint8_t)enabled;
            return HIOS_GFX_OK;
        }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_control_center_set_slider(
    hios_gfx_control_center_t *panel, uint32_t id, uint32_t value_percent)
{
    if (panel_validate(panel) != HIOS_GFX_OK || id == 0u ||
        value_percent > 100u)
        return HIOS_GFX_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < panel->slider_count; ++i)
        if (panel->sliders[i].id == id) {
            panel->sliders[i].value_percent = (uint8_t)value_percent;
            return HIOS_GFX_OK;
        }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_control_center_layout(
    const hios_gfx_control_center_t *panel,
    const hios_gfx_control_center_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_control_center_layout_t *layout_out)
{
    if (layout_out == NULL ||
        ranges_overlap(layout_out, sizeof(*layout_out), panel, sizeof(*panel)) ||
        ranges_overlap(layout_out, sizeof(*layout_out), style, sizeof(*style)) ||
        ranges_overlap(layout_out, sizeof(*layout_out), font, sizeof(*font)) ||
        (font != NULL && ranges_overlap(layout_out, sizeof(*layout_out),
            font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0]))))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_status_t status = panel_validate(panel);
    if (status != HIOS_GFX_OK) return status;
    status = style_validate(style);
    if (status != HIOS_GFX_OK) return status;
    if (!panel->open) return HIOS_GFX_NOT_FOUND;
    if (font == NULL || font->line_height > style->header_height ||
        screen_width <= 2u * style->side_margin ||
        screen_width > HIOS_GFX_MAX_DIMENSION ||
        screen_height > HIOS_GFX_MAX_DIMENSION)
        return HIOS_GFX_BAD_GEOMETRY;

    const int32_t inner_width =
        (int32_t)style->width - 2 * (int32_t)style->padding;
    const int32_t column_width =
        (inner_width - (int32_t)style->toggle_column_gap) / 2;
    if (inner_width <= (int32_t)style->slider_thumb_size ||
        column_width <= 0 ||
        style->toggle_icon_size >= style->toggle_height ||
        HIOS_GFX_THEME_CONTROL_CENTER_TILE_RADIUS >
            style->toggle_height / 2u ||
        (int32_t)style->toggle_icon_size + style->toggle_icon_gap +
            style->switch_width + (int32_t)style->padding >= column_width ||
        style->width > screen_width - 2u * style->side_margin)
        return HIOS_GFX_BAD_GEOMETRY;

    int32_t title_width = 0;
    status = measure_text(font, panel->title, panel->title_length,
                          style->title_color, &title_width);
    if (status != HIOS_GFX_OK) return status;
    if (title_width > inner_width) return HIOS_GFX_BAD_GEOMETRY;

    uint64_t height = 2u * (uint64_t)style->padding +
        style->header_height;
    uint32_t toggle_rows = (panel->toggle_count + 1u) / 2u;
    if (toggle_rows != 0u)
        height += style->section_gap +
            (uint64_t)toggle_rows * style->toggle_height +
            (uint64_t)(toggle_rows - 1u) * style->toggle_gap;

    for (uint32_t i = 0u; i < panel->toggle_count; ++i) {
        int32_t label_width = 0;
        status = measure_text(font, panel->toggles[i].label,
            panel->toggles[i].label_length, style->label_color, &label_width);
        if (status != HIOS_GFX_OK) return status;
        const int32_t max_label = column_width - (int32_t)style->toggle_icon_size -
            (int32_t)style->toggle_icon_gap - (int32_t)style->switch_width -
            (int32_t)style->padding;
        if (label_width > max_label) return HIOS_GFX_BAD_GEOMETRY;
    }

    if (panel->slider_count != 0u) {
        if (toggle_rows != 0u) height += style->section_gap;
        height += (uint64_t)panel->slider_count * style->slider_height +
            (uint64_t)(panel->slider_count - 1u) * style->toggle_gap;
    }
    if (height > HIOS_GFX_MAX_DIMENSION ||
        height + HIOS_GFX_THEME_MENUBAR_HEIGHT + style->top_gap > screen_height ||
        style->background->reflection_height > height ||
        style->background->corner_radius >
            (style->width < height ? style->width : height) / 2u)
        return HIOS_GFX_BAD_GEOMETRY;

    hios_gfx_control_center_layout_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.width = style->width;
    candidate.height = (int32_t)height;
    candidate.x = (int32_t)screen_width - style->side_margin - style->width;
    candidate.y = HIOS_GFX_THEME_MENUBAR_HEIGHT + style->top_gap;
    candidate.title_x = candidate.x + style->padding;
    candidate.title_baseline = candidate.y + style->padding +
        style->header_baseline;
    candidate.toggle_count = panel->toggle_count;
    const int32_t toggle_y0 = candidate.y + style->padding + style->header_height +
        (toggle_rows != 0u ? style->section_gap : 0u);
    for (uint32_t i = 0u; i < panel->toggle_count; ++i) {
        const uint32_t row = i / 2u;
        const uint32_t column = i % 2u;
        candidate.toggles[i].x = candidate.x + style->padding +
            (int32_t)column * (column_width + style->toggle_column_gap);
        candidate.toggles[i].y = toggle_y0 +
            (int32_t)row * (style->toggle_height + style->toggle_gap);
        candidate.toggles[i].width = column_width;
        candidate.toggles[i].height = style->toggle_height;
        candidate.toggles[i].id = panel->toggles[i].id;
    }

    candidate.slider_count = panel->slider_count;
    int32_t slider_y = toggle_y0;
    if (toggle_rows != 0u)
        slider_y += (int32_t)toggle_rows *
            (style->toggle_height) + (int32_t)(toggle_rows - 1u) *
            style->toggle_gap + style->section_gap;
    for (uint32_t i = 0u; i < panel->slider_count; ++i) {
        candidate.sliders[i].x = candidate.x + style->padding;
        candidate.sliders[i].y = slider_y +
            (int32_t)i * (style->slider_height + style->toggle_gap);
        candidate.sliders[i].width = inner_width;
        candidate.sliders[i].height = style->slider_height;
        candidate.sliders[i].track_x = candidate.sliders[i].x;
        candidate.sliders[i].track_width = inner_width;
        candidate.sliders[i].track_height = style->slider_track_height;
        candidate.sliders[i].track_y = candidate.sliders[i].y +
            style->slider_height - style->slider_track_height - 8;
        candidate.sliders[i].id = panel->sliders[i].id;
        int32_t label_width = 0;
        status = measure_text(font, panel->sliders[i].label,
            panel->sliders[i].label_length, style->label_color, &label_width);
        if (status != HIOS_GFX_OK) return status;
        if (label_width > inner_width) return HIOS_GFX_BAD_GEOMETRY;
    }

    *layout_out = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_control_center_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_control_center_t *panel,
    const hios_gfx_control_center_style_t *style,
    const hios_gfx_font_t *font,
    void *workspace, size_t workspace_bytes)
{
    if (surface == NULL || surface->pixels == NULL ||
        ranges_overlap(surface, sizeof(*surface), panel, sizeof(*panel)) ||
        ranges_overlap(surface, sizeof(*surface), style, sizeof(*style)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_surface_t checked_surface;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &checked_surface, surface->width, surface->height,
        surface->stride_pixels, surface->format,
        surface->pixels, surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_control_center_layout_t layout;
    status = hios_gfx_control_center_layout(
        panel, style, font, surface->width, surface->height, &layout);
    if (status != HIOS_GFX_OK) return status;

    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (ranges_overlap(surface, sizeof(*surface), surface->pixels, surface_bytes) ||
        ranges_overlap(surface->pixels, surface_bytes, panel, sizeof(*panel)) ||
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
         ranges_overlap(workspace, required, panel, sizeof(*panel)) ||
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
    status = hios_gfx_draw_text(
        surface, font, panel->title, panel->title_length,
        layout.title_x, layout.title_baseline,
        style->title_color, &final_x, &final_y);
    if (status != HIOS_GFX_OK) return status;

    for (uint32_t i = 0u; i < panel->toggle_count; ++i) {
        const hios_gfx_control_center_toggle_t *toggle = &panel->toggles[i];
        const int32_t x = layout.toggles[i].x;
        const int32_t y = layout.toggles[i].y;
        const hios_gfx_glass_style_t tile = {
            .tint = toggle->enabled ? style->toggle_on_tint : style->toggle_off_tint,
            .border = style->tile_border,
            .reflection = 0u,
            .corner_radius = HIOS_GFX_THEME_CONTROL_CENTER_TILE_RADIUS,
            .reflection_height = 0u,
            .blur_radius = 0u,
            .reserved = { 0u, 0u, 0u }
        };
        status = hios_gfx_draw_glass_panel(
            surface, x, y, layout.toggles[i].width,
            layout.toggles[i].height, &tile, NULL, 0u);
        if (status != HIOS_GFX_OK) return status;
        status = draw_icon(
            surface, x + style->padding / 2,
            y + (layout.toggles[i].height - style->toggle_icon_size) / 2,
            style->toggle_icon_size, toggle->icon_kind, style->icon_color);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_draw_text(
            surface, font, toggle->label, toggle->label_length,
            x + style->padding / 2 + style->toggle_icon_size +
                style->toggle_icon_gap,
            y + (layout.toggles[i].height + font->line_height) / 2,
            style->label_color, &final_x, &final_y);
        if (status != HIOS_GFX_OK) return status;

        const int32_t switch_x = x + layout.toggles[i].width -
            style->switch_width - style->padding / 2;
        const int32_t switch_y = y +
            (layout.toggles[i].height - style->switch_height) / 2;
        const hios_gfx_glass_style_t switch_style = {
            .tint = toggle->enabled ? style->switch_on_color : style->switch_off_color,
            .border = style->tile_border,
            .reflection = 0u,
            .corner_radius = style->switch_height / 2u,
            .reflection_height = 0u,
            .blur_radius = 0u,
            .reserved = { 0u, 0u, 0u }
        };
        status = hios_gfx_draw_glass_panel(
            surface, switch_x, switch_y,
            style->switch_width, style->switch_height,
            &switch_style, NULL, 0u);
        if (status != HIOS_GFX_OK) return status;
        const int32_t knob_x = toggle->enabled
            ? switch_x + style->switch_width - style->switch_knob_size - 2
            : switch_x + 2;
        const int32_t knob_y = switch_y +
            (style->switch_height - style->switch_knob_size) / 2;
        const hios_gfx_glass_style_t knob_style = {
            .tint = style->switch_knob_color,
            .border = 0u,
            .reflection = 0u,
            .corner_radius = style->switch_knob_size / 2u,
            .reflection_height = 0u,
            .blur_radius = 0u,
            .reserved = { 0u, 0u, 0u }
        };
        status = hios_gfx_draw_glass_panel(
            surface, knob_x, knob_y,
            style->switch_knob_size, style->switch_knob_size,
            &knob_style, NULL, 0u);
        if (status != HIOS_GFX_OK) return status;
    }

    for (uint32_t i = 0u; i < panel->slider_count; ++i) {
        const hios_gfx_control_center_slider_t *slider = &panel->sliders[i];
        const int32_t x = layout.sliders[i].x;
        const int32_t y = layout.sliders[i].y;
        status = hios_gfx_draw_text(
            surface, font, slider->label, slider->label_length,
            x, y + font->line_height + 2,
            style->label_color, &final_x, &final_y);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_fill_rect(
            surface, layout.sliders[i].track_x,
            layout.sliders[i].track_y,
            layout.sliders[i].track_width,
            layout.sliders[i].track_height, style->slider_track_color);
        if (status != HIOS_GFX_OK) return status;
        const int32_t fill_width =
            (layout.sliders[i].track_width * slider->value_percent) / 100;
        if (fill_width > 0) {
            status = hios_gfx_fill_rect(
                surface, layout.sliders[i].track_x,
                layout.sliders[i].track_y,
                fill_width, layout.sliders[i].track_height,
                style->slider_fill_color);
            if (status != HIOS_GFX_OK) return status;
        }
        const int32_t thumb_x = layout.sliders[i].track_x +
            ((layout.sliders[i].track_width - style->slider_thumb_size) *
             slider->value_percent) / 100;
        const int32_t thumb_y = layout.sliders[i].track_y +
            (layout.sliders[i].track_height - style->slider_thumb_size) / 2;
        const hios_gfx_glass_style_t thumb = {
            .tint = style->slider_thumb_color,
            .border = style->tile_border,
            .reflection = 0u,
            .corner_radius = style->slider_thumb_size / 2u,
            .reflection_height = 0u,
            .blur_radius = 0u,
            .reserved = { 0u, 0u, 0u }
        };
        status = hios_gfx_draw_glass_panel(
            surface, thumb_x, thumb_y,
            style->slider_thumb_size, style->slider_thumb_size,
            &thumb, NULL, 0u);
        if (status != HIOS_GFX_OK) return status;
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_control_center_hit_test(
    const hios_gfx_control_center_t *panel,
    const hios_gfx_control_center_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_control_center_hit_t *hit_out)
{
    if (hit_out == NULL ||
        ranges_overlap(hit_out, sizeof(*hit_out), panel, sizeof(*panel)) ||
        ranges_overlap(hit_out, sizeof(*hit_out), style, sizeof(*style)) ||
        ranges_overlap(hit_out, sizeof(*hit_out), font, sizeof(*font)) ||
        (font != NULL && ranges_overlap(hit_out, sizeof(*hit_out),
            font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0]))))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_control_center_layout_t layout;
    hios_gfx_status_t status = hios_gfx_control_center_layout(
        panel, style, font, screen_width, screen_height, &layout);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_control_center_hit_t candidate = {
        .kind = HIOS_GFX_CONTROL_CENTER_HIT_NONE,
        .control_id = 0u,
        .control_index = UINT32_MAX,
        .value_percent = 0u
    };
    for (uint32_t i = 0u; i < layout.toggle_count; ++i) {
        const int64_t right = (int64_t)layout.toggles[i].x +
            layout.toggles[i].width;
        const int64_t bottom = (int64_t)layout.toggles[i].y +
            layout.toggles[i].height;
        if (screen_x >= layout.toggles[i].x &&
            (int64_t)screen_x < right &&
            screen_y >= layout.toggles[i].y &&
            (int64_t)screen_y < bottom) {
            candidate.kind = HIOS_GFX_CONTROL_CENTER_HIT_TOGGLE;
            candidate.control_id = layout.toggles[i].id;
            candidate.control_index = i;
            *hit_out = candidate;
            return HIOS_GFX_OK;
        }
    }
    for (uint32_t i = 0u; i < layout.slider_count; ++i) {
        const int64_t right = (int64_t)layout.sliders[i].x +
            layout.sliders[i].width;
        const int64_t bottom = (int64_t)layout.sliders[i].y +
            layout.sliders[i].height;
        if (screen_x >= layout.sliders[i].x &&
            (int64_t)screen_x < right &&
            screen_y >= layout.sliders[i].y &&
            (int64_t)screen_y < bottom) {
            const int32_t relative_x = screen_x - layout.sliders[i].track_x;
            int32_t percent =
                (relative_x * 100) / (layout.sliders[i].track_width - 1);
            if (percent < 0) percent = 0;
            if (percent > 100) percent = 100;
            candidate.kind = HIOS_GFX_CONTROL_CENTER_HIT_SLIDER;
            candidate.control_id = layout.sliders[i].id;
            candidate.control_index = i;
            candidate.value_percent = (uint8_t)percent;
            *hit_out = candidate;
            return HIOS_GFX_OK;
        }
    }
    *hit_out = candidate;
    return HIOS_GFX_NOT_FOUND;
}
