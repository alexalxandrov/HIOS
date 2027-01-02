/* HIOS dark desktop Dock model and renderer. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_DOCK_H
#define HIOS_GFX_DOCK_H

#include "hios_glass.h"
#include "hios_gfx_icon.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_DOCK_MAX_ITEMS 16u
#define HIOS_GFX_DOCK_MAGIC UINT32_C(0x4847444b)
#define HIOS_GFX_DOCK_ITEM_RUNNING UINT32_C(0x01)
#define HIOS_GFX_DOCK_ITEM_SEPARATOR UINT32_C(0x02)
#define HIOS_GFX_DOCK_NO_ITEM UINT32_MAX

typedef enum {
    HIOS_GFX_DOCK_ICON_GRID = HIOS_GFX_ICON_GRID,
    HIOS_GFX_DOCK_ICON_BROWSER = HIOS_GFX_ICON_BROWSER,
    HIOS_GFX_DOCK_ICON_TERMINAL = HIOS_GFX_ICON_TERMINAL,
    HIOS_GFX_DOCK_ICON_FILES = HIOS_GFX_ICON_FILES,
    HIOS_GFX_DOCK_ICON_SETTINGS = HIOS_GFX_ICON_SETTINGS,
    HIOS_GFX_DOCK_ICON_TRASH = HIOS_GFX_ICON_TRASH
} hios_gfx_dock_icon_t;

typedef struct {
    uint32_t app_id;
    uint32_t flags;
    uint32_t tile_color;
    uint32_t glyph_color;
    uint8_t icon_kind;
    uint8_t reserved[3];
} hios_gfx_dock_item_t;

typedef struct {
    uint32_t magic;
    uint32_t count;
    uint32_t hovered_app_id;
    hios_gfx_dock_item_t items[HIOS_GFX_DOCK_MAX_ITEMS];
} hios_gfx_dock_t;

typedef struct {
    const hios_gfx_glass_style_t *panel;
    uint16_t icon_size;
    uint16_t min_icon_size;
    uint16_t max_width;
    uint16_t gap;
    uint16_t horizontal_padding;
    uint16_t vertical_padding;
    uint16_t bottom_margin;
    uint16_t side_margin;
    uint16_t tile_radius;
    uint16_t tile_reflection_height;
    uint16_t indicator_gap;
    uint16_t indicator_width;
    uint16_t indicator_height;
    uint16_t separator_width;
    uint32_t tile_border_color;
    uint32_t tile_reflection_color;
    uint32_t running_indicator_color;
    uint32_t separator_color;
} hios_gfx_dock_style_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    int32_t icon_size;
    uint32_t count;
    struct {
        int32_t x;
        int32_t y;
        int32_t width;
        int32_t height;
        uint32_t app_id;
        uint32_t flags;
    } items[HIOS_GFX_DOCK_MAX_ITEMS];
} hios_gfx_dock_layout_t;

/* Dark, centered, bottom-anchored HIOS Dock style. */
extern const hios_gfx_dock_style_t HIOS_GFX_DOCK_DARK;

hios_gfx_status_t hios_gfx_dock_init(
    hios_gfx_dock_t *dock, const hios_gfx_dock_item_t *items,
    size_t item_count);

hios_gfx_status_t hios_gfx_dock_set_running(
    hios_gfx_dock_t *dock, uint32_t app_id, int running);

/* Set the magnified/hovered icon, or zero to clear hover. */
hios_gfx_status_t hios_gfx_dock_set_hovered(
    hios_gfx_dock_t *dock, uint32_t app_id);

hios_gfx_status_t hios_gfx_dock_layout(
    const hios_gfx_dock_t *dock, const hios_gfx_dock_style_t *style,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_dock_layout_t *layout_out);

/* Renders only to the caller-owned off-screen surface and bounded workspace. */
hios_gfx_status_t hios_gfx_dock_render(
    hios_gfx_surface_t *surface, const hios_gfx_dock_t *dock,
    const hios_gfx_dock_style_t *style,
    void *workspace, size_t workspace_bytes);

/* Returns the item index or HIOS_GFX_NOT_FOUND for the capsule/background. */
hios_gfx_status_t hios_gfx_dock_hit_test(
    const hios_gfx_dock_t *dock, const hios_gfx_dock_style_t *style,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y, uint32_t *item_index_out);

#ifdef __cplusplus
}
#endif
#endif
