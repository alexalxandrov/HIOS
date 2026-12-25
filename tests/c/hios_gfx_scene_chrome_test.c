/* HIOS scene-to-chrome integration tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_scene.h"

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
    uint32_t target_pixels[160u * 100u];
    uint32_t window_pixels[120u * 64u];
    _Alignas(16) uint8_t workspace[65536];
    static const uint8_t glyph_a[7] = {
        0x70u, 0x88u, 0x88u, 0xf8u, 0x88u, 0x88u, 0x88u
    };
    static const uint8_t glyph_omega[7] = {
        0x70u, 0x88u, 0x88u, 0xa8u, 0xa8u, 0xa8u, 0x50u
    };
    static const hios_gfx_glyph_t glyphs[2] = {
        { 65u, 5u, 7u, 1u, 6u, 0, 7, glyph_a, sizeof(glyph_a) },
        { 0x03a9u, 5u, 7u, 1u, 6u, 0, 7, glyph_omega, sizeof(glyph_omega) }
    };
    static const hios_gfx_font_t font = { glyphs, 2u, 8u };
    static const hios_gfx_font_t incomplete_font = { glyphs, 1u, 8u };
    static const char title_utf8[] = "A\xce\xa9";
    static const char missing_title[] = "B";
    static const char malformed_utf8[] = "\xc0\xaf";
    hios_gfx_surface_t target, window_surface;
    hios_gfx_compositor_t compositor;
    hios_gfx_damage_t damage;
    hios_gfx_scene_t scene;
    hios_gfx_window_t window = 0u;
    hios_gfx_scene_window_info_t info;
    hios_gfx_damage_rect_t damage_rects[HIOS_GFX_DAMAGE_MAX_RECTS];
    size_t damage_count = 0u;

    for (size_t i = 0u; i < 160u * 100u; ++i)
        target_pixels[i] = UINT32_C(0xff080b10);
    for (size_t i = 0u; i < 120u * 64u; ++i)
        window_pixels[i] = UINT32_C(0xff202830);

    CHECK(hios_gfx_surface_init(&target, 160u, 100u, 160u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          target_pixels, sizeof(target_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(&window_surface, 120u, 64u, 120u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          window_pixels, sizeof(window_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_init(&compositor, &target) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_init(&damage, 160u, 100u) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_init(&scene, &compositor, &damage) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_create_window(
          &scene, &window_surface, 20, 18, 1,
          HIOS_GFX_SCENE_WINDOW_VISIBLE | HIOS_GFX_SCENE_WINDOW_FOCUSABLE,
          title_utf8, sizeof(title_utf8) - 1u, &window) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_set_title(
          &scene, window, title_utf8, sizeof(title_utf8) - 1u) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_focus(&scene, window) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_get_info(&scene, window, &info) == HIOS_GFX_OK);
    CHECK(info.title_length == sizeof(title_utf8) - 1u);
    CHECK(strcmp(info.title, title_utf8) == 0);

    /* Empty titles can still render the chrome without a font dependency. */
    CHECK(hios_gfx_scene_set_title(&scene, window, NULL, 0u) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_render_chrome(
          &scene, NULL, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_set_title(
          &scene, window, title_utf8, sizeof(title_utf8) - 1u) == HIOS_GFX_OK);

    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);
    const size_t required = hios_gfx_window_chrome_workspace_bytes(
        &window_surface, 0, 0, 120, 64, &HIOS_GFX_WINDOW_CHROME_DARK);
    CHECK(required > 0u && required <= sizeof(workspace));
    CHECK(hios_gfx_scene_render_chrome(
          &scene, &font, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(window_pixels[18u * 120u + 18u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.close_color);
    CHECK(window_pixels[18u * 120u + 36u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.minimize_color);
    CHECK(window_pixels[18u * 120u + 54u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.maximize_color);
    CHECK(window_pixels[16u * 120u + 77u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.title_color);
    CHECK(window_pixels[16u * 120u + 83u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.title_color);

    CHECK(hios_gfx_damage_snapshot(&damage, damage_rects,
          HIOS_GFX_DAMAGE_MAX_RECTS, &damage_count) == HIOS_GFX_OK);
    CHECK(damage_count == 1u);
    CHECK(damage_rects[0].x == 20 && damage_rects[0].y == 18);
    CHECK(damage_rects[0].width == 120u && damage_rects[0].height == 64u);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff080b10)) == HIOS_GFX_OK);
    CHECK(target_pixels[36u * 160u + 38u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.close_color);
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);

    /* Losing key-window focus invalidates and dims the titlebar controls/title. */
    CHECK(hios_gfx_scene_focus(&scene, 0u) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_snapshot(&damage, damage_rects,
          HIOS_GFX_DAMAGE_MAX_RECTS, &damage_count) == HIOS_GFX_OK);
    CHECK(damage_count == 1u);
    CHECK(damage_rects[0].x == 20 && damage_rects[0].y == 18);
    CHECK(hios_gfx_scene_render_chrome(
          &scene, &font, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(window_pixels[18u * 120u + 18u] ==
          HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.close_color);
    CHECK(window_pixels[16u * 120u + 77u] ==
          HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.title_color);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff080b10)) == HIOS_GFX_OK);
    CHECK(target_pixels[36u * 160u + 38u] ==
          HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE.close_color);
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);

    /* Regaining focus restores the colored key-window controls. */
    CHECK(hios_gfx_scene_focus(&scene, window) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_render_chrome(
          &scene, &font, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(window_pixels[18u * 120u + 18u] ==
          HIOS_GFX_WINDOW_CHROME_DARK.close_color);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff080b10)) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);

    /* Invalid UTF-8 is rejected without changing the stored title. */
    CHECK(hios_gfx_scene_set_title(
          &scene, window, malformed_utf8, sizeof(malformed_utf8) - 1u) ==
          HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_scene_get_info(&scene, window, &info) == HIOS_GFX_OK);
    CHECK(strcmp(info.title, title_utf8) == 0);

    /* Missing glyph coverage fails before modifying the window surface. */
    CHECK(hios_gfx_scene_set_title(
          &scene, window, missing_title, sizeof(missing_title) - 1u) == HIOS_GFX_OK);
    uint32_t before_failure[120u * 64u];
    memcpy(before_failure, window_pixels, sizeof(window_pixels));
    CHECK(hios_gfx_scene_render_chrome(
          &scene, &incomplete_font, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          workspace, sizeof(workspace)) == HIOS_GFX_NOT_FOUND);
    CHECK(memcmp(before_failure, window_pixels, sizeof(window_pixels)) == 0);

    CHECK(hios_gfx_scene_set_title(
          &scene, window, title_utf8, sizeof(title_utf8) - 1u) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_render_chrome(
          &scene, &font, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          workspace, required - 1u) == HIOS_GFX_BUFFER_TOO_SMALL);
    CHECK(hios_gfx_scene_render_chrome(
          &scene, &font, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);

    /* Corrupt stored title bytes are rejected before touching window pixels. */
    const char saved_title_byte = scene.windows[0].title[0];
    scene.windows[0].title[0] = (char)0xc0;
    memcpy(before_failure, window_pixels, sizeof(window_pixels));
    CHECK(hios_gfx_scene_render_chrome(
          &scene, &font, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          workspace, sizeof(workspace)) == HIOS_GFX_CORRUPT_STATE);
    CHECK(memcmp(before_failure, window_pixels, sizeof(window_pixels)) == 0);
    scene.windows[0].title[0] = saved_title_byte;

    CHECK(hios_gfx_scene_set_visible(&scene, window, 0) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_render_chrome(
          &scene, NULL, &HIOS_GFX_WINDOW_CHROME_DARK,
          &HIOS_GFX_WINDOW_CHROME_DARK_INACTIVE,
          NULL, 0u) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_destroy_window(&scene, window) == HIOS_GFX_OK);

    puts("HIOS_GFX_SCENE_CHROME_TESTS_PASSED");
    printf("HIOS_GFX_SCENE_CHROME_CHECKS=%u\n", checks);
    return 0;
}
