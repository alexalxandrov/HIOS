/* HIOS original dark wallpaper renderer tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_wallpaper.h"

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

static uint32_t opaque(uint32_t color)
{
    return (color >> 24) == 0xffu;
}

int main(void)
{
    uint32_t pixels[160u * 90u];
    hios_gfx_surface_t surface;
    for (size_t i = 0u; i < 160u * 90u; ++i)
        pixels[i] = UINT32_C(0xff080b10);
    CHECK(hios_gfx_surface_init(
          &surface, 160u, 90u, 160u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_wallpaper_render(
          &surface, &HIOS_GFX_WALLPAPER_DARK) == HIOS_GFX_OK);
    CHECK(pixels[0] != pixels[89u * 160u]);
    CHECK(pixels[60u * 160u + 20u] != pixels[60u * 160u + 140u]);
    CHECK(pixels[45u * 160u + 80u] != pixels[0]);
    CHECK(pixels[89u * 160u + 80u] != UINT32_C(0xff080b10));

    for (size_t i = 0u; i < 160u * 90u; ++i)
        CHECK(opaque(pixels[i]));

    uint32_t before[160u * 90u];
    memcpy(before, pixels, sizeof(pixels));
    hios_gfx_wallpaper_style_t invalid = HIOS_GFX_WALLPAPER_DARK;
    invalid.left_glow_strength = 129u;
    CHECK(hios_gfx_wallpaper_render(&surface, &invalid) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);

    invalid = HIOS_GFX_WALLPAPER_DARK;
    invalid.top_color = UINT32_C(0x7f101828);
    CHECK(hios_gfx_wallpaper_render(&surface, &invalid) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_wallpaper_render(&surface, NULL) == HIOS_GFX_BAD_ARGUMENT);

    puts("HIOS_GFX_WALLPAPER_TESTS_PASSED");
    printf("HIOS_GFX_WALLPAPER_CHECKS=%u\n", checks);
    return 0;
}
