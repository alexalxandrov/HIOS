/* HIOS A8 grayscale glyph and text layout tests. SPDX-License-Identifier: MIT. */
#include "hios_graphics.h"
#include <limits.h>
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
    uint32_t pixels[12u * 20u];
    hios_gfx_surface_t surface;
    const uint32_t background = UINT32_C(0xff101820);
    const uint32_t foreground = UINT32_C(0xffe08040);
    static const uint8_t coverage[16] = {
        0u, 64u, 128u, 255u,
        0u, 128u, 255u, 255u,
        64u, 255u, 255u, 128u,
        255u, 255u, 128u, 0u
    };
    hios_gfx_a8_glyph_t glyphs[2] = {
        { 65u, 4u, 4u, 4u, 5u, 1, 3, coverage, sizeof(coverage) },
        { 66u, 4u, 4u, 4u, 6u, 0, 3, coverage, sizeof(coverage) }
    };
    hios_gfx_a8_font_t font = { glyphs, 2u, 6u };

    for (size_t i = 0u; i < 12u * 20u; ++i) pixels[i] = background;
    CHECK(hios_gfx_surface_init(&surface, 12u, 20u, 12u,
        HIOS_GFX_ARGB8888_PREMULTIPLIED, pixels, sizeof(pixels)) == HIOS_GFX_OK);

    CHECK(hios_gfx_draw_a8_glyph(&surface, &glyphs[0], 1, 5, foreground) == HIOS_GFX_OK);
    CHECK(pixels[2u * 12u + 2u] == background); /* zero coverage */
    CHECK(pixels[2u * 12u + 3u] != background);  /* partial coverage */
    CHECK(pixels[2u * 12u + 3u] != foreground);
    CHECK(pixels[2u * 12u + 5u] == foreground);  /* full coverage */
    CHECK(pixels[5u * 12u + 2u] != background);  /* baseline bearing */
    CHECK(pixels[2u * 12u + 1u] == background);  /* left bearing */

    /* The same glyph clips safely when its left bearing crosses the surface. */
    for (size_t i = 0u; i < 12u * 20u; ++i) pixels[i] = background;
    CHECK(hios_gfx_draw_a8_glyph(&surface, &glyphs[0], -2, 5, foreground) == HIOS_GFX_OK);
    CHECK(pixels[2u * 12u] != background);

    /* Sorted A8 font table, advances, baseline metrics and LF layout. */
    for (size_t i = 0u; i < 12u * 20u; ++i) pixels[i] = background;
    const uint32_t text[] = { 65u, 66u, 0x0au, 65u };
    int32_t final_x = -1, final_y = -1;
    CHECK(hios_gfx_draw_a8_text(&surface, &font, text, 4u, 0, 5,
        foreground, &final_x, &final_y) == HIOS_GFX_OK);
    CHECK(final_x == 5);
    CHECK(final_y == 11);
    CHECK(pixels[2u * 12u + 8u] == foreground); /* second glyph */
    CHECK(pixels[8u * 12u + 4u] == foreground); /* line after LF */

    uint32_t before[12u * 20u];
    memcpy(before, pixels, sizeof(pixels));
    const uint32_t missing[] = { 65u, 67u };
    CHECK(hios_gfx_draw_a8_text(&surface, &font, missing, 2u, 0, 5,
        foreground, &final_x, &final_y) == HIOS_GFX_NOT_FOUND);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    hios_gfx_a8_glyph_t unsorted[2] = { glyphs[1], glyphs[0] };
    hios_gfx_a8_font_t invalid_font = { unsorted, 2u, 6u };
    CHECK(hios_gfx_draw_a8_text(&surface, &invalid_font, text, 4u, 0, 5,
        foreground, &final_x, &final_y) == HIOS_GFX_INVALID_FONT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    CHECK(hios_gfx_draw_a8_text(&surface, &font, text, 4u, INT32_MAX - 2, 5,
        foreground, &final_x, &final_y) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    CHECK(hios_gfx_draw_a8_text(&surface, &font, (const uint32_t *)pixels, 1u,
        0, 5, foreground, &final_x, &final_y) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    hios_gfx_a8_glyph_t aliased[2] = { glyphs[0], glyphs[1] };
    aliased[0].coverage = (const uint8_t *)pixels;
    aliased[0].coverage_bytes = sizeof(pixels);
    hios_gfx_a8_font_t aliased_font = { aliased, 2u, 6u };
    CHECK(hios_gfx_draw_a8_text(&surface, &aliased_font, text, 4u, 0, 5,
        foreground, &final_x, &final_y) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    hios_gfx_a8_glyph_t invalid = glyphs[0];
    invalid.coverage_bytes = 15u;
    CHECK(hios_gfx_draw_a8_glyph(&surface, &invalid, 1, 5, foreground) ==
          HIOS_GFX_INVALID_FONT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    invalid = glyphs[0];
    invalid.codepoint = 0xd800u;
    CHECK(hios_gfx_draw_a8_glyph(&surface, &invalid, 1, 5, foreground) ==
          HIOS_GFX_INVALID_FONT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    CHECK(hios_gfx_draw_a8_glyph(&surface, &glyphs[0], 1, 5,
        UINT32_C(0x80ff0000)) == HIOS_GFX_BAD_COLOR);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    invalid = glyphs[0];
    invalid.width = 0u;
    invalid.height = 0u;
    invalid.stride_bytes = 0u;
    invalid.coverage = NULL;
    invalid.coverage_bytes = 0u;
    CHECK(hios_gfx_draw_a8_glyph(&surface, &invalid, 1, 5, foreground) ==
          HIOS_GFX_OK);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_draw_a8_glyph(NULL, &glyphs[0], 1, 5, foreground) ==
          HIOS_GFX_BAD_ARGUMENT);

    puts("HIOS_GFX_A8_TESTS_PASSED");
    printf("HIOS_GFX_A8_CHECKS=%u\n", checks);
    return 0;
}
