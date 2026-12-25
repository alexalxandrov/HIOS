/* HIOS Stage 1 desktop boot-render host regression. SPDX-License-Identifier: MIT. */
#include "hios_desktop_boot.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_WIDTH 1280u
#define TEST_HEIGHT 800u
#define TEST_STRIDE (TEST_WIDTH * 4u)
#define TEST_BYTES ((size_t)TEST_STRIDE * TEST_HEIGHT)

static uint32_t fake_gop[TEST_WIDTH * TEST_HEIGHT];

int main(void)
{
    memset(fake_gop, 0xff, sizeof(fake_gop));
    const hios_display_mode_t mode = {
        .physical_base = UINT64_C(0x80000000),
        .framebuffer_bytes = TEST_BYTES,
        .width = TEST_WIDTH,
        .height = TEST_HEIGHT,
        .stride_bytes = TEST_STRIDE,
        .pixel_format = HIOS_DISPLAY_PIXEL_BGRX8888
    };

    uint64_t checksum = 0u;
    uint32_t samples = 0u;
    const int status = hios_desktop_boot_render(
        &mode, fake_gop, TEST_BYTES, &checksum, &samples);
    if (status != 0) {
        fprintf(stderr, "HIOS_DESKTOP_BOOT_HOST_TEST failed status=%d\n", status);
        return 1;
    }

    assert(samples == 9u);
    assert(checksum != 0u);
    for (size_t i = 0u; i < TEST_WIDTH * TEST_HEIGHT; ++i) {
        const uint32_t pixel = fake_gop[i];
        const uint32_t red = (pixel >> 16) & 0xffu;
        const uint32_t green = (pixel >> 8) & 0xffu;
        const uint32_t blue = pixel & 0xffu;
        const uint32_t reserved = pixel >> 24;
        assert(red == green);
        assert(green == blue);
        assert(reserved == 0u);
    }

    printf("HIOS_DESKTOP_BOOT_HOST_TEST_PASSED mode=%ux%u bytes=%zu samples=%u checksum=0x%016llx\n",
           TEST_WIDTH, TEST_HEIGHT, TEST_BYTES, samples,
           (unsigned long long)checksum);
    return 0;
}
