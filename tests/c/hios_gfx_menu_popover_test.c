/* HIOS application-menu popover model/layout/render/hit-test tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_menu_popover.h"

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

    hios_gfx_menu_popover_config_t config;
    memset(&config, 0, sizeof(config));
    config.menu_id = 11u;
    config.item_count = 5u;
    config.items[0].item_id = 100u;
    config.items[0].label_length = 2u;
    config.items[0].label[0] = 65u;
    config.items[0].label[1] = 66u;
    config.items[0].shortcut_length = 2u;
    config.items[0].shortcut[0] = 67u;
    config.items[0].shortcut[1] = 68u;
    config.items[0].flags = HIOS_GFX_MENU_POPOVER_ITEM_CHECKED;
    config.items[1].item_id = 101u;
    config.items[1].label_length = 2u;
    config.items[1].label[0] = 67u;
    config.items[1].label[1] = 68u;
    config.items[2].flags = HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR;
    config.items[3].item_id = 102u;
    config.items[3].flags = HIOS_GFX_MENU_POPOVER_ITEM_DISABLED;
    config.items[3].label_length = 2u;
    config.items[3].label[0] = 69u;
    config.items[3].label[1] = 70u;
    config.items[4].item_id = 103u;
    config.items[4].label_length = 2u;
    config.items[4].label[0] = 71u;
    config.items[4].label[1] = 72u;

    hios_gfx_menu_popover_t popover;
    hios_gfx_menu_popover_layout_t layout;
    hios_gfx_menu_popover_hit_t hit;
    uint32_t pixels[640u * 480u];
    static _Alignas(16) uint8_t workspace[512u * 1024u];
    hios_gfx_surface_t surface;
    for (size_t i = 0u; i < 640u * 480u; ++i)
        pixels[i] = UINT32_C(0xff080b10);

    CHECK(hios_gfx_menu_popover_init(&popover, &config) == HIOS_GFX_OK);
    CHECK(popover.open == 0u && popover.menu_id == 11u);
    CHECK(hios_gfx_menu_popover_layout(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 480u, 120, HIOS_GFX_THEME_MENUBAR_HEIGHT,
          &layout) == HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_menu_popover_set_open(&popover, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_menu_popover_set_highlight(&popover, 100u) == HIOS_GFX_OK);
    CHECK(hios_gfx_menu_popover_set_highlight(&popover, 102u) ==
          HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_menu_popover_set_checked(&popover, 101u, 1) == HIOS_GFX_OK);
    CHECK((popover.items[1].flags & HIOS_GFX_MENU_POPOVER_ITEM_CHECKED) != 0u);
    CHECK(hios_gfx_menu_popover_set_checked(&popover, 999u, 1) ==
          HIOS_GFX_NOT_FOUND);

    CHECK(hios_gfx_menu_popover_layout(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 480u, 120, HIOS_GFX_THEME_MENUBAR_HEIGHT,
          &layout) == HIOS_GFX_OK);
    CHECK(layout.x >= HIOS_GFX_MENU_POPOVER_DARK.screen_margin);
    CHECK(layout.y == (int32_t)HIOS_GFX_THEME_MENUBAR_HEIGHT);
    CHECK(layout.item_count == 5u);
    CHECK(HIOS_GFX_MENU_POPOVER_DARK.width ==
          HIOS_GFX_THEME_MENU_POPOVER_WIDTH);
    CHECK(HIOS_GFX_MENU_POPOVER_DARK.background->tint ==
          HIOS_GFX_THEME_MENU_POPOVER_GLASS_TINT);
    CHECK(HIOS_GFX_MENU_POPOVER_DARK.row_height ==
          HIOS_GFX_THEME_MENU_POPOVER_ROW_HEIGHT);
    CHECK(layout.height > 2 * HIOS_GFX_MENU_POPOVER_DARK.row_height);
    CHECK(layout.items[2].height ==
          HIOS_GFX_MENU_POPOVER_DARK.separator_height);
    hios_gfx_menu_popover_layout_t valid_layout = layout;
    CHECK(hios_gfx_menu_popover_layout(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 480u, 120, 470, &layout) == HIOS_GFX_OK);
    CHECK(layout.y < 470);
    CHECK(layout.x >= HIOS_GFX_MENU_POPOVER_DARK.screen_margin);
    CHECK(hios_gfx_menu_popover_layout(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 100u, 120, 30, &layout) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(hios_gfx_menu_popover_layout(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 480u, 120, HIOS_GFX_THEME_MENUBAR_HEIGHT,
          &layout) == HIOS_GFX_OK);
    CHECK(memcmp(&layout, &valid_layout, sizeof(layout)) == 0);

    CHECK(hios_gfx_menu_popover_hit_test(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 480u, 120, HIOS_GFX_THEME_MENUBAR_HEIGHT,
          layout.items[0].x + 6, layout.items[0].y + 4, &hit) == HIOS_GFX_OK);
    CHECK(hit.kind == HIOS_GFX_MENU_POPOVER_HIT_ITEM);
    CHECK(hit.menu_id == 11u && hit.item_id == 100u && hit.item_index == 0u);
    CHECK(hios_gfx_menu_popover_hit_test(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 480u, 120, HIOS_GFX_THEME_MENUBAR_HEIGHT,
          layout.items[3].x + 6, layout.items[3].y + 4, &hit) == HIOS_GFX_OK);
    CHECK(hit.kind == HIOS_GFX_MENU_POPOVER_HIT_DISABLED && hit.item_id == 102u);
    CHECK(hios_gfx_menu_popover_hit_test(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 480u, 120, HIOS_GFX_THEME_MENUBAR_HEIGHT,
          0, 0, &hit) == HIOS_GFX_NOT_FOUND);
    CHECK(hit.kind == HIOS_GFX_MENU_POPOVER_HIT_NONE);

    CHECK(hios_gfx_surface_init(
          &surface, 640u, 480u, 640u, HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);
    const size_t required = hios_gfx_blur_workspace_bytes(
        &surface, layout.x, layout.y, layout.width, layout.height,
        HIOS_GFX_MENU_POPOVER_DARK.background->blur_radius);
    CHECK(required > 0u && required < sizeof(workspace));
    uint32_t before[640u * 480u];
    memcpy(before, pixels, sizeof(pixels));
    CHECK(hios_gfx_menu_popover_render(
          &surface, &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          120, HIOS_GFX_THEME_MENUBAR_HEIGHT, workspace, required - 1u) ==
          HIOS_GFX_BUFFER_TOO_SMALL);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_menu_popover_render(
          &surface, &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          120, HIOS_GFX_THEME_MENUBAR_HEIGHT, workspace, sizeof(workspace)) ==
          HIOS_GFX_OK);
    CHECK(pixels[(layout.y + 2) * 640u + layout.x + layout.width / 2] !=
          UINT32_C(0xff080b10));
    CHECK(pixels[0] == UINT32_C(0xff080b10));

    CHECK(hios_gfx_menu_popover_set_open(&popover, 0) == HIOS_GFX_OK);
    CHECK(popover.highlighted_item_id == 0u);
    CHECK(hios_gfx_menu_popover_hit_test(
          &popover, &HIOS_GFX_MENU_POPOVER_DARK, &font,
          640u, 480u, 120, HIOS_GFX_THEME_MENUBAR_HEIGHT,
          layout.items[0].x + 6, layout.items[0].y + 4, &hit) ==
          HIOS_GFX_NOT_FOUND);

    hios_gfx_menu_popover_t before_invalid = popover;
    config.items[2].flags = HIOS_GFX_MENU_POPOVER_ITEM_SEPARATOR |
        HIOS_GFX_MENU_POPOVER_ITEM_CHECKED;
    CHECK(hios_gfx_menu_popover_init(&popover, &config) ==
          HIOS_GFX_CORRUPT_STATE);
    CHECK(memcmp(&popover, &before_invalid, sizeof(popover)) == 0);

    puts("HIOS_GFX_MENU_POPOVER_TESTS_PASSED");
    printf("HIOS_GFX_MENU_POPOVER_CHECKS=%u\n", checks);
    return 0;
}
