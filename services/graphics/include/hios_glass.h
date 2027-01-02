/* HIOS dark Liquid Glass material primitives. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GLASS_H
#define HIOS_GLASS_H

#include "hios_gfx_theme.h"
#include "hios_graphics.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_GLASS_MAX_BLUR_RADIUS 16u
#define HIOS_GFX_GLASS_DARK_ONLY HIOS_GFX_THEME_DARK_ONLY

typedef struct {
    uint32_t tint;          /* premultiplied ARGB; dark surface tint */
    uint32_t border;        /* premultiplied ARGB; thin edge */
    uint32_t reflection;    /* premultiplied ARGB; subtle top reflection */
    uint16_t corner_radius;
    uint16_t reflection_height;
    uint8_t blur_radius;
    uint8_t reserved[3];
} hios_gfx_glass_style_t;

/* One system-wide dark material. There is deliberately no light counterpart. */
extern const hios_gfx_glass_style_t HIOS_GFX_GLASS_DARK_PANEL;

/*
 * Bounded separable box blur over a clipped rectangle. The output rectangle is
 * blurred in place; samples are taken from the surrounding surface so the
 * panel edge does not become a hard blur boundary. A streaming row ring
 * bounds scratch to clipped_width × min(surface_height, 2×radius+1) pixels,
 * independent of panel height. workspace is caller-owned, 4-byte aligned,
 * must not overlap the surface, and needs hios_gfx_blur_workspace_bytes().
 */
size_t hios_gfx_blur_workspace_bytes(const hios_gfx_surface_t *surface,
                                    int32_t x, int32_t y,
                                    int32_t width, int32_t height,
                                    uint32_t radius);

hios_gfx_status_t hios_gfx_blur_rect(hios_gfx_surface_t *surface,
                                     int32_t x, int32_t y,
                                     int32_t width, int32_t height,
                                     uint32_t radius,
                                     void *workspace,
                                     size_t workspace_bytes);

/*
 * Draws an independently styled dark glass panel: backdrop blur, dark tint,
 * clipped rounded corners, one-pixel border and a bounded top reflection.
 * The operation is software-only and uses no physical address, GPU or device
 * authority. A performance fallback can use blur_radius=0 and opaque tint.
 */
hios_gfx_status_t hios_gfx_draw_glass_panel(
    hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t width, int32_t height,
    const hios_gfx_glass_style_t *style,
    void *workspace, size_t workspace_bytes);

#ifdef __cplusplus
}
#endif
#endif
