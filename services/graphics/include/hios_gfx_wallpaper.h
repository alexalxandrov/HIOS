/* HIOS original dark desktop wallpaper renderer. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_WALLPAPER_H
#define HIOS_GFX_WALLPAPER_H

#include "hios_graphics.h"
#include "hios_gfx_theme.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t top_color;
    uint32_t middle_color;
    uint32_t bottom_color;
    uint32_t left_glow_color;
    uint32_t right_glow_color;
    uint32_t horizon_glow_color;
    uint32_t upper_wave_color;
    uint32_t lower_wave_color;
    uint32_t wave_highlight_color;
    uint16_t left_glow_strength;
    uint16_t right_glow_strength;
    uint16_t horizon_glow_strength;
    uint16_t upper_wave_strength;
    uint16_t lower_wave_strength;
    uint16_t highlight_strength;
    uint16_t reserved;
} hios_gfx_wallpaper_style_t;

/* Original HIOS dark wallpaper: gradient, soft light fields and layered arcs. */
extern const hios_gfx_wallpaper_style_t HIOS_GFX_WALLPAPER_DARK;

hios_gfx_status_t hios_gfx_wallpaper_render(
    hios_gfx_surface_t *surface,
    const hios_gfx_wallpaper_style_t *style);

/* Recompose an in-bounds rectangle using coordinates from the full surface. */
hios_gfx_status_t hios_gfx_wallpaper_render_region(
    hios_gfx_surface_t *surface,
    const hios_gfx_wallpaper_style_t *style,
    uint32_t x, uint32_t y, uint32_t width, uint32_t height);

#ifdef __cplusplus
}
#endif
#endif
