/* HIOS Stage 1 desktop boot-render host regression. SPDX-License-Identifier: MIT. */
#include "hios_desktop_boot.h"
#include "hios_gfx_window_chrome.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_WIDTH 1280u
#define TEST_HEIGHT 800u
#define TEST_STRIDE (TEST_WIDTH * 4u)
#define TEST_BYTES ((size_t)TEST_STRIDE * TEST_HEIGHT)

static uint32_t fake_gop[TEST_WIDTH * TEST_HEIGHT];
static int32_t pointer_test_x = (int32_t)(TEST_WIDTH / 2u);
static int32_t pointer_test_y = (int32_t)(TEST_HEIGHT / 2u);

static void dispatch_pointer_move_to(int32_t x, int32_t y)
{
    hios_input_event_t event;
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 2u;
    event.device_id = 2u;
    event.type = HIOS_INPUT_EVENT_POINTER_MOTION;
    event.data.pointer_motion.delta_x_16_16 = (x - pointer_test_x) * 65536;
    event.data.pointer_motion.delta_y_16_16 = (y - pointer_test_y) * 65536;
    assert(hios_desktop_boot_dispatch_input(&event) == 0);
    pointer_test_x = x;
    pointer_test_y = y;
}

static void dispatch_pointer_button(int pressed)
{
    hios_input_event_t event;
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 3u;
    event.device_id = 2u;
    event.type = HIOS_INPUT_EVENT_POINTER_BUTTON;
    event.data.pointer_button.button = 1u;
    event.data.pointer_button.pressed = (uint8_t)(pressed != 0);
    assert(hios_desktop_boot_dispatch_input(&event) == 0);
}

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
        fprintf(stderr, "desktop input dispatch failed usage=0x%04x status=%d\n",
                (unsigned)usage, status);
        assert(status == 0);
    }
}

static size_t chromatic_pixel_count(void)
{
    size_t count = 0u;
    for (size_t i = 0u; i < TEST_WIDTH * TEST_HEIGHT; ++i) {
        const uint32_t pixel = fake_gop[i];
        const uint32_t red = (pixel >> 16) & 0xffu;
        const uint32_t green = (pixel >> 8) & 0xffu;
        const uint32_t blue = pixel & 0xffu;
        const uint32_t maximum = red > green
            ? (red > blue ? red : blue)
            : (green > blue ? green : blue);
        const uint32_t minimum = red < green
            ? (red < blue ? red : blue)
            : (green < blue ? green : blue);
        if (maximum - minimum >= 8u) ++count;
    }
    return count;
}

static void assert_chromatic_frame(const char *stage)
{
    const size_t count = chromatic_pixel_count();
    if (count < 1000u) {
        fprintf(stderr,
                "desktop color regression at %s: chromatic_pixels=%zu\n",
                stage, count);
    }
    assert(count >= 1000u);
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

static int write_preview_ppm(const char *path)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL) return -1;
    if (fprintf(file, "P6\n%u %u\n255\n", TEST_WIDTH, TEST_HEIGHT) < 0) {
        (void)fclose(file);
        return -1;
    }
    for (size_t i = 0u; i < TEST_WIDTH * TEST_HEIGHT; ++i) {
        const uint32_t pixel = fake_gop[i];
        const uint8_t rgb[3] = {
            (uint8_t)(pixel >> 16),
            (uint8_t)(pixel >> 8),
            (uint8_t)pixel
        };
        if (fwrite(rgb, 1u, sizeof(rgb), file) != sizeof(rgb)) {
            (void)fclose(file);
            return -1;
        }
    }
    return fclose(file) == 0 ? 0 : -1;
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
    size_t chromatic_pixels = 0u;
    for (size_t i = 0u; i < TEST_WIDTH * TEST_HEIGHT; ++i) {
        const uint32_t pixel = fake_gop[i];
        const uint32_t red = (pixel >> 16) & 0xffu;
        const uint32_t green = (pixel >> 8) & 0xffu;
        const uint32_t blue = pixel & 0xffu;
        const uint32_t reserved = pixel >> 24;
        assert(reserved == 0u);
        if (red != green || green != blue) ++chromatic_pixels;
    }
    assert(chromatic_pixels > 0u);
    assert_chromatic_frame("initial_render");
    assert(write_preview_ppm("hios-desktop-preview-initial.ppm") == 0);

    const uint64_t initial_frame = framebuffer_checksum();
    assert(hios_desktop_boot_set_input_status(1, 1) == 0);
    const uint64_t pointer_ready_frame = framebuffer_checksum();
    assert(pointer_ready_frame != initial_frame);
    assert_chromatic_frame("input_status_keyboard_and_pointer");
    hios_desktop_boot_render_stats_t render_stats;
    hios_desktop_boot_get_render_stats(&render_stats);
    const uint32_t after_status_full_redraws = render_stats.full_frame_redraws;
    const uint32_t after_status_partial_redraws = render_stats.partial_dock_redraws;
    const uint32_t after_status_partial_window_redraws = render_stats.partial_window_redraws;
    assert(hios_desktop_boot_set_input_status(1, 1) == 0);
    hios_desktop_boot_get_render_stats(&render_stats);
    assert(render_stats.full_frame_redraws == after_status_full_redraws);
    assert(render_stats.partial_dock_redraws == after_status_partial_redraws);
    dispatch_pointer_move_to(10, 100);
    hios_desktop_boot_get_render_stats(&render_stats);
    assert(render_stats.full_frame_redraws == after_status_full_redraws);
    assert(render_stats.partial_dock_redraws == after_status_partial_redraws);
    assert(render_stats.partial_window_redraws == after_status_partial_window_redraws);
    dispatch_pointer_move_to(544, 751);
    hios_desktop_boot_get_render_stats(&render_stats);
    assert(render_stats.full_frame_redraws == after_status_full_redraws);
    assert(render_stats.partial_dock_redraws == after_status_partial_redraws + 1u);
    assert_chromatic_frame("dock_hover_partial_redraw");
    dispatch_pointer_move_to(10, 100);
    hios_desktop_boot_get_render_stats(&render_stats);
    assert(render_stats.full_frame_redraws == after_status_full_redraws);
    assert(render_stats.partial_dock_redraws == after_status_partial_redraws + 2u);
    assert_chromatic_frame("dock_hover_clear_partial_redraw");

    assert(hios_desktop_boot_set_input_status(1, 0) == 0);
    const uint64_t keyboard_only_frame = framebuffer_checksum();
    assert(keyboard_only_frame != pointer_ready_frame);
    assert_chromatic_frame("input_status_keyboard_only");

    assert(hios_desktop_boot_set_input_status(0, 0) == 0);
    const uint64_t input_unavailable_frame = framebuffer_checksum();
    assert(input_unavailable_frame != keyboard_only_frame);
    assert_chromatic_frame("input_status_unavailable");
    assert(hios_desktop_boot_set_input_status(0, 1) == -1);

    /* Exercise a complete keyboard-driven Launcher -> Files preview launch. */
    const uint64_t before_launcher = framebuffer_checksum();
    dispatch_key(0xe3u); /* Left GUI / Launcher */
    const uint64_t launcher_open = framebuffer_checksum();
    assert(launcher_open != before_launcher);
    assert_chromatic_frame("launcher_open");
    assert(write_preview_ppm("hios-desktop-preview-launcher.ppm") == 0);
    dispatch_key(0x51u); /* Down selects the first enabled app. */
    dispatch_key(0x28u); /* Enter requests app launch. */
    const uint64_t files_preview = framebuffer_checksum();
    assert(files_preview != launcher_open);
    assert(files_preview != before_launcher);
    assert_chromatic_frame("files_preview");

    /* Menu items are actionable: click HIOS, then accept ABOUT HIOS. */
    const uint64_t before_menu = framebuffer_checksum();
    dispatch_pointer_move_to(150, 16);
    dispatch_pointer_button(1);
    dispatch_pointer_button(0);
    dispatch_pointer_move_to(150, 55);
    dispatch_pointer_button(1); /* Select ABOUT HIOS from the open popover. */
    dispatch_pointer_button(0);
    const uint64_t menu_action = framebuffer_checksum();
    assert(menu_action != before_menu);
    assert_chromatic_frame("menu_action");
    assert(write_preview_ppm("hios-desktop-preview-menu.ppm") == 0);

    /* Titlebar dragging remains live after menu routing is enabled. */
    const int32_t window_width =
        ((int32_t)TEST_WIDTH * 65) / 100;
    const int32_t window_height =
        ((int32_t)TEST_HEIGHT * 65) / 100;
    const int32_t window_x = ((int32_t)TEST_WIDTH - window_width) / 2;
    const int32_t window_y = ((int32_t)TEST_HEIGHT - window_height) / 2;
    hios_gfx_window_chrome_hit_t chrome_hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE;
    int32_t titlebar_x = -1, titlebar_y = -1;
    for (int32_t y = 0; y < 40 && titlebar_x < 0; ++y) {
        for (int32_t x = 0; x < window_width; ++x) {
            assert(hios_gfx_window_chrome_hit_test(
                &HIOS_GFX_WINDOW_CHROME_DARK, window_width, window_height,
                x, y, &chrome_hit) == HIOS_GFX_OK);
            if (chrome_hit == HIOS_GFX_WINDOW_CHROME_HIT_TITLEBAR) {
                titlebar_x = x; titlebar_y = y; break;
            }
        }
    }
    assert(titlebar_x >= 0 && titlebar_y >= 0);
    const int32_t body_sample_x = window_x + 8;
    const int32_t body_sample_y = window_y +
        (int32_t)HIOS_GFX_WINDOW_CHROME_DARK.titlebar_height + 8;
    const size_t body_sample_before_offset =
        (size_t)body_sample_y * TEST_WIDTH + (size_t)body_sample_x;
    const uint32_t body_sample_before =
        fake_gop[body_sample_before_offset];
    hios_desktop_boot_get_render_stats(&render_stats);
    const uint32_t before_drag_full_redraws = render_stats.full_frame_redraws;
    const uint32_t before_drag_partial_window_redraws = render_stats.partial_window_redraws;
    dispatch_pointer_move_to(window_x + titlebar_x, window_y + titlebar_y);
    dispatch_pointer_button(1);
    dispatch_pointer_move_to(window_x + titlebar_x + 32,
                             window_y + titlebar_y + 24);
    dispatch_pointer_button(0);
    hios_desktop_boot_get_render_stats(&render_stats);
    assert(render_stats.full_frame_redraws == before_drag_full_redraws);
    assert(render_stats.partial_window_redraws == before_drag_partial_window_redraws + 1u);
    const uint64_t dragged_window = framebuffer_checksum();
    assert(dragged_window != menu_action);
    assert_chromatic_frame("window_drag");
    const uint32_t old_body_after_drag =
        fake_gop[body_sample_before_offset];
    const size_t moved_body_offset =
        (size_t)(body_sample_y + 24) * TEST_WIDTH +
        (size_t)(body_sample_x + 32);
    assert(old_body_after_drag != body_sample_before);
    assert(fake_gop[moved_body_offset] == body_sample_before);

    /* Close hides the preview window while the desktop shell remains usable. */
    int32_t close_x = -1, close_y = -1;
    for (int32_t y = 0; y < 40 && close_x < 0; ++y) {
        for (int32_t x = 0; x < window_width; ++x) {
            assert(hios_gfx_window_chrome_hit_test(
                &HIOS_GFX_WINDOW_CHROME_DARK, window_width, window_height,
                x, y, &chrome_hit) == HIOS_GFX_OK);
            if (chrome_hit == HIOS_GFX_WINDOW_CHROME_HIT_CLOSE) {
                close_x = x; close_y = y; break;
            }
        }
    }
    assert(close_x >= 0 && close_y >= 0);
    dispatch_pointer_move_to(window_x + 32 + close_x,
                             window_y + 24 + close_y);
    dispatch_pointer_button(1);
    const uint64_t closed_window = framebuffer_checksum();
    assert(closed_window != dragged_window);
    assert_chromatic_frame("window_close");
    assert(fake_gop[moved_body_offset] != body_sample_before);

    printf("HIOS_DESKTOP_APP_PREVIEW_HOST_TEST_PASSED app=FILES backend=preview\n");
    printf("HIOS_DESKTOP_BOOT_HOST_TEST_PASSED mode=%ux%u bytes=%zu samples=%u checksum=0x%016llx input_states=3\n",
           TEST_WIDTH, TEST_HEIGHT, TEST_BYTES, samples,
           (unsigned long long)checksum);
    return 0;
}
