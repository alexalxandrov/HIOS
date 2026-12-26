/* HIOS coverage rasterizer regression tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_coverage.h"
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); return 1; } \
} while (0)
int main(void)
{
    uint32_t pixels[20u * 16u];
    hios_gfx_surface_t surface;
    const uint32_t bg = UINT32_C(0xff101820), red = UINT32_C(0xffff0000);
    for (size_t i = 0u; i < 20u * 16u; ++i) pixels[i] = bg;
    CHECK(hios_gfx_surface_init(&surface, 20u, 16u, 20u,
        HIOS_GFX_ARGB8888_PREMULTIPLIED, pixels, sizeof(pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_draw_rounded_rect_aa(&surface, 2, 2, 12, 10, 3u, red) == HIOS_GFX_OK);
    CHECK(pixels[6u * 20u + 7u] == red);
    CHECK(pixels[0] == bg);
    CHECK(pixels[2u * 20u + 2u] != red);
    CHECK(pixels[3u * 20u + 2u] != bg);
    CHECK(pixels[3u * 20u + 2u] != red);
    CHECK(pixels[6u * 20u + 2u] == red);
    CHECK(pixels[6u * 20u + 13u] == red);
    CHECK(pixels[12u * 20u + 7u] == bg);

    for (size_t i = 0u; i < 20u * 16u; ++i) pixels[i] = bg;
    CHECK(hios_gfx_draw_rounded_rect_aa(&surface, -2, -2, 8, 8, 2u, red) == HIOS_GFX_OK);
    CHECK(pixels[0] == red);
    CHECK(pixels[7] == bg);
    CHECK(pixels[7u * 20u] == bg);

    CHECK(hios_gfx_draw_rounded_rect_aa(&surface, 3, 3, 4, 4, 0u, red) == HIOS_GFX_OK);
    CHECK(pixels[3u * 20u + 3u] == red);
    CHECK(pixels[6u * 20u + 6u] == red);
    CHECK(pixels[7u * 20u + 7u] == bg);

    CHECK(hios_gfx_draw_rounded_rect_aa(&surface, 10, 3, 4, 4, 0u,
        UINT32_C(0x80008000)) == HIOS_GFX_OK);
    CHECK(pixels[4u * 20u + 11u] != bg);
    CHECK(pixels[4u * 20u + 11u] != UINT32_C(0x80008000));

    uint32_t before[20u * 16u];
    memcpy(before, pixels, sizeof(pixels));
    CHECK(hios_gfx_draw_rounded_rect_aa(&surface, 1, 1, 8, 8, 5u, red) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_draw_rounded_rect_aa(&surface, 1, 1, -1, 8, 0u, red) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_draw_rounded_rect_aa(&surface, 1, 1, 8, 8, 0u,
        UINT32_C(0x800000ff)) == HIOS_GFX_BAD_COLOR);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_draw_rounded_rect_aa(NULL, 1, 1, 8, 8, 0u, red) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_draw_rounded_rect_aa(&surface, 1, 1, 0, 8, 0u, red) == HIOS_GFX_OK);
    puts("HIOS_GFX_COVERAGE_TESTS_PASSED");
    printf("HIOS_GFX_COVERAGE_CHECKS=%u\n", checks);
    return 0;
}
