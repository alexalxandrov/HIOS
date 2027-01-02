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

/* Reused for desktop output sizes; keep the buffer off the stack. */
static uint32_t resolution_pixels[1920u * 1080u];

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

    /* The atmospheric fields and ribbons must remain visually continuous. */
    uint32_t maximum_neighbor_delta = 0u;
    for (uint32_t y = 0u; y < 90u; ++y) {
        for (uint32_t x = 0u; x < 160u; ++x) {
            const uint32_t current = pixels[(size_t)y * 160u + x];
            if (x + 1u < 160u) {
                const uint32_t next = pixels[(size_t)y * 160u + x + 1u];
                uint32_t delta = 0u;
                for (uint32_t shift = 0u; shift <= 16u; shift += 8u) {
                    const uint32_t a = (current >> shift) & 0xffu;
                    const uint32_t b = (next >> shift) & 0xffu;
                    delta += a > b ? a - b : b - a;
                }
                if (delta > maximum_neighbor_delta)
                    maximum_neighbor_delta = delta;
            }
            if (y + 1u < 90u) {
                const uint32_t next = pixels[(size_t)(y + 1u) * 160u + x];
                uint32_t delta = 0u;
                for (uint32_t shift = 0u; shift <= 16u; shift += 8u) {
                    const uint32_t a = (current >> shift) & 0xffu;
                    const uint32_t b = (next >> shift) & 0xffu;
                    delta += a > b ? a - b : b - a;
                }
                if (delta > maximum_neighbor_delta)
                    maximum_neighbor_delta = delta;
            }
        }
    }
    CHECK(maximum_neighbor_delta <= 48u);

    uint32_t region_pixels[160u * 90u];
    for (size_t i = 0u; i < 160u * 90u; ++i)
        region_pixels[i] = UINT32_C(0xff080b10);
    hios_gfx_surface_t region_surface;
    CHECK(hios_gfx_surface_init(
          &region_surface, 160u, 90u, 160u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          region_pixels, sizeof(region_pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_wallpaper_render_region(
          &region_surface, &HIOS_GFX_WALLPAPER_DARK,
          23u, 17u, 61u, 29u) == HIOS_GFX_OK);
    for (uint32_t y = 0u; y < 90u; ++y) {
        for (uint32_t x = 0u; x < 160u; ++x) {
            const uint32_t actual = region_pixels[(size_t)y * 160u + x];
            if (x >= 23u && x < 84u && y >= 17u && y < 46u)
                CHECK(actual == pixels[(size_t)y * 160u + x]);
            else
                CHECK(actual == UINT32_C(0xff080b10));
        }
    }
    CHECK(hios_gfx_wallpaper_render_region(
          &region_surface, &HIOS_GFX_WALLPAPER_DARK,
          159u, 89u, 2u, 1u) == HIOS_GFX_BAD_GEOMETRY);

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

    /* Exercise the wallpaper at the three principal desktop GOP sizes. */
    static const uint32_t widths[] = { 1280u, 1600u, 1920u };
    static const uint32_t heights[] = { 800u, 900u, 1080u };
    for (size_t mode = 0u; mode < sizeof(widths) / sizeof(widths[0]); ++mode) {
        hios_gfx_surface_t resolution_surface;
        CHECK(hios_gfx_surface_init(
              &resolution_surface, widths[mode], heights[mode], widths[mode],
              HIOS_GFX_ARGB8888_PREMULTIPLIED, resolution_pixels,
              sizeof(resolution_pixels)) == HIOS_GFX_OK);
        CHECK(hios_gfx_wallpaper_render(
              &resolution_surface, &HIOS_GFX_WALLPAPER_DARK) == HIOS_GFX_OK);
        int all_pixels_opaque = 1;
        const size_t pixel_count = (size_t)widths[mode] * heights[mode];
        for (size_t i = 0u; i < pixel_count; ++i) {
            if (!opaque(resolution_pixels[i])) {
                all_pixels_opaque = 0;
                break;
            }
        }
        CHECK(all_pixels_opaque);
        CHECK(resolution_pixels[0] !=
              resolution_pixels[(size_t)(heights[mode] - 1u) * widths[mode]]);
        CHECK(resolution_pixels[pixel_count / 2u] != resolution_pixels[0]);
    }

    puts("HIOS_GFX_WALLPAPER_TESTS_PASSED");
    printf("HIOS_GFX_WALLPAPER_CHECKS=%u\n", checks);
    return 0;
}
