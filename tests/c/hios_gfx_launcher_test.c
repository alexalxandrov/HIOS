/* HIOS local app launcher tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_launcher.h"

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
    hios_gfx_launcher_config_t config;
    memset(&config, 0, sizeof(config));
    config.app_count = 4u;
    config.apps[0].app_id = 10u;
    config.apps[0].flags = HIOS_GFX_LAUNCHER_APP_FAVORITE;
    config.apps[0].icon_kind = 1u;
    config.apps[0].tile_color = UINT32_C(0xff284f79);
    config.apps[0].glyph_color = UINT32_C(0xfff4f7fb);
    config.apps[0].label_length = 2u;
    config.apps[0].label[0] = 65u;
    config.apps[0].label[1] = 66u;
    config.apps[0].detail_length = 2u;
    config.apps[0].detail[0] = 67u;
    config.apps[0].detail[1] = 68u;

    config.apps[1].app_id = 20u;
    config.apps[1].icon_kind = 2u;
    config.apps[1].tile_color = UINT32_C(0xff3a6554);
    config.apps[1].glyph_color = UINT32_C(0xfff4f7fb);
    config.apps[1].label_length = 2u;
    config.apps[1].label[0] = 67u;
    config.apps[1].label[1] = 68u;
    config.apps[1].detail_length = 2u;
    config.apps[1].detail[0] = 69u;
    config.apps[1].detail[1] = 70u;

    config.apps[2].app_id = 30u;
    config.apps[2].flags = HIOS_GFX_LAUNCHER_APP_DISABLED;
    config.apps[2].icon_kind = 3u;
    config.apps[2].tile_color = UINT32_C(0xff70543c);
    config.apps[2].glyph_color = UINT32_C(0xfff4f7fb);
    config.apps[2].label_length = 2u;
    config.apps[2].label[0] = 65u;
    config.apps[2].label[1] = 68u;
    config.apps[2].detail_length = 2u;
    config.apps[2].detail[0] = 67u;
    config.apps[2].detail[1] = 70u;

    config.apps[3].app_id = 40u;
    config.apps[3].flags = HIOS_GFX_LAUNCHER_APP_RUNNING;
    config.apps[3].icon_kind = 4u;
    config.apps[3].tile_color = UINT32_C(0xff485078);
    config.apps[3].glyph_color = UINT32_C(0xfff4f7fb);
    config.apps[3].label_length = 2u;
    config.apps[3].label[0] = 69u;
    config.apps[3].label[1] = 70u;
    config.apps[3].detail_length = 2u;
    config.apps[3].detail[0] = 71u;
    config.apps[3].detail[1] = 72u;

    hios_gfx_launcher_t launcher;
    hios_gfx_launcher_layout_t layout;
    uint32_t pixels[640u * 480u];
    static _Alignas(16) uint8_t workspace[2u * 1024u * 1024u];
    hios_gfx_surface_t surface;
    for (size_t i = 0u; i < 640u * 480u; ++i)
        pixels[i] = UINT32_C(0xff080b10);

    CHECK(hios_gfx_launcher_init(&launcher, &config) == HIOS_GFX_OK);
    CHECK(launcher.result_count == 4u);
    CHECK(launcher.selected_result == 0u);
    CHECK(hios_gfx_launcher_layout(
          &launcher, &HIOS_GFX_LAUNCHER_DARK, &font,
          640u, 480u, &layout) == HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_launcher_set_open(&launcher, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_launcher_layout(
          &launcher, &HIOS_GFX_LAUNCHER_DARK, &font,
          640u, 480u, &layout) == HIOS_GFX_OK);
    CHECK(layout.width == HIOS_GFX_LAUNCHER_DARK.width);
    CHECK(layout.visible_count == 4u);
    CHECK(layout.x == (640 - layout.width) / 2);
    CHECK(layout.y == (480 - layout.height) / 2);
    CHECK(HIOS_GFX_LAUNCHER_DARK.width ==
          HIOS_GFX_THEME_LAUNCHER_WIDTH);
    CHECK(HIOS_GFX_LAUNCHER_DARK.background->tint ==
          HIOS_GFX_THEME_LAUNCHER_GLASS_TINT);

    CHECK(hios_gfx_launcher_move_selection(&launcher, 1) == HIOS_GFX_OK);
    CHECK(launcher.selected_result == 1u);
    uint32_t app_id = 0u;
    CHECK(hios_gfx_launcher_accept_selection(&launcher, &app_id) == HIOS_GFX_OK);
    CHECK(app_id == 20u);
    CHECK(hios_gfx_launcher_move_selection(&launcher, -1) == HIOS_GFX_OK);
    CHECK(launcher.selected_result == 0u);
    CHECK(hios_gfx_launcher_move_selection(&launcher, -1) == HIOS_GFX_OK);
    CHECK(launcher.selected_result == 3u);
    CHECK(hios_gfx_launcher_accept_selection(&launcher, &app_id) == HIOS_GFX_OK);
    CHECK(app_id == 40u);

    const uint32_t query[] = { 65u };
    CHECK(hios_gfx_launcher_set_query(&launcher, query, 1u) == HIOS_GFX_OK);
    CHECK(launcher.result_count == 2u);
    CHECK(launcher.selected_result == 0u);
    CHECK(hios_gfx_launcher_accept_selection(&launcher, &app_id) == HIOS_GFX_OK);
    CHECK(app_id == 10u);
    CHECK(hios_gfx_launcher_set_query(&launcher, NULL, 0u) == HIOS_GFX_OK);
    CHECK(launcher.result_count == 4u);

    const int32_t row_x = layout.rows[0].x + 12;
    const int32_t row_y = layout.rows[0].y + 10;
    CHECK(hios_gfx_launcher_hit_test(
          &launcher, &HIOS_GFX_LAUNCHER_DARK, &font,
          640u, 480u, row_x, row_y, &app_id) == HIOS_GFX_OK);
    CHECK(app_id == 10u);
    const int32_t disabled_x = layout.rows[2].x + 12;
    const int32_t disabled_y = layout.rows[2].y + 10;
    CHECK(hios_gfx_launcher_hit_test(
          &launcher, &HIOS_GFX_LAUNCHER_DARK, &font,
          640u, 480u, disabled_x, disabled_y, &app_id) ==
          HIOS_GFX_BAD_ARGUMENT);

    CHECK(hios_gfx_surface_init(
          &surface, 640u, 480u, 640u, HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);
    const size_t required = hios_gfx_blur_workspace_bytes(
        &surface, layout.x, layout.y, layout.width, layout.height,
        HIOS_GFX_LAUNCHER_DARK.background->blur_radius);
    CHECK(required > 0u && required < sizeof(workspace));
    uint32_t before[640u * 480u];
    memcpy(before, pixels, sizeof(pixels));
    CHECK(hios_gfx_launcher_render(
          &surface, &launcher, &HIOS_GFX_LAUNCHER_DARK, &font,
          workspace, required - 1u) == HIOS_GFX_BUFFER_TOO_SMALL);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_launcher_render(
          &surface, &launcher, &HIOS_GFX_LAUNCHER_DARK, &font,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(pixels[(layout.y + 2) * 640u + layout.x + layout.width / 2] !=
          UINT32_C(0xff080b10));
    CHECK(pixels[0] == UINT32_C(0xff080b10));
    size_t search_detail_pixels = 0u;
    for (int32_t y = layout.search_y;
         y < layout.search_y + layout.search_height; ++y) {
        for (int32_t x = layout.search_x;
             x < layout.search_x + layout.search_width; ++x) {
            if (pixels[(size_t)y * 640u + (size_t)x] ==
                HIOS_GFX_LAUNCHER_DARK.detail_color)
                ++search_detail_pixels;
        }
    }
    CHECK(search_detail_pixels > 0u);

    const uint32_t no_match[] = { 0x007au };
    CHECK(hios_gfx_launcher_set_query(&launcher, no_match, 1u) == HIOS_GFX_OK);
    CHECK(launcher.result_count == 0u);
    CHECK(hios_gfx_launcher_accept_selection(&launcher, &app_id) ==
          HIOS_GFX_NOT_FOUND);

    puts("HIOS_GFX_LAUNCHER_TESTS_PASSED");
    printf("HIOS_GFX_LAUNCHER_CHECKS=%u\n", checks);
    return 0;
}
