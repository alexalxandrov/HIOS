/* HIOS bounded software graphics core. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GRAPHICS_H
#define HIOS_GRAPHICS_H
#include <stddef.h>
#include <stdint.h>

#define HIOS_GFX_MAX_DIMENSION 4096u
#define HIOS_GFX_MAX_SURFACE_PIXELS 16777216u
#define HIOS_GFX_MAX_LAYERS 16u
#define HIOS_GFX_ARGB8888_PREMULTIPLIED 1u

typedef enum {
    HIOS_GFX_OK = 0, HIOS_GFX_BAD_ARGUMENT = -1, HIOS_GFX_BAD_GEOMETRY = -2,
    HIOS_GFX_BUFFER_TOO_SMALL = -3, HIOS_GFX_UNSUPPORTED_FORMAT = -4,
    HIOS_GFX_BAD_COLOR = -5, HIOS_GFX_LAYER_LIMIT = -6,
    HIOS_GFX_DUPLICATE_ID = -7, HIOS_GFX_NOT_FOUND = -8,
    HIOS_GFX_INVALID_FONT = -9, HIOS_GFX_TEXT_TOO_LONG = -10, HIOS_GFX_CORRUPT_STATE = -11
} hios_gfx_status_t;

typedef struct {
    uint32_t width, height, stride_pixels, format;
    uint32_t *pixels;
    size_t buffer_bytes;
} hios_gfx_surface_t;

typedef struct {
    uint32_t id;
    hios_gfx_surface_t *surface; /* borrowed; caller owns the backing buffer */
    int32_t x, y, z;
} hios_gfx_layer_t;

typedef struct {
    hios_gfx_surface_t *target; /* off-screen target; never a physical framebuffer */
    hios_gfx_layer_t layers[HIOS_GFX_MAX_LAYERS];
    uint32_t layer_count;
} hios_gfx_compositor_t;

#define HIOS_GFX_MAX_GLYPHS 1024u
#define HIOS_GFX_MAX_GLYPH_DIMENSION 256u
#define HIOS_GFX_MAX_TEXT_CODEPOINTS 4096u

typedef struct {
    uint32_t codepoint;
    uint16_t width, height, stride_bytes;
    uint16_t advance;
    int16_t bearing_x, bearing_y;
    const uint8_t *bitmap; /* 1 bpp, most-significant bit first */
    size_t bitmap_bytes;
} hios_gfx_glyph_t;

/* Caller-owned 8-bit grayscale glyph coverage (A8), one byte per pixel. */
typedef struct {
    uint32_t codepoint;
    uint16_t width, height, stride_bytes;
    uint16_t advance;
    int16_t bearing_x, bearing_y;
    const uint8_t *coverage;
    size_t coverage_bytes;
} hios_gfx_a8_glyph_t;

typedef struct {
    const hios_gfx_a8_glyph_t *glyphs; /* sorted by Unicode scalar value */
    uint32_t glyph_count;
    uint16_t line_height;
} hios_gfx_a8_font_t;

typedef struct {
    const hios_gfx_glyph_t *glyphs; /* sorted by codepoint, caller-owned */
    uint32_t glyph_count;
    uint16_t line_height;
} hios_gfx_font_t;

#define HIOS_GFX_SCANOUT_RGBX8888 1u
#define HIOS_GFX_SCANOUT_BGRX8888 2u
#define HIOS_GFX_SCANOUT_RGB565_LE 3u

typedef struct {
    uint32_t width, height, stride_bytes, format;
    void *buffer; /* caller-supplied memory mapping; no physical address is stored */
    size_t buffer_bytes;
} hios_gfx_scanout_t;

/* Pixel words are logical 0xAARRGGBB with premultiplied RGB channels. */
hios_gfx_status_t hios_gfx_surface_init(hios_gfx_surface_t *, uint32_t, uint32_t,
                                        uint32_t, uint32_t, void *, size_t);
hios_gfx_status_t hios_gfx_fill_rect(hios_gfx_surface_t *, int32_t, int32_t,
                                     int32_t, int32_t, uint32_t);
hios_gfx_status_t hios_gfx_compositor_init(hios_gfx_compositor_t *, hios_gfx_surface_t *);
hios_gfx_status_t hios_gfx_compositor_add(hios_gfx_compositor_t *, uint32_t,
                                          hios_gfx_surface_t *, int32_t, int32_t, int32_t);
hios_gfx_status_t hios_gfx_compositor_remove(hios_gfx_compositor_t *, uint32_t);
hios_gfx_status_t hios_gfx_compositor_set_layer(hios_gfx_compositor_t *, uint32_t,
                                                int32_t, int32_t, int32_t);
hios_gfx_status_t hios_gfx_compositor_compose(hios_gfx_compositor_t *, uint32_t);
hios_gfx_status_t hios_gfx_compositor_compose_region(
    hios_gfx_compositor_t *, int32_t, int32_t, int32_t, int32_t, uint32_t);
hios_gfx_status_t hios_gfx_compositor_compose_region_with_background(
    hios_gfx_compositor_t *, int32_t, int32_t, int32_t, int32_t,
    const hios_gfx_surface_t *background_surface);
hios_gfx_status_t hios_gfx_draw_glyph(hios_gfx_surface_t *, const hios_gfx_font_t *,
                                      uint32_t, int32_t, int32_t, uint32_t);
hios_gfx_status_t hios_gfx_draw_a8_glyph(
    hios_gfx_surface_t *, const hios_gfx_a8_glyph_t *, int32_t, int32_t, uint32_t);
hios_gfx_status_t hios_gfx_draw_a8_text(
    hios_gfx_surface_t *, const hios_gfx_a8_font_t *,
    const uint32_t *, size_t, int32_t, int32_t, uint32_t, int32_t *, int32_t *);
hios_gfx_status_t hios_gfx_draw_text(hios_gfx_surface_t *, const hios_gfx_font_t *,
                                     const uint32_t *, size_t, int32_t, int32_t,
                                     uint32_t, int32_t *, int32_t *);
hios_gfx_status_t hios_gfx_present(const hios_gfx_surface_t *,
                                   const hios_gfx_scanout_t *, uint32_t);
#endif
