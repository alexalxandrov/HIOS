/* HIOS display-service contract tests. SPDX-License-Identifier: MIT. */
#include "hios_display_service.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static hios_display_mode_t valid_mode(void)
{
    hios_display_mode_t mode = {
        .physical_base = UINT64_C(0xe0000000),
        .framebuffer_bytes = UINT64_C(7680) * 1080u,
        .width = 1920u,
        .height = 1080u,
        .stride_bytes = 7680u,
        .pixel_format = HIOS_DISPLAY_PIXEL_BGRX8888
    };
    return mode;
}

int main(void)
{
    hios_display_mode_t mode = valid_mode();
    hios_display_validation_t result;
    hios_display_rect_t rect = {0u, 0u, 1920u, 1080u};

    assert(hios_display_validate_mode(&mode, &result) == HIOS_DISPLAY_OK);
    assert(result.bytes_per_pixel == 4u);
    assert(result.mapping_bytes == UINT64_C(8294400));
    assert(hios_display_validate_rect(&mode, &rect) == HIOS_DISPLAY_OK);

    rect.x = 1919u;
    rect.width = 2u;
    assert(hios_display_validate_rect(&mode, &rect) ==
           HIOS_DISPLAY_OUT_OF_BOUNDS);

    mode = valid_mode();
    mode.physical_base++;
    assert(hios_display_validate_mode(&mode, &result) ==
           HIOS_DISPLAY_BAD_ALIGNMENT);

    mode = valid_mode();
    mode.stride_bytes = 7676u;
    mode.framebuffer_bytes = (uint64_t)mode.stride_bytes * mode.height;
    assert(hios_display_validate_mode(&mode, &result) ==
           HIOS_DISPLAY_BAD_STRIDE);

    mode = valid_mode();
    mode.framebuffer_bytes--;
    assert(hios_display_validate_mode(&mode, &result) ==
           HIOS_DISPLAY_BAD_LENGTH);

    mode = valid_mode();
    mode.pixel_format = 99u;
    assert(hios_display_validate_mode(&mode, &result) ==
           HIOS_DISPLAY_UNSUPPORTED_FORMAT);

    mode = valid_mode();
    mode.width = HIOS_DISPLAY_MAX_DIMENSION + 1u;
    assert(hios_display_validate_mode(&mode, &result) ==
           HIOS_DISPLAY_BAD_DIMENSIONS);

    mode = valid_mode();
    mode.physical_base = UINT64_MAX & ~UINT64_C(4095);
    assert(hios_display_validate_mode(&mode, &result) ==
           HIOS_DISPLAY_OVERFLOW);

    mode = valid_mode();
    mode.stride_bytes = UINT32_MAX - 3u;
    mode.framebuffer_bytes = (uint64_t)mode.stride_bytes * mode.height;
    assert(hios_display_validate_mode(&mode, &result) ==
           HIOS_DISPLAY_BAD_LENGTH);

    rect.x = UINT32_MAX;
    rect.width = UINT32_MAX;
    rect.y = 0u;
    rect.height = 1u;
    mode = valid_mode();
    assert(hios_display_validate_rect(&mode, &rect) ==
           HIOS_DISPLAY_OUT_OF_BOUNDS);

    mode = valid_mode();
    mode.width = 1366u;
    mode.height = 768u;
    mode.stride_bytes = 5464u;
    mode.framebuffer_bytes = (uint64_t)mode.stride_bytes * mode.height;
    assert(hios_display_validate_mode(&mode, &result) == HIOS_DISPLAY_OK);
    assert(result.mapping_bytes == UINT64_C(4198400));

    mode.pixel_format = HIOS_DISPLAY_PIXEL_RGB565_LE;
    mode.stride_bytes = 2732u;
    mode.framebuffer_bytes = (uint64_t)mode.stride_bytes * mode.height;
    assert(hios_display_validate_mode(&mode, &result) == HIOS_DISPLAY_OK);
    assert(result.bytes_per_pixel == 2u);
    assert(result.mapping_bytes == UINT64_C(2101248));

    mode.width = 0u;
    assert(hios_display_validate_mode(&mode, &result) ==
           HIOS_DISPLAY_BAD_DIMENSIONS);
    assert(hios_display_validate_mode(NULL, &result) ==
           HIOS_DISPLAY_BAD_ARGUMENT);
    assert(hios_display_validate_mode(&mode, NULL) ==
           HIOS_DISPLAY_BAD_ARGUMENT);

    /* Deterministic in-memory scanout fixture: exact mapping length, BGRX
       channel order, row padding and untouched page tail are all checked. */
    hios_display_mode_t fixture = {
        .physical_base = UINT64_C(0xe0000000),
        .framebuffer_bytes = 24u,
        .width = 2u,
        .height = 2u,
        .stride_bytes = 12u,
        .pixel_format = HIOS_DISPLAY_PIXEL_BGRX8888
    };
    uint32_t source_pixels[4] = {
        UINT32_C(0xffff0000), UINT32_C(0xff00ff00),
        UINT32_C(0xff0000ff), UINT32_C(0xffffffff)
    };
    hios_gfx_surface_t source;
    assert(hios_gfx_surface_init(&source, 2u, 2u, 2u,
        HIOS_GFX_ARGB8888_PREMULTIPLIED, source_pixels,
        sizeof(source_pixels)) == HIOS_GFX_OK);
    uint8_t *memory = (uint8_t *)malloc(HIOS_DISPLAY_PAGE_BYTES);
    assert(memory != NULL);
    memset(memory, 0xa5, HIOS_DISPLAY_PAGE_BYTES);
    assert(hios_display_present(&fixture, &source, memory,
        HIOS_DISPLAY_PAGE_BYTES, UINT32_C(0xff000000)) == HIOS_DISPLAY_OK);
    const uint8_t expected_bgrx[8] = {0u, 0u, 255u, 0u, 0u, 255u, 0u, 0u};
    assert(memcmp(memory, expected_bgrx, sizeof(expected_bgrx)) == 0);
    assert(memory[8] == 0xa5u && memory[9] == 0xa5u &&
           memory[10] == 0xa5u && memory[11] == 0xa5u);
    const uint8_t expected_second_row[8] = {
        255u, 0u, 0u, 0u, 255u, 255u, 255u, 0u
    };
    assert(memcmp(memory + 12u, expected_second_row,
                  sizeof(expected_second_row)) == 0);
    assert(memory[20] == 0xa5u && memory[23] == 0xa5u &&
           memory[HIOS_DISPLAY_PAGE_BYTES - 1u] == 0xa5u);

    /* A short or oversized mapping is rejected before any write. */
    memset(memory, 0x5a, HIOS_DISPLAY_PAGE_BYTES);
    assert(hios_display_present(&fixture, &source, memory,
        HIOS_DISPLAY_PAGE_BYTES - 1u, UINT32_C(0xff000000)) ==
        HIOS_DISPLAY_BAD_LENGTH);
    assert(memory[0] == 0x5au && memory[HIOS_DISPLAY_PAGE_BYTES - 1u] == 0x5au);
    assert(hios_display_present(&fixture, &source, memory,
        HIOS_DISPLAY_PAGE_BYTES + 1u, UINT32_C(0xff000000)) ==
        HIOS_DISPLAY_BAD_LENGTH);
    assert(memory[0] == 0x5au);

    /* Direct GOP rendering accepts full-color pixels in either byte order. */
    fixture.framebuffer_bytes = 24u;
    fixture.stride_bytes = 12u;
    fixture.pixel_format = HIOS_DISPLAY_PIXEL_BGRX8888;
    uint32_t *direct_pixels = (uint32_t *)memory;
    direct_pixels[0] = UINT32_C(0x00102030);
    direct_pixels[1] = UINT32_C(0x00405060);
    direct_pixels[2] = UINT32_C(0x00708090);
    direct_pixels[3] = UINT32_C(0x00a0b0c0);
    direct_pixels[4] = UINT32_C(0x00d0e0f0);
    direct_pixels[5] = UINT32_C(0x00010203);
    hios_gfx_surface_t direct_surface = {
        .width = 2u, .height = 2u, .stride_pixels = 3u,
        .format = HIOS_GFX_ARGB8888_PREMULTIPLIED,
        .pixels = direct_pixels, .buffer_bytes = HIOS_DISPLAY_PAGE_BYTES
    };
    assert(hios_display_present_direct(
        &fixture, &direct_surface, direct_pixels,
        HIOS_DISPLAY_PAGE_BYTES) == HIOS_DISPLAY_OK);
    fixture.pixel_format = HIOS_DISPLAY_PIXEL_RGBX8888;
    assert(hios_display_present_direct(
        &fixture, &direct_surface, direct_pixels,
        HIOS_DISPLAY_PAGE_BYTES) == HIOS_DISPLAY_OK);
    uint8_t other_mapping[HIOS_DISPLAY_PAGE_BYTES];
    assert(hios_display_present_direct(
        &fixture, &direct_surface, other_mapping,
        HIOS_DISPLAY_PAGE_BYTES) == HIOS_DISPLAY_BAD_ARGUMENT);
    direct_surface.stride_pixels = 2u;
    assert(hios_display_present_direct(
        &fixture, &direct_surface, direct_pixels,
        HIOS_DISPLAY_PAGE_BYTES) == HIOS_DISPLAY_BAD_STRIDE);
    direct_surface.stride_pixels = 3u;
    direct_pixels[0] = UINT32_C(0x80102030);
    assert(hios_display_present_direct(
        &fixture, &direct_surface, direct_pixels,
        HIOS_DISPLAY_PAGE_BYTES) == HIOS_DISPLAY_BAD_COLOR);
    direct_pixels[0] = UINT32_C(0x00102030);
    fixture.pixel_format = HIOS_DISPLAY_PIXEL_RGB565_LE;
    assert(hios_display_present_direct(
        &fixture, &direct_surface, direct_pixels,
        HIOS_DISPLAY_PAGE_BYTES) == HIOS_DISPLAY_UNSUPPORTED_FORMAT);

    /* RGB565 is little-endian and follows the validated 16-bit stride. */
    fixture.framebuffer_bytes = 8u;
    fixture.stride_bytes = 4u;
    fixture.pixel_format = HIOS_DISPLAY_PIXEL_RGB565_LE;
    memset(memory, 0xa5, HIOS_DISPLAY_PAGE_BYTES);
    assert(hios_display_present(&fixture, &source, memory,
        HIOS_DISPLAY_PAGE_BYTES, UINT32_C(0xff000000)) == HIOS_DISPLAY_OK);
    assert(memory[0] == 0x00u && memory[1] == 0xf8u);
    assert(memory[2] == 0xe0u && memory[3] == 0x07u);
    assert(memory[4] == 0x1fu && memory[5] == 0x00u);
    assert(memory[6] == 0xffu && memory[7] == 0xffu);
    free(memory);

    puts("HIOS_DISPLAY_SERVICE_TEST_PASS");
    return 0;
}
