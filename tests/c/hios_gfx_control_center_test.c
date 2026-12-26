/* HIOS Control Center model/layout/render/hit-test tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_control_center.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

int main(void)
{
    static const uint8_t glyph_bitmap[7] = {
        0x70u, 0x88u, 0x88u, 0xf8u, 0x88u, 0x88u, 0x88u
    };
    static const hios_gfx_glyph_t glyphs[8] = {
        { 65u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 66u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 67u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 68u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 69u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 70u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 71u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) },
        { 72u, 5u, 7u, 1u, 6u, 0, 7, glyph_bitmap, sizeof(glyph_bitmap) }
    };
    static const hios_gfx_font_t font = { glyphs, 8u, 8u };
    hios_gfx_control_center_config_t config;
    memset(&config, 0, sizeof(config));
    config.title_length = 2u;
    config.title[0] = 67u;
    config.title[1] = 68u;
    config.toggle_count = 4u;
    config.toggles[0].id = 1u;
    config.toggles[0].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_WIFI;
    config.toggles[0].enabled = 1u;
    config.toggles[0].label_length = 2u;
    config.toggles[0].label[0] = 65u;
    config.toggles[0].label[1] = 66u;
    config.toggles[1].id = 2u;
    config.toggles[1].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_BLUETOOTH;
    config.toggles[1].label_length = 2u;
    config.toggles[1].label[0] = 67u;
    config.toggles[1].label[1] = 68u;
    config.toggles[2].id = 3u;
    config.toggles[2].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_FOCUS;
    config.toggles[2].enabled = 1u;
    config.toggles[2].label_length = 2u;
    config.toggles[2].label[0] = 69u;
    config.toggles[2].label[1] = 70u;
    config.toggles[3].id = 4u;
    config.toggles[3].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_AIRPLANE;
    config.toggles[3].label_length = 2u;
    config.toggles[3].label[0] = 71u;
    config.toggles[3].label[1] = 72u;
    config.slider_count = 2u;
    config.sliders[0].id = 10u;
    config.sliders[0].value_percent = 45u;
    config.sliders[0].label_length = 2u;
    config.sliders[0].label[0] = 65u;
    config.sliders[0].label[1] = 66u;
    config.sliders[1].id = 11u;
    config.sliders[1].value_percent = 75u;
    config.sliders[1].label_length = 2u;
    config.sliders[1].label[0] = 67u;
    config.sliders[1].label[1] = 68u;

    hios_gfx_control_center_t panel;
    hios_gfx_control_center_layout_t layout;
    hios_gfx_control_center_hit_t hit;
    uint32_t pixels[480u * 400u];
    static _Alignas(16) uint8_t workspace[512u * 1024u];
    hios_gfx_surface_t surface;
    for (size_t i = 0u; i < 480u * 400u; ++i)
        pixels[i] = UINT32_C(0xff080b10);

    CHECK(hios_gfx_control_center_init(&panel, &config) == HIOS_GFX_OK);
    CHECK(panel.open == 0u);
    CHECK(HIOS_GFX_CONTROL_CENTER_DARK.width ==
          HIOS_GFX_THEME_CONTROL_CENTER_WIDTH);
    CHECK(HIOS_GFX_CONTROL_CENTER_DARK.background->tint ==
          HIOS_GFX_THEME_CONTROL_CENTER_GLASS_TINT);
    CHECK(hios_gfx_control_center_layout(
          &panel, &HIOS_GFX_CONTROL_CENTER_DARK, &font,
          480u, 400u, &layout) == HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_control_center_set_open(&panel, 1) == HIOS_GFX_OK);
    CHECK(hios_gfx_control_center_layout(
          &panel, &HIOS_GFX_CONTROL_CENTER_DARK, &font,
          480u, 400u, &layout) == HIOS_GFX_OK);
    CHECK(layout.x == 480 - HIOS_GFX_CONTROL_CENTER_DARK.side_margin -
          HIOS_GFX_CONTROL_CENTER_DARK.width);
    CHECK(layout.y == (int32_t)HIOS_GFX_THEME_MENUBAR_HEIGHT +
          HIOS_GFX_CONTROL_CENTER_DARK.top_gap);
    CHECK(layout.toggle_count == 4u && layout.slider_count == 2u);
    CHECK(layout.height < 400);

    const int32_t toggle_x =
        layout.toggles[0].x + layout.toggles[0].width / 2;
    const int32_t toggle_y =
        layout.toggles[0].y + layout.toggles[0].height / 2;
    CHECK(hios_gfx_control_center_hit_test(
          &panel, &HIOS_GFX_CONTROL_CENTER_DARK, &font,
          480u, 400u, toggle_x, toggle_y, &hit) == HIOS_GFX_OK);
    CHECK(hit.kind == HIOS_GFX_CONTROL_CENTER_HIT_TOGGLE);
    CHECK(hit.control_id == 1u && hit.control_index == 0u);
    CHECK(hios_gfx_control_center_set_toggle(&panel, 1u, 0) == HIOS_GFX_OK);
    CHECK(panel.toggles[0].enabled == 0u);
    CHECK(hios_gfx_control_center_set_toggle(&panel, 999u, 1) ==
          HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_control_center_set_toggle(&panel, 1u, 2) ==
          HIOS_GFX_BAD_ARGUMENT);

    const int32_t slider_x =
        layout.sliders[1].track_x + layout.sliders[1].track_width / 2;
    const int32_t slider_y =
        layout.sliders[1].y + layout.sliders[1].height / 2;
    CHECK(hios_gfx_control_center_hit_test(
          &panel, &HIOS_GFX_CONTROL_CENTER_DARK, &font,
          480u, 400u, slider_x, slider_y, &hit) == HIOS_GFX_OK);
    CHECK(hit.kind == HIOS_GFX_CONTROL_CENTER_HIT_SLIDER);
    CHECK(hit.control_id == 11u && hit.value_percent >= 49u &&
          hit.value_percent <= 51u);
    CHECK(hios_gfx_control_center_set_slider(&panel, 11u, 88u) == HIOS_GFX_OK);
    CHECK(panel.sliders[1].value_percent == 88u);
    CHECK(hios_gfx_control_center_set_slider(&panel, 11u, 101u) ==
          HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_control_center_set_slider(&panel, 999u, 10u) ==
          HIOS_GFX_NOT_FOUND);

    CHECK(hios_gfx_surface_init(
          &surface, 480u, 400u, 480u, HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);
    const size_t required = hios_gfx_blur_workspace_bytes(
        &surface, layout.x, layout.y, layout.width, layout.height,
        HIOS_GFX_CONTROL_CENTER_DARK.background->blur_radius);
    CHECK(required > 0u && required < sizeof(workspace));
    uint32_t before[480u * 400u];
    memcpy(before, pixels, sizeof(pixels));
    CHECK(hios_gfx_control_center_render(
          &surface, &panel, &HIOS_GFX_CONTROL_CENTER_DARK, &font,
          workspace, required - 1u) == HIOS_GFX_BUFFER_TOO_SMALL);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_control_center_render(
          &surface, &panel, &HIOS_GFX_CONTROL_CENTER_DARK, &font,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(pixels[(layout.y + 2) * 480u +
          layout.x + layout.width / 2] != UINT32_C(0xff080b10));
    CHECK(pixels[0] == UINT32_C(0xff080b10));

    CHECK(hios_gfx_control_center_set_open(&panel, 0) == HIOS_GFX_OK);
    CHECK(hios_gfx_control_center_hit_test(
          &panel, &HIOS_GFX_CONTROL_CENTER_DARK, &font,
          480u, 400u, toggle_x, toggle_y, &hit) == HIOS_GFX_NOT_FOUND);

    config.toggle_count = HIOS_GFX_CONTROL_CENTER_MAX_TOGGLES + 1u;
    hios_gfx_control_center_t before_invalid = panel;
    CHECK(hios_gfx_control_center_init(&panel, &config) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(memcmp(&panel, &before_invalid, sizeof(panel)) == 0);

    puts("HIOS_GFX_CONTROL_CENTER_TESTS_PASSED");
    printf("HIOS_GFX_CONTROL_CENTER_CHECKS=%u\n", checks);
    return 0;
}
