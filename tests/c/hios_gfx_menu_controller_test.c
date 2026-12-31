/* HIOS menu controller integration tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_menu_controller.h"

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
    bar_config.menu_count = 2u;
    bar_config.menus[0].menu_id = 10u;
    bar_config.menus[0].label_length = 2u;
    bar_config.menus[0].label[0] = 65u;
    bar_config.menus[0].label[1] = 66u;
    bar_config.menus[1].menu_id = 20u;
    bar_config.menus[1].label_length = 2u;
    bar_config.menus[1].label[0] = 67u;
    bar_config.menus[1].label[1] = 68u;

    hios_gfx_menu_popover_config_t first_config;
    memset(&first_config, 0, sizeof(first_config));
    first_config.menu_id = 10u;
    first_config.item_count = 2u;
    first_config.items[0].item_id = 100u;
    first_config.items[0].label_length = 2u;
    first_config.items[0].label[0] = 65u;
    first_config.items[0].label[1] = 66u;
    first_config.items[1].item_id = 101u;
    first_config.items[1].flags = HIOS_GFX_MENU_POPOVER_ITEM_DISABLED;
    first_config.items[1].label_length = 2u;
    first_config.items[1].label[0] = 67u;
    first_config.items[1].label[1] = 68u;

    hios_gfx_menu_popover_config_t second_config;
    memset(&second_config, 0, sizeof(second_config));
    second_config.menu_id = 20u;
    second_config.item_count = 1u;
    second_config.items[0].item_id = 200u;
    second_config.items[0].label_length = 2u;
    second_config.items[0].label[0] = 69u;
    second_config.items[0].label[1] = 70u;

    hios_gfx_menubar_t menubar;
    hios_gfx_menu_popover_t first, second;
    hios_gfx_menu_controller_t controller;
    hios_gfx_menubar_hit_t bar_hit;
    hios_gfx_menu_popover_hit_t popover_hit;
    hios_gfx_menu_popover_layout_t layout;

    CHECK(hios_gfx_menubar_init(&menubar, &bar_config) == HIOS_GFX_OK);
    CHECK(hios_gfx_menu_popover_init(&first, &first_config) == HIOS_GFX_OK);
    CHECK(hios_gfx_menu_popover_init(&second, &second_config) == HIOS_GFX_OK);
    hios_gfx_menu_popover_t *popovers[2] = { &second, &first };
    CHECK(hios_gfx_menu_controller_init(
          &controller, &menubar, popovers, 2u) == HIOS_GFX_OK);
    CHECK(controller.active_menu_id == 0u);
    CHECK(first.open == 0u && second.open == 0u);

    CHECK(hios_gfx_menu_controller_open(&controller, 10u) == HIOS_GFX_OK);
    CHECK(menubar.open_menu_id == 10u && first.open == 1u && second.open == 0u);
    CHECK(hios_gfx_menu_controller_layout_active(
          &controller, &HIOS_GFX_MENUBAR_DARK,
          &HIOS_GFX_MENU_POPOVER_DARK, &font, 800u, 480u,
          &layout) == HIOS_GFX_OK);
    CHECK(layout.x >= HIOS_GFX_MENU_POPOVER_DARK.screen_margin);
    CHECK(layout.y == (int32_t)HIOS_GFX_THEME_MENUBAR_HEIGHT);

    const int32_t row_x = layout.items[0].x + 4;
    const int32_t row_y = layout.items[0].y + 4;
    CHECK(hios_gfx_menu_controller_hit_test_active(
          &controller, &HIOS_GFX_MENUBAR_DARK,
          &HIOS_GFX_MENU_POPOVER_DARK, &font,
          800u, 480u, row_x, row_y, &popover_hit) == HIOS_GFX_OK);
    CHECK(popover_hit.item_id == 100u);
    uint32_t command_id = 0u;
    CHECK(hios_gfx_menu_controller_accept_hit(
          &controller, &popover_hit, &command_id) == HIOS_GFX_OK);
    CHECK(command_id == 100u);

    CHECK(hios_gfx_menu_controller_open(&controller, 20u) == HIOS_GFX_OK);
    CHECK(menubar.open_menu_id == 20u && first.open == 0u && second.open == 1u);
    CHECK(hios_gfx_menu_controller_open(&controller, 20u) == HIOS_GFX_OK);
    CHECK(controller.active_menu_id == 0u && menubar.open_menu_id == 0u);
    CHECK(first.open == 0u && second.open == 0u);
    CHECK(hios_gfx_menu_controller_layout_active(
          &controller, &HIOS_GFX_MENUBAR_DARK,
          &HIOS_GFX_MENU_POPOVER_DARK, &font, 800u, 480u,
          &layout) == HIOS_GFX_NOT_FOUND);

    const int32_t bar_point_x = 80;
    const int32_t bar_point_y = 16;
    CHECK(hios_gfx_menu_controller_handle_bar_point(
          &controller, &HIOS_GFX_MENUBAR_DARK, &font,
          800u, 480u, bar_point_x, bar_point_y, &bar_hit) == HIOS_GFX_OK);
    CHECK(bar_hit.kind == HIOS_GFX_MENUBAR_HIT_APP_MENU);
    CHECK(controller.active_menu_id == bar_hit.item_id);

    CHECK(hios_gfx_menu_controller_layout_active(
          &controller, &HIOS_GFX_MENUBAR_DARK,
          &HIOS_GFX_MENU_POPOVER_DARK, &font, 800u, 480u,
          &layout) == HIOS_GFX_OK);
    CHECK(hios_gfx_menu_controller_hit_test_active(
          &controller, &HIOS_GFX_MENUBAR_DARK,
          &HIOS_GFX_MENU_POPOVER_DARK, &font,
          800u, 480u, layout.items[1].x + 4, layout.items[1].y + 4,
          &popover_hit) == HIOS_GFX_OK);
    CHECK(popover_hit.kind == HIOS_GFX_MENU_POPOVER_HIT_DISABLED);
    CHECK(hios_gfx_menu_controller_accept_hit(
          &controller, &popover_hit, &command_id) == HIOS_GFX_BAD_ARGUMENT);

    hios_gfx_menu_controller_t before_invalid = controller;
    hios_gfx_menu_popover_t *bad_popovers[2] = { &first, &first };
    CHECK(hios_gfx_menu_controller_init(
          &controller, &menubar, bad_popovers, 2u) == HIOS_GFX_DUPLICATE_ID);
    CHECK(memcmp(&controller, &before_invalid, sizeof(controller)) == 0);

    hios_gfx_menu_popover_t *active_popover =
        controller.active_menu_id == first.menu_id ? &first : &second;
    CHECK(active_popover->menu_id == controller.active_menu_id);
    const uint32_t saved_item_count = active_popover->item_count;
    active_popover->item_count = HIOS_GFX_MENU_POPOVER_MAX_ITEMS + 1u;
    popover_hit.kind = HIOS_GFX_MENU_POPOVER_HIT_ITEM;
    popover_hit.menu_id = controller.active_menu_id;
    popover_hit.item_id = 1u;
    popover_hit.item_index = HIOS_GFX_MENU_POPOVER_MAX_ITEMS;
    command_id = UINT32_C(0xdeadbeef);
    CHECK(hios_gfx_menu_controller_accept_hit(
          &controller, &popover_hit, &command_id) == HIOS_GFX_CORRUPT_STATE);
    CHECK(command_id == UINT32_C(0xdeadbeef));
    active_popover->item_count = saved_item_count;

    puts("HIOS_GFX_MENU_CONTROLLER_TESTS_PASSED");
    printf("HIOS_GFX_MENU_CONTROLLER_CHECKS=%u\n", checks);
    return 0;
}
