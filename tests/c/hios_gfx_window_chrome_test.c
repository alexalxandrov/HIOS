/* HIOS dark Liquid Glass window chrome tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_window_chrome.h"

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
    uint32_t pixels[120u * 64u];
    _Alignas(16) uint8_t workspace[65536];
    static const uint8_t glyph_a[7] = {
        0x70u, 0x88u, 0x88u, 0xf8u, 0x88u, 0x88u, 0x88u
    };
    static const hios_gfx_glyph_t glyphs[1] = {{
        65u, 5u, 7u, 1u, 6u, 0, 7, glyph_a, sizeof(glyph_a)
    }};
    static const hios_gfx_font_t font = { glyphs, 1u, 8u };
    const uint32_t title[] = { 65u };
    hios_gfx_surface_t surface;
    hios_gfx_window_chrome_style_t invalid_style = HIOS_GFX_WINDOW_CHROME_DARK;

    for (size_t i = 0u; i < 120u * 64u; ++i)
        pixels[i] = UINT32_C(0xff202830);
    CHECK(hios_gfx_surface_init(&surface, 120u, 64u, 120u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);
    const size_t required = hios_gfx_window_chrome_workspace_bytes(
        &surface, 0, 0, 120, 64, &HIOS_GFX_WINDOW_CHROME_DARK);
    CHECK(required > 0u && required <= sizeof(workspace));

    hios_gfx_window_chrome_hit_t hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE;
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 18, 18, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_CLOSE);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 36, 18, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_MINIMIZE);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 54, 18, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_ZOOM);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 78, 18, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_TITLEBAR);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 100, 50, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_NONE);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 1, 50, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_LEFT);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 118, 50, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_RIGHT);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 60, 62, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 1, 62, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_LEFT);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 120, 64, 118, 62, &hit) == HIOS_GFX_OK);
    CHECK(hit == HIOS_GFX_WINDOW_CHROME_HIT_RESIZE_BOTTOM_RIGHT);
    CHECK(hios_gfx_window_chrome_hit_test(
          &HIOS_GFX_WINDOW_CHROME_DARK, 80, 64, 18, 18, &hit) ==
          HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_window_chrome_hit_test(
          NULL, 120, 64, 18, 18, &hit) == HIOS_GFX_BAD_ARGUMENT);

    CHECK(HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.close_color ==
          HIOS_GFX_THEME_WINDOW_INACTIVE_CONTROL_COLOR);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.minimize_color ==
          HIOS_GFX_THEME_WINDOW_INACTIVE_CONTROL_COLOR);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.maximize_color ==
          HIOS_GFX_THEME_WINDOW_INACTIVE_CONTROL_COLOR);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.title_color ==
          HIOS_GFX_THEME_WINDOW_INACTIVE_TITLE_COLOR);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.titlebar_height ==
          HIOS_GFX_WINDOW_CHROME_DARK.titlebar_height);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.glass ==
          HIOS_GFX_WINDOW_CHROME_DARK.glass);

    CHECK(HIOS_GFX_THEME_DARK_ONLY == 1u);
    CHECK(HIOS_GFX_GLASS_DARK_ONLY == HIOS_GFX_THEME_DARK_ONLY);
    CHECK(HIOS_GFX_GLASS_DARK_PANEL.tint == HIOS_GFX_THEME_GLASS_PANEL_TINT);
    CHECK(HIOS_GFX_GLASS_DARK_PANEL.border == HIOS_GFX_THEME_GLASS_BORDER);
    CHECK(HIOS_GFX_GLASS_DARK_PANEL.reflection == HIOS_GFX_THEME_GLASS_TOP_REFLECTION);
    CHECK(HIOS_GFX_GLASS_DARK_PANEL.corner_radius == HIOS_GFX_THEME_GLASS_CORNER_RADIUS);
    CHECK(HIOS_GFX_GLASS_DARK_PANEL.reflection_height == HIOS_GFX_THEME_GLASS_REFLECTION_HEIGHT);
    CHECK(HIOS_GFX_GLASS_DARK_PANEL.blur_radius == HIOS_GFX_THEME_GLASS_BLUR_RADIUS);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.titlebar_height == HIOS_GFX_THEME_WINDOW_TITLEBAR_HEIGHT);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.control_diameter == HIOS_GFX_THEME_WINDOW_CONTROL_DIAMETER);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.control_border_diameter == HIOS_GFX_THEME_WINDOW_CONTROL_BORDER_DIAMETER);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.control_first_center_x == HIOS_GFX_THEME_WINDOW_CONTROL_FIRST_CENTER_X);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.control_center_spacing == HIOS_GFX_THEME_WINDOW_CONTROL_CENTER_SPACING);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.title_left == HIOS_GFX_THEME_WINDOW_TITLE_LEFT);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.title_baseline == HIOS_GFX_THEME_WINDOW_TITLE_BASELINE);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.title_right_padding == HIOS_GFX_THEME_WINDOW_TITLE_RIGHT_PADDING);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.close_color == HIOS_GFX_THEME_WINDOW_CLOSE_COLOR);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.minimize_color == HIOS_GFX_THEME_WINDOW_MINIMIZE_COLOR);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.maximize_color == HIOS_GFX_THEME_WINDOW_MAXIMIZE_COLOR);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.title_color == HIOS_GFX_THEME_WINDOW_TITLE_COLOR);
    CHECK(HIOS_GFX_WINDOW_CHROME_DARK.separator_color == HIOS_GFX_THEME_WINDOW_SEPARATOR_COLOR);
    CHECK(hios_gfx_draw_window_chrome(
          &surface, 0, 0, 120, 64, &font, title, 1u,
          &HIOS_GFX_WINDOW_CHROME_DARK,
          workspace, required) == HIOS_GFX_OK);

    CHECK(pixels[18u * 120u + 18u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.close_color);
    CHECK(pixels[18u * 120u + 36u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.minimize_color);
    CHECK(pixels[18u * 120u + 54u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.maximize_color);
    CHECK(pixels[16u * 120u + 77u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.title_color);
    CHECK(pixels[5u * 120u + 100u] != UINT32_C(0xff202830));

    CHECK(hios_gfx_draw_window_chrome(
          &surface, 0, 0, 120, 64, &font, title, 1u,
          &HIOS_GFX_WINDOW_CHROME_DARK,
          workspace, required - 1u) == HIOS_GFX_BUFFER_TOO_SMALL);

    invalid_style.control_diameter = 0u;
    CHECK(hios_gfx_window_chrome_workspace_bytes(
          &surface, 0, 0, 120, 64, &invalid_style) == 0u);
    CHECK(hios_gfx_draw_window_chrome(
          &surface, 0, 0, 120, 64, &font, title, 1u,
          &invalid_style, workspace, sizeof(workspace)) ==
          HIOS_GFX_BAD_ARGUMENT);

    CHECK(hios_gfx_draw_window_chrome(
          &surface, 0, 0, 120, 64, &font, title,
          HIOS_GFX_MAX_TEXT_CODEPOINTS + 1u,
          &HIOS_GFX_WINDOW_CHROME_DARK,
          workspace, sizeof(workspace)) == HIOS_GFX_BAD_ARGUMENT);

    const uint32_t missing[] = { 66u };
    uint32_t before_missing[120u * 64u];
    memcpy(before_missing, pixels, sizeof(pixels));
    CHECK(hios_gfx_draw_window_chrome(
          &surface, 0, 0, 120, 64, &font, missing, 1u,
          &HIOS_GFX_WINDOW_CHROME_DARK,
          workspace, required) == HIOS_GFX_NOT_FOUND);
    CHECK(memcmp(before_missing, pixels, sizeof(pixels)) == 0);

    CHECK(hios_gfx_draw_window_chrome(
          &surface, 0, 0, 60, 64, &font, title, 1u,
          &HIOS_GFX_WINDOW_CHROME_DARK,
          workspace, sizeof(workspace)) == HIOS_GFX_BAD_ARGUMENT);

    printf("HIOS_GFX_WINDOW_CHROME_TESTS_PASSED checks=%u\n", checks);
    return 0;
}
