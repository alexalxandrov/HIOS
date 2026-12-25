/* HIOS fixed-capacity window scene model. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_SCENE_H
#define HIOS_GFX_SCENE_H

#include "hios_gfx_damage.h"
#include "hios_gfx_window_chrome.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_SCENE_MAX_WINDOWS 16u
#define HIOS_GFX_SCENE_TITLE_BYTES 64u
#define HIOS_GFX_SCENE_MAGIC UINT32_C(0x48475343)
#define HIOS_GFX_SCENE_WINDOW_VISIBLE UINT32_C(0x01)
#define HIOS_GFX_SCENE_WINDOW_FOCUSABLE UINT32_C(0x02)

typedef uint64_t hios_gfx_window_t;

typedef struct {
    hios_gfx_surface_t *surface;
    uint32_t generation;
    uint32_t layer_id;
    uint32_t flags;
    int32_t x;
    int32_t y;
    int32_t z;
    uint16_t title_length;
    uint8_t active;
    uint8_t retired;
    char title[HIOS_GFX_SCENE_TITLE_BYTES];
} hios_gfx_scene_window_slot_t;

typedef struct {
    uint32_t magic;
    hios_gfx_compositor_t *compositor;
    hios_gfx_damage_t *damage;
    hios_gfx_window_t focused_window;
    hios_gfx_scene_window_slot_t windows[HIOS_GFX_SCENE_MAX_WINDOWS];
} hios_gfx_scene_t;

typedef struct {
    uint32_t flags;
    uint32_t width;
    uint32_t height;
    int32_t x;
    int32_t y;
    int32_t z;
    uint16_t title_length;
    uint8_t focused;
    char title[HIOS_GFX_SCENE_TITLE_BYTES];
} hios_gfx_scene_window_info_t;

/* The scene borrows the compositor, damage tracker and all surface buffers. */
hios_gfx_status_t hios_gfx_scene_init(
    hios_gfx_scene_t *scene, hios_gfx_compositor_t *compositor,
    hios_gfx_damage_t *damage);

hios_gfx_status_t hios_gfx_scene_create_window(
    hios_gfx_scene_t *scene, hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t z, uint32_t flags,
    const char *title, size_t title_length, hios_gfx_window_t *window_out);

hios_gfx_status_t hios_gfx_scene_set_title(
    hios_gfx_scene_t *scene, hios_gfx_window_t window,
    const char *title, size_t title_length);

/*
 * Draws key-window and inactive titlebars using the scene's focused_window.
 * Both styles must be valid; the larger required blur workspace is used.
 * Screen regions are invalidated before drawing.
 */
hios_gfx_status_t hios_gfx_scene_render_chrome(
    hios_gfx_scene_t *scene, const hios_gfx_font_t *font,
    const hios_gfx_window_chrome_style_t *active_style,
    const hios_gfx_window_chrome_style_t *inactive_style,
    void *workspace, size_t workspace_bytes);

hios_gfx_status_t hios_gfx_scene_destroy_window(
    hios_gfx_scene_t *scene, hios_gfx_window_t window);

hios_gfx_status_t hios_gfx_scene_move_window(
    hios_gfx_scene_t *scene, hios_gfx_window_t window,
    int32_t x, int32_t y);

hios_gfx_status_t hios_gfx_scene_set_z(
    hios_gfx_scene_t *scene, hios_gfx_window_t window, int32_t z);

hios_gfx_status_t hios_gfx_scene_set_visible(
    hios_gfx_scene_t *scene, hios_gfx_window_t window, int visible);

hios_gfx_status_t hios_gfx_scene_hit_test(
    const hios_gfx_scene_t *scene, int32_t screen_x, int32_t screen_y,
    hios_gfx_window_t *window_out);

hios_gfx_status_t hios_gfx_scene_focus(
    hios_gfx_scene_t *scene, hios_gfx_window_t window);

/* Cycles through active, visible, focusable windows in slot creation order. */
hios_gfx_status_t hios_gfx_scene_cycle_focus(
    hios_gfx_scene_t *scene, int reverse, hios_gfx_window_t *window_out);

hios_gfx_status_t hios_gfx_scene_invalidate(
    hios_gfx_scene_t *scene, hios_gfx_window_t window,
    int32_t local_x, int32_t local_y, int32_t width, int32_t height);

hios_gfx_status_t hios_gfx_scene_get_info(
    const hios_gfx_scene_t *scene, hios_gfx_window_t window,
    hios_gfx_scene_window_info_t *info);

hios_gfx_status_t hios_gfx_scene_compose_damage(
    hios_gfx_scene_t *scene, uint32_t background);

hios_gfx_status_t hios_gfx_scene_compose_damage_with_background(
    hios_gfx_scene_t *scene,
    const hios_gfx_surface_t *background_surface);

hios_gfx_status_t hios_gfx_scene_clear_damage(hios_gfx_scene_t *scene);

#ifdef __cplusplus
}
#endif
#endif
