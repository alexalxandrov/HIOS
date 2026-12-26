/* HIOS desktop Control Center panel. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_CONTROL_CENTER_H
#define HIOS_GFX_CONTROL_CENTER_H

#include "hios_glass.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_CONTROL_CENTER_MAX_TOGGLES 8u
#define HIOS_GFX_CONTROL_CENTER_MAX_SLIDERS 4u
#define HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS 24u
#define HIOS_GFX_CONTROL_CENTER_MAGIC UINT32_C(0x48474343)

typedef enum {
    HIOS_GFX_CONTROL_CENTER_ICON_WIFI = 1,
    HIOS_GFX_CONTROL_CENTER_ICON_BLUETOOTH = 2,
    HIOS_GFX_CONTROL_CENTER_ICON_FOCUS = 3,
    HIOS_GFX_CONTROL_CENTER_ICON_AIRPLANE = 4,
    HIOS_GFX_CONTROL_CENTER_ICON_SOUND = 5,
    HIOS_GFX_CONTROL_CENTER_ICON_DISPLAY = 6
} hios_gfx_control_center_icon_t;

typedef enum {
    HIOS_GFX_CONTROL_CENTER_HIT_NONE = 0,
    HIOS_GFX_CONTROL_CENTER_HIT_TOGGLE = 1,
    HIOS_GFX_CONTROL_CENTER_HIT_SLIDER = 2
} hios_gfx_control_center_hit_kind_t;

typedef struct {
    uint32_t id;
    uint8_t icon_kind;
    uint8_t enabled;
    uint16_t label_length;
    uint32_t label[HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS];
} hios_gfx_control_center_toggle_t;

typedef struct {
    uint32_t id;
    uint8_t value_percent;
    uint8_t reserved[3];
    uint16_t label_length;
    uint16_t reserved2;
    uint32_t label[HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS];
} hios_gfx_control_center_slider_t;

typedef struct {
    uint16_t title_length;
    uint16_t reserved;
    uint32_t title[HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS];
    uint32_t toggle_count;
    hios_gfx_control_center_toggle_t toggles[HIOS_GFX_CONTROL_CENTER_MAX_TOGGLES];
    uint32_t slider_count;
    hios_gfx_control_center_slider_t sliders[HIOS_GFX_CONTROL_CENTER_MAX_SLIDERS];
} hios_gfx_control_center_config_t;

typedef struct {
    uint32_t magic;
    uint8_t open;
    uint8_t reserved0[3];
    uint16_t title_length;
    uint16_t reserved1;
    uint32_t title[HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS];
    uint32_t toggle_count;
    hios_gfx_control_center_toggle_t toggles[HIOS_GFX_CONTROL_CENTER_MAX_TOGGLES];
    uint32_t slider_count;
    hios_gfx_control_center_slider_t sliders[HIOS_GFX_CONTROL_CENTER_MAX_SLIDERS];
} hios_gfx_control_center_t;

typedef struct {
    const hios_gfx_glass_style_t *background;
    uint16_t width;
    uint16_t side_margin;
    uint16_t top_gap;
    uint16_t padding;
    uint16_t header_height;
    uint16_t header_baseline;
    uint16_t section_gap;
    uint16_t toggle_height;
    uint16_t toggle_gap;
    uint16_t toggle_column_gap;
    uint16_t toggle_icon_size;
    uint16_t toggle_icon_gap;
    uint16_t switch_width;
    uint16_t switch_height;
    uint16_t switch_knob_size;
    uint16_t slider_height;
    uint16_t slider_track_height;
    uint16_t slider_thumb_size;
    uint32_t title_color;
    uint32_t label_color;
    uint32_t icon_color;
    uint32_t toggle_on_tint;
    uint32_t toggle_off_tint;
    uint32_t tile_border;
    uint32_t switch_on_color;
    uint32_t switch_off_color;
    uint32_t switch_knob_color;
    uint32_t slider_track_color;
    uint32_t slider_fill_color;
    uint32_t slider_thumb_color;
} hios_gfx_control_center_style_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    int32_t title_x;
    int32_t title_baseline;
    uint32_t toggle_count;
    struct { int32_t x, y, width, height; uint32_t id; } toggles[HIOS_GFX_CONTROL_CENTER_MAX_TOGGLES];
    uint32_t slider_count;
    struct {
        int32_t x, y, width, height;
        int32_t track_x, track_y, track_width, track_height;
        uint32_t id;
    } sliders[HIOS_GFX_CONTROL_CENTER_MAX_SLIDERS];
} hios_gfx_control_center_layout_t;

typedef struct {
    hios_gfx_control_center_hit_kind_t kind;
    uint32_t control_id;
    uint32_t control_index;
    uint8_t value_percent;
} hios_gfx_control_center_hit_t;

extern const hios_gfx_control_center_style_t HIOS_GFX_CONTROL_CENTER_DARK;

hios_gfx_status_t hios_gfx_control_center_init(
    hios_gfx_control_center_t *panel,
    const hios_gfx_control_center_config_t *config);

hios_gfx_status_t hios_gfx_control_center_set_open(
    hios_gfx_control_center_t *panel, int open);

hios_gfx_status_t hios_gfx_control_center_set_toggle(
    hios_gfx_control_center_t *panel, uint32_t id, int enabled);

hios_gfx_status_t hios_gfx_control_center_set_slider(
    hios_gfx_control_center_t *panel, uint32_t id, uint32_t value_percent);

hios_gfx_status_t hios_gfx_control_center_layout(
    const hios_gfx_control_center_t *panel,
    const hios_gfx_control_center_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_control_center_layout_t *layout_out);

hios_gfx_status_t hios_gfx_control_center_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_control_center_t *panel,
    const hios_gfx_control_center_style_t *style,
    const hios_gfx_font_t *font,
    void *workspace, size_t workspace_bytes);

hios_gfx_status_t hios_gfx_control_center_hit_test(
    const hios_gfx_control_center_t *panel,
    const hios_gfx_control_center_style_t *style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_control_center_hit_t *hit_out);

#ifdef __cplusplus
}
#endif
#endif
