/* HIOS menu-bar to popover controller. SPDX-License-Identifier: MIT. */
#include "hios_gfx_menu_controller.h"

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

static hios_gfx_status_t controller_validate(
    const hios_gfx_menu_controller_t *controller)
{
    if (controller == NULL ||
        controller->magic != HIOS_GFX_MENU_CONTROLLER_MAGIC ||
        controller->menubar == NULL ||
        controller->popover_count == 0u ||
        controller->popover_count > HIOS_GFX_MENU_CONTROLLER_MAX_MENUS ||
        controller->menubar->magic != HIOS_GFX_MENUBAR_MAGIC ||
        controller->popover_count != controller->menubar->menu_count ||
        controller->active_menu_id != controller->menubar->open_menu_id)
        return HIOS_GFX_BAD_ARGUMENT;

    for (uint32_t i = 0u; i < controller->popover_count; ++i) {
        const hios_gfx_menu_popover_t *popover = controller->popovers[i];
        if (popover == NULL ||
            popover->magic != HIOS_GFX_MENU_POPOVER_MAGIC ||
            popover->item_count > HIOS_GFX_MENU_POPOVER_MAX_ITEMS ||
            popover->open > 1u ||
            ((popover->menu_id == controller->active_menu_id) !=
             (popover->open != 0u)))
            return HIOS_GFX_CORRUPT_STATE;
        for (uint32_t j = 0u; j < i; ++j)
            if (controller->popovers[j] == popover ||
                controller->popovers[j]->menu_id == popover->menu_id)
                return HIOS_GFX_CORRUPT_STATE;
        int found = 0;
        for (uint32_t j = 0u; j < controller->menubar->menu_count; ++j)
            if (controller->menubar->menus[j].menu_id == popover->menu_id)
                found = 1;
        if (!found) return HIOS_GFX_CORRUPT_STATE;
    }
    return HIOS_GFX_OK;
}

static hios_gfx_menu_popover_t *find_popover(
    const hios_gfx_menu_controller_t *controller, uint32_t menu_id)
{
    for (uint32_t i = 0u; i < controller->popover_count; ++i)
        if (controller->popovers[i]->menu_id == menu_id)
            return controller->popovers[i];
    return NULL;
}

hios_gfx_status_t hios_gfx_menu_controller_init(
    hios_gfx_menu_controller_t *controller,
    hios_gfx_menubar_t *menubar,
    hios_gfx_menu_popover_t *const *popovers,
    size_t popover_count)
{
    if (controller == NULL || menubar == NULL || popovers == NULL ||
        popover_count == 0u ||
        popover_count > HIOS_GFX_MENU_CONTROLLER_MAX_MENUS ||
        ranges_overlap(controller, sizeof(*controller), menubar, sizeof(*menubar)) ||
        ranges_overlap(controller, sizeof(*controller), popovers,
                       popover_count * sizeof(popovers[0])))
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_menubar_t bar_candidate = *menubar;
    hios_gfx_status_t status =
        hios_gfx_menubar_set_open_menu(&bar_candidate, 0u);
    if (status != HIOS_GFX_OK || popover_count != menubar->menu_count)
        return HIOS_GFX_BAD_ARGUMENT;

    hios_gfx_menu_controller_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = HIOS_GFX_MENU_CONTROLLER_MAGIC;
    candidate.menubar = menubar;
    candidate.popover_count = (uint32_t)popover_count;

    for (uint32_t i = 0u; i < candidate.popover_count; ++i) {
        if (popovers[i] == NULL ||
            ranges_overlap(controller, sizeof(*controller),
                           popovers[i], sizeof(*popovers[i])) ||
            ranges_overlap(menubar, sizeof(*menubar),
                           popovers[i], sizeof(*popovers[i])))
            return HIOS_GFX_BAD_ARGUMENT;
        hios_gfx_menu_popover_t popover_candidate = *popovers[i];
        status = hios_gfx_menu_popover_set_open(&popover_candidate, 0);
        if (status != HIOS_GFX_OK) return status;
        candidate.popovers[i] = popovers[i];
        for (uint32_t j = 0u; j < i; ++j)
            if (candidate.popovers[j] == popovers[i] ||
                candidate.popovers[j]->menu_id == popovers[i]->menu_id)
                return HIOS_GFX_DUPLICATE_ID;
        int found = 0;
        for (uint32_t j = 0u; j < menubar->menu_count; ++j)
            if (menubar->menus[j].menu_id == popovers[i]->menu_id)
                found = 1;
        if (!found) return HIOS_GFX_NOT_FOUND;
    }

    *menubar = bar_candidate;
    for (uint32_t i = 0u; i < candidate.popover_count; ++i) {
        candidate.popovers[i]->open = 0u;
        candidate.popovers[i]->highlighted_item_id = 0u;
    }
    *controller = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menu_controller_open(
    hios_gfx_menu_controller_t *controller, uint32_t menu_id)
{
    hios_gfx_status_t status = controller_validate(controller);
    if (status != HIOS_GFX_OK) return status;

    if (menu_id == controller->active_menu_id && menu_id != 0u)
        menu_id = 0u;
    if (menu_id != 0u && find_popover(controller, menu_id) == NULL)
        return HIOS_GFX_NOT_FOUND;

    hios_gfx_menubar_t bar_candidate = *controller->menubar;
    status = hios_gfx_menubar_set_open_menu(&bar_candidate, menu_id);
    if (status != HIOS_GFX_OK) return status;

    /* Validate every target transition on private copies before committing. */
    for (uint32_t i = 0u; i < controller->popover_count; ++i) {
        hios_gfx_menu_popover_t candidate = *controller->popovers[i];
        status = hios_gfx_menu_popover_set_open(
            &candidate, candidate.menu_id == menu_id ? 1 : 0);
        if (status != HIOS_GFX_OK) return status;
    }

    *controller->menubar = bar_candidate;
    for (uint32_t i = 0u; i < controller->popover_count; ++i) {
        hios_gfx_menu_popover_t *popover = controller->popovers[i];
        popover->open = (uint8_t)(popover->menu_id == menu_id);
        if (menu_id == 0u || popover->menu_id != menu_id)
            popover->highlighted_item_id = 0u;
    }
    controller->active_menu_id = menu_id;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_menu_controller_handle_bar_point(
    hios_gfx_menu_controller_t *controller,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_menubar_hit_t *bar_hit_out)
{
    if (bar_hit_out == NULL ||
        ranges_overlap(bar_hit_out, sizeof(*bar_hit_out),
                       controller, sizeof(*controller)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = controller_validate(controller);
    if (status != HIOS_GFX_OK) return status;

    hios_gfx_menubar_hit_t hit;
    status = hios_gfx_menubar_hit_test(
        controller->menubar, bar_style, font,
        screen_width, screen_height, screen_x, screen_y, &hit);
    if (status == HIOS_GFX_NOT_FOUND) {
        *bar_hit_out = hit;
        return status;
    }
    if (status != HIOS_GFX_OK) return status;
    if (hit.kind == HIOS_GFX_MENUBAR_HIT_APP_MENU)
        status = hios_gfx_menu_controller_open(controller, hit.item_id);
    else if (controller->active_menu_id != 0u)
        status = hios_gfx_menu_controller_open(controller, 0u);
    if (status == HIOS_GFX_OK) *bar_hit_out = hit;
    return status;
}

static hios_gfx_status_t active_anchor(
    const hios_gfx_menu_controller_t *controller,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t *anchor_x_out, int32_t *anchor_y_out,
    hios_gfx_menu_popover_t **popover_out)
{
    hios_gfx_status_t status = controller_validate(controller);
    if (status != HIOS_GFX_OK) return status;
    if (controller->active_menu_id == 0u) return HIOS_GFX_NOT_FOUND;

    hios_gfx_menubar_layout_t layout;
    status = hios_gfx_menubar_layout(
        controller->menubar, bar_style, font,
        screen_width, screen_height, &layout);
    if (status != HIOS_GFX_OK) return status;

    for (uint32_t i = 0u; i < layout.menu_count; ++i) {
        if (layout.menus[i].id == controller->active_menu_id) {
            *anchor_x_out = layout.menus[i].x;
            *anchor_y_out = layout.height;
            *popover_out = find_popover(controller, controller->active_menu_id);
            return *popover_out != NULL ? HIOS_GFX_OK : HIOS_GFX_CORRUPT_STATE;
        }
    }
    return HIOS_GFX_CORRUPT_STATE;
}

hios_gfx_status_t hios_gfx_menu_controller_layout_active(
    const hios_gfx_menu_controller_t *controller,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_menu_popover_style_t *popover_style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    hios_gfx_menu_popover_layout_t *layout_out)
{
    if (layout_out == NULL ||
        ranges_overlap(layout_out, sizeof(*layout_out),
                       controller, sizeof(*controller)))
        return HIOS_GFX_BAD_ARGUMENT;
    int32_t anchor_x = 0, anchor_y = 0;
    hios_gfx_menu_popover_t *popover = NULL;
    hios_gfx_status_t status = active_anchor(
        controller, bar_style, font, screen_width, screen_height,
        &anchor_x, &anchor_y, &popover);
    if (status != HIOS_GFX_OK) return status;
    return hios_gfx_menu_popover_layout(
        popover, popover_style, font, screen_width, screen_height,
        anchor_x, anchor_y, layout_out);
}

hios_gfx_status_t hios_gfx_menu_controller_render_active(
    const hios_gfx_menu_controller_t *controller,
    hios_gfx_surface_t *surface,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_menu_popover_style_t *popover_style,
    const hios_gfx_font_t *font,
    void *workspace, size_t workspace_bytes)
{
    if (surface == NULL ||
        ranges_overlap(surface, sizeof(*surface), controller, sizeof(*controller)))
        return HIOS_GFX_BAD_ARGUMENT;
    int32_t anchor_x = 0, anchor_y = 0;
    hios_gfx_menu_popover_t *popover = NULL;
    hios_gfx_status_t status = active_anchor(
        controller, bar_style, font, surface->width, surface->height,
        &anchor_x, &anchor_y, &popover);
    if (status != HIOS_GFX_OK) return status;
    return hios_gfx_menu_popover_render(
        surface, popover, popover_style, font,
        anchor_x, anchor_y, workspace, workspace_bytes);
}

hios_gfx_status_t hios_gfx_menu_controller_hit_test_active(
    const hios_gfx_menu_controller_t *controller,
    const hios_gfx_menubar_style_t *bar_style,
    const hios_gfx_menu_popover_style_t *popover_style,
    const hios_gfx_font_t *font,
    uint32_t screen_width, uint32_t screen_height,
    int32_t screen_x, int32_t screen_y,
    hios_gfx_menu_popover_hit_t *hit_out)
{
    if (hit_out == NULL ||
        ranges_overlap(hit_out, sizeof(*hit_out), controller, sizeof(*controller)))
        return HIOS_GFX_BAD_ARGUMENT;
    int32_t anchor_x = 0, anchor_y = 0;
    hios_gfx_menu_popover_t *popover = NULL;
    hios_gfx_status_t status = active_anchor(
        controller, bar_style, font, screen_width, screen_height,
        &anchor_x, &anchor_y, &popover);
    if (status != HIOS_GFX_OK) return status;
    return hios_gfx_menu_popover_hit_test(
        popover, popover_style, font,
        screen_width, screen_height, anchor_x, anchor_y,
        screen_x, screen_y, hit_out);
}

hios_gfx_status_t hios_gfx_menu_controller_accept_hit(
    const hios_gfx_menu_controller_t *controller,
    const hios_gfx_menu_popover_hit_t *hit,
    uint32_t *command_id_out)
{
    if (command_id_out == NULL ||
        ranges_overlap(command_id_out, sizeof(*command_id_out),
                       controller, sizeof(*controller)) ||
        ranges_overlap(command_id_out, sizeof(*command_id_out), hit, sizeof(*hit)))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_status_t status = controller_validate(controller);
    if (status != HIOS_GFX_OK) return status;
    if (hit == NULL || controller->active_menu_id == 0u ||
        hit->menu_id != controller->active_menu_id)
        return HIOS_GFX_BAD_ARGUMENT;
    if (hit->kind == HIOS_GFX_MENU_POPOVER_HIT_DISABLED)
        return HIOS_GFX_BAD_ARGUMENT;
    if (hit->kind != HIOS_GFX_MENU_POPOVER_HIT_ITEM ||
        hit->item_id == 0u)
        return HIOS_GFX_NOT_FOUND;

    hios_gfx_menu_popover_t *popover =
        find_popover(controller, controller->active_menu_id);
    if (popover == NULL || hit->item_index >= popover->item_count ||
        popover->items[hit->item_index].item_id != hit->item_id ||
        (popover->items[hit->item_index].flags &
         (HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR |
          HIOS_GFX_MENU_POPOVER_ITEM_DISABLED)) != 0u)
        return HIOS_GFX_CORRUPT_STATE;
    *command_id_out = hit->item_id;
    return HIOS_GFX_OK;
}
