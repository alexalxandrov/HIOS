/* HIOS integrated desktop shell frame and pointer routing tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_desktop_shell.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

int main(void)
{
    static const uint8_t glyph_bitmap[7] = {
        0x70u, 0x88u, 0x88u, 0xf8u, 0x88u, 0x88u, 0x88u
    };
    static const hios_gfx_glyph_t glyphs[8] = {
        { 65u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 66u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 67u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 68u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 69u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 70u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 71u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 72u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) }
    };
    static const hios_gfx_font_t font = { glyphs, 8u, 8u };

    hios_gfx_menubar_config_t bar_config;
    memset(&bar_config, 0, sizeof(bar_config));
    bar_config.active_app_id = 1u;
    bar_config.active_app_label_length = 2u;
    bar_config.active_app_label[0] = 71u;
    bar_config.active_app_label[1] = 72u;
    bar_config.menu_count = 1u;
    bar_config.menus[0].menu_id = 10u;
    bar_config.menus[0].label_length = 2u;
    bar_config.menus[0].label[0] = 65u;
    bar_config.menus[0].label[1] = 66u;
    bar_config.status_count = 1u;
    bar_config.status[0].item_id = 500u;
    bar_config.status[0].icon_kind = HIOS_GFX_MENUBAR_ICON_CONTROL_CENTER;

    hios_gfx_menu_popover_config_t popover_config;
    memset(&popover_config, 0, sizeof(popover_config));
    popover_config.menu_id = 10u;
    popover_config.item_count = 1u;
    popover_config.items[0].item_id = 700u;
    popover_config.items[0].label_length = 2u;
    popover_config.items[0].label[0] = 65u;
    popover_config.items[0].label[1] = 66u;

    hios_gfx_control_center_config_t control_config;
    memset(&control_config, 0, sizeof(control_config));
    control_config.title_length = 2u;
    control_config.title[0] = 67u;
    control_config.title[1] = 68u;
    control_config.toggle_count = 1u;
    control_config.toggles[0].id = 800u;
    control_config.toggles[0].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_WIFI;
    control_config.toggles[0].label_length = 2u;
    control_config.toggles[0].label[0] = 65u;
    control_config.toggles[0].label[1] = 66u;

    hios_gfx_launcher_config_t launcher_config;
    memset(&launcher_config, 0, sizeof(launcher_config));
    launcher_config.app_count = 2u;
    launcher_config.apps[0].app_id = 1001u;
    launcher_config.apps[0].icon_kind = 1u;
    launcher_config.apps[0].tile_color = UINT32_C(0xff284f79);
    launcher_config.apps[0].glyph_color = UINT32_C(0xfff4f7fb);
    launcher_config.apps[0].label_length = 2u;
    launcher_config.apps[0].label[0] = 65u;
    launcher_config.apps[0].label[1] = 66u;
    launcher_config.apps[0].detail_length = 2u;
    launcher_config.apps[0].detail[0] = 67u;
    launcher_config.apps[0].detail[1] = 68u;
    launcher_config.apps[1].app_id = 1002u;
    launcher_config.apps[1].flags = HIOS_GFX_LAUNCHER_APP_DISABLED;
    launcher_config.apps[1].icon_kind = 2u;
    launcher_config.apps[1].tile_color = UINT32_C(0xff485078);
    launcher_config.apps[1].glyph_color = UINT32_C(0xfff4f7fb);
    launcher_config.apps[1].label_length = 2u;
    launcher_config.apps[1].label[0] = 69u;
    launcher_config.apps[1].label[1] = 70u;
    launcher_config.apps[1].detail_length = 2u;
    launcher_config.apps[1].detail[0] = 71u;
    launcher_config.apps[1].detail[1] = 72u;

    const hios_gfx_dock_item_t dock_items[1] = {
        { 900u, HIOS_GFX_DOCK_ITEM_RUNNING,
          UINT32_C(0xff284f79), UINT32_C(0xfff4f7fb),
          HIOS_GFX_DOCK_ICON_BROWSER, { 0u, 0u, 0u } }
    };

    hios_gfx_menubar_t menubar;
    hios_gfx_menu_popover_t popover;
    hios_gfx_menu_popover_t *popovers[1] = { &popover };
    hios_gfx_menu_controller_t menu_controller;
    hios_gfx_launcher_t launcher;
    hios_gfx_control_center_t control_center;
    hios_gfx_dock_t dock;
    hios_gfx_surface_t surface;
    hios_gfx_desktop_shell_t shell;
    hios_gfx_desktop_event_t event;
    hios_gfx_scene_window_info_t window_info;
    uint32_t pixels[800u * 480u];
    static _Alignas(16) uint8_t workspace[2u * 1024u * 1024u];
    for (size_t i = 0u; i < 800u * 480u; ++i)
        pixels[i] = UINT32_C(0xff080b10);

    CHECK(hios_gfx_launcher_init(&launcher, &launcher_config) == HIOS_GFX_OK);
    CHECK(hios_gfx_menubar_init(&menubar, &bar_config) == HIOS_GFX_OK);
    CHECK(hios_gfx_menu_popover_init(&popover, &popover_config) == HIOS_GFX_OK);
    CHECK(hios_gfx_control_center_init(&control_center, &control_config) == HIOS_GFX_OK);
    CHECK(hios_gfx_dock_init(&dock, dock_items, 1u) == HIOS_GFX_OK);
    CHECK(hios_gfx_menu_controller_init(
          &menu_controller, &menubar, popovers, 1u) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(
          &surface, 800u, 480u, 800u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED, pixels, sizeof(pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_init(
          &shell, &surface, &font, &menubar, &dock, &control_center,
          &menu_controller, &HIOS_GFX_MENUBAR_DARK, &HIOS_GFX_DOCK_DARK,
          &HIOS_GFX_CONTROL_CENTER_DARK, &HIOS_GFX_MENU_POPOVER_DARK) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_attach_launcher(
          &shell, &launcher, &HIOS_GFX_LAUNCHER_DARK) == HIOS_GFX_OK);

    /* Launcher is a topmost shell overlay; input returns requests only. */
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_LAUNCHER, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_LAUNCHER_TOGGLED);
    CHECK(event.value_percent == 1u && launcher.open == 1u);
    const uint32_t launcher_query[] = { 65u };
    CHECK(hios_gfx_desktop_shell_text_input(
          &shell, launcher_query, 1u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_LAUNCHER_QUERY_CHANGED);
    CHECK(event.item_id == 1001u);
    CHECK(launcher.result_count == 1u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_BACKSPACE, 0u, &event) == HIOS_GFX_OK);
    CHECK(launcher.query_length == 0u && launcher.result_count == 2u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_DOWN, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_LAUNCHER_SELECTION_CHANGED);
    CHECK(event.item_id == 1001u); /* Disabled app is skipped. */
    CHECK(hios_gfx_desktop_shell_render(
          &shell, workspace, sizeof(workspace)) == HIOS_GFX_OK);
    hios_gfx_launcher_layout_t launcher_layout;
    CHECK(hios_gfx_launcher_layout(
          &launcher, &HIOS_GFX_LAUNCHER_DARK, &font,
          800u, 480u, &launcher_layout) == HIOS_GFX_OK);
    CHECK(launcher_layout.visible_count == 2u);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, launcher_layout.rows[1].x + 8,
          launcher_layout.rows[1].y + 8, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_NONE);
    CHECK(launcher.open == 1u); /* Disabled result cannot launch. */
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, launcher_layout.rows[0].x + 8,
          launcher_layout.rows[0].y + 8, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_APP_LAUNCH_REQUESTED);
    CHECK(event.item_id == 1001u && launcher.open == 0u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_LAUNCHER, 0u, &event) == HIOS_GFX_OK);
    CHECK(launcher.open == 1u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_ESCAPE, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_LAUNCHER_TOGGLED);
    CHECK(event.value_percent == 0u && launcher.open == 0u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_LAUNCHER, 0u, &event) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_ENTER, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_APP_LAUNCH_REQUESTED);
    CHECK(event.item_id == 1001u && launcher.open == 0u);

    hios_gfx_dock_layout_t workspace_dock_layout;
    CHECK(hios_gfx_dock_layout(
          &dock, &HIOS_GFX_DOCK_DARK, 800u, 480u,
          &workspace_dock_layout) == HIOS_GFX_OK);
    const size_t required = hios_gfx_blur_workspace_bytes(
        &surface, workspace_dock_layout.x, workspace_dock_layout.y,
        workspace_dock_layout.width, workspace_dock_layout.height,
        HIOS_GFX_DOCK_DARK.panel->blur_radius);
    CHECK(required > 0u && required < sizeof(workspace));
    uint32_t before[800u * 480u];
    memcpy(before, pixels, sizeof(pixels));
    CHECK(hios_gfx_desktop_shell_render(
          &shell, workspace, required - 1u) == HIOS_GFX_BUFFER_TOO_SMALL);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_desktop_shell_render(
          &shell, workspace, sizeof(workspace)) == HIOS_GFX_OK);
    /* The menu bar is transparent; no full-width material is painted. */
    CHECK(pixels[10u * 800u + 400u] == before[10u * 800u + 400u]);
    CHECK(pixels[100u * 800u + 400u] == UINT32_C(0xff080b10));

    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 80, 16, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_MENU_OPENED);
    CHECK(menu_controller.active_menu_id == 10u);
    CHECK(hios_gfx_desktop_shell_render(
          &shell, workspace, sizeof(workspace)) == HIOS_GFX_OK);

    hios_gfx_menu_popover_layout_t menu_layout;
    CHECK(hios_gfx_menu_controller_layout_active(
          &menu_controller, &HIOS_GFX_MENUBAR_DARK,
          &HIOS_GFX_MENU_POPOVER_DARK, &font,
          800u, 480u, &menu_layout) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, menu_layout.items[0].x + 4,
          menu_layout.items[0].y + 4, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_MENU_COMMAND);
    CHECK(event.menu_id == 10u && event.item_id == 700u);

    /* Logical arrows highlight menu items; Enter returns the command ID. */
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_DOWN, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_MENU_ITEM_HIGHLIGHTED);
    CHECK(event.item_id == 700u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_ENTER, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_MENU_COMMAND);
    CHECK(event.item_id == 700u && menu_controller.active_menu_id == 0u);

    /* Escape closes an open application menu without accepting a command. */
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 80, 16, &event) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_ESCAPE, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_MENU_CLOSED);
    CHECK(event.menu_id == 10u);
    CHECK(menu_controller.active_menu_id == 0u);

    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 80, 16, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_MENU_OPENED);
    CHECK(menu_controller.active_menu_id == 10u);

    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 780, 16, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_CONTROL_TOGGLE);
    CHECK(control_center.open == 1u);
    CHECK(menu_controller.active_menu_id == 0u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_ESCAPE, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_CONTROL_TOGGLE);
    CHECK(event.value_percent == 0u && control_center.open == 0u);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 780, 16, &event) == HIOS_GFX_OK);
    CHECK(control_center.open == 1u);
    CHECK(hios_gfx_desktop_shell_render(
          &shell, workspace, sizeof(workspace)) == HIOS_GFX_OK);

    hios_gfx_control_center_layout_t cc_layout;
    CHECK(hios_gfx_control_center_layout(
          &control_center, &HIOS_GFX_CONTROL_CENTER_DARK,
          &font, 800u, 480u, &cc_layout) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, cc_layout.toggles[0].x + 4,
          cc_layout.toggles[0].y + 4, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_CONTROL_TOGGLE);
    CHECK(event.item_id == 800u);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 780, 16, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_CONTROL_TOGGLE);
    CHECK(event.value_percent == 0u && control_center.open == 0u);
    hios_gfx_dock_layout_t dock_layout;
    CHECK(hios_gfx_dock_layout(
          &dock, &HIOS_GFX_DOCK_DARK, 800u, 480u, &dock_layout) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, dock_layout.items[0].x + 4,
          dock_layout.items[0].y + 4, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_DOCK_ITEM);
    CHECK(event.item_id == 900u);

    CHECK(hios_gfx_desktop_shell_pointer_move(
          &shell, dock_layout.items[0].x + 4,
          dock_layout.items[0].y + 4, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_DOCK_HOVER_CHANGED);
    CHECK(event.item_id == 900u);
    CHECK(dock.hovered_app_id == 900u);
    CHECK(hios_gfx_desktop_shell_pointer_move(
          &shell, dock_layout.items[0].x + 5,
          dock_layout.items[0].y + 5, &event) == HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_desktop_shell_pointer_move(
          &shell, 20, 20, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_DOCK_HOVER_CHANGED);
    CHECK(event.item_id == 0u);
    CHECK(dock.hovered_app_id == 0u);

    /* Attach an actual window scene and separate wallpaper backing surface. */
    uint32_t wallpaper_pixels[800u * 480u];
    uint32_t window_pixels[160u * 96u];
    uint32_t second_window_pixels[120u * 80u];
    hios_gfx_surface_t wallpaper_surface, window_surface, second_window_surface;
    hios_gfx_compositor_t compositor;
    hios_gfx_damage_t damage;
    hios_gfx_scene_t scene;
    hios_gfx_window_t window_token = 0u, second_window_token = 0u;
    for (size_t i = 0u; i < 800u * 480u; ++i)
        wallpaper_pixels[i] = UINT32_C(0xff080b10);
    for (size_t i = 0u; i < 160u * 96u; ++i)
        window_pixels[i] = UINT32_C(0xff202830);
    for (size_t i = 0u; i < 120u * 80u; ++i)
        second_window_pixels[i] = UINT32_C(0xff303840);

    CHECK(hios_gfx_surface_init(
          &wallpaper_surface, 800u, 480u, 800u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          wallpaper_pixels, sizeof(wallpaper_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(
          &window_surface, 160u, 96u, 160u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          window_pixels, sizeof(window_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(
          &second_window_surface, 120u, 80u, 120u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          second_window_pixels, sizeof(second_window_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_init(&compositor, &surface) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_init(&damage, 800u, 480u) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_init(&scene, &compositor, &damage) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_create_window(
          &scene, &window_surface, 300, 100, 1,
          HIOS_GFX_SCENE_WINDOW_VISIBLE | HIOS_GFX_SCENE_WINDOW_FOCUSABLE,
          "AB", 2u, &window_token) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_create_window(
          &scene, &second_window_surface, 520, 100, 2,
          HIOS_GFX_SCENE_WINDOW_VISIBLE | HIOS_GFX_SCENE_WINDOW_FOCUSABLE,
          "CD", 2u, &second_window_token) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_focus(&scene, window_token) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_attach_scene(
          &shell, &wallpaper_surface, &scene, &HIOS_GFX_WALLPAPER_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE) == HIOS_GFX_OK);
    CHECK(hios_gfx_desktop_shell_render(
          &shell, workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(damage.count == 0u);
    CHECK(pixels[80u * 800u + 80u] == wallpaper_pixels[80u * 800u + 80u]);
    CHECK(pixels[160u * 800u + 360u] == window_pixels[60u * 160u + 60u]);
    CHECK(pixels[118u * 800u + 318u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.close_color);
    CHECK(wallpaper_pixels[80u * 800u + 80u] !=
          UINT32_C(0xff080b10));

    /* Tab / Shift+Tab cycle through visible focusable scene windows. */
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_TAB, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_FOCUSED);
    CHECK(event.window == second_window_token);
    CHECK(scene.focused_window == second_window_token);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_TAB,
          HIOS_GFX_DESKTOP_MOD_SHIFT, &event) == HIOS_GFX_OK);
    CHECK(event.window == window_token);
    CHECK(scene.focused_window == window_token);

    /* Tab dismisses Control Center before moving keyboard focus. */
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 780, 16, &event) == HIOS_GFX_OK);
    CHECK(control_center.open == 1u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_TAB, 0u, &event) == HIOS_GFX_OK);
    CHECK(event.window == second_window_token);
    CHECK(control_center.open == 0u);
    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_TAB,
          HIOS_GFX_DESKTOP_MOD_SHIFT, &event) == HIOS_GFX_OK);
    CHECK(event.window == window_token);

    CHECK(hios_gfx_desktop_shell_key_down(
          &shell, HIOS_GFX_DESKTOP_KEY_ENTER,
          HIOS_GFX_DESKTOP_MOD_SHIFT, &event) == HIOS_GFX_BAD_ARGUMENT);

    /* A second frame restores wallpaper and composes the updated window. */
    window_pixels[60u * 160u + 60u] = UINT32_C(0xff306040);
    CHECK(hios_gfx_desktop_shell_render(
          &shell, workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(pixels[160u * 800u + 360u] == UINT32_C(0xff306040));
    CHECK(pixels[80u * 800u + 80u] == wallpaper_pixels[80u * 800u + 80u]);

    /* Client content focuses without capturing a titlebar drag. */
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 360, 160, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_FOCUSED);
    CHECK(event.window == window_token);
    CHECK(hios_gfx_desktop_shell_pointer_move(
          &shell, 370, 170, &event) == HIOS_GFX_NOT_FOUND);

    /* Close/Minimize/Zoom are requests; they do not mutate window lifecycle. */
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 318, 118, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_CLOSE_REQUESTED);
    CHECK(event.window == window_token);
    CHECK(hios_gfx_scene_get_info(
          &scene, window_token, &window_info) == HIOS_GFX_OK);
    CHECK((window_info.flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) != 0u);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 336, 118, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_MINIMIZE_REQUESTED);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 354, 118, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_ZOOM_REQUESTED);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 301, 150, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_RESIZE_REQUESTED);
    CHECK(event.window_hit == HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_LEFT);
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 459, 195, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_RESIZE_REQUESTED);
    CHECK(event.window_hit == HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_RIGHT);

    /* Titlebar drag captures one pointer until an explicit pointer-up. */
    CHECK(hios_gfx_desktop_shell_pointer_down(
          &shell, 380, 118, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_BEGIN);
    CHECK(event.window == window_token);
    CHECK(hios_gfx_desktop_shell_pointer_move(
          &shell, 410, 138, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_UPDATE);
    CHECK(event.window == window_token);
    CHECK(hios_gfx_scene_get_info(
          &scene, window_token, &window_info) == HIOS_GFX_OK);
    CHECK(window_info.x == 330 && window_info.y == 120);
    CHECK(hios_gfx_desktop_shell_pointer_up(
          &shell, 410, 138, &event) == HIOS_GFX_OK);
    CHECK(event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_END);
    CHECK(hios_gfx_desktop_shell_pointer_move(
          &shell, 420, 150, &event) == HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_desktop_shell_render(
          &shell, workspace, sizeof(workspace)) == HIOS_GFX_OK);

    CHECK(hios_gfx_desktop_shell_init(
          &shell, &surface, &font, &menubar, &dock, &control_center,
          &menu_controller, &HIOS_GFX_MENUBAR_DARK, &HIOS_GFX_DOCK_DARK,
          &HIOS_GFX_CONTROL_CENTER_DARK, &HIOS_GFX_MENU_POPOVER_DARK) ==
          HIOS_GFX_OK);
    CHECK(shell.magic == HIOS_GFX_DESKTOP_SHELL_MAGIC);
    CHECK(shell.surface == &surface && shell.scene == NULL);
    CHECK(shell.wallpaper_surface == NULL && shell.wallpaper_style == NULL);
    CHECK(shell.active_window_style == NULL &&
          shell.inactive_window_style == NULL);

    puts("HIOS_GFX_DESKTOP_SHELL_TESTS_PASSED");
    printf("HIOS_GFX_DESKTOP_SHELL_CHECKS=%u\n", checks);
    return 0;
}
