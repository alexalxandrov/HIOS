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

static void dispatch_key(uint16_t usage)
{
    hios_input_event_t event;
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 1u;
    event.device_id = 1u;
    event.type = HIOS_INPUT_EVENT_KEY;
    event.data.key.usage = usage;
    event.data.key.pressed = 1u;
    const int status = hios_desktop_boot_dispatch_input(&event);
    if (status != 0) {
        fflush(stdout);
        fprintf(stderr, "desktop input dispatch failed usage=0x%04x status=%d\\n",
                (unsigned)usage, status);
        assert(status == 0);
    }
}

static uint64_t framebuffer_checksum(void)
{
    uint64_t checksum = UINT64_C(1469598103934665603);
    for (size_t i = 0u; i < TEST_WIDTH * TEST_HEIGHT; ++i) {
        checksum ^= fake_gop[i];
        checksum *= UINT64_C(1099511628211);
    }
    return checksum;
}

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

    const uint64_t initial_frame = framebuffer_checksum();
    assert(hios_desktop_boot_set_input_status(1, 1) == 0);
    const uint64_t pointer_ready_frame = framebuffer_checksum();
    assert(pointer_ready_frame != initial_frame);

    assert(hios_desktop_boot_set_input_status(1, 0) == 0);
    const uint64_t keyboard_only_frame = framebuffer_checksum();
    assert(keyboard_only_frame != pointer_ready_frame);

    assert(hios_desktop_boot_set_input_status(0, 0) == 0);
    const uint64_t input_unavailable_frame = framebuffer_checksum();
    assert(input_unavailable_frame != keyboard_only_frame);
    assert(hios_desktop_boot_set_input_status(0, 1) == -1);

    /* Exercise a complete keyboard-driven Launcher -> Files preview launch. */
    const uint64_t before_launcher = framebuffer_checksum();
    dispatch_key(0xe3u); /* Left GUI / Launcher */
    const uint64_t launcher_open = framebuffer_checksum();
    assert(launcher_open != before_launcher);
    dispatch_key(0x51u); /* Down selects the first enabled app. */
    dispatch_key(0x28u); /* Enter requests app launch. */
    const uint64_t files_preview = framebuffer_checksum();
    assert(files_preview != launcher_open);
    assert(files_preview != before_launcher);

    printf("HIOS_DESKTOP_APP_PREVIEW_HOST_TEST_PASSED app=FILES backend=preview\n");
    printf("HIOS_DESKTOP_BOOT_HOST_TEST_PASSED mode=%ux%u bytes=%zu samples=%u checksum=0x%016llx input_states=3\n",
           TEST_WIDTH, TEST_HEIGHT, TEST_BYTES, samples,
           (unsigned long long)checksum);
    return 0;
}
