/* HIOS menu-bar to popover controller. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_MENU_CONTROLLER_H
#define HIOS_GFX_MENU_CONTROLLER_H

#include "hios_gfx_menubar.h"
#include "hios_gfx_menu_popover.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_MENU_CONTROLLER_MAGIC UINT32_C(0x48474d43)
#define HIOS_GFX_MENU_CONTROLLER_MAX_MENUS HIOS_GFX_MENUBAR_MAX_MENUS

typedef struct {
    uint32_t magic;
    hios_gfx_menubar_t *menubar; /* borrowed; controller owns open state */
    uint32_t popover_count;
    hios_gfx_menu_popover_t *popovers[HIOS_GFX_MENU_CONTROLLER_MAX_MENUS];
    uint32_t active_menu_id;
} hios_gfx_menu_controller_t;

/*
 * Bind one initialized popover to every menu-bar menu, in any order.
 * The menu bar and popover objects remain caller-owned and must outlive
 * the controller. Do not mutate their open/highlight state directly.
 */
hios_gfx_status_t hios_gfx_menu_controller_init(
    hios_gfx_menu_controller_t *controller,
    hios_gfx_menubar_t *menubar,
    hios_gfx_menu_popover_t *const *popovers,
    size_t popover_count);

/* menu_id==0 closes all menus; selecting the currently open menu toggles it. */
hios_gfx_status_t hios_gfx_menu_controller_open(
    hios_gfx_menu_controller_t *controller, uint32_t menu_id);

hios_gfx_status_t hios_gfx_menu_controller_handle_bar_point(
    hios_gfx_menu_controller_t *controller,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_menubar_hit_t *bar_hit_out);

hios_gfx_status_t hios_gfx_menu_controller_layout_active(
    const hios_gfx_menu_controller_t *controller,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_menu_popover_style_t *popover_style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_menu_popover_layout_t *layout_out);

hios_gfx_status_t hios_gfx_menu_controller_render_active(
    const hios_gfx_menu_controller_t *controller,
    hios_gfx_surface_t *surface,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_menu_popover_style_t *popover_style,
    const hios_gfx_font_t *font,
    void *workspace, size_t workspace_bytes);

hios_gfx_status_t hios_gfx_menu_controller_hit_test_active(
    const hios_gfx_menu_controller_t *controller,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_menu_popover_style_t *popover_style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_menu_popover_hit_t *hit_out);

/* Returns the selected command ID only; never executes it. */
hios_gfx_status_t hios_gfx_menu_controller_accept_hit(
    const hios_gfx_menu_controller_t *controller,
    const hios_gfx_menu_popover_hit_t *hit,
    uint32_t *command_id_out);

#ifdef __cplusplus
}
#endif
#endif
