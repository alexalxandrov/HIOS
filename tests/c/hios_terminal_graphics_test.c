/* HIOS terminal software-surface renderer tests. SPDX-License-Identifier: MIT. */
#include "hios_terminal_graphics.h"
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(v) do { ++checks; if (!(v)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #v); return 1; \
} } while (0)
int main(void)
{
    hios_terminal_t t;
    hios_terminal_cell_t cells[2];
    uint32_t pixels[12u * 8u], before[12u * 8u];
    hios_gfx_surface_t surface;
    static const uint8_t mask[] = { 0u,255u, 255u,255u, 0u,255u };
    hios_gfx_a8_glyph_t glyphs[] = {
        { 32u,0u,0u,0u,4u,0,0,NULL,0u },
        { 63u,2u,3u,2u,4u,0,3,mask,sizeof(mask) },
        { 65u,2u,3u,2u,4u,0,3,mask,sizeof(mask) },
        { 0x0444u,2u,3u,2u,4u,0,3,mask,sizeof(mask) }
    };
    hios_gfx_a8_font_t font = { glyphs, 4u, 6u };
    CHECK(hios_terminal_init(&t, 2u, 1u, cells, 2u, NULL, 0u) == HIOS_TERMINAL_OK);
    {
        static const uint8_t text[] = { 'A', 0xd1u, 0x84u };
        CHECK(hios_terminal_write_utf8(&t, text, sizeof(text)) == HIOS_TERMINAL_OK);
    }
    CHECK(hios_gfx_surface_init(&surface, 12u, 8u, 12u,
        HIOS_GFX_ARGB8888_PREMULTIPLIED, pixels, sizeof(pixels)) == HIOS_GFX_OK);
    memset(pixels, 0, sizeof(pixels));
    CHECK(hios_terminal_render(&t, &surface, &font, 6u, 8u) == HIOS_GFX_OK);
    CHECK(pixels[0] == HIOS_TERMINAL_DEFAULT_BG);
    CHECK(pixels[3u * 12u + 2u] == HIOS_TERMINAL_DEFAULT_FG);
    CHECK(pixels[3u * 12u + 8u] == HIOS_TERMINAL_DEFAULT_FG);
    t.cells[0].attributes |= HIOS_TERMINAL_ATTR_INVERSE;
    CHECK(hios_terminal_render(&t, &surface, &font, 6u, 8u) == HIOS_GFX_OK);
    CHECK(pixels[0] == HIOS_TERMINAL_DEFAULT_FG);
    CHECK(pixels[3u * 12u + 2u] == HIOS_TERMINAL_DEFAULT_BG);
    t.cells[0].attributes = 0u; t.cells[0].codepoint = 0x0451u;
    CHECK(hios_terminal_render(&t, &surface, &font, 6u, 8u) == HIOS_GFX_OK);
    memcpy(before, pixels, sizeof(before));
    CHECK(hios_terminal_render(&t, &surface, &font, 0u, 8u) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(memcmp(before, pixels, sizeof(before)) == 0);
    CHECK(hios_terminal_render(&t, &surface, &font, 7u, 8u) == HIOS_GFX_BAD_GEOMETRY);
    CHECK(memcmp(before, pixels, sizeof(before)) == 0);
    {
        hios_gfx_a8_glyph_t unsorted[4] = { glyphs[1], glyphs[0], glyphs[2], glyphs[3] };
        hios_gfx_a8_font_t invalid = { unsorted, 4u, 6u };
        CHECK(hios_terminal_render(&t, &surface, &invalid, 6u, 8u) ==
              HIOS_GFX_INVALID_FONT);
        CHECK(memcmp(before, pixels, sizeof(before)) == 0);
    }
    puts("HIOS_TERMINAL_GRAPHICS_TESTS_PASSED");
    printf("HIOS_TERMINAL_GRAPHICS_CHECKS=%u\n", checks);
    return 0;
}
