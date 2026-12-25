/* HIOS display-service contract tests. SPDX-License-Identifier: MIT. */
#include "hios_display_service.h"

#include <assert.h>
#include <stdio.h>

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

    puts("HIOS_DISPLAY_SERVICE_TEST_PASS");
    return 0;
}
