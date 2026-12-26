/* HIOS desktop application-menu popover. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_MENU_POPOVER_H
#define HIOS_GFX_MENU_POPOVER_H

#include "hios_glass.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_MENU_POPOVER_MAX_ITEMS 16u
#define HIOS_GFX_MENU_POPOVER_LABEL_CODEPOINTS 32u
#define HIOS_GFX_MENU_POPOVER_SHORTCUT_CODEPOINTS 16u
#define HIOS_GFX_MENU_POPOVER_MAGIC UINT32_C(0x48474d50)

#define HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR UINT32_C(0x01)
#define HIOS_GFX_MENU_POPOVER_ITEM_DISABLED UINT32_C(0x02)
#define HIOS_GFX_MENU_POPOVER_ITEM_CHECKED UINT32_C(0x04)

typedef enum {
    HIOS_GFX_MENU_POPOVER_HIT_NONE = 0,
    HIOS_GFX_MENU_POPOVER_HIT_ITEM = 1,
    HIOS_GFX_MENU_POPOVER_HIT_DISABLED = 2
} hios_gfx_menu_popover_hit_kind_t;

typedef struct {
    uint32_t item_id;
    uint32_t flags;
    uint16_t label_length;
    uint16_t shortcut_length;
    uint32_t label[HIOS_GFX_MENU_POPOVER_LABEL_CODEPOINTS];
    uint32_t shortcut[HIOS_GFX_MENU_POPOVER_SHORTCUT_CODEPOINTS];
} hios_gfx_menu_popover_item_t;

typedef struct {
    uint32_t menu_id;
    uint32_t item_count;
    hios_gfx_menu_popover_item_t items[HIOS_GFX_MENU_POPOVER_MAX_ITEMS];
} hios_gfx_menu_popover_config_t;

typedef struct {
    uint32_t magic;
    uint32_t menu_id;
    uint8_t open;
    uint8_t reserved[3];
    uint32_t highlighted_item_id;
    uint32_t item_count;
    hios_gfx_menu_popover_item_t items[HIOS_GFX_MENU_POPOVER_MAX_ITEMS];
} hios_gfx_menu_popover_t;

typedef struct {
    const hios_gfx_glass_style_t *background;
    uint16_t width;
    uint16_t screen_margin;
    uint16_t row_height;
    uint16_t separator_height;
    uint16_t padding;
    uint16_t label_left_padding;
    uint16_t shortcut_gap;
    uint16_t checkmark_width;
    uint16_t text_baseline;
    uint32_t label_color;
    uint32_t shortcut_color;
    uint32_t disabled_color;
    uint32_t highlight_tint;
    uint32_t highlight_border;
    uint32_t checkmark_color;
    uint32_t separator_color;
} hios_gfx_menu_popover_style_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    uint32_t item_count;
    struct { int32_t x, y, width, height; uint32_t id; uint32_t flags; } items[HIOS_GFX_MENU_POPOVER_MAX_ITEMS];
} hios_gfx_menu_popover_layout_t;

typedef struct {
    hios_gfx_menu_popover_hit_kind_t kind;
    uint32_t menu_id;
    uint32_t item_id;
    uint32_t item_index;
} hios_gfx_menu_popover_hit_t;

extern const hios_gfx_menu_popover_style_t HIOS_GFX_MENU_POPOVER_DARK;

hios_gfx_status_t hios_gfx_menu_popover_init(
    hios_gfx_menu_popover_t *popover,
    const hios_gfx_menu_popover_config_t *config);

hios_gfx_status_t hios_gfx_menu_popover_set_open(
    hios_gfx_menu_popover_t *popover, int open);

hios_gfx_status_t hios_gfx_menu_popover_set_highlight(
    hios_gfx_menu_popover_t *popover, uint32_t item_id);

hios_gfx_status_t hios_gfx_menu_popover_set_checked(
    hios_gfx_menu_popover_t *popover, uint32_t item_id, int checked);

hios_gfx_status_t hios_gfx_menu_popover_layout(
    const hios_gfx_menu_popover_t *popover,
    const hios_gfx_menu_popover_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t anchor_x, int32_t anchor_y,
    hios_gfx_menu_popover_layout_t *layout_out);

hios_gfx_status_t hios_gfx_menu_popover_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_menu_popover_t *popover,
    const hios_gfx_menu_popover_style_t *style,
    const hios_gfx_font_t *font,
    int32_t anchor_x, int32_t anchor_y,
    void *workspace, size_t workspace_bytes);

hios_gfx_status_t hios_gfx_menu_popover_hit_test(
    const hios_gfx_menu_popover_t *popover,
    const hios_gfx_menu_popover_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t anchor_x, int32_t anchor_y,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_menu_popover_hit_t *hit_out);

#ifdef __cplusplus
}
#endif
#endif
