/* HIOS fixed-capacity window scene regression tests. SPDX-License-Identifier: MIT. */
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
    uint32_t target_pixels[8u * 6u];
    uint32_t editor_pixels[2u * 2u];
    uint32_t inspector_pixels[2u * 2u];
    hios_gfx_surface_t target, editor, inspector;
    hios_gfx_compositor_t compositor;
    hios_gfx_damage_t damage;
    hios_gfx_scene_t scene;
    hios_gfx_window_t editor_window = 0u, inspector_window = 0u;
    hios_gfx_window_t hit_window = 0u;
    hios_gfx_scene_window_info_t info;
    hios_gfx_damage_rect_t rects[HIOS_GFX_DAMAGE_MAX_RECTS];
    size_t rect_count = 0u;

    for (size_t i = 0u; i < 8u * 6u; ++i) target_pixels[i] = 0u;
    for (size_t i = 0u; i < 2u * 2u; ++i) {
        editor_pixels[i] = UINT32_C(0xffff0000);
        inspector_pixels[i] = UINT32_C(0xff0000ff);
    }
    CHECK(hios_gfx_surface_init(&target, 8u, 6u, 8u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          target_pixels, sizeof(target_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(&editor, 2u, 2u, 2u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          editor_pixels, sizeof(editor_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(&inspector, 2u, 2u, 2u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          inspector_pixels, sizeof(inspector_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_init(&compositor, &target) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_init(&damage, 8u, 6u) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_init(&scene, &compositor, &damage) == HIOS_GFX_OK);

    CHECK(hios_gfx_scene_create_window(&scene, &editor, 1, 1, 0,
          HIOS_GFX_SCENE_WINDOW_VISIBLE | HIOS_GFX_SCENE_WINDOW_FOCUSABLE,
          "Editor", 6u, &editor_window) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_create_window(&scene, &inspector, 3, 1, 1,
          HIOS_GFX_SCENE_WINDOW_VISIBLE | HIOS_GFX_SCENE_WINDOW_FOCUSABLE,
          "Inspector", 9u, &inspector_window) == HIOS_GFX_OK);
    CHECK(editor_window != 0u && inspector_window != 0u &&
          editor_window != inspector_window);
    CHECK(compositor.layer_count == 2u);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff000000)) == HIOS_GFX_OK);
    CHECK(target_pixels[9] == UINT32_C(0xffff0000));
    CHECK(target_pixels[11] == UINT32_C(0xff0000ff));
    CHECK(target_pixels[0] == UINT32_C(0xff000000));
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_hit_test(&scene, 1, 1, &hit_window) == HIOS_GFX_OK);
    CHECK(hit_window == editor_window);
    CHECK(hios_gfx_scene_hit_test(&scene, 3, 1, &hit_window) == HIOS_GFX_OK);
    CHECK(hit_window == inspector_window);
    CHECK(hios_gfx_scene_hit_test(&scene, 7, 5, &hit_window) == HIOS_GFX_NOT_FOUND);
    CHECK(hit_window == 0u);

    CHECK(hios_gfx_scene_get_info(&scene, editor_window, &info) == HIOS_GFX_OK);
    CHECK(info.x == 1 && info.y == 1 && info.z == 0);
    CHECK(info.width == 2u && info.height == 2u);
    CHECK(info.title_length == 6u && strcmp(info.title, "Editor") == 0);
    CHECK(info.focused == 0u);
    CHECK(hios_gfx_scene_focus(&scene, editor_window) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_get_info(&scene, editor_window, &info) == HIOS_GFX_OK);
    CHECK(info.focused == 1u);

    CHECK(hios_gfx_scene_move_window(&scene, editor_window, 5, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff000000)) == HIOS_GFX_OK);
    CHECK(target_pixels[9] == UINT32_C(0xff000000));
    CHECK(target_pixels[13] == UINT32_C(0xffff0000));
    CHECK(target_pixels[11] == UINT32_C(0xff0000ff));
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);

    CHECK(hios_gfx_scene_set_visible(&scene, inspector_window, 0) == HIOS_GFX_OK);
    CHECK(compositor.layer_count == 1u);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff000000)) == HIOS_GFX_OK);
    CHECK(target_pixels[11] == UINT32_C(0xff000000));
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_focus(&scene, inspector_window) == HIOS_GFX_BAD_ARGUMENT);

    CHECK(hios_gfx_scene_set_visible(&scene, inspector_window, 1) == HIOS_GFX_OK);
    CHECK(compositor.layer_count == 2u);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff000000)) == HIOS_GFX_OK);
    CHECK(target_pixels[11] == UINT32_C(0xff0000ff));
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);

    CHECK(hios_gfx_scene_move_window(&scene, editor_window, 3, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff000000)) == HIOS_GFX_OK);
    CHECK(target_pixels[11] == UINT32_C(0xff0000ff));
    CHECK(hios_gfx_scene_hit_test(&scene, 3, 1, &hit_window) == HIOS_GFX_OK);
    CHECK(hit_window == inspector_window);
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_set_z(&scene, editor_window, 2) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff000000)) == HIOS_GFX_OK);
    CHECK(target_pixels[11] == UINT32_C(0xffff0000));
    CHECK(hios_gfx_scene_hit_test(&scene, 3, 1, &hit_window) == HIOS_GFX_OK);
    CHECK(hit_window == editor_window);
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);

    CHECK(hios_gfx_scene_invalidate(&scene, editor_window, 0, 0, 1, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_snapshot(&damage, rects, HIOS_GFX_DAMAGE_MAX_RECTS,
          &rect_count) == HIOS_GFX_OK);
    CHECK(rect_count != 0u);
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);

    CHECK(hios_gfx_scene_focus(&scene, inspector_window) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_get_info(&scene, inspector_window, &info) == HIOS_GFX_OK);
    CHECK(info.focused == 1u);
    CHECK(hios_gfx_scene_destroy_window(&scene, editor_window) == HIOS_GFX_OK);
    CHECK(compositor.layer_count == 1u);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff000000)) == HIOS_GFX_OK);
    CHECK(target_pixels[11] == UINT32_C(0xff0000ff));
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_destroy_window(&scene, inspector_window) == HIOS_GFX_OK);
    CHECK(compositor.layer_count == 0u);
    CHECK(hios_gfx_scene_compose_damage(&scene, UINT32_C(0xff000000)) == HIOS_GFX_OK);
    CHECK(target_pixels[11] == UINT32_C(0xff000000));
    CHECK(hios_gfx_scene_clear_damage(&scene) == HIOS_GFX_OK);
    CHECK(hios_gfx_scene_destroy_window(&scene, editor_window) == HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_scene_move_window(&scene, editor_window, 0, 0) == HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_scene_set_visible(&scene, inspector_window, 2) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_scene_create_window(&scene, &editor, 0, 0, 0,
          HIOS_GFX_SCENE_WINDOW_VISIBLE, "x", HIOS_GFX_SCENE_TITLE_BYTES,
          &editor_window) == HIOS_GFX_BAD_ARGUMENT);

    printf("HIOS_GFX_SCENE_TESTS_PASSED checks=%u\n", checks);
    return 0;
}
