/* HIOS desktop shell frame and pointer router. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_DESKTOP_SHELL_H
#define HIOS_GFX_DESKTOP_SHELL_H

#include "hios_gfx_control_center.h"
#include "hios_gfx_dock.h"
#include "hios_gfx_menu_controller.h"
#include "hios_gfx_launcher.h"
#include "hios_gfx_scene.h"
#include "hios_gfx_wallpaper.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_DESKTOP_SHELL_MAGIC UINT32_C(0x48474453)

typedef enum {
    HIOS_GFX_DESKTOP_EVENT_NONE = 0,
    HIOS_GFX_DESKTOP_EVENT_BRAND = 1,
    HIOS_GFX_DESKTOP_EVENT_MENU_OPENED = 2,
    HIOS_GFX_DESKTOP_EVENT_MENU_CLOSED = 3,
    HIOS_GFX_DESKTOP_EVENT_MENU_COMMAND = 4,
    HIOS_GFX_DESKTOP_EVENT_MENU_DISABLED = 5,
    HIOS_GFX_DESKTOP_EVENT_STATUS_ITEM = 6,
    HIOS_GFX_DESKTOP_EVENT_CONTROL_TOGGLE = 7,
    HIOS_GFX_DESKTOP_EVENT_CONTROL_SLIDER = 8,
    HIOS_GFX_DESKTOP_EVENT_DOCK_ITEM = 9,
    HIOS_GFX_DESKTOP_EVENT_WINDOW_FOCUSED = 10,
    HIOS_GFX_DESKTOP_EVENT_WINDOW_CLOSE_REQUESTED = 11,
    HIOS_GFX_DESKTOP_EVENT_WINDOW_MINIMIZE_REQUESTED = 12,
    HIOS_GFX_DESKTOP_EVENT_WINDOW_ZOOM_REQUESTED = 13,
    HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_BEGIN = 14,
    HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_UPDATE = 15,
    HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_END = 16,
    HIOS_GFX_DESKTOP_EVENT_WINDOW_RESIZE_REQUESTED = 17,
    HIOS_GFX_DESKTOP_EVENT_MENU_ITEM_HIGHLIGHTED = 18,
    HIOS_GFX_DESKTOP_EVENT_LAUNCHER_TOGGLED = 19,
    HIOS_GFX_DESKTOP_EVENT_LAUNCHER_QUERY_CHANGED = 20,
    HIOS_GFX_DESKTOP_EVENT_LAUNCHER_SELECTION_CHANGED = 21,
    HIOS_GFX_DESKTOP_EVENT_APP_LAUNCH_REQUESTED = 22,
    HIOS_GFX_DESKTOP_EVENT_DOCK_HOVER_CHANGED = 23
} hios_gfx_desktop_event_kind_t;

typedef enum {
    HIOS_GFX_DESKTOP_KEY_ESCAPE = 1,
    HIOS_GFX_DESKTOP_KEY_ENTER = 2,
    HIOS_GFX_DESKTOP_KEY_TAB = 3,
    HIOS_GFX_DESKTOP_KEY_UP = 4,
    HIOS_GFX_DESKTOP_KEY_DOWN = 5,
    HIOS_GFX_DESKTOP_KEY_LAUNCHER = 6,
    HIOS_GFX_DESKTOP_KEY_BACKSPACE = 7
} hios_gfx_desktop_key_t;

#define HIOS_GFX_DESKTOP_MOD_SHIFT UINT32_C(0x01)

typedef struct {
    hios_gfx_desktop_event_kind_t kind;
    uint32_t menu_id;
    uint32_t item_id;
    uint32_t item_index;
    uint8_t value_percent;
    hios_gfx_window_t window;
    uint32_t window_hit;
} hios_gfx_desktop_event_t;

/*
 * The shell borrows one precomposed desktop surface and all component models.
 * The wallpaper/window scene must already be present in surface->pixels.
 * Rendering order is: menu bar, active menu popover, Control Center, Dock,
 * then the optional launcher as the topmost overlay.
 */
typedef struct {
    uint32_t magic;
    hios_gfx_surface_t *surface;
    const hios_gfx_font_t *font;
    hios_gfx_menubar_t *menubar;
    hios_gfx_dock_t *dock;
    hios_gfx_control_center_t *control_center;
    hios_gfx_menu_controller_t *menu_controller;
    hios_gfx_launcher_t *launcher;
    const hios_gfx_menubar_style_t *menubar_style;
    const hios_gfx_dock_style_t *dock_style;
    const hios_gfx_control_center_style_t *control_center_style;
    const hios_gfx_menu_popover_style_t *menu_popover_style;
    const hios_gfx_launcher_style_t *launcher_style;
    /* Optional full-frame path. Wallpaper surface is separate from scanout target. */
    hios_gfx_surface_t *wallpaper_surface;
    hios_gfx_scene_t *scene;
    const hios_gfx_wallpaper_style_t *wallpaper_style;
    const hios_gfx_window_chrome_style_t *active_window_style;
    const hios_gfx_window_chrome_style_t *inactive_window_style;
    /* Single-pointer titlebar drag state; no input device authority is held. */
    hios_gfx_window_t dragging_window;
    int32_t drag_start_screen_x;
    int32_t drag_start_screen_y;
    int32_t drag_start_window_x;
    int32_t drag_start_window_y;
} hios_gfx_desktop_shell_t;

hios_gfx_status_t hios_gfx_desktop_shell_init(
    hios_gfx_desktop_shell_t *shell,
    hios_gfx_surface_t *surface,
    const hios_gfx_font_t *font,
    hios_gfx_menubar_t *menubar,
    hios_gfx_dock_t *dock,
    hios_gfx_control_center_t *control_center,
    hios_gfx_menu_controller_t *menu_controller,
    const hios_gfx_menubar_style_t *menubar_style,
    const hios_gfx_dock_style_t *dock_style,
    const hios_gfx_control_center_style_t *control_center_style,
    const hios_gfx_menu_popover_style_t *menu_popover_style);

/* Preflights every visible component and the maximum shared blur workspace. */
/*
 * Attach an off-screen wallpaper surface and a window scene whose compositor
 * target is shell->surface. The scene, wallpaper surface and its backing memory
 * are borrowed and must outlive the shell. This enables full background/window
 * composition; without it the caller must precompose that background itself.
 */
hios_gfx_status_t hios_gfx_desktop_shell_attach_scene(
    hios_gfx_desktop_shell_t *shell,
    hios_gfx_surface_t *wallpaper_surface,
    hios_gfx_scene_t *scene,
    const hios_gfx_wallpaper_style_t *wallpaper_style,
    const hios_gfx_window_chrome_style_t *active_window_style,
    const hios_gfx_window_chrome_style_t *inactive_window_style);

/* Preflights every visible component and the maximum shared blur workspace. */
/* Attach a fixed-capacity application catalog and its dark visual style. */
hios_gfx_status_t hios_gfx_desktop_shell_attach_launcher(
    hios_gfx_desktop_shell_t *shell,
    hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_style_t *launcher_style);

hios_gfx_status_t hios_gfx_desktop_shell_render(
    const hios_gfx_desktop_shell_t *shell,
    void *workspace, size_t workspace_bytes);

/*
 * Routes one pointer-down through the topmost visible UI. Events are returned
 * to the caller; this function never executes applications or system commands.
 */
hios_gfx_status_t hios_gfx_desktop_shell_pointer_down(
    hios_gfx_desktop_shell_t *shell,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_desktop_event_t *event_out);

hios_gfx_status_t hios_gfx_desktop_shell_pointer_move(
    hios_gfx_desktop_shell_t *shell,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_desktop_event_t *event_out);

hios_gfx_status_t hios_gfx_desktop_shell_pointer_up(
    hios_gfx_desktop_shell_t *shell,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_desktop_event_t *event_out);

/*
 * Logical-key interface; the input service maps physical scancodes/layouts
 * into these values. Escape dismisses transient panels, arrows navigate the
 * active menu, Enter returns its command ID, and Tab cycles window focus.
 */
/* Append normalized Unicode codepoints to the open launcher's query. */
hios_gfx_status_t hios_gfx_desktop_shell_text_input(
    hios_gfx_desktop_shell_t *shell,
    const uint32_t *codepoints, size_t count,
    hios_gfx_desktop_event_t *event_out);

hios_gfx_status_t hios_gfx_desktop_shell_key_down(
    hios_gfx_desktop_shell_t *shell,
    hios_gfx_desktop_key_t key, uint32_t modifiers,
    hios_gfx_desktop_event_t *event_out);

#ifdef __cplusplus
}
#endif
#endif
