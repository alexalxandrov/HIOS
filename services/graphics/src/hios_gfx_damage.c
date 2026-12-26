/* HIOS bounded graphics damage tracking. SPDX-License-Identifier: MIT. */
#include "hios_gfx_damage.h"

#include <string.h>

static int damage_valid(const hios_gfx_damage_t *damage)
{
    return damage != NULL && damage->magic == HIOS_GFX_DAMAGE_MAGIC &&
           damage->width != 0u && damage->height != 0u &&
           damage->width <= HIOS_GFX_MAX_DIMENSION &&
           damage->height <= HIOS_GFX_MAX_DIMENSION &&
           damage->count <= HIOS_GFX_DAMAGE_MAX_RECTS;
}

static int ranges_overlap(const void *a_ptr, size_t a_bytes,
                          const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr;
    const uintptr_t b = (uintptr_t)b_ptr;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static int rects_touch(const hios_gfx_damage_rect_t *a,
                       const hios_gfx_damage_rect_t *b)
{
    const int64_t ar = (int64_t)a->x + a->width;
    const int64_t ab = (int64_t)a->y + a->height;
    const int64_t br = (int64_t)b->x + b->width;
    const int64_t bb = (int64_t)b->y + b->height;
    return (int64_t)a->x <= br && (int64_t)b->x <= ar &&
           (int64_t)a->y <= bb && (int64_t)b->y <= ab;
}

static void rect_union(hios_gfx_damage_rect_t *a,
                       const hios_gfx_damage_rect_t *b)
{
    const int64_t left = a->x < b->x ? a->x : b->x;
    const int64_t top = a->y < b->y ? a->y : b->y;
    const int64_t ar = (int64_t)a->x + a->width;
    const int64_t br = (int64_t)b->x + b->width;
    const int64_t ab = (int64_t)a->y + a->height;
    const int64_t bb = (int64_t)b->y + b->height;
    const int64_t right = ar > br ? ar : br;
    const int64_t bottom = ab > bb ? ab : bb;
    a->x = (int32_t)left;
    a->y = (int32_t)top;
    a->width = (uint32_t)(right - left);
    a->height = (uint32_t)(bottom - top);
}

static void damage_full_surface(hios_gfx_damage_t *damage)
{
    damage->count = 1u;
    damage->rects[0] = (hios_gfx_damage_rect_t){
        0, 0, damage->width, damage->height
    };
}

hios_gfx_status_t hios_gfx_damage_init(
    hios_gfx_damage_t *damage, uint32_t width, uint32_t height)
{
    if (damage == NULL) return HIOS_GFX_BAD_ARGUMENT;
    if (width == 0u || height == 0u ||
        width > HIOS_GFX_MAX_DIMENSION ||
        height > HIOS_GFX_MAX_DIMENSION)
        return HIOS_GFX_BAD_GEOMETRY;
    memset(damage, 0, sizeof(*damage));
    damage->magic = HIOS_GFX_DAMAGE_MAGIC;
    damage->width = width;
    damage->height = height;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_damage_add(
    hios_gfx_damage_t *damage, int32_t x, int32_t y,
    int32_t width, int32_t height)
{
    if (!damage_valid(damage)) return HIOS_GFX_BAD_ARGUMENT;
    if (width < 0 || height < 0) return HIOS_GFX_BAD_GEOMETRY;
    if (width == 0 || height == 0) return HIOS_GFX_OK;

    int64_t left = x < 0 ? 0 : x;
    int64_t top = y < 0 ? 0 : y;
    int64_t right = (int64_t)x + width;
    int64_t bottom = (int64_t)y + height;
    if (right > damage->width) right = damage->width;
    if (bottom > damage->height) bottom = damage->height;
    if (left >= right || top >= bottom) return HIOS_GFX_OK;

    hios_gfx_damage_rect_t candidate = {
        (int32_t)left, (int32_t)top,
        (uint32_t)(right - left), (uint32_t)(bottom - top)
    };

    /* Coalesce transitively: a union may now touch an earlier rectangle. */
    for (uint32_t i = 0u; i < damage->count;) {
        if (!rects_touch(&candidate, &damage->rects[i])) {
            ++i;
            continue;
        }
        rect_union(&candidate, &damage->rects[i]);
        for (uint32_t j = i + 1u; j < damage->count; ++j)
            damage->rects[j - 1u] = damage->rects[j];
        --damage->count;
        i = 0u;
    }

    if (damage->count == HIOS_GFX_DAMAGE_MAX_RECTS) {
        damage_full_surface(damage);
        return HIOS_GFX_OK;
    }
    damage->rects[damage->count++] = candidate;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_damage_snapshot(
    const hios_gfx_damage_t *damage,
    hios_gfx_damage_rect_t *rects, size_t capacity, size_t *rect_count)
{
    if (!damage_valid(damage) || rect_count == NULL ||
        (capacity != 0u && rects == NULL) ||
        capacity > SIZE_MAX / sizeof(*rects) ||
        ranges_overlap(damage, sizeof(*damage), rect_count, sizeof(*rect_count)) ||
        (capacity != 0u && ranges_overlap(
            damage, sizeof(*damage), rects, capacity * sizeof(*rects))) ||
        (capacity != 0u && ranges_overlap(
            rect_count, sizeof(*rect_count), rects, capacity * sizeof(*rects))))
        return HIOS_GFX_BAD_ARGUMENT;

    if (capacity < damage->count) {
        *rect_count = damage->count;
        return HIOS_GFX_BUFFER_TOO_SMALL;
    }
    if (damage->count != 0u)
        memcpy(rects, damage->rects, damage->count * sizeof(*rects));
    *rect_count = damage->count;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_damage_clear(hios_gfx_damage_t *damage)
{
    if (!damage_valid(damage)) return HIOS_GFX_BAD_ARGUMENT;
    memset(damage->rects, 0, sizeof(damage->rects));
    damage->count = 0u;
    return HIOS_GFX_OK;
}


hios_gfx_status_t hios_gfx_compositor_compose_damage(
    hios_gfx_compositor_t *compositor,
    const hios_gfx_damage_t *damage, uint32_t background)
{
    if (compositor == NULL || compositor->target == NULL ||
        !damage_valid(damage))
        return HIOS_GFX_BAD_ARGUMENT;
    if (compositor->target->width != damage->width ||
        compositor->target->height != damage->height)
        return HIOS_GFX_BAD_GEOMETRY;

    hios_gfx_damage_rect_t rects[HIOS_GFX_DAMAGE_MAX_RECTS];
    size_t count = 0u;
    hios_gfx_status_t status = hios_gfx_damage_snapshot(
        damage, rects, HIOS_GFX_DAMAGE_MAX_RECTS, &count);
    if (status != HIOS_GFX_OK) return status;

    for (size_t i = 0u; i < count; ++i) {
        status = hios_gfx_compositor_compose_region(
            compositor, rects[i].x, rects[i].y,
            (int32_t)rects[i].width, (int32_t)rects[i].height,
            background);
        if (status != HIOS_GFX_OK) return status;
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_compositor_compose_damage_with_background(
    hios_gfx_compositor_t *compositor,
    const hios_gfx_damage_t *damage,
    const hios_gfx_surface_t *background_surface)
{
    if (compositor == NULL || compositor->target == NULL ||
        !damage_valid(damage) || background_surface == NULL)
        return HIOS_GFX_BAD_ARGUMENT;
    if (compositor->target->width != damage->width ||
        compositor->target->height != damage->height ||
        background_surface->width != damage->width ||
        background_surface->height != damage->height)
        return HIOS_GFX_BAD_GEOMETRY;

    hios_gfx_damage_rect_t rects[HIOS_GFX_DAMAGE_MAX_RECTS];
    size_t count = 0u;
    hios_gfx_status_t status = hios_gfx_damage_snapshot(
        damage, rects, HIOS_GFX_DAMAGE_MAX_RECTS, &count);
    if (status != HIOS_GFX_OK) return status;

    for (size_t i = 0u; i < count; ++i) {
        status = hios_gfx_compositor_compose_region_with_background(
            compositor, rects[i].x, rects[i].y,
            (int32_t)rects[i].width, (int32_t)rects[i].height,
            background_surface);
        if (status != HIOS_GFX_OK) return status;
    }
    return HIOS_GFX_OK;
}
