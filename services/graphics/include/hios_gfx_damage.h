/* HIOS bounded graphics damage tracking. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_DAMAGE_H
#define HIOS_GFX_DAMAGE_H

#include "hios_graphics.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_GFX_DAMAGE_MAX_RECTS 32u
#define HIOS_GFX_DAMAGE_MAGIC UINT32_C(0x4847444d)

typedef struct {
    int32_t x;
    int32_t y;
    uint32_t width;
    uint32_t height;
} hios_gfx_damage_rect_t;

/*
 * Fixed-capacity damage accumulator. Rectangles are clipped to the configured
 * surface and overlapping or edge-adjacent rectangles are coalesced. If the
 * bounded list fills, it degrades to one full-surface rectangle.
 *
 * The caller serializes access. No allocation, timer, framebuffer or device
 * authority is used here; a display service may consume snapshots at its own
 * frame boundary.
 */
typedef struct {
    uint32_t magic;
    uint32_t width;
    uint32_t height;
    uint32_t count;
    hios_gfx_damage_rect_t rects[HIOS_GFX_DAMAGE_MAX_RECTS];
} hios_gfx_damage_t;

hios_gfx_status_t hios_gfx_damage_init(
    hios_gfx_damage_t *damage, uint32_t width, uint32_t height);

hios_gfx_status_t hios_gfx_damage_add(
    hios_gfx_damage_t *damage, int32_t x, int32_t y,
    int32_t width, int32_t height);

/*
 * Copy the current batch without clearing it. On BUFFER_TOO_SMALL,
 * *rect_count receives the required number and the output remains untouched.
 */
hios_gfx_status_t hios_gfx_damage_snapshot(
    const hios_gfx_damage_t *damage,
    hios_gfx_damage_rect_t *rects, size_t capacity, size_t *rect_count);

/* Clear the current batch after the consumer has successfully presented it. */
hios_gfx_status_t hios_gfx_damage_clear(hios_gfx_damage_t *damage);

/*
 * Recompose only the current damage batch. The tracker is not cleared: the
 * caller clears it only after the resulting frame has been presented.
 */
hios_gfx_status_t hios_gfx_compositor_compose_damage(
    hios_gfx_compositor_t *compositor,
    const hios_gfx_damage_t *damage, uint32_t background);

/* Recompose damaged regions from a caller-owned wallpaper/background surface. */
hios_gfx_status_t hios_gfx_compositor_compose_damage_with_background(
    hios_gfx_compositor_t *compositor,
    const hios_gfx_damage_t *damage,
    const hios_gfx_surface_t *background_surface);

#ifdef __cplusplus
}
#endif
#endif
