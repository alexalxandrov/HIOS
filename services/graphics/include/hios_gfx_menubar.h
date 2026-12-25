/* HIOS transparent desktop menu bar. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_MENUBAR_H
#define HIOS_GFX_MENUBAR_H

#include "hios_glass.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_MENUBAR_MAX_MENUS 8u
#define HIOS_GFX_MENUBAR_MAX_STATUS_ITEMS 8u
#define HIOS_GFX_MENUBAR_LABEL_CODEPOINTS 24u
#define HIOS_GFX_MENUBAR_STATUS_CODEPOINTS 16u
#define HIOS_GFX_MENUBAR_MAGIC UINT32_C(0x48474d42)
#define HIOS_GFX_MENUBAR_NO_ID UINT32_C(0)
#define HIOS_GFX_MENUBAR_NO_ITEM UINT32_MAX

#define HIOS_GFX_MENUBAR_STATUS_ACTIVE UINT32_C(0x01)

typedef enum {
    HIOS_GFX_MENUBAR_ICON_WIFI = 1,
    HIOS_GFX_MENUBAR_ICON_VOLUME = 2,
    HIOS_GFX_MENUBAR_ICON_BATTERY = 3,
    HIOS_GFX_MENUBAR_ICON_CONTROL_CENTER = 4
} hios_gfx_menubar_icon_t;

typedef enum {
    HIOS_GFX_MENUBAR_HIT_NONE = 0,
    HIOS_GFX_MENUBAR_HIT_BRAND = 1,
    HIOS_GFX_MENUBAR_HIT_APP_MENU = 2,
    HIOS_GFX_MENUBAR_HIT_STATUS = 3
} hios_gfx_menubar_hit_kind_t;

typedef struct {
    uint32_t menu_id;
    uint16_t label_length;
    uint16_t reserved;
    uint32_t label[HIOS_GFX_MENUBAR_LABEL_CODEPOINTS];
} hios_gfx_menubar_menu_t;

typedef struct {
    uint32_t item_id;
    uint32_t flags;
    uint8_t icon_kind;
    uint8_t label_length;
    uint16_t reserved;
    uint32_t label[HIOS_GFX_MENUBAR_STATUS_CODEPOINTS];
} hios_gfx_menubar_status_item_t;

typedef struct {
    uint32_t active_app_id;
    uint16_t active_app_label_length;
    uint16_t reserved;
    uint32_t active_app_label[HIOS_GFX_MENUBAR_LABEL_CODEPOINTS];
    uint32_t menu_count;
    hios_gfx_menubar_menu_t menus[HIOS_GFX_MENUBAR_MAX_MENUS];
    uint32_t status_count;
    hios_gfx_menubar_status_item_t status[HIOS_GFX_MENUBAR_MAX_STATUS_ITEMS];
} hios_gfx_menubar_config_t;

typedef struct {
    uint32_t magic;
    uint32_t active_app_id;
    uint16_t active_app_label_length;
    uint16_t reserved;
    uint32_t active_app_label[HIOS_GFX_MENUBAR_LABEL_CODEPOINTS];
    uint32_t menu_count;
    hios_gfx_menubar_menu_t menus[HIOS_GFX_MENUBAR_MAX_MENUS];
    uint32_t status_count;
    hios_gfx_menubar_status_item_t status[HIOS_GFX_MENUBAR_MAX_STATUS_ITEMS];
    uint32_t open_menu_id;
} hios_gfx_menubar_t;

typedef struct {
    const hios_gfx_glass_style_t *background;
    uint16_t height;
    uint16_t left_margin;
    uint16_t right_margin;
    uint16_t brand_size;
    uint16_t brand_right_gap;
    uint16_t active_app_gap;
    uint16_t menu_gap;
    uint16_t menu_horizontal_padding;
    uint16_t menu_vertical_padding;
    uint16_t status_gap;
    uint16_t status_icon_size;
    uint16_t status_label_gap;
    uint16_t text_baseline;
    uint16_t separator_height;
    uint32_t text_color;
    uint32_t active_app_color;
    uint32_t selected_menu_color;
    uint32_t selected_menu_border;
    uint32_t brand_color;
    uint32_t status_color;
    uint32_t status_active_color;
    uint32_t separator_color;
} hios_gfx_menubar_style_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    uint32_t menu_count;
    struct { int32_t x, y, width, height; uint32_t id; } menus[HIOS_GFX_MENUBAR_MAX_MENUS];
    uint32_t status_count;
    struct { int32_t x, y, width, height; uint32_t id; } status[HIOS_GFX_MENUBAR_MAX_STATUS_ITEMS];
    int32_t brand_x;
    int32_t brand_y;
    int32_t brand_size;
} hios_gfx_menubar_layout_t;

typedef struct {
    hios_gfx_menubar_hit_kind_t kind;
    uint32_t item_id;
    uint32_t item_index;
} hios_gfx_menubar_hit_t;

extern const hios_gfx_menubar_style_t HIOS_GFX_MENUBAR_DARK;

hios_gfx_status_t hios_gfx_menubar_init(
    hios_gfx_menubar_t *menubar, const hios_gfx_menubar_config_t *config);

hios_gfx_status_t hios_gfx_menubar_set_open_menu(
    hios_gfx_menubar_t *menubar, uint32_t menu_id);

hios_gfx_status_t hios_gfx_menubar_layout(
    const hios_gfx_menubar_t *menubar,
    const hios_gfx_menubar_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_menubar_layout_t *layout_out);

hios_gfx_status_t hios_gfx_menubar_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_menubar_t *menubar,
    const hios_gfx_menubar_style_t *style,
    const hios_gfx_font_t *font,
    void *workspace, size_t workspace_bytes);

hios_gfx_status_t hios_gfx_menubar_hit_test(
    const hios_gfx_menubar_t *menubar,
    const hios_gfx_menubar_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_menubar_hit_t *hit_out);

#ifdef __cplusplus
}
#endif
#endif
