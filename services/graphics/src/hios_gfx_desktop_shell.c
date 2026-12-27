/* HIOS desktop shell frame and pointer router. SPDX-License-Identifier: MIT. */
#include "hios_gfx_desktop_shell.h"

#include <stdint.h>
#include <string.h>

static int ranges_overlap(
    const void *left, size_t left_bytes, const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b) return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static hios_gfx_status_t shell_validate(
    const hios_gfx_desktop_shell_t *shell)
{
    if (shell == NULL || shell->magic != HIOS_GFX_DESKTOP_SHELL_MAGIC ||
        shell->surface == NULL || shell->surface->pixels == NULL ||
        shell->font == NULL || shell->menubar == NULL ||
        shell->dock == NULL || shell->control_center == NULL ||
        shell->menu_controller == NULL || shell->menubar_style == NULL ||
        shell->dock_style == NULL || shell->control_center_style == NULL ||
        shell->menu_popover_style == NULL ||
        ((shell->launcher == NULL) != (shell->launcher_style == NULL)) ||
        (shell->launcher != NULL &&
         (shell->launcher->magic != HIOS_GFX_LAUNCHER_MAGIC ||
          shell->launcher->app_count == 0u ||
          shell->launcher->app_count > HIOS_GFX_LAUNCHER_MAX_APPS ||
          shell->launcher->query_length > HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS ||
          shell->launcher->open > 1u ||
          shell->launcher_style->background == NULL)) ||
        shell->font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
        (shell->font->glyph_count != 0u && shell->font->glyphs == NULL) ||
        shell->menu_controller->menubar != shell->menubar)
        return HIOS_GFX_BAD_ARGUMENT;

    if (shell->scene == NULL) {
        if (shell->wallpaper_surface != NULL ||
            shell->wallpaper_style != NULL ||
            shell->active_window_style != NULL ||
            shell->inactive_window_style != NULL)
            return HIOS_GFX_BAD_ARGUMENT;
    } else {
        if (shell->wallpaper_surface == NULL ||
            shell->wallpaper_style == NULL ||
            shell->active_window_style == NULL ||
            shell->inactive_window_style == NULL ||
            shell->scene->magic != HIOS_GFX_SCENE_MAGIC ||
            shell->scene->compositor == NULL ||
            shell->scene->damage == NULL ||
            shell->scene->compositor->target != shell->surface ||
            shell->wallpaper_surface->width != shell->surface->width ||
            shell->wallpaper_surface->height != shell->surface->height ||
            shell->scene->damage->width != shell->surface->width ||
            shell->scene->damage->height != shell->surface->height)
            return HIOS_GFX_BAD_ARGUMENT;
    }
    return HIOS_GFX_OK;
}

static size_t max_workspace(size_t current, size_t required)
{
    return required > current ? required : current;
}

static int scene_aliases_region(
    const hios_gfx_desktop_shell_t *shell,
    const void *region, size_t region_bytes);

static int memory_aliases_shell_data(
    const hios_gfx_desktop_shell_t *shell,
    const void *region, size_t region_bytes)
{
    const size_t surface_bytes =
        (size_t)shell->surface->stride_pixels *
        shell->surface->height * sizeof(uint32_t);
    const hios_gfx_font_t *font = shell->font;

#define OVERLAPS(ptr, bytes) ranges_overlap(region, region_bytes, (ptr), (bytes))
    if (OVERLAPS(shell, sizeof(*shell)) ||
        OVERLAPS(shell->surface, sizeof(*shell->surface)) ||
        OVERLAPS(shell->surface->pixels, surface_bytes) ||
        OVERLAPS(font, sizeof(*font)) ||
        OVERLAPS(font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0])) ||
        OVERLAPS(shell->menubar, sizeof(*shell->menubar)) ||
        OVERLAPS(shell->dock, sizeof(*shell->dock)) ||
        OVERLAPS(shell->control_center, sizeof(*shell->control_center)) ||
        OVERLAPS(shell->menu_controller, sizeof(*shell->menu_controller)) ||
        OVERLAPS(shell->menubar_style, sizeof(*shell->menubar_style)) ||
        OVERLAPS(shell->dock_style, sizeof(*shell->dock_style)) ||
        OVERLAPS(shell->control_center_style, sizeof(*shell->control_center_style)) ||
        OVERLAPS(shell->menu_popover_style, sizeof(*shell->menu_popover_style)) ||
        (shell->launcher != NULL &&
         (OVERLAPS(shell->launcher, sizeof(*shell->launcher)) ||
          OVERLAPS(shell->launcher_style, sizeof(*shell->launcher_style)) ||
          OVERLAPS(shell->launcher_style->background,
                   sizeof(*shell->launcher_style->background)))) ||
        OVERLAPS(shell->menubar_style->background,
                 sizeof(*shell->menubar_style->background)) ||
        OVERLAPS(shell->dock_style->panel, sizeof(*shell->dock_style->panel)) ||
        OVERLAPS(shell->control_center_style->background,
                 sizeof(*shell->control_center_style->background)) ||
        OVERLAPS(shell->menu_popover_style->background,
                 sizeof(*shell->menu_popover_style->background)))
        return 1;

    for (uint32_t i = 0u; i < font->glyph_count; ++i)
        if (font->glyphs[i].bitmap != NULL &&
            OVERLAPS(font->glyphs[i].bitmap, font->glyphs[i].bitmap_bytes))
            return 1;

    for (uint32_t i = 0u; i < shell->menu_controller->popover_count; ++i)
        if (shell->menu_controller->popovers[i] == NULL ||
            OVERLAPS(shell->menu_controller->popovers[i],
                     sizeof(*shell->menu_controller->popovers[i])))
            return 1;
    if (scene_aliases_region(shell, region, region_bytes)) return 1;
#undef OVERLAPS
    return 0;
}

static int surface_aliases_shell_models(
    const hios_gfx_desktop_shell_t *shell)
{
    const size_t surface_bytes =
        (size_t)shell->surface->stride_pixels *
        shell->surface->height * sizeof(uint32_t);
    const void *pixels = shell->surface->pixels;
    const hios_gfx_font_t *font = shell->font;

#define OVERLAPS(ptr, bytes) ranges_overlap(pixels, surface_bytes, (ptr), (bytes))
    if (OVERLAPS(shell, sizeof(*shell)) ||
        OVERLAPS(shell->surface, sizeof(*shell->surface)) ||
        OVERLAPS(font, sizeof(*font)) ||
        OVERLAPS(font->glyphs, (size_t)font->glyph_count * sizeof(font->glyphs[0])) ||
        OVERLAPS(shell->menubar, sizeof(*shell->menubar)) ||
        OVERLAPS(shell->dock, sizeof(*shell->dock)) ||
        OVERLAPS(shell->control_center, sizeof(*shell->control_center)) ||
        OVERLAPS(shell->menu_controller, sizeof(*shell->menu_controller)) ||
        OVERLAPS(shell->menubar_style, sizeof(*shell->menubar_style)) ||
        OVERLAPS(shell->dock_style, sizeof(*shell->dock_style)) ||
        OVERLAPS(shell->control_center_style, sizeof(*shell->control_center_style)) ||
        OVERLAPS(shell->menu_popover_style, sizeof(*shell->menu_popover_style)) ||
        (shell->launcher != NULL &&
         (OVERLAPS(shell->launcher, sizeof(*shell->launcher)) ||
          OVERLAPS(shell->launcher_style, sizeof(*shell->launcher_style)) ||
          OVERLAPS(shell->launcher_style->background,
                   sizeof(*shell->launcher_style->background)))) ||
        OVERLAPS(shell->menubar_style->background,
                 sizeof(*shell->menubar_style->background)) ||
        OVERLAPS(shell->dock_style->panel, sizeof(*shell->dock_style->panel)) ||
        OVERLAPS(shell->control_center_style->background,
                 sizeof(*shell->control_center_style->background)) ||
        OVERLAPS(shell->menu_popover_style->background,
                 sizeof(*shell->menu_popover_style->background)))
        return 1;

    for (uint32_t i = 0u; i < font->glyph_count; ++i)
        if (font->glyphs[i].bitmap != NULL &&
            OVERLAPS(font->glyphs[i].bitmap, font->glyphs[i].bitmap_bytes))
            return 1;
    for (uint32_t i = 0u; i < shell->menu_controller->popover_count; ++i)
        if (shell->menu_controller->popovers[i] == NULL ||
            OVERLAPS(shell->menu_controller->popovers[i],
                     sizeof(*shell->menu_controller->popovers[i])))
            return 1;
    if (scene_aliases_region(shell, pixels, surface_bytes)) return 1;
#undef OVERLAPS
    return 0;
}

static int scene_aliases_region(
    const hios_gfx_desktop_shell_t *shell,
    const void *region, size_t region_bytes)
{
    if (shell->scene == NULL) return 0;
#define OVERLAPS(ptr, bytes) ranges_overlap(region, region_bytes, (ptr), (bytes))
    if (OVERLAPS(shell->scene, sizeof(*shell->scene)) ||
        OVERLAPS(shell->scene->compositor,
                 sizeof(*shell->scene->compositor)) ||
        OVERLAPS(shell->scene->damage, sizeof(*shell->scene->damage)) ||
        OVERLAPS(shell->wallpaper_surface,
                 sizeof(*shell->wallpaper_surface)) ||
        OVERLAPS(shell->wallpaper_surface->pixels,
                 (size_t)shell->wallpaper_surface->stride_pixels *
                 shell->wallpaper_surface->height * sizeof(uint32_t)) ||
        OVERLAPS(shell->wallpaper_style, sizeof(*shell->wallpaper_style)) ||
        OVERLAPS(shell->active_window_style,
                 sizeof(*shell->active_window_style)) ||
        OVERLAPS(shell->inactive_window_style,
                 sizeof(*shell->inactive_window_style)))
        return 1;

    for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i) {
        const hios_gfx_scene_window_slot_t *window = &shell->scene->windows[i];
        if (OVERLAPS(window, sizeof(*window))) return 1;
        if (window->active && window->surface != NULL) {
            if (OVERLAPS(window->surface, sizeof(*window->surface)) ||
                OVERLAPS(window->surface->pixels,
                    (size_t)window->surface->stride_pixels *
                    window->surface->height * sizeof(uint32_t)))
                return 1;
        }
    }
#undef OVERLAPS
    return 0;
}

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
    const hios_gfx_menu_popover_style_t *menu_popover_style)
{
    if (shell == NULL || surface == NULL || font == NULL ||
        menubar == NULL || dock == NULL || control_center == NULL ||
        menu_controller == NULL || menubar_style == NULL ||
        dock_style == NULL || control_center_style == NULL ||
        menu_popover_style == NULL ||
        ranges_overlap(shell, sizeof(*shell), surface, sizeof(*surface)) ||
        ranges_overlap(shell, sizeof(*shell), menubar, sizeof(*menubar)) ||
        ranges_overlap(shell, sizeof(*shell), dock, sizeof(*dock)) ||
        ranges_overlap(shell, sizeof(*shell), control_center,
                       sizeof(*control_center)) ||
        ranges_overlap(shell, sizeof(*shell), menu_controller,
                       sizeof(*menu_controller)) ||
        ranges_overlap(shell, sizeof(*shell), font, sizeof(*font)) ||
        ranges_overlap(shell, sizeof(*shell), menubar_style, sizeof(*menubar_style)) ||
        ranges_overlap(shell, sizeof(*shell), dock_style, sizeof(*dock_style)) ||
        ranges_overlap(shell, sizeof(*shell), control_center_style,
                       sizeof(*control_center_style)) ||
        ranges_overlap(shell, sizeof(*shell), menu_popover_style,
                       sizeof(*menu_popover_style)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_surface_t checked_surface;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &checked_surface, surface->width, surface->height,
        surface->stride_pixels, surface->format,
        surface->pixels, surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_desktop_shell_t candidate = {
        .magic = HIOS_GFX_DESKTOP_SHELL_MAGIC,
        .surface = surface,
        .font = font,
        .menubar = menubar,
        .dock = dock,
        .control_center = control_center,
        .menu_controller = menu_controller,
        .menubar_style = menubar_style,
        .dock_style = dock_style,
        .control_center_style = control_center_style,
        .menu_popover_style = menu_popover_style
    };
    *shell = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_desktop_shell_attach_scene(
    hios_gfx_desktop_shell_t *shell,
    hios_gfx_surface_t *wallpaper_surface,
    hios_gfx_scene_t *scene,
    const hios_gfx_wallpaper_style_t *wallpaper_style,
    const hios_gfx_window_chrome_style_t *active_window_style,
    const hios_gfx_window_chrome_style_t *inactive_window_style)
{
    hios_gfx_status_t status = shell_validate(shell);
    if (status != HIOS_GFX_OK || wallpaper_surface == NULL || scene == NULL ||
        wallpaper_style == NULL || active_window_style == NULL ||
        inactive_window_style == NULL)
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_surface_t checked_wallpaper;
    status = hios_gfx_surface_init(
        &checked_wallpaper, wallpaper_surface->width, wallpaper_surface->height,
        wallpaper_surface->stride_pixels, wallpaper_surface->format,
        wallpaper_surface->pixels, wallpaper_surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;

    if (scene->magic != HIOS_GFX_SCENE_MAGIC ||
        scene->compositor == NULL || scene->damage == NULL ||
        scene->compositor->target != shell->surface ||
        wallpaper_surface->width != shell->surface->width ||
        wallpaper_surface->height != shell->surface->height ||
        scene->damage->width != shell->surface->width ||
        scene->damage->height != shell->surface->height ||
        wallpaper_surface->format != shell->surface->format ||
        ranges_overlap(shell, sizeof(*shell), wallpaper_surface,
                       sizeof(*wallpaper_surface)) ||
        ranges_overlap(shell, sizeof(*shell), scene, sizeof(*scene)) ||
        ranges_overlap(wallpaper_surface, sizeof(*wallpaper_surface),
                       shell->surface, sizeof(*shell->surface)) ||
        ranges_overlap(wallpaper_surface->pixels,
            (size_t)wallpaper_surface->stride_pixels *
            wallpaper_surface->height * sizeof(uint32_t),
            shell->surface->pixels,
            (size_t)shell->surface->stride_pixels *
            shell->surface->height * sizeof(uint32_t)))
        return HIOS_GFX_BAD_ARGUMENT;

    const size_t wallpaper_bytes =
        (size_t)wallpaper_surface->stride_pixels *
        wallpaper_surface->height * sizeof(uint32_t);
    for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i) {
        const hios_gfx_scene_window_slot_t *window = &scene->windows[i];
        if (!window->active) continue;
        if (window->surface == NULL) return HIOS_GFX_CORRUPT_STATE;
        const size_t window_bytes =
            (size_t)window->surface->stride_pixels *
            window->surface->height * sizeof(uint32_t);
        if (ranges_overlap(wallpaper_surface->pixels, wallpaper_bytes,
                           window->surface->pixels, window_bytes) ||
            ranges_overlap(wallpaper_surface->pixels, wallpaper_bytes,
                           window->surface, sizeof(*window->surface)))
            return HIOS_GFX_BAD_ARGUMENT;
    }

    hios_gfx_desktop_shell_t candidate = *shell;
    candidate.wallpaper_surface = wallpaper_surface;
    candidate.scene = scene;
    candidate.wallpaper_style = wallpaper_style;
    candidate.active_window_style = active_window_style;
    candidate.inactive_window_style = inactive_window_style;
    status = shell_validate(&candidate);
    if (status != HIOS_GFX_OK) return status;
    *shell = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_desktop_shell_attach_launcher(
    hios_gfx_desktop_shell_t *shell,
    hios_gfx_launcher_t *launcher,
    const hios_gfx_launcher_style_t *launcher_style)
{
    hios_gfx_status_t status = shell_validate(shell);
    if (status != HIOS_GFX_OK || launcher == NULL || launcher_style == NULL ||
        launcher->magic != HIOS_GFX_LAUNCHER_MAGIC ||
        launcher_style->background == NULL ||
        ranges_overlap(shell, sizeof(*shell), launcher, sizeof(*launcher)) ||
        ranges_overlap(shell, sizeof(*shell), launcher_style,
                       sizeof(*launcher_style)) ||
        ranges_overlap(launcher, sizeof(*launcher),
                       launcher_style, sizeof(*launcher_style)) ||
        memory_aliases_shell_data(shell, launcher, sizeof(*launcher)) ||
        memory_aliases_shell_data(shell, launcher_style,
                                  sizeof(*launcher_style)) ||
        memory_aliases_shell_data(shell, launcher_style->background,
                                  sizeof(*launcher_style->background)) ||
        ranges_overlap(shell->surface->pixels,
            (size_t)shell->surface->stride_pixels * shell->surface->height *
                sizeof(uint32_t),
            launcher, sizeof(*launcher)) ||
        ranges_overlap(shell->surface->pixels,
            (size_t)shell->surface->stride_pixels * shell->surface->height *
                sizeof(uint32_t),
            launcher_style, sizeof(*launcher_style)) ||
        ranges_overlap(shell->surface->pixels,
            (size_t)shell->surface->stride_pixels * shell->surface->height *
                sizeof(uint32_t),
            launcher_style->background,
            sizeof(*launcher_style->background)))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_desktop_shell_t candidate = *shell;
    candidate.launcher = launcher;
    candidate.launcher_style = launcher_style;
    status = shell_validate(&candidate);
    if (status != HIOS_GFX_OK) return status;
    *shell = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_desktop_shell_render(
    const hios_gfx_desktop_shell_t *shell,
    void *workspace, size_t workspace_bytes)
{
    hios_gfx_status_t status = shell_validate(shell);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_surface_t checked_surface;
    status = hios_gfx_surface_init(
        &checked_surface, shell->surface->width, shell->surface->height,
        shell->surface->stride_pixels, shell->surface->format,
        shell->surface->pixels, shell->surface->buffer_bytes);
    if (status != HIOS_GFX_OK) return status;
    if (surface_aliases_shell_models(shell)) return HIOS_GFX_BAD_ARGUMENT;

    if (shell->menu_controller->active_menu_id !=
            shell->menubar->open_menu_id ||
        (shell->control_center->open != 0u &&
         shell->menu_controller->active_menu_id != 0u))
        return HIOS_GFX_CORRUPT_STATE;

    hios_gfx_menubar_layout_t bar_layout;
    hios_gfx_dock_layout_t dock_layout;
    status = hios_gfx_menubar_layout(
        shell->menubar, shell->menubar_style, shell->font,
        shell->surface->width, shell->surface->height, &bar_layout);
    if (status != HIOS_GFX_OK) return status;
    status = hios_gfx_dock_layout(
        shell->dock, shell->dock_style,
        shell->surface->width, shell->surface->height, &dock_layout);
    if (status != HIOS_GFX_OK) return status;

    size_t required_workspace = 0u;
    required_workspace = max_workspace(required_workspace,
        hios_gfx_blur_workspace_bytes(
            shell->surface, bar_layout.x, bar_layout.y,
            bar_layout.width, bar_layout.height,
            shell->menubar_style->background->blur_radius));
    required_workspace = max_workspace(required_workspace,
        hios_gfx_blur_workspace_bytes(
            shell->surface, dock_layout.x, dock_layout.y,
            dock_layout.width, dock_layout.height,
            shell->dock_style->panel->blur_radius));

    hios_gfx_control_center_layout_t control_layout;
    if (shell->control_center->open != 0u) {
        status = hios_gfx_control_center_layout(
            shell->control_center, shell->control_center_style, shell->font,
            shell->surface->width, shell->surface->height, &control_layout);
        if (status != HIOS_GFX_OK) return status;
        required_workspace = max_workspace(required_workspace,
            hios_gfx_blur_workspace_bytes(
                shell->surface, control_layout.x, control_layout.y,
                control_layout.width, control_layout.height,
                shell->control_center_style->background->blur_radius));
    }

    hios_gfx_menu_popover_layout_t popover_layout;
    if (shell->menu_controller->active_menu_id != 0u) {
        status = hios_gfx_menu_controller_layout_active(
            shell->menu_controller, shell->menubar_style,
            shell->menu_popover_style, shell->font,
            shell->surface->width, shell->surface->height, &popover_layout);
        if (status != HIOS_GFX_OK) return status;
        required_workspace = max_workspace(required_workspace,
            hios_gfx_blur_workspace_bytes(
                shell->surface, popover_layout.x, popover_layout.y,
                popover_layout.width, popover_layout.height,
                shell->menu_popover_style->background->blur_radius));
    }

    hios_gfx_launcher_layout_t launcher_layout;
    if (shell->launcher != NULL && shell->launcher->open != 0u) {
        status = hios_gfx_launcher_layout(
            shell->launcher, shell->launcher_style, shell->font,
            shell->surface->width, shell->surface->height, &launcher_layout);
        if (status != HIOS_GFX_OK) return status;
        required_workspace = max_workspace(required_workspace,
            hios_gfx_blur_workspace_bytes(
                shell->surface, launcher_layout.x, launcher_layout.y,
                launcher_layout.width, launcher_layout.height,
                shell->launcher_style->background->blur_radius));
    }

    if (shell->scene != NULL) {
        if (shell->scene->magic != HIOS_GFX_SCENE_MAGIC ||
            shell->scene->compositor == NULL ||
            shell->scene->compositor->target != shell->surface ||
            shell->scene->damage == NULL)
            return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i) {
            const hios_gfx_scene_window_slot_t *window =
                &shell->scene->windows[i];
            if (!window->active ||
                (window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) == 0u)
                continue;
            const size_t active_required =
                hios_gfx_window_chrome_workspace_bytes(
                    window->surface, 0, 0,
                    (int32_t)window->surface->width,
                    (int32_t)window->surface->height,
                    shell->active_window_style);
            const size_t inactive_required =
                hios_gfx_window_chrome_workspace_bytes(
                    window->surface, 0, 0,
                    (int32_t)window->surface->width,
                    (int32_t)window->surface->height,
                    shell->inactive_window_style);
            if (active_required == 0u || inactive_required == 0u)
                return HIOS_GFX_BAD_GEOMETRY;
            required_workspace = max_workspace(required_workspace,
                active_required);
            required_workspace = max_workspace(required_workspace,
                inactive_required);
        }
    }

    if (workspace == NULL || workspace_bytes < required_workspace)
        return HIOS_GFX_BUFFER_TOO_SMALL;
    if (((uintptr_t)workspace % _Alignof(uint32_t)) != 0u ||
        memory_aliases_shell_data(shell, workspace, required_workspace))
        return HIOS_GFX_BAD_ARGUMENT;

    if (shell->scene != NULL) {
        /* Full-frame damage keeps wallpaper and translucent layers coherent. */
        status = hios_gfx_damage_add(
            shell->scene->damage, 0, 0,
            (int32_t)shell->surface->width,
            (int32_t)shell->surface->height);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_wallpaper_render(
            shell->wallpaper_surface, shell->wallpaper_style);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_scene_render_chrome(
            shell->scene, shell->font,
            shell->active_window_style, shell->inactive_window_style,
            workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_scene_compose_damage_with_background(
            shell->scene, shell->wallpaper_surface);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_scene_clear_damage(shell->scene);
        if (status != HIOS_GFX_OK) return status;
    }

    /* Render in z-order over the composed wallpaper/window scene. */
    status = hios_gfx_menubar_render(
        shell->surface, shell->menubar, shell->menubar_style, shell->font,
        workspace, workspace_bytes);
    if (status != HIOS_GFX_OK) return status;

    if (shell->menu_controller->active_menu_id != 0u) {
        status = hios_gfx_menu_controller_render_active(
            shell->menu_controller, shell->surface,
            shell->menubar_style, shell->menu_popover_style,
            shell->font, workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
    }

    if (shell->control_center->open != 0u) {
        status = hios_gfx_control_center_render(
            shell->surface, shell->control_center,
            shell->control_center_style, shell->font,
            workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
    }

    status = hios_gfx_dock_render(
        shell->surface, shell->dock, shell->dock_style,
        workspace, workspace_bytes);
    if (status != HIOS_GFX_OK) return status;

    if (shell->launcher != NULL && shell->launcher->open != 0u)
        return hios_gfx_launcher_render(
            shell->surface, shell->launcher, shell->launcher_style,
            shell->font, workspace, workspace_bytes);
    return HIOS_GFX_OK;
}

static hios_gfx_status_t route_menu_bar_hit(
    hios_gfx_desktop_shell_t *shell,
    const hios_gfx_menubar_hit_t *bar_hit,
    hios_gfx_desktop_event_t *event)
{
    hios_gfx_status_t status;
    memset(event, 0, sizeof(*event));
    event->item_index = UINT32_MAX;

    if (bar_hit->kind == HIOS_GFX_MENUBAR_HIT_APP_MENU) {
        if (shell->control_center->open != 0u) {
            status = hios_gfx_control_center_set_open(
                shell->control_center, 0);
            if (status != HIOS_GFX_OK) return status;
        }
        status = hios_gfx_menu_controller_open(
            shell->menu_controller, bar_hit->item_id);
        if (status != HIOS_GFX_OK) return status;
        event->kind = shell->menu_controller->active_menu_id != 0u
            ? HIOS_GFX_DESKTOP_EVENT_MENU_OPENED
            : HIOS_GFX_DESKTOP_EVENT_MENU_CLOSED;
        event->menu_id = bar_hit->item_id;
        event->item_id = bar_hit->item_id;
        event->item_index = bar_hit->item_index;
        return HIOS_GFX_OK;
    }

    if (bar_hit->kind == HIOS_GFX_MENUBAR_HIT_BRAND) {
        if (shell->control_center->open != 0u) {
            status = hios_gfx_control_center_set_open(shell->control_center, 0);
            if (status != HIOS_GFX_OK) return status;
        }
        if (shell->menu_controller->active_menu_id != 0u) {
            status = hios_gfx_menu_controller_open(shell->menu_controller, 0u);
            if (status != HIOS_GFX_OK) return status;
        }
        event->kind = HIOS_GFX_DESKTOP_EVENT_BRAND;
        return HIOS_GFX_OK;
    }

    if (bar_hit->kind == HIOS_GFX_MENUBAR_HIT_STATUS) {
        for (uint32_t i = 0u; i < shell->menubar->status_count; ++i) {
            const hios_gfx_menubar_status_item_t *item =
                &shell->menubar->status[i];
            if (item->item_id != bar_hit->item_id) continue;
            event->item_id = item->item_id;
            event->item_index = i;
            if (item->icon_kind == HIOS_GFX_MENUBAR_ICON_CONTROL_CENTER) {
                const int open = shell->control_center->open == 0u;
                if (shell->menu_controller->active_menu_id != 0u) {
                    status = hios_gfx_menu_controller_open(
                        shell->menu_controller, 0u);
                    if (status != HIOS_GFX_OK) return status;
                }
                status = hios_gfx_control_center_set_open(
                    shell->control_center, open);
                if (status != HIOS_GFX_OK) return status;
                event->kind = HIOS_GFX_DESKTOP_EVENT_CONTROL_TOGGLE;
                event->value_percent = (uint8_t)open;
            } else {
                if (shell->control_center->open != 0u) {
                    status = hios_gfx_control_center_set_open(
                        shell->control_center, 0);
                    if (status != HIOS_GFX_OK) return status;
                }
                if (shell->menu_controller->active_menu_id != 0u) {
                    status = hios_gfx_menu_controller_open(
                        shell->menu_controller, 0u);
                    if (status != HIOS_GFX_OK) return status;
                }
                event->kind = HIOS_GFX_DESKTOP_EVENT_STATUS_ITEM;
            }
            return HIOS_GFX_OK;
        }
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_desktop_shell_pointer_down(
    hios_gfx_desktop_shell_t *shell,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_desktop_event_t *event_out)
{
    if (event_out == NULL ||
        ranges_overlap(event_out, sizeof(*event_out), shell, sizeof(*shell)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = shell_validate(shell);
    if (status != HIOS_GFX_OK) return status;
    if (memory_aliases_shell_data(shell, event_out, sizeof(*event_out)))
        return HIOS_GFX_BAD_ARGUMENT;
    if (shell->dragging_window != 0u) return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_desktop_event_t event = {
        .kind = HIOS_GFX_DESKTOP_EVENT_NONE,
        .menu_id = 0u,
        .item_id = 0u,
        .item_index = UINT32_MAX,
        .value_percent = 0u,
        .window = 0u,
        .window_hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE
    };

    if (shell->launcher != NULL && shell->launcher->open != 0u) {
        hios_gfx_launcher_layout_t layout;
        status = hios_gfx_launcher_layout(
            shell->launcher, shell->launcher_style, shell->font,
            shell->surface->width, shell->surface->height, &layout);
        if (status != HIOS_GFX_OK) return status;
        const int64_t right = (int64_t)layout.x + layout.width;
        const int64_t bottom = (int64_t)layout.y + layout.height;
        if ((int64_t)screen_x >= layout.x && (int64_t)screen_x < right &&
            (int64_t)screen_y >= layout.y && (int64_t)screen_y < bottom) {
            for (uint32_t i = 0u; i < layout.visible_count; ++i) {
                const int64_t row_right =
                    (int64_t)layout.rows[i].x + layout.rows[i].width;
                const int64_t row_bottom =
                    (int64_t)layout.rows[i].y + layout.rows[i].height;
                if ((int64_t)screen_x < layout.rows[i].x ||
                    (int64_t)screen_x >= row_right ||
                    (int64_t)screen_y < layout.rows[i].y ||
                    (int64_t)screen_y >= row_bottom)
                    continue;
                const uint32_t app_index = layout.rows[i].app_index;
                if (app_index >= shell->launcher->app_count)
                    return HIOS_GFX_CORRUPT_STATE;
                const hios_gfx_launcher_app_t *app =
                    &shell->launcher->apps[app_index];
                if ((app->flags & HIOS_GFX_LAUNCHER_APP_DISABLED) != 0u) {
                    *event_out = event;
                    return HIOS_GFX_OK;
                }
                event.kind = HIOS_GFX_DESKTOP_EVENT_APP_LAUNCH_REQUESTED;
                event.item_id = app->app_id;
                event.item_index = shell->launcher->first_visible_result + i;
                status = hios_gfx_launcher_set_open(shell->launcher, 0);
                if (status != HIOS_GFX_OK) return status;
                *event_out = event;
                return HIOS_GFX_OK;
            }
            *event_out = event;
            return HIOS_GFX_OK;
        }
        status = hios_gfx_launcher_set_open(shell->launcher, 0);
        if (status != HIOS_GFX_OK) return status;
    }

    hios_gfx_menubar_hit_t bar_hit;
    const hios_gfx_status_t bar_status = hios_gfx_menubar_hit_test(
        shell->menubar, shell->menubar_style, shell->font,
        shell->surface->width, shell->surface->height,
        screen_x, screen_y, &bar_hit);
    if (bar_status != HIOS_GFX_OK && bar_status != HIOS_GFX_NOT_FOUND)
        return bar_status;

    /* A click on the activating bar control toggles/switches the overlay. */
    if ((shell->menu_controller->active_menu_id != 0u ||
         shell->control_center->open != 0u) &&
        bar_status == HIOS_GFX_OK) {
        status = route_menu_bar_hit(shell, &bar_hit, &event);
        if (status == HIOS_GFX_OK) {
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (status != HIOS_GFX_NOT_FOUND) return status;
    }

    if (shell->menu_controller->active_menu_id != 0u) {
        hios_gfx_menu_popover_hit_t hit;
        status = hios_gfx_menu_controller_hit_test_active(
            shell->menu_controller, shell->menubar_style,
            shell->menu_popover_style, shell->font,
            shell->surface->width, shell->surface->height,
            screen_x, screen_y, &hit);
        if (status == HIOS_GFX_OK) {
            event.menu_id = hit.menu_id;
            event.item_id = hit.item_id;
            event.item_index = hit.item_index;
            if (hit.kind == HIOS_GFX_MENU_POPOVER_HIT_ITEM)
                event.kind = HIOS_GFX_DESKTOP_EVENT_MENU_COMMAND;
            else if (hit.kind == HIOS_GFX_MENU_POPOVER_HIT_DISABLED)
                event.kind = HIOS_GFX_DESKTOP_EVENT_MENU_DISABLED;
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (status != HIOS_GFX_NOT_FOUND) return status;
        status = hios_gfx_menu_controller_open(shell->menu_controller, 0u);
        if (status != HIOS_GFX_OK) return status;
    }

    if (shell->control_center->open != 0u) {
        hios_gfx_control_center_hit_t hit;
        status = hios_gfx_control_center_hit_test(
            shell->control_center, shell->control_center_style,
            shell->font, shell->surface->width, shell->surface->height,
            screen_x, screen_y, &hit);
        if (status == HIOS_GFX_OK) {
            event.item_id = hit.control_id;
            event.item_index = hit.control_index;
            event.value_percent = hit.value_percent;
            event.kind = hit.kind == HIOS_GFX_CONTROL_CENTER_HIT_TOGGLE
                ? HIOS_GFX_DESKTOP_EVENT_CONTROL_TOGGLE
                : HIOS_GFX_DESKTOP_EVENT_CONTROL_SLIDER;
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (status != HIOS_GFX_NOT_FOUND) return status;
        status = hios_gfx_control_center_set_open(shell->control_center, 0);
        if (status != HIOS_GFX_OK) return status;
    }

    if (bar_status == HIOS_GFX_OK) {
        status = route_menu_bar_hit(shell, &bar_hit, &event);
        if (status == HIOS_GFX_OK) {
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (status != HIOS_GFX_NOT_FOUND) return status;
    }

    uint32_t dock_index = HIOS_GFX_DOCK_NO_ITEM;
    status = hios_gfx_dock_hit_test(
        shell->dock, shell->dock_style,
        shell->surface->width, shell->surface->height,
        screen_x, screen_y, &dock_index);
    if (status == HIOS_GFX_OK) {
        if (dock_index >= shell->dock->count) return HIOS_GFX_CORRUPT_STATE;
        const hios_gfx_dock_item_t *item = &shell->dock->items[dock_index];
        if ((item->flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) != 0u)
            return HIOS_GFX_NOT_FOUND;
        event.kind = HIOS_GFX_DESKTOP_EVENT_DOCK_ITEM;
        event.item_id = item->app_id;
        event.item_index = dock_index;
        *event_out = event;
        return HIOS_GFX_OK;
    }
    if (status != HIOS_GFX_NOT_FOUND) return status;

    if (shell->scene != NULL) {
        hios_gfx_window_t window = 0u;
        status = hios_gfx_scene_hit_test(
            shell->scene, screen_x, screen_y, &window);
        if (status == HIOS_GFX_OK) {
            hios_gfx_scene_window_info_t info;
            status = hios_gfx_scene_get_info(shell->scene, window, &info);
            if (status != HIOS_GFX_OK) return status;
            status = hios_gfx_scene_focus(shell->scene, window);
            if (status != HIOS_GFX_OK) return status;

            const int64_t local_x = (int64_t)screen_x - info.x;
            const int64_t local_y = (int64_t)screen_y - info.y;
            if (local_x < INT32_MIN || local_x > INT32_MAX ||
                local_y < INT32_MIN || local_y > INT32_MAX)
                return HIOS_GFX_BAD_GEOMETRY;
            hios_gfx_window_chrome_hit_t chrome_hit =
                HIOS_GFX_WINDOW_CHROME_HIT_NONE;
            status = hios_gfx_window_chrome_hit_test(
                shell->active_window_style,
                (int32_t)info.width, (int32_t)info.height,
                (int32_t)local_x, (int32_t)local_y, &chrome_hit);
            if (status != HIOS_GFX_OK) return status;

            event.window = window;
            switch (chrome_hit) {
            case HIOS_GFX_WINDOW_CHROME_HIT_CLOSE:
                event.kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_CLOSE_REQUESTED;
                break;
            case HIOS_GFX_WINDOW_CHROME_HIT_MINIMIZE:
                event.kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_MINIMIZE_REQUESTED;
                break;
            case HIOS_GFX_WINDOW_CHROME_HIT_ZOOM:
                event.kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_ZOOM_REQUESTED;
                break;
            case HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_LEFT:
            case HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_RIGHT:
            case HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM:
            case HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_LEFT:
            case HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_RIGHT:
                event.kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_RESIZE_REQUESTED;
                event.window_hit = (uint32_t)chrome_hit;
                break;
            case HIOS_GFX_WINDOW_CHROME_HIT_TITLEBAR:
                shell->dragging_window = window;
                shell->drag_start_screen_x = screen_x;
                shell->drag_start_screen_y = screen_y;
                shell->drag_start_window_x = info.x;
                shell->drag_start_window_y = info.y;
                event.kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_BEGIN;
                break;
            default:
                event.kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_FOCUSED;
                break;
            }
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (status != HIOS_GFX_NOT_FOUND) return status;
    }

    *event_out = event;
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_desktop_shell_pointer_move(
    hios_gfx_desktop_shell_t *shell,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_desktop_event_t *event_out)
{
    if (event_out == NULL ||
        ranges_overlap(event_out, sizeof(*event_out), shell, sizeof(*shell)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = shell_validate(shell);
    if (status != HIOS_GFX_OK) return status;
    if (memory_aliases_shell_data(shell, event_out, sizeof(*event_out)))
        return HIOS_GFX_BAD_ARGUMENT;
    if (shell->dragging_window == 0u || shell->scene == NULL) {
        uint32_t hovered_app_id = 0u;
        const int overlay_open =
            (shell->launcher != NULL && shell->launcher->open != 0u) ||
            shell->control_center->open != 0u ||
            shell->menu_controller->active_menu_id != 0u;
        if (!overlay_open) {
            uint32_t item_index = HIOS_GFX_DOCK_NO_ITEM;
            status = hios_gfx_dock_hit_test(
                shell->dock, shell->dock_style,
                shell->surface->width, shell->surface->height,
                screen_x, screen_y, &item_index);
            if (status == HIOS_GFX_OK) {
                if (item_index >= shell->dock->count)
                    return HIOS_GFX_CORRUPT_STATE;
                const hios_gfx_dock_item_t *item =
                    &shell->dock->items[item_index];
                if ((item->flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) == 0u)
                    hovered_app_id = item->app_id;
            } else if (status != HIOS_GFX_NOT_FOUND) {
                return status;
            }
        }
        if (shell->dock->hovered_app_id == hovered_app_id)
            return HIOS_GFX_NOT_FOUND;

        status = hios_gfx_dock_set_hovered(shell->dock, hovered_app_id);
        if (status != HIOS_GFX_OK) return status;
        hios_gfx_desktop_event_t event = {
            .kind = HIOS_GFX_DESKTOP_EVENT_DOCK_HOVER_CHANGED,
            .menu_id = 0u,
            .item_id = hovered_app_id,
            .item_index = HIOS_GFX_DOCK_NO_ITEM,
            .value_percent = 0u,
            .window = 0u,
            .window_hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE
        };
        *event_out = event;
        return HIOS_GFX_OK;
    }

    hios_gfx_scene_window_info_t info;
    status = hios_gfx_scene_get_info(
        shell->scene, shell->dragging_window, &info);
    if (status != HIOS_GFX_OK) {
        shell->dragging_window = 0u;
        return status;
    }

    const int64_t next_x = (int64_t)shell->drag_start_window_x +
        ((int64_t)screen_x - shell->drag_start_screen_x);
    const int64_t next_y = (int64_t)shell->drag_start_window_y +
        ((int64_t)screen_y - shell->drag_start_screen_y);
    if (next_x < INT32_MIN || next_x > INT32_MAX ||
        next_y < INT32_MIN || next_y > INT32_MAX)
        return HIOS_GFX_BAD_GEOMETRY;

    status = hios_gfx_scene_move_window(
        shell->scene, shell->dragging_window,
        (int32_t)next_x, (int32_t)next_y);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_desktop_event_t event = {
        .kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_UPDATE,
        .menu_id = 0u,
        .item_id = 0u,
        .item_index = UINT32_MAX,
        .value_percent = 0u,
        .window = shell->dragging_window,
        .window_hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE
    };
    *event_out = event;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_desktop_shell_pointer_up(
    hios_gfx_desktop_shell_t *shell,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_desktop_event_t *event_out)
{
    (void)screen_x;
    (void)screen_y;
    if (event_out == NULL ||
        ranges_overlap(event_out, sizeof(*event_out), shell, sizeof(*shell)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = shell_validate(shell);
    if (status != HIOS_GFX_OK) return status;
    if (memory_aliases_shell_data(shell, event_out, sizeof(*event_out)))
        return HIOS_GFX_BAD_ARGUMENT;
    if (shell->dragging_window == 0u) return HIOS_GFX_NOT_FOUND;

    hios_gfx_desktop_event_t event = {
        .kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_END,
        .menu_id = 0u,
        .item_id = 0u,
        .item_index = UINT32_MAX,
        .value_percent = 0u,
        .window = shell->dragging_window,
        .window_hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE
    };
    shell->dragging_window = 0u;
    shell->drag_start_screen_x = 0;
    shell->drag_start_screen_y = 0;
    shell->drag_start_window_x = 0;
    shell->drag_start_window_y = 0;
    *event_out = event;
    return HIOS_GFX_OK;
}


static hios_gfx_menu_popover_t *active_shell_popover(
    const hios_gfx_desktop_shell_t *shell)
{
    if (shell->menu_controller->active_menu_id == 0u) return NULL;
    for (uint32_t i = 0u; i < shell->menu_controller->popover_count; ++i) {
        hios_gfx_menu_popover_t *popover =
            shell->menu_controller->popovers[i];
        if (popover != NULL &&
            popover->menu_id == shell->menu_controller->active_menu_id)
            return popover;
    }
    return NULL;
}

static hios_gfx_status_t move_menu_highlight(
    hios_gfx_menu_popover_t *popover, int down,
    uint32_t *item_index_out)
{
    if (popover == NULL || item_index_out == NULL ||
        popover->open == 0u || popover->item_count == 0u)
        return HIOS_GFX_BAD_ARGUMENT;

    int32_t current = -1;
    for (uint32_t i = 0u; i < popover->item_count; ++i)
        if (popover->items[i].item_id == popover->highlighted_item_id) {
            current = (int32_t)i;
            break;
        }

    for (uint32_t step = 1u; step <= popover->item_count; ++step) {
        uint32_t index;
        if (down != 0) {
            index = current < 0
                ? step - 1u
                : ((uint32_t)current + step) % popover->item_count;
        } else {
            index = current < 0
                ? (popover->item_count - step % popover->item_count) %
                    popover->item_count
                : ((uint32_t)current + popover->item_count -
                   step % popover->item_count) % popover->item_count;
        }
        const hios_gfx_menu_popover_item_t *item = &popover->items[index];
        if ((item->flags & (HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR |
                            HIOS_GFX_MENU_POPOVER_ITEM_DISABLED)) != 0u)
            continue;
        const hios_gfx_status_t status =
            hios_gfx_menu_popover_set_highlight(popover, item->item_id);
        if (status != HIOS_GFX_OK) return status;
        *item_index_out = index;
        return HIOS_GFX_OK;
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_desktop_shell_text_input(
    hios_gfx_desktop_shell_t *shell,
    const uint32_t *codepoints, size_t count,
    hios_gfx_desktop_event_t *event_out)
{
    if (event_out == NULL || count > HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS ||
        (count != 0u && codepoints == NULL) ||
        (count != 0u && ranges_overlap(
            event_out, sizeof(*event_out), codepoints,
            count * sizeof(uint32_t))) ||
        ranges_overlap(event_out, sizeof(*event_out), shell, sizeof(*shell)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = shell_validate(shell);
    if (status != HIOS_GFX_OK) return status;
    if (memory_aliases_shell_data(shell, event_out, sizeof(*event_out)) ||
        (count != 0u && memory_aliases_shell_data(
            shell, codepoints, count * sizeof(uint32_t))))
        return HIOS_GFX_BAD_ARGUMENT;
    if (shell->launcher == NULL || shell->launcher->open == 0u)
        return HIOS_GFX_NOT_FOUND;
    if (count > HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS -
                    shell->launcher->query_length)
        return HIOS_GFX_BUFFER_TOO_SMALL;

    uint32_t query[HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS];
    const size_t next_length = shell->launcher->query_length + count;
    memcpy(query, shell->launcher->query,
           shell->launcher->query_length * sizeof(query[0]));
    if (count != 0u)
        memcpy(query + shell->launcher->query_length,
               codepoints, count * sizeof(query[0]));
    status = hios_gfx_launcher_set_query(
        shell->launcher, query, next_length);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_desktop_event_t event = {
        .kind = HIOS_GFX_DESKTOP_EVENT_LAUNCHER_QUERY_CHANGED,
        .menu_id = 0u,
        .item_id = 0u,
        .item_index = shell->launcher->selected_result,
        .value_percent = 0u,
        .window = 0u,
        .window_hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE
    };
    if (shell->launcher->selected_result != UINT32_MAX) {
        const uint32_t index =
            shell->launcher->result_indices[shell->launcher->selected_result];
        if (index >= shell->launcher->app_count)
            return HIOS_GFX_CORRUPT_STATE;
        event.item_id = shell->launcher->apps[index].app_id;
    }
    *event_out = event;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_desktop_shell_key_down(
    hios_gfx_desktop_shell_t *shell,
    hios_gfx_desktop_key_t key, uint32_t modifiers,
    hios_gfx_desktop_event_t *event_out)
{
    if (event_out == NULL ||
        ranges_overlap(event_out, sizeof(*event_out), shell, sizeof(*shell)) ||
        (modifiers & ~HIOS_GFX_DESKTOP_MOD_SHIFT) != 0u ||
        ((modifiers & HIOS_GFX_DESKTOP_MOD_SHIFT) != 0u &&
         key != HIOS_GFX_DESKTOP_KEY_TAB) ||
        key < HIOS_GFX_DESKTOP_KEY_ESCAPE ||
        key > HIOS_GFX_DESKTOP_KEY_BACKSPACE)
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = shell_validate(shell);
    if (status != HIOS_GFX_OK) return status;
    if (memory_aliases_shell_data(shell, event_out, sizeof(*event_out)))
        return HIOS_GFX_BAD_ARGUMENT;
    if (shell->menu_controller->active_menu_id != 0u &&
        shell->control_center->open != 0u)
        return HIOS_GFX_CORRUPT_STATE;

    hios_gfx_desktop_event_t event = {
        .kind = HIOS_GFX_DESKTOP_EVENT_NONE,
        .menu_id = 0u,
        .item_id = 0u,
        .item_index = UINT32_MAX,
        .value_percent = 0u,
        .window = 0u,
        .window_hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE
    };

    if (key == HIOS_GFX_DESKTOP_KEY_LAUNCHER) {
        if (shell->launcher == NULL) return HIOS_GFX_NOT_FOUND;
        const int open = shell->launcher->open == 0u;
        if (open != 0) {
            if (shell->menu_controller->active_menu_id != 0u) {
                status = hios_gfx_menu_controller_open(
                    shell->menu_controller, 0u);
                if (status != HIOS_GFX_OK) return status;
            }
            if (shell->control_center->open != 0u) {
                status = hios_gfx_control_center_set_open(
                    shell->control_center, 0);
                if (status != HIOS_GFX_OK) return status;
            }
        }
        status = hios_gfx_launcher_set_open(shell->launcher, open);
        if (status != HIOS_GFX_OK) return status;
        event.kind = HIOS_GFX_DESKTOP_EVENT_LAUNCHER_TOGGLED;
        event.value_percent = (uint8_t)open;
        *event_out = event;
        return HIOS_GFX_OK;
    }

    if (key == HIOS_GFX_DESKTOP_KEY_ESCAPE) {
        if (shell->launcher != NULL && shell->launcher->open != 0u) {
            status = hios_gfx_launcher_set_open(shell->launcher, 0);
            if (status != HIOS_GFX_OK) return status;
            event.kind = HIOS_GFX_DESKTOP_EVENT_LAUNCHER_TOGGLED;
            event.value_percent = 0u;
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (shell->menu_controller->active_menu_id != 0u) {
            event.menu_id = shell->menu_controller->active_menu_id;
            status = hios_gfx_menu_controller_open(
                shell->menu_controller, 0u);
            if (status != HIOS_GFX_OK) return status;
            event.kind = HIOS_GFX_DESKTOP_EVENT_MENU_CLOSED;
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (shell->control_center->open != 0u) {
            status = hios_gfx_control_center_set_open(
                shell->control_center, 0);
            if (status != HIOS_GFX_OK) return status;
            event.kind = HIOS_GFX_DESKTOP_EVENT_CONTROL_TOGGLE;
            event.value_percent = 0u;
            *event_out = event;
            return HIOS_GFX_OK;
        }
        return HIOS_GFX_NOT_FOUND;
    }

    if (key == HIOS_GFX_DESKTOP_KEY_TAB) {
        const int dismissed_launcher =
            shell->launcher != NULL && shell->launcher->open != 0u;
        if (dismissed_launcher) {
            status = hios_gfx_launcher_set_open(shell->launcher, 0);
            if (status != HIOS_GFX_OK) return status;
        }
        if (shell->scene == NULL) {
            if (!dismissed_launcher) return HIOS_GFX_NOT_FOUND;
            event.kind = HIOS_GFX_DESKTOP_EVENT_LAUNCHER_TOGGLED;
            event.value_percent = 0u;
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (shell->menu_controller->active_menu_id != 0u) {
            status = hios_gfx_menu_controller_open(
                shell->menu_controller, 0u);
            if (status != HIOS_GFX_OK) return status;
        }
        if (shell->control_center->open != 0u) {
            status = hios_gfx_control_center_set_open(
                shell->control_center, 0);
            if (status != HIOS_GFX_OK) return status;
        }
        hios_gfx_window_t next = 0u;
        status = hios_gfx_scene_cycle_focus(
            shell->scene, (modifiers & HIOS_GFX_DESKTOP_MOD_SHIFT) != 0u,
            &next);
        if (status != HIOS_GFX_OK) return status;
        event.kind = HIOS_GFX_DESKTOP_EVENT_WINDOW_FOCUSED;
        event.window = next;
        *event_out = event;
        return HIOS_GFX_OK;
    }

    if (shell->launcher != NULL && shell->launcher->open != 0u) {
        if (key == HIOS_GFX_DESKTOP_KEY_BACKSPACE) {
            if (shell->launcher->query_length == 0u)
                return HIOS_GFX_NOT_FOUND;
            uint32_t query[HIOS_GFX_LAUNCHER_QUERY_CODEPOINTS];
            const size_t next_length = shell->launcher->query_length - 1u;
            memcpy(query, shell->launcher->query,
                   next_length * sizeof(query[0]));
            status = hios_gfx_launcher_set_query(
                shell->launcher, query, next_length);
            if (status != HIOS_GFX_OK) return status;
            event.kind = HIOS_GFX_DESKTOP_EVENT_LAUNCHER_QUERY_CHANGED;
            event.item_index = shell->launcher->selected_result;
            if (shell->launcher->selected_result != UINT32_MAX) {
                const uint32_t index =
                    shell->launcher->result_indices[
                        shell->launcher->selected_result];
                if (index >= shell->launcher->app_count)
                    return HIOS_GFX_CORRUPT_STATE;
                event.item_id = shell->launcher->apps[index].app_id;
            }
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (key == HIOS_GFX_DESKTOP_KEY_UP ||
            key == HIOS_GFX_DESKTOP_KEY_DOWN) {
            status = hios_gfx_launcher_move_selection(
                shell->launcher,
                key == HIOS_GFX_DESKTOP_KEY_DOWN ? 1 : -1);
            if (status != HIOS_GFX_OK) return status;
            event.kind = HIOS_GFX_DESKTOP_EVENT_LAUNCHER_SELECTION_CHANGED;
            event.item_index = shell->launcher->selected_result;
            if (shell->launcher->selected_result != UINT32_MAX) {
                const uint32_t index =
                    shell->launcher->result_indices[
                        shell->launcher->selected_result];
                if (index >= shell->launcher->app_count)
                    return HIOS_GFX_CORRUPT_STATE;
                event.item_id = shell->launcher->apps[index].app_id;
            }
            *event_out = event;
            return HIOS_GFX_OK;
        }
        if (key == HIOS_GFX_DESKTOP_KEY_ENTER) {
            uint32_t app_id = 0u;
            status = hios_gfx_launcher_accept_selection(
                shell->launcher, &app_id);
            if (status != HIOS_GFX_OK) return status;
            status = hios_gfx_launcher_set_open(shell->launcher, 0);
            if (status != HIOS_GFX_OK) return status;
            event.kind = HIOS_GFX_DESKTOP_EVENT_APP_LAUNCH_REQUESTED;
            event.item_id = app_id;
            event.item_index = UINT32_MAX;
            *event_out = event;
            return HIOS_GFX_OK;
        }
        return HIOS_GFX_NOT_FOUND;
    }

    if (shell->menu_controller->active_menu_id == 0u)
        return HIOS_GFX_NOT_FOUND;

    hios_gfx_menu_popover_t *popover = active_shell_popover(shell);
    if (popover == NULL || popover->open == 0u)
        return HIOS_GFX_CORRUPT_STATE;

    if (key == HIOS_GFX_DESKTOP_KEY_UP ||
        key == HIOS_GFX_DESKTOP_KEY_DOWN) {
        uint32_t index = UINT32_MAX;
        status = move_menu_highlight(
            popover, key == HIOS_GFX_DESKTOP_KEY_DOWN, &index);
        if (status != HIOS_GFX_OK) return status;
        event.kind = HIOS_GFX_DESKTOP_EVENT_MENU_ITEM_HIGHLIGHTED;
        event.menu_id = popover->menu_id;
        event.item_id = popover->items[index].item_id;
        event.item_index = index;
        *event_out = event;
        return HIOS_GFX_OK;
    }

    if (key == HIOS_GFX_DESKTOP_KEY_ENTER) {
        uint32_t index = UINT32_MAX;
        for (uint32_t i = 0u; i < popover->item_count; ++i)
            if (popover->items[i].item_id == popover->highlighted_item_id) {
                index = i;
                break;
            }
        if (index == UINT32_MAX) {
            status = move_menu_highlight(popover, 1, &index);
            if (status != HIOS_GFX_OK) return status;
        }

        hios_gfx_menu_popover_hit_t hit = {
            .kind = HIOS_GFX_MENU_POPOVER_HIT_ITEM,
            .menu_id = popover->menu_id,
            .item_id = popover->items[index].item_id,
            .item_index = index
        };
        uint32_t command_id = 0u;
        status = hios_gfx_menu_controller_accept_hit(
            shell->menu_controller, &hit, &command_id);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_menu_controller_open(
            shell->menu_controller, 0u);
        if (status != HIOS_GFX_OK) return status;
        event.kind = HIOS_GFX_DESKTOP_EVENT_MENU_COMMAND;
        event.menu_id = hit.menu_id;
        event.item_id = command_id;
        event.item_index = index;
        *event_out = event;
        return HIOS_GFX_OK;
    }

    return HIOS_GFX_NOT_FOUND;
}
