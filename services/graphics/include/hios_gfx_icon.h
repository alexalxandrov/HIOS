/* Shared HIOS vector icon renderer. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_ICON_H
#define HIOS_GFX_ICON_H

#include "hios_graphics.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HIOS_GFX_ICON_GRID = 1,
    HIOS_GFX_ICON_BROWSER = 2,
    HIOS_GFX_ICON_TERMINAL = 3,
    HIOS_GFX_ICON_FILES = 4,
    HIOS_GFX_ICON_SETTINGS = 5,
    HIOS_GFX_ICON_TRASH = 6,
    HIOS_GFX_ICON_SEARCH = 7,
    HIOS_GFX_ICON_ACTIVITY = 8
} hios_gfx_icon_kind_t;

typedef struct {
    uint32_t foreground;
    uint32_t cutout;
    uint32_t accent;
} hios_gfx_icon_palette_t;

/* Returns a deterministic per-icon palette in premultiplied ARGB. */
hios_gfx_status_t hios_gfx_icon_palette_for_kind(
    uint8_t icon_kind, uint32_t cutout,
    hios_gfx_icon_palette_t *palette_out);

/* Draws the base glyph and a restrained specular accent layer. */
hios_gfx_status_t hios_gfx_icon_render_layered(
    hios_gfx_surface_t *surface, int32_t x, int32_t y, int32_t size,
    uint8_t icon_kind, const hios_gfx_icon_palette_t *palette);

/*
 * Draw one original HIOS vector glyph into an existing tile. Foreground and
 * background colors are premultiplied ARGB; background is used for cut-outs.
 * Rasterization is CPU-only, antialiased and uses bounded stack scratch.
 */
hios_gfx_status_t hios_gfx_icon_render(
    hios_gfx_surface_t *surface, int32_t x, int32_t y, int32_t size,
    uint8_t icon_kind, uint32_t foreground, uint32_t background);

#ifdef __cplusplus
}
#endif

#endif
