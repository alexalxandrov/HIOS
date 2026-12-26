/* HIOS isolated display-service contract. SPDX-License-Identifier: MIT. */
#include "hios_display_service.h"

static bool add_u64(uint64_t a, uint64_t b, uint64_t *out)
{
    if (out == NULL || a > UINT64_MAX - b) return false;
    *out = a + b;
    return true;
}

static bool multiply_u64(uint64_t a, uint64_t b, uint64_t *out)
{
    if (out == NULL || (a != 0u && b > UINT64_MAX / a)) return false;
    *out = a * b;
    return true;
}

static bool round_up_page(uint64_t value, uint64_t *out)
{
    uint64_t adjusted;
    if (!add_u64(value, HIOS_DISPLAY_PAGE_BYTES - 1u, &adjusted))
        return false;
    *out = adjusted & ~((uint64_t)HIOS_DISPLAY_PAGE_BYTES - 1u);
    return true;
}

hios_display_status_t hios_display_validate_mode(
    const hios_display_mode_t *mode,
    hios_display_validation_t *validation)
{
    uint32_t bytes_per_pixel;
    uint64_t pixels;
    uint64_t minimum_stride;
    uint64_t required_bytes;
    uint64_t mapping_bytes;
    uint64_t physical_end;

    if (mode == NULL || validation == NULL)
        return HIOS_DISPLAY_BAD_ARGUMENT;

    validation->mapping_bytes = 0u;
    validation->bytes_per_pixel = 0u;

    if (mode->width == 0u || mode->height == 0u ||
        mode->width > HIOS_DISPLAY_MAX_DIMENSION ||
        mode->height > HIOS_DISPLAY_MAX_DIMENSION)
        return HIOS_DISPLAY_BAD_DIMENSIONS;

    if (!multiply_u64(mode->width, mode->height, &pixels) ||
        pixels > HIOS_DISPLAY_MAX_PIXELS)
        return HIOS_DISPLAY_BAD_DIMENSIONS;

    switch (mode->pixel_format) {
    case HIOS_DISPLAY_PIXEL_RGBX8888:
    case HIOS_DISPLAY_PIXEL_BGRX8888:
        bytes_per_pixel = 4u;
        break;
    case HIOS_DISPLAY_PIXEL_RGB565_LE:
        bytes_per_pixel = 2u;
        break;
    default:
        return HIOS_DISPLAY_UNSUPPORTED_FORMAT;
    }

    if (mode->physical_base == 0u ||
        (mode->physical_base & (HIOS_DISPLAY_PAGE_BYTES - 1u)) != 0u)
        return HIOS_DISPLAY_BAD_ALIGNMENT;

    if (!multiply_u64(mode->width, bytes_per_pixel, &minimum_stride))
        return HIOS_DISPLAY_OVERFLOW;
    if (mode->stride_bytes < minimum_stride ||
        mode->stride_bytes % bytes_per_pixel != 0u)
        return HIOS_DISPLAY_BAD_STRIDE;

    if (!multiply_u64(mode->stride_bytes, mode->height, &required_bytes))
        return HIOS_DISPLAY_OVERFLOW;
    if (required_bytes == 0u ||
        required_bytes > HIOS_DISPLAY_MAX_FRAMEBUFFER_BYTES ||
        mode->framebuffer_bytes != required_bytes)
        return HIOS_DISPLAY_BAD_LENGTH;

    if (!round_up_page(required_bytes, &mapping_bytes) ||
        mapping_bytes > HIOS_DISPLAY_MAX_FRAMEBUFFER_BYTES +
            HIOS_DISPLAY_PAGE_BYTES)
        return HIOS_DISPLAY_OVERFLOW;
    if (!add_u64(mode->physical_base, mapping_bytes, &physical_end))
        return HIOS_DISPLAY_OVERFLOW;
    (void)physical_end;

    validation->mapping_bytes = mapping_bytes;
    validation->bytes_per_pixel = bytes_per_pixel;
    return HIOS_DISPLAY_OK;
}

hios_display_status_t hios_display_validate_rect(
    const hios_display_mode_t *mode,
    const hios_display_rect_t *rect)
{
    hios_display_validation_t validation;
    uint64_t right;
    uint64_t bottom;
    hios_display_status_t status;

    if (rect == NULL) return HIOS_DISPLAY_BAD_ARGUMENT;
    status = hios_display_validate_mode(mode, &validation);
    if (status != HIOS_DISPLAY_OK) return status;
    if (rect->width == 0u || rect->height == 0u)
        return HIOS_DISPLAY_BAD_DIMENSIONS;
    if (!add_u64(rect->x, rect->width, &right) ||
        !add_u64(rect->y, rect->height, &bottom))
        return HIOS_DISPLAY_OVERFLOW;
    if (right > mode->width || bottom > mode->height)
        return HIOS_DISPLAY_OUT_OF_BOUNDS;
    return HIOS_DISPLAY_OK;
}

hios_display_status_t hios_display_present(
    const hios_display_mode_t *mode,
    const hios_gfx_surface_t *source,
    void *mapped_framebuffer,
    size_t mapped_bytes,
    uint32_t background)
{
    hios_display_validation_t validation;
    hios_display_status_t status;

    if (source == NULL || mapped_framebuffer == NULL)
        return HIOS_DISPLAY_BAD_ARGUMENT;
    status = hios_display_validate_mode(mode, &validation);
    if (status != HIOS_DISPLAY_OK) return status;
    if ((uint64_t)mapped_bytes != validation.mapping_bytes)
        return HIOS_DISPLAY_BAD_LENGTH;
    if (source->width != mode->width || source->height != mode->height)
        return HIOS_DISPLAY_BAD_DIMENSIONS;

    uint32_t scanout_format;
    switch (mode->pixel_format) {
    case HIOS_DISPLAY_PIXEL_RGBX8888:
        scanout_format = HIOS_GFX_SCANOUT_RGBX8888;
        break;
    case HIOS_DISPLAY_PIXEL_BGRX8888:
        scanout_format = HIOS_GFX_SCANOUT_BGRX8888;
        break;
    case HIOS_DISPLAY_PIXEL_RGB565_LE:
        scanout_format = HIOS_GFX_SCANOUT_RGB565_LE;
        break;
    default:
        return HIOS_DISPLAY_UNSUPPORTED_FORMAT;
    }

    const hios_gfx_scanout_t scanout = {
        .width = mode->width,
        .height = mode->height,
        .stride_bytes = mode->stride_bytes,
        .format = scanout_format,
        .buffer = mapped_framebuffer,
        .buffer_bytes = mapped_bytes
    };
    if (hios_gfx_present(source, &scanout, background) != HIOS_GFX_OK)
        return HIOS_DISPLAY_RENDER_FAILED;
    return HIOS_DISPLAY_OK;
}

hios_display_status_t hios_display_present_direct(
    const hios_display_mode_t *mode,
    const hios_gfx_surface_t *source,
    const void *mapped_framebuffer,
    size_t mapped_bytes)
{
    hios_display_validation_t validation;
    if (source == NULL || mapped_framebuffer == NULL)
        return HIOS_DISPLAY_BAD_ARGUMENT;

    hios_display_status_t status = hios_display_validate_mode(mode, &validation);
    if (status != HIOS_DISPLAY_OK) return status;

    if (mode->pixel_format != HIOS_DISPLAY_PIXEL_RGBX8888 &&
        mode->pixel_format != HIOS_DISPLAY_PIXEL_BGRX8888)
        return HIOS_DISPLAY_UNSUPPORTED_FORMAT;
    if ((uint64_t)mapped_bytes != validation.mapping_bytes ||
        (uint64_t)source->buffer_bytes < validation.mapping_bytes)
        return HIOS_DISPLAY_BAD_LENGTH;
    if (source->pixels != mapped_framebuffer)
        return HIOS_DISPLAY_BAD_ARGUMENT;
    if (source->width != mode->width || source->height != mode->height)
        return HIOS_DISPLAY_BAD_DIMENSIONS;
    if (source->format != HIOS_GFX_ARGB8888_PREMULTIPLIED ||
        source->stride_pixels > UINT32_MAX / sizeof(uint32_t) ||
        source->stride_pixels * sizeof(uint32_t) != mode->stride_bytes)
        return HIOS_DISPLAY_BAD_STRIDE;

    /*
     * The mapped scanout is also the software composition target. Require
     * equal R/G/B and X=0 for every visible pixel, so unknown channel masks
     * cannot change the displayed hue or expose an uninitialised X byte.
     */
    for (uint32_t y = 0u; y < source->height; ++y) {
        const uint32_t *row =
            source->pixels + (size_t)y * source->stride_pixels;
        for (uint32_t x = 0u; x < source->width; ++x) {
            const uint32_t pixel = row[x];
            const uint32_t red = (pixel >> 16) & 0xffu;
            const uint32_t green = (pixel >> 8) & 0xffu;
            const uint32_t blue = pixel & 0xffu;
            const uint32_t reserved = pixel >> 24;
            if (red != green || green != blue || reserved != 0u)
                return HIOS_DISPLAY_BAD_COLOR;
        }
    }
    return HIOS_DISPLAY_OK;
}

const char *hios_display_status_string(hios_display_status_t status)
{
    switch (status) {
    case HIOS_DISPLAY_OK: return "ok";
    case HIOS_DISPLAY_BAD_ARGUMENT: return "bad_argument";
    case HIOS_DISPLAY_BAD_DIMENSIONS: return "bad_dimensions";
    case HIOS_DISPLAY_UNSUPPORTED_FORMAT: return "unsupported_format";
    case HIOS_DISPLAY_BAD_STRIDE: return "bad_stride";
    case HIOS_DISPLAY_BAD_LENGTH: return "bad_length";
    case HIOS_DISPLAY_BAD_ALIGNMENT: return "bad_alignment";
    case HIOS_DISPLAY_OVERFLOW: return "overflow";
    case HIOS_DISPLAY_OUT_OF_BOUNDS: return "out_of_bounds";
    case HIOS_DISPLAY_RENDER_FAILED: return "render_failed";
    case HIOS_DISPLAY_BAD_COLOR: return "bad_color";
    default: return "unknown";
    }
}
