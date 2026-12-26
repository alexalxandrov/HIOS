/* HIOS local application launcher. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_LAUNCHER_H
#define HIOS_GFX_LAUNCHER_H

#include "hios_glass.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_LAUNCHER_MAX_APPS 32u
#define HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS 32u
#define HIOS_GFX_LAUNCHER_LABEL_CODEPOINTS 32u
#define HIOS_GFX_LAUNCHER_DETAIL_CODEPOINTS 48u
#define HIOS_GFX_LAUNCHER_VISIBLE_ROWS 8u
#define HIOS_GFX_LAUNCHER_MAGIC UINT32_C(0x48474c41)

#define HIOS_GFX_LAUNCHER_APP_DISABLED UINT32_C(0x01)
#define HIOS_GFX_LAUNCHER_APP_RUNNING UINT32_C(0x02)
#define HIOS_GFX_LAUNCHER_APP_FAVORITE UINT32_C(0x04)

typedef struct {
    uint32_t app_id;
    uint32_t flags;
    uint32_t tile_color;
    uint32_t glyph_color;
    uint8_t icon_kind;
    uint8_t reserved[3];
    uint16_t label_length;
    uint16_t detail_length;
    uint32_t label[HIOS_GFX_LAUNCHER_LABEL_CODEPOINTS];
    uint32_t detail[HIOS_GFX_LAUNCHER_DETAIL_CODEPOINTS];
} hios_gfx_launcher_app_t;

typedef struct {
    uint32_t app_count;
    hios_gfx_launcher_app_t apps[HIOS_GFX_LAUNCHER_MAX_APPS];
} hios_gfx_launcher_config_t;

typedef struct {
    uint32_t magic;
    uint8_t open;
    uint8_t reserved[3];
    uint16_t query_length;
    uint16_t reserved2;
    uint32_t query[HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS];
    uint32_t app_count;
    hios_gfx_launcher_app_t apps[HIOS_GFX_LAUNCHER_MAX_APPS];
    uint32_t result_count;
    uint8_t result_indices[HIOS_GFX_LAUNCHER_MAX_APPS];
    uint32_t selected_result;
    uint32_t first_visible_result;
} hios_gfx_launcher_t;

typedef struct {
    const hios_gfx_glass_style_t *background;
    uint16_t width;
    uint16_t max_width;
    uint16_t screen_margin;
    uint16_t top_padding;
    uint16_t bottom_padding;
    uint16_t search_height;
    uint16_t search_gap;
    uint16_t row_height;
    uint16_t row_gap;
    uint16_t icon_size;
    uint16_t icon_gap;
    uint16_t label_baseline;
    uint16_t detail_baseline;
    uint16_t tile_radius;
    uint16_t highlight_radius;
    uint32_t search_tint;
    uint32_t search_border;
    uint32_t row_highlight_tint;
    uint32_t row_highlight_border;
    uint32_t label_color;
    uint32_t detail_color;
    uint32_t disabled_color;
    uint32_t icon_border;
    uint32_t running_color;
    uint32_t favorite_color;
} hios_gfx_launcher_style_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    int32_t search_x;
    int32_t search_y;
    int32_t search_width;
    int32_t search_height;
    uint32_t visible_count;
    struct {
        int32_t x, y, width, height;
        uint32_t app_id;
        uint32_t app_index;
    } rows[HIOS_GFX_LAUNCHER_VISIBLE_ROWS];
} hios_gfx_launcher_layout_t;

extern const hios_gfx_launcher_style_t HIOS_GFX_LAUNCHER_DARK;

hios_gfx_status_t hios_gfx_launcher_init(
    hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_config_t *config);

hios_gfx_status_t hios_gfx_launcher_set_open(
    hios_gfx_launcher_t *launcher, int open);

hios_gfx_status_t hios_gfx_launcher_set_query(
    hios_gfx_launcher_t *launcher, const uint32_t *query, size_t query_length);

hios_gfx_status_t hios_gfx_launcher_move_selection(
    hios_gfx_launcher_t *launcher, int direction);

hios_gfx_status_t hios_gfx_launcher_accept_selection(
    const hios_gfx_launcher_t *launcher, uint32_t *app_id_out);

hios_gfx_status_t hios_gfx_launcher_layout(
    const hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_launcher_layout_t *layout_out);

hios_gfx_status_t hios_gfx_launcher_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_style_t *style,
    const hios_gfx_font_t *font,
    void *workspace, size_t workspace_bytes);

hios_gfx_status_t hios_gfx_launcher_hit_test(
    const hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    uint32_t *app_id_out);

#ifdef __cplusplus
}
#endif
#endif
