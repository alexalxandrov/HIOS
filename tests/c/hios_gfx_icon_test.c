/* HIOS shared vector icon renderer tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_icon.h"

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
    enum { WIDTH = 320, HEIGHT = 48, ICON_SIZE = 32 };
    static uint32_t pixels[WIDTH * HEIGHT];
    const uint32_t background = UINT32_C(0xff24344a);
    const uint32_t foreground = UINT32_C(0xfff4f7fb);
    for (size_t i = 0u; i < WIDTH * HEIGHT; ++i) pixels[i] = background;

    hios_gfx_surface_t surface;
    CHECK(hios_gfx_surface_init(
          &surface, WIDTH, HEIGHT, WIDTH,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);

    for (uint8_t icon = HIOS_GFX_ICON_GRID;
         icon <= HIOS_GFX_ICON_ACTIVITY; ++icon) {
        const int32_t x = 3 + (int32_t)(icon - 1u) * 36;
        CHECK(hios_gfx_icon_render(
              &surface, x, 8, ICON_SIZE,
              icon, foreground, background) == HIOS_GFX_OK);
        size_t changed = 0u;
        size_t antialiased = 0u;
        for (int32_t y = 8; y < 8 + ICON_SIZE; ++y) {
            for (int32_t px = x; px < x + ICON_SIZE; ++px) {
                const uint32_t value = pixels[(size_t)y * WIDTH + (size_t)px];
                if (value != background) ++changed;
                if (value != background && value != foreground)
                    ++antialiased;
            }
        }
        CHECK(changed > 30u);
        CHECK(antialiased > 0u);
    }

    size_t missing_accents = 0u;
    for (uint8_t icon = HIOS_GFX_ICON_GRID;
         icon <= HIOS_GFX_ICON_ACTIVITY; ++icon) {
        const int32_t x = 3 + (int32_t)(icon - 1u) * 36;
        hios_gfx_icon_palette_t palette;
        CHECK(hios_gfx_icon_palette_for_kind(
              icon, background, &palette) == HIOS_GFX_OK);
        CHECK(palette.accent != palette.foreground);
        CHECK(hios_gfx_icon_render_layered(
              &surface, x, 8, ICON_SIZE, icon, &palette) == HIOS_GFX_OK);
        size_t accent_pixels = 0u;
        for (int32_t py = 8; py < 8 + ICON_SIZE; ++py)
            for (int32_t px = x; px < x + ICON_SIZE; ++px)
                if (pixels[(size_t)py * WIDTH + (size_t)px] == palette.accent)
                    ++accent_pixels;
        if (accent_pixels == 0u) {
            fprintf(stderr, "ICON_ACCENT_MISSING kind=%u\\n", (unsigned)icon);
            ++missing_accents;
        }
    }
    CHECK(missing_accents == 0u);
    CHECK(hios_gfx_icon_palette_for_kind(
          HIOS_GFX_ICON_BROWSER, background, NULL) == HIOS_GFX_BAD_ARGUMENT);

    CHECK(hios_gfx_icon_render(
          &surface, 0, 0, 32, 0u, foreground, background) ==
          HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_icon_render(
          &surface, 0, 0, 15, HIOS_GFX_ICON_SEARCH,
          foreground, background) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_icon_render(
          &surface, 0, 0, 32, HIOS_GFX_ICON_SEARCH,
          UINT32_C(0x00112233), background) == HIOS_GFX_BAD_ARGUMENT);

    puts("HIOS_GFX_ICON_TESTS_PASSED");
    return 0;
}
