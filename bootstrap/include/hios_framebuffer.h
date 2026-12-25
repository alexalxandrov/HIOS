/* HIOS full-height GOP text-console geometry. SPDX-License-Identifier: MIT. */
#ifndef HIOS_FRAMEBUFFER_H
#define HIOS_FRAMEBUFFER_H

#include <stdint.h>

#define HIOS_FB_DEBUG_COLS 80u
#define HIOS_FB_DEBUG_MAX_ROWS 280u
#define HIOS_FB_DEBUG_GLYPH_SCALE 2u
#define HIOS_FB_DEBUG_CELL_WIDTH (6u * HIOS_FB_DEBUG_GLYPH_SCALE)
#define HIOS_FB_DEBUG_CHAR_HEIGHT (8u * HIOS_FB_DEBUG_GLYPH_SCALE)
#define HIOS_FB_DEBUG_TOP_PIXELS 8u
#define HIOS_FB_DEBUG_WIDTH_PIXELS (HIOS_FB_DEBUG_COLS * HIOS_FB_DEBUG_CELL_WIDTH)
#define HIOS_FB_DEBUG_MIN_HEIGHT_PIXELS (HIOS_FB_DEBUG_TOP_PIXELS + HIOS_FB_DEBUG_CHAR_HEIGHT)

#define HIOS_FB_PAGE_SIZE 4096u
#define HIOS_FB_MAX_FRAME_PAGES 4096u
#define HIOS_FB_PAGE_TABLE_SPAN_BYTES (UINT64_C(1) << 21)
#define HIOS_FB_VSPACE_SPAN_BYTES (UINT64_C(1) << 30)
#define HIOS_FB_PAGES_PER_PAGE_TABLE 512u
#define HIOS_FB_MAX_PAGE_TABLES (HIOS_FB_MAX_FRAME_PAGES / HIOS_FB_PAGES_PER_PAGE_TABLE)

typedef struct {
    uint64_t address;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
    uint8_t bpp;
    uint8_t type;
} hios_framebuffer_descriptor_t;

#define HIOS_FB_SCANOUT_MAX_WIDTH 1920u
#define HIOS_FB_SCANOUT_MAX_HEIGHT 1080u

typedef struct {
    uint64_t framebuffer_bytes;
    uint64_t required_bytes;
    uint64_t mapped_bytes;
    uint32_t page_count;
} hios_framebuffer_mapping_plan_t;

typedef enum {
    HIOS_FB_PLAN_OK = 0,
    HIOS_FB_PLAN_BAD_ARGUMENT = -1,
    HIOS_FB_PLAN_UNALIGNED_BASE = -2,
    HIOS_FB_PLAN_UNSUPPORTED_MODE = -3,
    HIOS_FB_PLAN_BAD_PITCH = -4,
    HIOS_FB_PLAN_ARITHMETIC_OVERFLOW = -5,
    HIOS_FB_PLAN_OUTSIDE_FRAMEBUFFER = -6,
    HIOS_FB_PLAN_EXCEEDS_MAPPING_LIMIT = -7
} hios_framebuffer_plan_status_t;

/*
 * Calculate the exact byte extent needed for the fixed-width console through
 * the final complete text row of the supplied framebuffer.
 */
hios_framebuffer_plan_status_t hios_framebuffer_plan_debug_mapping(
    const hios_framebuffer_descriptor_t *framebuffer,
    hios_framebuffer_mapping_plan_t *plan);

/*
 * Plan a complete 32-bpp GOP scanout mapping for the bounded Stage 1 desktop.
 * Unlike the diagnostic console plan, required_bytes covers every pixel row.
 */
hios_framebuffer_plan_status_t hios_framebuffer_plan_scanout_mapping(
    const hios_framebuffer_descriptor_t *framebuffer,
    hios_framebuffer_mapping_plan_t *plan);

#endif
