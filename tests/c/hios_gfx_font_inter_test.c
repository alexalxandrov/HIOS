/* HIOS Inter A8 font-pack regression tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_font_inter.h"

#include <stdio.h>
#include <stdint.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

int main(void)
{
    CHECK(HIOS_GFX_FONT_INTER_UI.glyphs != NULL);
    CHECK(HIOS_GFX_FONT_INTER_DISPLAY.glyphs != NULL);
    CHECK(HIOS_GFX_FONT_INTER_UI.glyph_count >= 160u);
    CHECK(HIOS_GFX_FONT_INTER_DISPLAY.glyph_count ==
          HIOS_GFX_FONT_INTER_UI.glyph_count);
    CHECK(HIOS_GFX_FONT_INTER_UI.line_height >= 16u);
    CHECK(HIOS_GFX_FONT_INTER_DISPLAY.line_height >
          HIOS_GFX_FONT_INTER_UI.line_height);
    CHECK(HIOS_GFX_FONT_INTER_UI_BASELINE > 0u);
    CHECK(HIOS_GFX_FONT_INTER_DISPLAY_BASELINE >
          HIOS_GFX_FONT_INTER_UI_BASELINE);

    uint32_t pixels[640u * 96u];
    for (size_t i = 0u; i < sizeof(pixels) / sizeof(pixels[0]); ++i)
        pixels[i] = UINT32_C(0xff080b10);
    hios_gfx_surface_t surface;
    CHECK(hios_gfx_surface_init(
          &surface, 640u, 96u, 640u, HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);

    const uint32_t russian_text[] = {
        'H', 'I', 'O', 'S', ' ', 0x416u, 0x44fu, 0x401u, 0x451u,
        ' ', 0x2014u, ' ', 0x20bdu
    };
    int32_t final_x = 0, final_y = 0;
    CHECK(hios_gfx_draw_text(
          &surface, &HIOS_GFX_FONT_INTER_UI, russian_text,
          sizeof(russian_text) / sizeof(russian_text[0]),
          12, HIOS_GFX_FONT_INTER_UI_BASELINE + 28,
          UINT32_C(0xfff4f7fb), &final_x, &final_y) == HIOS_GFX_OK);
    CHECK(final_x > 12);
    CHECK(final_y == (int32_t)HIOS_GFX_FONT_INTER_UI_BASELINE + 28);

    const uint32_t heading[] = { 'H', 'I', 'O', 'S', ' ', 'D', 'E', 'S', 'K' };
    CHECK(hios_gfx_draw_text(
          &surface, &HIOS_GFX_FONT_INTER_DISPLAY, heading,
          sizeof(heading) / sizeof(heading[0]),
          12, HIOS_GFX_FONT_INTER_DISPLAY_BASELINE + 70,
          UINT32_C(0xfff4f7fb), &final_x, &final_y) == HIOS_GFX_OK);
    CHECK(final_x > 100);

    uint32_t solid_pixels = 0u;
    uint32_t antialiased_pixels = 0u;
    for (size_t i = 0u; i < sizeof(pixels) / sizeof(pixels[0]); ++i) {
        if (pixels[i] == UINT32_C(0xfff4f7fb)) ++solid_pixels;
        else if (pixels[i] != UINT32_C(0xff080b10)) ++antialiased_pixels;
    }
    CHECK(solid_pixels > 100u);
    CHECK(antialiased_pixels > 20u);

    puts("HIOS_GFX_INTER_FONT_TESTS_PASSED");
    return 0;
}
