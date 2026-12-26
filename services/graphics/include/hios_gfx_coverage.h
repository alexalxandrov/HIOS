/* HIOS bounded software coverage rasterizer. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_COVERAGE_H
#define HIOS_GFX_COVERAGE_H
#include "hios_graphics.h"
/* Deterministic 4x4 subpixel rounded rectangle; caller-owned off-screen surface. */
hios_gfx_status_t hios_gfx_draw_rounded_rect_aa(
    hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t width, int32_t height,
    uint32_t radius, uint32_t premultiplied_argb);
#endif
