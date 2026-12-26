/* HIOS isolated display-service contract. SPDX-License-Identifier: MIT. */
#ifndef HIOS_DISPLAY_SERVICE_H
#define HIOS_DISPLAY_SERVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hios_graphics.h"

#define HIOS_DISPLAY_PAGE_BYTES 4096u
#define HIOS_DISPLAY_MAX_DIMENSION 4096u
#define HIOS_DISPLAY_MAX_PIXELS 16777216u
#define HIOS_DISPLAY_MAX_FRAMEBUFFER_BYTES 67108864u

#define HIOS_DISPLAY_PIXEL_RGBX8888 1u
#define HIOS_DISPLAY_PIXEL_BGRX8888 2u
#define HIOS_DISPLAY_PIXEL_RGB565_LE 3u

typedef enum {
    HIOS_DISPLAY_OK = 0,
    HIOS_DISPLAY_BAD_ARGUMENT = -1,
    HIOS_DISPLAY_BAD_DIMENSIONS = -2,
    HIOS_DISPLAY_UNSUPPORTED_FORMAT = -3,
    HIOS_DISPLAY_BAD_STRIDE = -4,
    HIOS_DISPLAY_BAD_LENGTH = -5,
    HIOS_DISPLAY_BAD_ALIGNMENT = -6,
    HIOS_DISPLAY_OVERFLOW = -7,
    HIOS_DISPLAY_OUT_OF_BOUNDS = -8,
    HIOS_DISPLAY_RENDER_FAILED = -9,
    HIOS_DISPLAY_BAD_COLOR = -10
} hios_display_status_t;

/*
 * Immutable mode descriptor copied from validated firmware metadata.
 * physical_base is a physical address, never a process virtual pointer.
 * framebuffer_bytes is the exact pitch * height span; mapping_bytes is
 * computed by the validator and page-rounded for capability mapping.
 */
typedef struct {
    uint64_t physical_base;
    uint64_t framebuffer_bytes;
    uint32_t width;
    uint32_t height;
    uint32_t stride_bytes;
    uint32_t pixel_format;
} hios_display_mode_t;

typedef struct {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
} hios_display_rect_t;

typedef struct {
    uint64_t mapping_bytes;
    uint32_t bytes_per_pixel;
} hios_display_validation_t;

hios_display_status_t hios_display_validate_mode(
    const hios_display_mode_t *mode,
    hios_display_validation_t *validation);

hios_display_status_t hios_display_validate_rect(
    const hios_display_mode_t *mode,
    const hios_display_rect_t *rect);

hios_display_status_t hios_display_present(
    const hios_display_mode_t *mode,
    const hios_gfx_surface_t *source,
    void *mapped_framebuffer,
    size_t mapped_bytes,
    uint32_t background);

/*
 * Validate a surface already rendered directly into the one mapped GOP
 * scanout region. No copy is performed. Stage 1 uses this only after reducing
 * every visible pixel to equal RGB channels and clearing the reserved byte,
 * because the current seL4 BootInfo record omits GOP channel masks.
 */
hios_display_status_t hios_display_present_direct(
    const hios_display_mode_t *mode,
    const hios_gfx_surface_t *source,
    const void *mapped_framebuffer,
    size_t mapped_bytes);

const char *hios_display_status_string(hios_display_status_t status);

#endif
