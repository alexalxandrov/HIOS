/* Bounded GOP debug-surface geometry. SPDX-License-Identifier: MIT. */
#include "hios_framebuffer.h"

#include <stddef.h>

hios_framebuffer_plan_status_t hios_framebuffer_plan_debug_mapping(
    const hios_framebuffer_descriptor_t *fb,
    hios_framebuffer_mapping_plan_t *plan)
{
    if (fb == 0 || plan == 0) {
        return HIOS_FB_PLAN_BAD_ARGUMENT;
    }

    plan->framebuffer_bytes = 0;
    plan->required_bytes = 0;
    plan->mapped_bytes = 0;
    plan->page_count = 0;

    if (fb->address == 0 || (fb->address & (HIOS_FB_PAGE_SIZE - 1u)) != 0) {
        return HIOS_FB_PLAN_UNALIGNED_BASE;
    }
    if (fb->type != 1u || fb->bpp != 32u ||
        fb->width < HIOS_FB_DEBUG_WIDTH_PIXELS ||
        fb->height < HIOS_FB_DEBUG_MIN_HEIGHT_PIXELS) {
        return HIOS_FB_PLAN_UNSUPPORTED_MODE;
    }

    const uint64_t minimum_pitch = (uint64_t)fb->width * sizeof(uint32_t);
    if ((fb->pitch & (sizeof(uint32_t) - 1u)) != 0 ||
        (uint64_t)fb->pitch < minimum_pitch) {
        return HIOS_FB_PLAN_BAD_PITCH;
    }

    const uint64_t full_bytes = (uint64_t)fb->pitch * (uint64_t)fb->height;
    const uint64_t preceding_rows =
        (uint64_t)(fb->height - 1u) * fb->pitch;
    const uint64_t rendered_row_bytes =
        (uint64_t)HIOS_FB_DEBUG_WIDTH_PIXELS * sizeof(uint32_t);
    if (preceding_rows > UINT64_MAX - rendered_row_bytes) {
        return HIOS_FB_PLAN_ARITHMETIC_OVERFLOW;
    }
    const uint64_t required_bytes = preceding_rows + rendered_row_bytes;

    if (required_bytes > full_bytes) {
        return HIOS_FB_PLAN_OUTSIDE_FRAMEBUFFER;
    }
    if (required_bytes > UINT64_MAX - (HIOS_FB_PAGE_SIZE - 1u)) {
        return HIOS_FB_PLAN_ARITHMETIC_OVERFLOW;
    }

    const uint64_t mapped_bytes =
        (required_bytes + HIOS_FB_PAGE_SIZE - 1u) &
        ~((uint64_t)HIOS_FB_PAGE_SIZE - 1u);
    if (fb->address > UINT64_MAX - mapped_bytes) {
        return HIOS_FB_PLAN_ARITHMETIC_OVERFLOW;
    }

    const uint64_t page_count = mapped_bytes / HIOS_FB_PAGE_SIZE;
    if (mapped_bytes > HIOS_FB_VSPACE_SPAN_BYTES ||
        page_count == 0 || page_count > HIOS_FB_MAX_FRAME_PAGES ||
        page_count > UINT32_MAX) {
        return HIOS_FB_PLAN_EXCEEDS_MAPPING_LIMIT;
    }

    plan->framebuffer_bytes = full_bytes;
    plan->required_bytes = required_bytes;
    plan->mapped_bytes = mapped_bytes;
    plan->page_count = (uint32_t)page_count;
    return HIOS_FB_PLAN_OK;
}

hios_framebuffer_plan_status_t hios_framebuffer_plan_scanout_mapping(
    const hios_framebuffer_descriptor_t *fb,
    hios_framebuffer_mapping_plan_t *plan)
{
    if (fb == NULL || plan == NULL) return HIOS_FB_PLAN_BAD_ARGUMENT;

    plan->framebuffer_bytes = 0u;
    plan->required_bytes = 0u;
    plan->mapped_bytes = 0u;
    plan->page_count = 0u;

    if (fb->address == 0u ||
        (fb->address & (HIOS_FB_PAGE_SIZE - 1u)) != 0u)
        return HIOS_FB_PLAN_UNALIGNED_BASE;

    if (fb->type != 1u || fb->bpp != 32u ||
        fb->width < 800u || fb->height < 600u ||
        fb->width > HIOS_FB_SCANOUT_MAX_WIDTH ||
        fb->height > HIOS_FB_SCANOUT_MAX_HEIGHT)
        return HIOS_FB_PLAN_UNSUPPORTED_MODE;

    const uint64_t minimum_pitch = (uint64_t)fb->width * sizeof(uint32_t);
    if ((fb->pitch & (sizeof(uint32_t) - 1u)) != 0u ||
        (uint64_t)fb->pitch < minimum_pitch)
        return HIOS_FB_PLAN_BAD_PITCH;

    if (fb->height != 0u &&
        (uint64_t)fb->pitch > UINT64_MAX / (uint64_t)fb->height)
        return HIOS_FB_PLAN_ARITHMETIC_OVERFLOW;
    const uint64_t full_bytes = (uint64_t)fb->pitch * fb->height;
    if (full_bytes == 0u ||
        full_bytes > HIOS_FB_VSPACE_SPAN_BYTES ||
        full_bytes > UINT64_MAX - (HIOS_FB_PAGE_SIZE - 1u))
        return HIOS_FB_PLAN_EXCEEDS_MAPPING_LIMIT;

    const uint64_t mapped_bytes =
        (full_bytes + HIOS_FB_PAGE_SIZE - 1u) &
        ~((uint64_t)HIOS_FB_PAGE_SIZE - 1u);
    if (fb->address > UINT64_MAX - mapped_bytes)
        return HIOS_FB_PLAN_ARITHMETIC_OVERFLOW;

    const uint64_t page_count = mapped_bytes / HIOS_FB_PAGE_SIZE;
    if (page_count == 0u || page_count > HIOS_FB_MAX_FRAME_PAGES ||
        page_count > UINT32_MAX)
        return HIOS_FB_PLAN_EXCEEDS_MAPPING_LIMIT;

    plan->framebuffer_bytes = full_bytes;
    plan->required_bytes = full_bytes;
    plan->mapped_bytes = mapped_bytes;
    plan->page_count = (uint32_t)page_count;
    return HIOS_FB_PLAN_OK;
}
