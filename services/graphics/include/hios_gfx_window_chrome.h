/* HIOS dark Liquid Glass window chrome. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_WINDOW_CHROME_H
#define HIOS_GFX_WINDOW_CHROME_H

#include "hios_glass.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_WINDOW_CHROME_TITLEBAR_MIN_HEIGHT HIOS_GFX_THEME_WINDOW_TITLEBAR_MIN_HEIGHT

typedef struct {
    const hios_gfx_glass_style_t *glass;
    uint32_t close_color;
    uint32_t minimize_color;
    uint32_t maximize_color;
    uint32_t control_border_color;
    uint32_t title_color;
    uint32_t separator_color;
    uint16_t titlebar_height;
    uint16_t control_diameter;
    uint16_t control_border_diameter;
    uint16_t control_first_center_x;
    uint16_t control_center_spacing;
    uint16_t title_left;
    uint16_t title_baseline;
    uint16_t title_right_padding;
    uint16_t resize_hit_width;
} hios_gfx_window_chrome_style_t;

typedef enum {
    HIOS_GFX_WINDOW_CHROME_HIT_NONE = 0,
    HIOS_GFX_WINDOW_CHROME_HIT_CLOSE = 1,
    HIOS_GFX_WINDOW_CHROME_HIT_MINIMIZE = 2,
    HIOS_GFX_WINDOW_CHROME_HIT_ZOOM = 3,
    HIOS_GFX_WINDOW_CHROME_HIT_TITLEBAR = 4,
    HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_LEFT = 5,
    HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_RIGHT = 6,
    HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM = 7,
    HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_LEFT = 8,
    HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_RIGHT = 9
} hios_gfx_window_chrome_hit_t;

/* Dark-only key-window and inactive-window styles share geometry/material. */
extern const hios_gfx_window_chrome_style_t HIOS_GFX_WINDOW_CHROME_DARK;
extern const hios_gfx_window_chrome_style_t HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE;

/*
 * Classifies a window-local point as a titlebar control/drag region, resize
 * edge/corner, or none. Control targets extend two pixels beyond the drawn
 * border; resize targets use the configured inner border width.
 * Coordinates outside the window return OK with HIOS_GFX_WINDOW_CHROME_HIT_NONE.
 */
hios_gfx_status_t hios_gfx_window_chrome_hit_test(
    const hios_gfx_window_chrome_style_t *style,
    int32_t width, int32_t height, int32_t local_x, int32_t local_y,
    hios_gfx_window_chrome_hit_t *hit_out);

/* Caller-owned blur workspace size for the titlebar rectangle. */
size_t hios_gfx_window_chrome_workspace_bytes(
    const hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t width, int32_t height,
    const hios_gfx_window_chrome_style_t *style);

/*
 * Draws a dark glass titlebar, three antialiased window controls, a separator,
 * and an optional codepoint-array title. Font data and workspace are borrowed.
 * Title text is clipped to the titlebar viewport; UTF-8 decoding and shaping
 * remain the caller's responsibility.
 */
hios_gfx_status_t hios_gfx_draw_window_chrome(
    hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t width, int32_t height,
    const hios_gfx_font_t *font,
    const uint32_t *title_codepoints, size_t title_count,
    const hios_gfx_window_chrome_style_t *style,
    void *workspace, size_t workspace_bytes);

#ifdef __cplusplus
}
#endif
#endif
