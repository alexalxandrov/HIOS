/* HIOS A8 grayscale glyph rasterizer tests. SPDX-License-Identifier: MIT. */
#include "hios_graphics.h"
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
    uint32_t pixels[12u * 10u];
    hios_gfx_surface_t surface;
    const uint32_t background = UINT32_C(0xff101820);
    const uint32_t foreground = UINT32_C(0xffe08040);
    static const uint8_t coverage[16] = {
        0u, 64u, 128u, 255u,
        0u, 128u, 255u, 255u,
        64u, 255u, 255u, 128u,
        255u, 255u, 128u, 0u
    };
    hios_gfx_a8_glyph_t glyph = {
        65u, 4u, 4u, 4u, 5u, 1, 3, coverage, sizeof(coverage)
    };

    for (size_t i = 0u; i < 12u * 10u; ++i) pixels[i] = background;
    CHECK(hios_gfx_surface_init(&surface, 12u, 10u, 12u,
        HIOS_GFX_ARGB8888_PREMULTIPLIED, pixels, sizeof(pixels)) == HIOS_GFX_OK);

    CHECK(hios_gfx_draw_a8_glyph(&surface, &glyph, 1, 5, foreground) == HIOS_GFX_OK);
    CHECK(pixels[2u * 12u + 2u] == background); /* zero coverage */
    CHECK(pixels[2u * 12u + 3u] != background);  /* partial coverage */
    CHECK(pixels[2u * 12u + 3u] != foreground);
    CHECK(pixels[2u * 12u + 5u] == foreground);  /* full coverage */
    CHECK(pixels[5u * 12u + 2u] != background);  /* baseline bearing */
    CHECK(pixels[2u * 12u + 1u] == background);  /* left bearing */

    /* The same glyph clips safely when its left bearing crosses the surface. */
    for (size_t i = 0u; i < 12u * 10u; ++i) pixels[i] = background;
    CHECK(hios_gfx_draw_a8_glyph(&surface, &glyph, -2, 5, foreground) == HIOS_GFX_OK);
    CHECK(pixels[2u * 12u] != background);

    uint32_t before[12u * 10u];
    memcpy(before, pixels, sizeof(pixels));
    hios_gfx_a8_glyph_t invalid = glyph;
    invalid.coverage_bytes = 15u;
    CHECK(hios_gfx_draw_a8_glyph(&surface, &invalid, 1, 5, foreground) ==
          HIOS_GFX_INVALID_FONT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    invalid = glyph;
    invalid.codepoint = 0xd800u;
    CHECK(hios_gfx_draw_a8_glyph(&surface, &invalid, 1, 5, foreground) ==
          HIOS_GFX_INVALID_FONT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    invalid = glyph;
    invalid.coverage = (const uint8_t *)pixels;
    invalid.coverage_bytes = sizeof(pixels);
    CHECK(hios_gfx_draw_a8_glyph(&surface, &invalid, 1, 5, foreground) ==
          HIOS_GFX_BAD_ARGUMENT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    CHECK(hios_gfx_draw_a8_glyph(&surface, &glyph, 1, 5,
        UINT32_C(0x80ff0000)) == HIOS_GFX_BAD_COLOR);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    invalid = glyph;
    invalid.width = 0u;
    invalid.height = 0u;
    invalid.stride_bytes = 0u;
    invalid.coverage = NULL;
    invalid.coverage_bytes = 0u;
    CHECK(hios_gfx_draw_a8_glyph(&surface, &invalid, 1, 5, foreground) ==
          HIOS_GFX_OK);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_draw_a8_glyph(NULL, &glyph, 1, 5, foreground) ==
          HIOS_GFX_BAD_ARGUMENT);

    puts("HIOS_GFX_A8_TESTS_PASSED");
    printf("HIOS_GFX_A8_CHECKS=%u\n", checks);
    return 0;
}
