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

    CHECK(hios_gfx_damage_add(&damage, 0, 0, -1, 2) == HIOS_GFX_BAD_GEOMETRY);
    damage.magic = 0u;
    CHECK(hios_gfx_damage_clear(&damage) == HIOS_GFX_BAD_ARGUMENT);

    puts("HIOS_GFX_DAMAGE_TEST_PASS");
    printf("HIOS_GFX_DAMAGE_TEST_CHECKS=%u\n", checks);
    return 0;
}
