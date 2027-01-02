/* HIOS maximum-resolution glass workspace regression. SPDX-License-Identifier: MIT. */
#include "hios_gfx_font_inter.h"
#include "hios_gfx_control_center.h"
#include "hios_gfx_menubar.h"
#include "hios_gfx_menu_popover.h"
#include "hios_gfx_window_chrome.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static uint32_t pixels[1920u * 1080u];
static uint32_t workspace[65536u];

#define REF_WIDTH 17u
#define REF_HEIGHT 13u
static uint32_t ref_original[REF_WIDTH * REF_HEIGHT];
static uint32_t ref_expected[REF_WIDTH * REF_HEIGHT];
static uint32_t ref_actual[REF_WIDTH * REF_HEIGHT];
static uint32_t ref_horizontal[REF_WIDTH * REF_HEIGHT];
static uint32_t ref_workspace[REF_WIDTH * 33u];

static uint32_t reference_average(const uint32_t *source, size_t stride,
                                  size_t count)
{
    uint64_t a = 0u, r = 0u, g = 0u, b = 0u;
    for (size_t i = 0u; i < count; ++i) {
        const uint32_t pixel = source[i * stride];
        a += (pixel >> 24) & 0xffu;
        r += (pixel >> 16) & 0xffu;
        g += (pixel >> 8) & 0xffu;
        b += pixel & 0xffu;
    }
    const uint32_t divisor = (uint32_t)count;
    return (((uint32_t)((a + divisor / 2u) / divisor)) << 24) |
           (((uint32_t)((r + divisor / 2u) / divisor)) << 16) |
           (((uint32_t)((g + divisor / 2u) / divisor)) << 8) |
           ((uint32_t)((b + divisor / 2u) / divisor));
}

/* Retained two-pass reference used to prove the streaming ring is pixel-identical. */
static void reference_blur(
    uint32_t *destination, const uint32_t *source,
    int32_t x, int32_t y, int32_t width, int32_t height, uint32_t radius)
{
    const int64_t left = x < 0 ? 0 : x;
    const int64_t top = y < 0 ? 0 : y;
    int64_t right = (int64_t)x + width;
    int64_t bottom = (int64_t)y + height;
    if (right > REF_WIDTH) right = REF_WIDTH;
    if (bottom > REF_HEIGHT) bottom = REF_HEIGHT;
    if (left >= right || top >= bottom) return;

    const uint32_t output_width = (uint32_t)(right - left);
    const uint32_t sample_top = top > radius ? (uint32_t)top - radius : 0u;
    uint64_t sample_bottom = (uint64_t)(bottom - 1) + radius;
    if (sample_bottom >= REF_HEIGHT) sample_bottom = REF_HEIGHT - 1u;
    const uint32_t input_height =
        (uint32_t)sample_bottom - sample_top + 1u;

    for (uint32_t row = 0u; row < input_height; ++row) {
        const uint32_t sy = sample_top + row;
        for (uint32_t column = 0u; column < output_width; ++column) {
            const int64_t sx = left + column;
            const uint32_t x0 = sx > radius ? (uint32_t)(sx - radius) : 0u;
            uint64_t x1 = (uint64_t)sx + radius;
            if (x1 >= REF_WIDTH) x1 = REF_WIDTH - 1u;
            ref_horizontal[(size_t)row * output_width + column] =
                reference_average(source + (size_t)sy * REF_WIDTH + x0,
                                  1u, (size_t)(x1 - x0 + 1u));
        }
    }

    for (int64_t dy = top; dy < bottom; ++dy) {
        const uint32_t y0 = dy > radius ? (uint32_t)(dy - radius) : 0u;
        uint64_t y1 = (uint64_t)dy + radius;
        if (y1 >= REF_HEIGHT) y1 = REF_HEIGHT - 1u;
        const uint32_t row0 = y0 > sample_top ? y0 - sample_top : 0u;
        const uint32_t row1 = (uint32_t)y1 - sample_top;
        for (uint32_t column = 0u; column < output_width; ++column) {
            destination[(size_t)dy * REF_WIDTH + (size_t)left + column] =
                reference_average(
                    ref_horizontal + (size_t)row0 * output_width + column,
                    output_width, (size_t)(row1 - row0 + 1u));
        }
    }
}

static int verify_streaming_blur_equivalence(void)
{
    for (uint32_t y = 0u; y < REF_HEIGHT; ++y) {
        for (uint32_t x = 0u; x < REF_WIDTH; ++x) {
            const uint32_t red = (x * 13u + y * 7u) & 0xffu;
            const uint32_t green = (x * 5u + y * 17u) & 0xffu;
            const uint32_t blue = (x * 19u + y * 3u) & 0xffu;
            ref_original[(size_t)y * REF_WIDTH + x] =
                UINT32_C(0xff000000) | (red << 16) | (green << 8) | blue;
        }
    }

    static const struct {
        int32_t x, y, width, height;
        uint32_t radius;
    } cases[] = {
        { 0, 0, 17, 13, 1u },
        { -4, -3, 12, 10, 3u },
        { 7, 5, 14, 12, 4u },
        { -5, 4, 25, 6, 8u },
        { 2, -8, 10, 25, 16u }
    };

    for (size_t i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        memcpy(ref_expected, ref_original, sizeof(ref_original));
        memcpy(ref_actual, ref_original, sizeof(ref_original));
        reference_blur(ref_expected, ref_original,
            cases[i].x, cases[i].y, cases[i].width, cases[i].height,
            cases[i].radius);

        hios_gfx_surface_t small_surface;
        if (hios_gfx_surface_init(
                &small_surface, REF_WIDTH, REF_HEIGHT, REF_WIDTH,
                HIOS_GFX_ARGB8888_PREMULTIPLIED,
                ref_actual, sizeof(ref_actual)) != HIOS_GFX_OK)
            return 1;
        const size_t need = hios_gfx_blur_workspace_bytes(
            &small_surface, cases[i].x, cases[i].y,
            cases[i].width, cases[i].height, cases[i].radius);
        if (need == 0u || need > sizeof(ref_workspace) ||
            hios_gfx_blur_rect(
                &small_surface, cases[i].x, cases[i].y,
                cases[i].width, cases[i].height, cases[i].radius,
                ref_workspace, need) != HIOS_GFX_OK ||
            memcmp(ref_expected, ref_actual, sizeof(ref_actual)) != 0)
            return 1;
    }
    return 0;
}

static uint16_t copy_ascii(uint32_t *out, const char *text, size_t capacity)
{
    size_t count = 0u;
    while (text[count] != '\0' && count < capacity) {
        out[count] = (uint8_t)text[count];
        ++count;
    }
    return text[count] == '\0' ? (uint16_t)count : 0u;
}

int main(void)
{
    CHECK(verify_streaming_blur_equivalence() == 0);
    hios_gfx_surface_t surface;
    CHECK(hios_gfx_surface_init(
          &surface, 1920u, 1080u, 1920u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);
    CHECK(hios_gfx_fill_rect(
          &surface, 0, 0, 1920, 1080, UINT32_C(0xff080b10)) == HIOS_GFX_OK);

    /* Window titlebar: 2 px backdrop blur over a full-width desktop surface. */
    hios_gfx_glass_style_t window_glass = *HIOS_GFX_WINDOW_CHROME_DARK.glass;
    window_glass.blur_radius = 4u;
    hios_gfx_window_chrome_style_t window_style = HIOS_GFX_WINDOW_CHROME_DARK;
    window_style.glass = &window_glass;
    uint32_t title[32];
    const uint16_t title_count = copy_ascii(title, "WELCOME TO HIOS", 32u);
    CHECK(title_count != 0u);
    CHECK(hios_gfx_window_chrome_workspace_bytes(
          &surface, 450, 180, 1020, 700, &window_style) <= sizeof(workspace));
    CHECK(hios_gfx_draw_window_chrome(
          &surface, 450, 180, 1020, 700,
          &HIOS_GFX_FONT_INTER_UI, title, title_count,
          &window_style, workspace, sizeof(workspace)) == HIOS_GFX_OK);

    /* Menubar: 1 px blur fits the 256 KiB scratch ceiling at 1920 px width. */
    hios_gfx_menubar_config_t bar_config;
    memset(&bar_config, 0, sizeof(bar_config));
    bar_config.active_app_id = 1u;
    bar_config.active_app_label_length =
        copy_ascii(bar_config.active_app_label, "HIOS",
                   HIOS_GFX_MENUBAR_LABEL_CODEPOINTS);
    bar_config.menu_count = 3u;
    const char *menu_names[3] = { "FILE", "VIEW", "HELP" };
    for (uint32_t i = 0u; i < 3u; ++i) {
        bar_config.menus[i].menu_id = 10u + i;
        bar_config.menus[i].label_length = copy_ascii(
            bar_config.menus[i].label, menu_names[i],
            HIOS_GFX_MENUBAR_LABEL_CODEPOINTS);
    }
    bar_config.status_count = 1u;
    bar_config.status[0].item_id = 20u;
    bar_config.status[0].icon_kind = HIOS_GFX_MENUBAR_ICON_WIFI;
    bar_config.status[0].label_length = copy_ascii(
        bar_config.status[0].label, "09:41", HIOS_GFX_MENUBAR_STATUS_CODEPOINTS);
    hios_gfx_menubar_t bar;
    CHECK(hios_gfx_menubar_init(&bar, &bar_config) == HIOS_GFX_OK);
    hios_gfx_glass_style_t bar_glass = *HIOS_GFX_MENUBAR_DARK.background;
    bar_glass.blur_radius = 4u;
    hios_gfx_menubar_style_t bar_style = HIOS_GFX_MENUBAR_DARK;
    bar_style.background = &bar_glass;
    hios_gfx_menubar_layout_t bar_layout;
    CHECK(hios_gfx_menubar_layout(
          &bar, &bar_style, &HIOS_GFX_FONT_INTER_UI,
          1920u, 1080u, &bar_layout) == HIOS_GFX_OK);
    CHECK(hios_gfx_blur_workspace_bytes(
          &surface, 0, 0, bar_layout.width, bar_layout.height, 4u) <=
          sizeof(workspace));
    CHECK(hios_gfx_menubar_render(
          &surface, &bar, &bar_style, &HIOS_GFX_FONT_INTER_UI,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);

    /* Popover: blur samples the already-rendered menubar/window underneath. */
    hios_gfx_menu_popover_config_t pop_config;
    memset(&pop_config, 0, sizeof(pop_config));
    pop_config.menu_id = 10u;
    pop_config.item_count = 4u;
    const char *item_names[4] = {
        "ABOUT HIOS", "OPEN FILE", "FULL SCREEN", "HELP"
    };
    for (uint32_t i = 0u; i < 4u; ++i) {
        pop_config.items[i].item_id = 100u + i;
        pop_config.items[i].label_length = copy_ascii(
            pop_config.items[i].label, item_names[i],
            HIOS_GFX_MENU_POPOVER_LABEL_CODEPOINTS);
    }
    hios_gfx_menu_popover_t popover;
    CHECK(hios_gfx_menu_popover_init(&popover, &pop_config) == HIOS_GFX_OK);
    CHECK(hios_gfx_menu_popover_set_open(&popover, 1) == HIOS_GFX_OK);
    hios_gfx_glass_style_t pop_glass = *HIOS_GFX_MENU_POPOVER_DARK.background;
    pop_glass.blur_radius = 6u;
    hios_gfx_menu_popover_style_t pop_style = HIOS_GFX_MENU_POPOVER_DARK;
    pop_style.background = &pop_glass;
    const int32_t anchor_x =
        bar_layout.menus[0].x + bar_layout.menus[0].width / 2;
    const int32_t anchor_y = bar_layout.y + bar_layout.height;
    hios_gfx_menu_popover_layout_t pop_layout;
    CHECK(hios_gfx_menu_popover_layout(
          &popover, &pop_style, &HIOS_GFX_FONT_INTER_UI,
          1920u, 1080u, anchor_x, anchor_y, &pop_layout) == HIOS_GFX_OK);
    CHECK(hios_gfx_blur_workspace_bytes(
          &surface, pop_layout.x, pop_layout.y,
          pop_layout.width, pop_layout.height, 6u) <= sizeof(workspace));
    CHECK(hios_gfx_menu_popover_render(
          &surface, &popover, &pop_style, &HIOS_GFX_FONT_INTER_UI,
          anchor_x, anchor_y, workspace, sizeof(workspace)) == HIOS_GFX_OK);

    /* Compact Control Center: a full 6 px frosted panel within the same cap. */
    hios_gfx_control_center_config_t control_config;
    memset(&control_config, 0, sizeof(control_config));
    control_config.title_length = copy_ascii(
        control_config.title, "CONTROL CENTER", HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS);
    control_config.toggle_count = 2u;
    control_config.toggles[0].id = 1u;
    control_config.toggles[0].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_WIFI;
    control_config.toggles[0].enabled = 1u;
    control_config.toggles[0].label_length = copy_ascii(
        control_config.toggles[0].label, "NETWORK",
        HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS);
    control_config.toggles[1].id = 2u;
    control_config.toggles[1].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_DISPLAY;
    control_config.toggles[1].enabled = 1u;
    control_config.toggles[1].label_length = copy_ascii(
        control_config.toggles[1].label, "DISPLAY",
        HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS);
    hios_gfx_control_center_t control_center;
    CHECK(hios_gfx_control_center_init(
          &control_center, &control_config) == HIOS_GFX_OK);
    CHECK(hios_gfx_control_center_set_open(
          &control_center, 1) == HIOS_GFX_OK);
    hios_gfx_glass_style_t control_glass =
        *HIOS_GFX_CONTROL_CENTER_DARK.background;
    control_glass.blur_radius = 6u;
    hios_gfx_control_center_style_t control_style =
        HIOS_GFX_CONTROL_CENTER_DARK;
    control_style.background = &control_glass;
    hios_gfx_control_center_layout_t control_layout;
    CHECK(hios_gfx_control_center_layout(
          &control_center, &control_style, &HIOS_GFX_FONT_INTER_UI,
          1920u, 1080u, &control_layout) == HIOS_GFX_OK);
    CHECK(hios_gfx_blur_workspace_bytes(
          &surface, control_layout.x, control_layout.y,
          control_layout.width, control_layout.height, 6u) <= sizeof(workspace));
    CHECK(hios_gfx_control_center_render(
          &surface, &control_center, &control_style,
          &HIOS_GFX_FONT_INTER_UI, workspace, sizeof(workspace)) == HIOS_GFX_OK);

    /* Large Launcher-sized panel now fits without height-proportional scratch. */
    hios_gfx_glass_style_t launcher_glass = HIOS_GFX_GLASS_DARK_PANEL;
    launcher_glass.blur_radius = 6u;
    launcher_glass.corner_radius = 28u;
    const size_t launcher_need = hios_gfx_blur_workspace_bytes(
        &surface, 650, 300, 620, 420, launcher_glass.blur_radius);
    CHECK(launcher_need <= sizeof(workspace));
    CHECK(hios_gfx_draw_glass_panel(
          &surface, 650, 300, 620, 420, &launcher_glass,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);

    /* Worst-case full-width bar at maximum blur still fits 256 KiB. */
    const size_t maximum_blur_need = hios_gfx_blur_workspace_bytes(
        &surface, 0, 0, 1920, 32, HIOS_GFX_GLASS_MAX_BLUR_RADIUS);
    CHECK(maximum_blur_need == 253440u);
    CHECK(maximum_blur_need <= sizeof(workspace));
    CHECK(hios_gfx_blur_rect(
          &surface, 0, 0, 1920, 32, HIOS_GFX_GLASS_MAX_BLUR_RADIUS,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);

    puts("HIOS_GFX_GLASS_WORKSPACE_TESTS_PASSED");
    return 0;
}
