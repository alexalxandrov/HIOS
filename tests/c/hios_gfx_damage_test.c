/* HIOS bounded graphics damage tracking tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_damage.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

int main(void)
{
    hios_gfx_damage_t damage;
    hios_gfx_damage_rect_t rects[HIOS_GFX_DAMAGE_MAX_RECTS];
    size_t count = 0u;

    CHECK(hios_gfx_damage_init(NULL, 100u, 80u) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_damage_init(&damage, 0u, 80u) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(hios_gfx_damage_init(&damage, 100u, 80u) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_snapshot(&damage, rects, 32u, &count) == HIOS_GFX_OK);
    CHECK(count == 0u);

    CHECK(hios_gfx_damage_add(&damage, -2, 3, 5, 4) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_add(&damage, 0, 0, 0, 10) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_add(&damage, 200, 200, 4, 4) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_snapshot(&damage, rects, 32u, &count) == HIOS_GFX_OK);
    CHECK(count == 1u);
    CHECK(rects[0].x == 0 && rects[0].y == 3);
    CHECK(rects[0].width == 3u && rects[0].height == 4u);

    /* Overlap and edge adjacency coalesce into a single bounding rectangle. */
    CHECK(hios_gfx_damage_add(&damage, 2, 5, 5, 4) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_snapshot(&damage, rects, 32u, &count) == HIOS_GFX_OK);
    CHECK(count == 1u);
    CHECK(rects[0].x == 0 && rects[0].y == 3);
    CHECK(rects[0].width == 7u && rects[0].height == 6u);

    CHECK(hios_gfx_damage_add(&damage, 20, 20, 2, 2) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_add(&damage, 22, 20, 2, 2) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_snapshot(&damage, rects, 32u, &count) == HIOS_GFX_OK);
    CHECK(count == 2u);
    CHECK(rects[1].x == 20 && rects[1].y == 20);
    CHECK(rects[1].width == 4u && rects[1].height == 2u);

    /* Snapshot capacity failure is non-destructive and reports required size. */
    rects[0] = (hios_gfx_damage_rect_t){ 77, 77, 77u, 77u };
    count = 0u;
    CHECK(hios_gfx_damage_snapshot(&damage, rects, 1u, &count) ==
          HIOS_GFX_BUFFER_TOO_SMALL);
    CHECK(count == 2u && rects[0].x == 77);

    CHECK(hios_gfx_damage_clear(&damage) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_snapshot(&damage, rects, 0u, &count) == HIOS_GFX_OK);
    CHECK(count == 0u);

    /* The 33rd disjoint rectangle falls back to a full-surface invalidation. */
    CHECK(hios_gfx_damage_init(&damage, 4096u, 64u) == HIOS_GFX_OK);
    for (int32_t i = 0; i < (int32_t)HIOS_GFX_DAMAGE_MAX_RECTS; ++i)
        CHECK(hios_gfx_damage_add(&damage, i * 2, 0, 1, 1) == HIOS_GFX_OK);
    CHECK(damage.count == HIOS_GFX_DAMAGE_MAX_RECTS);
    CHECK(hios_gfx_damage_add(&damage, 0, 2, 1, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_snapshot(&damage, rects, 32u, &count) == HIOS_GFX_OK);
    CHECK(count == 1u);
    CHECK(rects[0].x == 0 && rects[0].y == 0);
    CHECK(rects[0].width == 4096u && rects[0].height == 64u);

    /* Damage-aware composition only repaints the marked target region. */
    uint32_t target_pixels[16] = { 0u };
    uint32_t layer_pixels[4] = {
        0xffff0000u, 0xffff0000u, 0xffff0000u, 0xffff0000u
    };
    hios_gfx_surface_t target, layer;
    hios_gfx_compositor_t compositor;
    hios_gfx_damage_t paint;
    CHECK(hios_gfx_surface_init(&target, 4u, 4u, 4u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED, target_pixels,
          sizeof(target_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(&layer, 2u, 2u, 2u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED, layer_pixels,
          sizeof(layer_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_init(&compositor, &target) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_add(&compositor, 1u, &layer, 1, 1, 0) ==
          HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_compose(&compositor, 0xff0000ffu) == HIOS_GFX_OK);
    CHECK(target_pixels[0] == 0xff0000ffu);
    CHECK(target_pixels[5] == 0xffff0000u && target_pixels[6] == 0xffff0000u);

    layer_pixels[0] = 0xff00ff00u;
    CHECK(hios_gfx_damage_init(&paint, 4u, 4u) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_add(&paint, 1, 1, 1, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_compose_damage(
          &compositor, &paint, 0xff0000ffu) == HIOS_GFX_OK);
    CHECK(target_pixels[5] == 0xff00ff00u);
    CHECK(target_pixels[6] == 0xffff0000u);
    CHECK(target_pixels[0] == 0xff0000ffu);
    CHECK(paint.count == 1u); /* composition never clears before presentation */

    /* A wallpaper surface is copied for each damaged rectangle before layers. */
    uint32_t wallpaper_pixels[16], target2_pixels[16], layer2_pixels[4] = {
        UINT32_C(0x80800000), UINT32_C(0x80800000),
        UINT32_C(0x80800000), UINT32_C(0x80800000)
    };
    uint32_t background_colors[4] = {
        UINT32_C(0xff102030), UINT32_C(0xff203040),
        UINT32_C(0xff304050), UINT32_C(0xff405060)
    };
    for (size_t i = 0u; i < 16u; ++i) {
        wallpaper_pixels[i] = UINT32_C(0xff102030) + (uint32_t)i;
        target2_pixels[i] = UINT32_C(0xff000000);
    }
    hios_gfx_surface_t target2, wallpaper, layer2;
    hios_gfx_compositor_t compositor2;
    hios_gfx_damage_t paint2;
    CHECK(hios_gfx_surface_init(&target2, 4u, 4u, 4u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          target2_pixels, sizeof(target2_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(&wallpaper, 4u, 4u, 4u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          wallpaper_pixels, sizeof(wallpaper_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_surface_init(&layer2, 2u, 2u, 2u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          layer2_pixels, sizeof(layer2_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_init(&compositor2, &target2) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_add(&compositor2, 2u, &layer2, 1, 1, 0) ==
          HIOS_GFX_OK);
    CHECK(hios_gfx_damage_init(&paint2, 4u, 4u) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_add(&paint2, 0, 0, 4, 4) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_compose_damage_with_background(
          &compositor2, &paint2, &wallpaper) == HIOS_GFX_OK);
    CHECK(target2_pixels[0] == wallpaper_pixels[0]);
    CHECK(target2_pixels[5] != wallpaper_pixels[5]);
    CHECK(target2_pixels[5] == UINT32_C(0xff88101a));
    wallpaper_pixels[0] = UINT32_C(0xffabcdef);
    CHECK(hios_gfx_damage_clear(&paint2) == HIOS_GFX_OK);
    CHECK(hios_gfx_damage_add(&paint2, 0, 0, 1, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_compose_damage_with_background(
          &compositor2, &paint2, &wallpaper) == HIOS_GFX_OK);
    CHECK(target2_pixels[0] == UINT32_C(0xffabcdef));
    CHECK(target2_pixels[5] == UINT32_C(0xff88101a));
    CHECK(hios_gfx_compositor_compose_region_with_background(
          &compositor2, 0, 0, 1, 1, &target2) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_compositor_compose_damage_with_background(
          &compositor2, &paint2, &target2) == HIOS_GFX_BAD_ARGUMENT);
    uint32_t bad_wallpaper_pixels[16];
    memcpy(bad_wallpaper_pixels, wallpaper_pixels, sizeof(wallpaper_pixels));
    bad_wallpaper_pixels[0] = UINT32_C(0x10112233);
    hios_gfx_surface_t bad_wallpaper;
    CHECK(hios_gfx_surface_init(&bad_wallpaper, 4u, 4u, 4u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          bad_wallpaper_pixels, sizeof(bad_wallpaper_pixels)) == HIOS_GFX_OK);
    uint32_t target_before_bad[16];
    memcpy(target_before_bad, target2_pixels, sizeof(target2_pixels));
    CHECK(hios_gfx_compositor_compose_damage_with_background(
          &compositor2, &paint2, &bad_wallpaper) == HIOS_GFX_BAD_COLOR);
    CHECK(memcmp(target_before_bad, target2_pixels, sizeof(target2_pixels)) == 0);
    CHECK(background_colors[0] == UINT32_C(0xff102030));    hios_gfx_damage_t mismatched;
    CHECK(hios_gfx_damage_init(&mismatched, 3u, 4u) == HIOS_GFX_OK);
    CHECK(hios_gfx_compositor_compose_damage(
          &compositor, &mismatched, 0xff0000ffu) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(hios_gfx_compositor_compose_region(
          &compositor, 0, 0, -1, 1, 0xff0000ffu) ==
          HIOS_GFX_BAD_GEOMETRY);
    CHECK(hios_gfx_damage_add(&damage, 0, 0, -1, 2) == HIOS_GFX_BAD_GEOMETRY);
    damage.magic = 0u;
    CHECK(hios_gfx_damage_clear(&damage) == HIOS_GFX_BAD_ARGUMENT);

    puts("HIOS_GFX_DAMAGE_TEST_PASS");
    printf("HIOS_GFX_DAMAGE_TEST_CHECKS=%u\n", checks);
    return 0;
}
