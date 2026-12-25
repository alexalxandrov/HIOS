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
        shell->font->glyph_count > HIOS_GFX_MAX_GLYPHS ||
        (shell->font->glyph_count != 0u && shell->font->glyphs == NULL) ||
        shell->menu_controller->menubar != shell->menubar)
        return HIOS_GFX_BAD_ARGUMENT;
    return HIOS_GFX_OK;
}

static size_t max_workspace(size_t current, size_t required)
{
    return required > current ? required : current;
}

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

    if (workspace == NULL || workspace_bytes < required_workspace)
        return HIOS_GFX_BUFFER_TOO_SMALL;
    if (((uintptr_t)workspace % _Alignof(uint32_t)) != 0u ||
        memory_aliases_shell_data(shell, workspace, required_workspace))
        return HIOS_GFX_BAD_ARGUMENT;

    /* Render in z-order over the already composed wallpaper/window scene. */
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

    return hios_gfx_dock_render(
        shell->surface, shell->dock, shell->dock_style,
        workspace, workspace_bytes);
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

    hios_gfx_desktop_event_t event = {
        .kind = HIOS_GFX_DESKTOP_EVENT_NONE,
        .menu_id = 0u,
        .item_id = 0u,
        .item_index = UINT32_MAX,
        .value_percent = 0u
    };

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

    *event_out = event;
    return HIOS_GFX_NOT_FOUND;
}
