/* HIOS transparent menu bar layout/render/hit-test tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_menubar.h"

#include <stdio.h>
#include <string.h>

static const uint8_t control_center_pattern[7] = {
    0x00u, 0x7fu, 0x30u, 0x7fu, 0x0cu, 0x7fu, 0x00u
};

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
    hios_gfx_menubar_config_t config;
    memset(&config, 0, sizeof(config));
    config.active_app_id = 1u;
    config.active_app_label_length = 2u;
    config.active_app_label[0] = 71u;
    config.active_app_label[1] = 72u;
    config.menu_count = 3u;
    config.menus[0].menu_id = 10u;
    config.menus[0].label_length = 2u;
    config.menus[0].label[0] = 65u;
    config.menus[0].label[1] = 66u;
    config.menus[1].menu_id = 11u;
    config.menus[1].label_length = 2u;
    config.menus[1].label[0] = 67u;
    config.menus[1].label[1] = 68u;
    config.menus[2].menu_id = 12u;
    config.menus[2].label_length = 2u;
    config.menus[2].label[0] = 69u;
    config.menus[2].label[1] = 70u;
    config.status_count = 3u;
    config.status[0].item_id = 100u;
    config.status[0].icon_kind = HIOS_GFX_MENUBAR_ICON_WIFI;
    config.status[0].flags = HIOS_GFX_MENUBAR_STATUS_ACTIVE;
    config.status[1].item_id = 101u;
    config.status[1].icon_kind = HIOS_GFX_MENUBAR_ICON_BATTERY;
    config.status[1].label_length = 2u;
    config.status[1].label[0] = 65u;
    config.status[1].label[1] = 66u;
    config.status[2].item_id = 102u;
    config.status[2].icon_kind = HIOS_GFX_MENUBAR_ICON_CONTROL_CENTER;

    hios_gfx_menubar_t menubar;
    hios_gfx_menubar_layout_t layout;
    hios_gfx_menubar_hit_t hit;
    uint32_t pixels[800u * 80u];
    hios_gfx_surface_t surface;

    for (uint32_t y = 0u; y < 80u; ++y) {
        for (uint32_t x = 0u; x < 800u; ++x) {
            const uint32_t checker = ((x / 8u) + (y / 8u)) & 1u;
            pixels[(size_t)y * 800u + x] = checker != 0u
                ? UINT32_C(0xff1a2a3a) : UINT32_C(0xff080b10);
        }
    }

    CHECK(hios_gfx_menubar_init(&menubar, &config) == HIOS_GFX_OK);
    CHECK(menubar.menu_count == 3u && menubar.status_count == 3u);
    CHECK(HIOS_GFX_MENUBAR_DARK.height == HIOS_GFX_THEME_MENUBAR_HEIGHT);
    CHECK(HIOS_GFX_MENUBAR_DARK.background->tint ==
          HIOS_GFX_THEME_MENUBAR_GLASS_TINT);
    CHECK(HIOS_GFX_MENUBAR_DARK.text_color ==
          HIOS_GFX_THEME_MENUBAR_TEXT_COLOR);
    CHECK(HIOS_GFX_MENUBAR_DARK.background->tint == 0u);
    CHECK(HIOS_GFX_MENUBAR_DARK.background->border == 0u);
    CHECK(HIOS_GFX_MENUBAR_DARK.background->reflection == 0u);
    CHECK(HIOS_GFX_MENUBAR_DARK.background->reflection_height == 0u);
    CHECK(HIOS_GFX_MENUBAR_DARK.background->blur_radius == 0u);
    CHECK(HIOS_GFX_MENUBAR_DARK.separator_color == 0u);
    CHECK(hios_gfx_menubar_set_open_menu(&menubar, 11u) == HIOS_GFX_OK);
    CHECK(menubar.open_menu_id == 11u);
    CHECK(hios_gfx_menubar_set_open_menu(&menubar, 999u) == HIOS_GFX_NOT_FOUND);
    CHECK(menubar.open_menu_id == 11u);
    CHECK(hios_gfx_menubar_set_open_menu(&menubar, 0u) == HIOS_GFX_OK);

    CHECK(hios_gfx_menubar_layout(
          &menubar, &HIOS_GFX_MENUBAR_DARK, &font,
          800u, 80u, &layout) == HIOS_GFX_OK);
    CHECK(layout.width == 800 && layout.height == HIOS_GFX_MENUBAR_DARK.height);
    CHECK(layout.menu_count == 3u && layout.status_count == 3u);
    CHECK(layout.menus[0].x < layout.menus[1].x);
    CHECK(layout.status[0].x < layout.status[1].x);
    CHECK(layout.brand_x >= 0 && layout.brand_y >= 0);
    hios_gfx_menubar_layout_t valid_layout = layout;
    CHECK(hios_gfx_menubar_layout(
          &menubar, &HIOS_GFX_MENUBAR_DARK, &font,
          20u, 80u, &layout) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(memcmp(&layout, &valid_layout, sizeof(layout)) == 0);

    const int32_t menu_x = layout.menus[1].x + layout.menus[1].width / 2;
    const int32_t menu_y = layout.menus[1].y + layout.menus[1].height / 2;
    CHECK(hios_gfx_menubar_hit_test(
          &menubar, &HIOS_GFX_MENUBAR_DARK, &font, 800u, 80u,
          menu_x, menu_y, &hit) == HIOS_GFX_OK);
    CHECK(hit.kind == HIOS_GFX_MENUBAR_HIT_APP_MENU);
    CHECK(hit.item_id == 11u && hit.item_index == 1u);
    const int32_t status_x = layout.status[2].x + layout.status[2].width / 2;
    const int32_t status_y = layout.status[2].y + layout.status[2].height / 2;
    CHECK(hios_gfx_menubar_hit_test(
          &menubar, &HIOS_GFX_MENUBAR_DARK, &font, 800u, 80u,
          status_x, status_y, &hit) == HIOS_GFX_OK);
    CHECK(hit.kind == HIOS_GFX_MENUBAR_HIT_STATUS && hit.item_id == 102u);
    CHECK(hios_gfx_menubar_hit_test(
          &menubar, &HIOS_GFX_MENUBAR_DARK, &font, 800u, 80u,
          18, 16, &hit) == HIOS_GFX_OK);
    CHECK(hit.kind == HIOS_GFX_MENUBAR_HIT_BRAND);
    CHECK(hios_gfx_menubar_hit_test(
          &menubar, &HIOS_GFX_MENUBAR_DARK, &font, 800u, 80u,
          799, 79, &hit) == HIOS_GFX_NOT_FOUND);

    CHECK(hios_gfx_surface_init(
          &surface, 800u, 80u, 800u, HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);
    const size_t required = hios_gfx_blur_workspace_bytes(
        &surface, 0, 0, 800, HIOS_GFX_MENUBAR_DARK.height,
        HIOS_GFX_MENUBAR_DARK.background->blur_radius);
    CHECK(required == 0u);
    uint32_t before[800u * 80u];
    memcpy(before, pixels, sizeof(pixels));
    CHECK(hios_gfx_menubar_render(
          &surface, &menubar, &HIOS_GFX_MENUBAR_DARK, &font,
          NULL, 0u) == HIOS_GFX_OK);

    /* The blank centre of the menu bar must expose the exact desktop pixels.
     * This also checks the bottom edge: no strip, reflection or separator. */
    int quiet_band_unchanged = 1;
    for (uint32_t y = 0u; y < HIOS_GFX_THEME_MENUBAR_HEIGHT; ++y) {
        for (uint32_t x = 250u; x < 550u; ++x) {
            const size_t pixel = (size_t)y * 800u + x;
            if (pixels[pixel] != before[pixel])
                quiet_band_unchanged = 0;
        }
    }
    CHECK(quiet_band_unchanged);

    /*
     * The Control Center status glyph must be the slider control, not the
     * diagonal X placeholder that previously looked like a misplaced Close
     * button at the right edge of the desktop.
     */
    const uint32_t icon_scale =
        HIOS_GFX_MENUBAR_DARK.status_icon_size / 7u;
    CHECK(icon_scale == 2u);
    for (uint32_t row = 0u; row < 7u; ++row) {
        for (uint32_t column = 0u; column < 7u; ++column) {
            const size_t sample_index =
                (size_t)(layout.status[2].y + (int32_t)(row * icon_scale)) *
                    800u +
                (size_t)(layout.status[2].x +
                         (int32_t)(column * icon_scale));
            const int expected =
                (control_center_pattern[row] &
                 (uint8_t)(1u << (6u - column))) != 0u;
            CHECK((pixels[sample_index] ==
                   HIOS_GFX_MENUBAR_DARK.status_color) == expected);
        }
    }
    CHECK(pixels[10u * 800u + 400u] == before[10u * 800u + 400u]);
    CHECK(pixels[40u * 800u] == before[40u * 800u]);

    CHECK(hios_gfx_menubar_set_open_menu(&menubar, 11u) == HIOS_GFX_OK);
    CHECK(hios_gfx_menubar_render(
          &surface, &menubar, &HIOS_GFX_MENUBAR_DARK, &font,
          NULL, 0u) == HIOS_GFX_OK);

    config.menu_count = HIOS_GFX_MENUBAR_MAX_MENUS + 1u;
    CHECK(hios_gfx_menubar_init(&menubar, &config) == HIOS_GFX_BAD_ARGUMENT);
    config.menu_count = 3u;
    config.menus[1].menu_id = config.menus[0].menu_id;
    hios_gfx_menubar_t before_invalid = menubar;
    CHECK(hios_gfx_menubar_init(&menubar, &config) == HIOS_GFX_CORRUPT_STATE);
    CHECK(memcmp(&menubar, &before_invalid, sizeof(menubar)) == 0);

    puts("HIOS_GFX_MENUBAR_TESTS_PASSED");
    printf("HIOS_GFX_MENUBAR_CHECKS=%u\n", checks);
    return 0;
}
