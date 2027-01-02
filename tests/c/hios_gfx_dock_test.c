/* HIOS bounded Dock layout/render/hit-test tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_dock.h"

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
    static const hios_gfx_dock_item_t items[5] = {
        { 1u, HIOS_GFX_DOCK_ITEM_RUNNING,
          UINT32_C(0xff284f79), UINT32_C(0xfff4f7fb),
          HIOS_GFX_DOCK_ICON_BROWSER, { 0u, 0u, 0u } },
        { 2u, 0u, UINT32_C(0xff3a6554), UINT32_C(0xfff4f7fb),
          HIOS_GFX_DOCK_ICON_FILES, { 0u, 0u, 0u } },
        { 0u, HIOS_GFX_DOCK_ITEM_SEPARATOR,
          0u, 0u, 0u, { 0u, 0u, 0u } },
        { 3u, 0u, UINT32_C(0xff70543c), UINT32_C(0xfff4f7fb),
          HIOS_GFX_DOCK_ICON_TERMINAL, { 0u, 0u, 0u } },
        { 4u, 0u, UINT32_C(0xff485078), UINT32_C(0xfff4f7fb),
          HIOS_GFX_DOCK_ICON_SETTINGS, { 0u, 0u, 0u } }
    };
    hios_gfx_dock_item_t invalid_items[5];
    hios_gfx_dock_t dock;
    hios_gfx_dock_layout_t layout;
    uint32_t pixels[320u * 240u];
    static _Alignas(16) uint8_t workspace[512u * 1024u];
    hios_gfx_surface_t surface;
    uint32_t item_index = HIOS_GFX_DOCK_NO_ITEM;

    for (size_t i = 0u; i < 320u * 240u; ++i)
        pixels[i] = UINT32_C(0xff080b10);

    CHECK(hios_gfx_dock_init(&dock, items, 5u) == HIOS_GFX_OK);
    CHECK(dock.count == 5u);
    CHECK((dock.items[0].flags & HIOS_GFX_DOCK_ITEM_RUNNING) != 0u);
    CHECK(hios_gfx_dock_set_running(&dock, 2u, 1) == HIOS_GFX_OK);
    CHECK((dock.items[1].flags & HIOS_GFX_DOCK_ITEM_RUNNING) != 0u);
    CHECK(hios_gfx_dock_set_running(&dock, 2u, 0) == HIOS_GFX_OK);
    CHECK((dock.items[1].flags & HIOS_GFX_DOCK_ITEM_RUNNING) == 0u);
    CHECK(hios_gfx_dock_set_running(&dock, 999u, 1) == HIOS_GFX_NOT_FOUND);
    CHECK(hios_gfx_dock_set_running(&dock, 2u, 2) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_dock_set_hovered(&dock, 2u) == HIOS_GFX_OK);
    CHECK(dock.hovered_app_id == 2u);
    CHECK(hios_gfx_dock_set_hovered(&dock, 999u) == HIOS_GFX_NOT_FOUND);
    CHECK(dock.hovered_app_id == 2u);
    CHECK(hios_gfx_dock_set_hovered(&dock, 0u) == HIOS_GFX_OK);
    CHECK(dock.hovered_app_id == 0u);

    CHECK(hios_gfx_dock_layout(
          &dock, &HIOS_GFX_DOCK_DARK, 320u, 240u, &layout) == HIOS_GFX_OK);
    CHECK(layout.count == 5u);
    CHECK(HIOS_GFX_DOCK_DARK.icon_size == HIOS_GFX_THEME_DOCK_ICON_SIZE);
    CHECK(HIOS_GFX_DOCK_DARK.min_icon_size == HIOS_GFX_THEME_DOCK_MIN_ICON_SIZE);
    CHECK(HIOS_GFX_DOCK_DARK.max_width == HIOS_GFX_THEME_DOCK_MAX_WIDTH);
    CHECK(HIOS_GFX_DOCK_DARK.panel->tint == HIOS_GFX_THEME_DOCK_GLASS_TINT);
    CHECK(HIOS_GFX_DOCK_DARK.tile_radius == HIOS_GFX_THEME_DOCK_TILE_RADIUS);
    CHECK(layout.width <= 320);
    CHECK(layout.height > 0);
    CHECK(layout.x >= 0 && layout.y >= 0);
    CHECK(layout.icon_size >= HIOS_GFX_DOCK_DARK.min_icon_size);
    CHECK(layout.items[2].app_id == 0u);
    CHECK((layout.items[2].flags & HIOS_GFX_DOCK_ITEM_SEPARATOR) != 0u);

    const int32_t first_center_x =
        layout.items[0].x + layout.items[0].width / 2;
    const int32_t first_center_y =
        layout.items[0].y + layout.items[0].height / 2;
    CHECK(hios_gfx_dock_hit_test(
          &dock, &HIOS_GFX_DOCK_DARK, 320u, 240u,
          first_center_x, first_center_y, &item_index) == HIOS_GFX_OK);
    CHECK(item_index == 0u);

    /* Hover enlarges the first icon by 4 px per edge; its visible extension
     * must remain hittable, while the next icon's normal bounds take priority. */
    CHECK(hios_gfx_dock_set_hovered(&dock, 1u) == HIOS_GFX_OK);
    CHECK(hios_gfx_dock_hit_test(
          &dock, &HIOS_GFX_DOCK_DARK, 320u, 240u,
          layout.items[0].x - 3, first_center_y, &item_index) == HIOS_GFX_OK);
    CHECK(item_index == 0u);
    CHECK(hios_gfx_dock_hit_test(
          &dock, &HIOS_GFX_DOCK_DARK, 320u, 240u,
          layout.items[0].x + layout.items[0].width + 3,
          first_center_y, &item_index) == HIOS_GFX_OK);
    CHECK(item_index == 0u);
    const int32_t second_center_x =
        layout.items[1].x + layout.items[1].width / 2;
    const int32_t second_center_y =
        layout.items[1].y + layout.items[1].height / 2;
    CHECK(hios_gfx_dock_hit_test(
          &dock, &HIOS_GFX_DOCK_DARK, 320u, 240u,
          second_center_x, second_center_y, &item_index) == HIOS_GFX_OK);
    CHECK(item_index == 1u);
    CHECK(hios_gfx_dock_set_hovered(&dock, 0u) == HIOS_GFX_OK);

    const int32_t separator_center_x =
        layout.items[2].x + layout.items[2].width / 2;
    const int32_t separator_center_y =
        layout.items[2].y + layout.items[2].height / 2;
    CHECK(hios_gfx_dock_hit_test(
          &dock, &HIOS_GFX_DOCK_DARK, 320u, 240u,
          separator_center_x, separator_center_y, &item_index) == HIOS_GFX_OK);
    CHECK(item_index == 2u);
    CHECK(hios_gfx_dock_hit_test(
          &dock, &HIOS_GFX_DOCK_DARK, 320u, 240u,
          0, 0, &item_index) == HIOS_GFX_NOT_FOUND);
    CHECK(item_index == HIOS_GFX_DOCK_NO_ITEM);
    CHECK(hios_gfx_dock_layout(
          &dock, &HIOS_GFX_DOCK_DARK, 64u, 64u, &layout) ==
          HIOS_GFX_BAD_GEOMETRY);

    CHECK(hios_gfx_surface_init(
          &surface, 320u, 240u, 320u,
          HIOS_GFX_ARGB8888_PREMULTIPLIED,
          pixels, sizeof(pixels)) == HIOS_GFX_OK);
    const size_t required = hios_gfx_blur_workspace_bytes(
        &surface, layout.x, layout.y, layout.width, layout.height,
        HIOS_GFX_DOCK_DARK.panel->blur_radius);
    CHECK(required > 0u && required < sizeof(workspace));
    /*
     * Shared vector glyphs use bounded stack-local scratch. With backdrop
     * blur disabled, the Dock must render without a caller workspace.
     */
    hios_gfx_dock_style_t opaque_style = HIOS_GFX_DOCK_DARK;
    hios_gfx_glass_style_t opaque_panel = *HIOS_GFX_DOCK_DARK.panel;
    opaque_panel.blur_radius = 0u;
    opaque_style.panel = &opaque_panel;
    CHECK(hios_gfx_dock_render(
          &surface, &dock, &opaque_style, NULL, 0u) == HIOS_GFX_OK);

    uint32_t before[320u * 240u];
    memcpy(before, pixels, sizeof(pixels));
    CHECK(hios_gfx_dock_render(
          &surface, &dock, &HIOS_GFX_DOCK_DARK,
          workspace, required - 1u) == HIOS_GFX_BUFFER_TOO_SMALL);
    CHECK(memcmp(before, pixels, sizeof(pixels)) == 0);
    CHECK(hios_gfx_dock_render(
          &surface, &dock, &HIOS_GFX_DOCK_DARK,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(pixels[0] == UINT32_C(0xff080b10));
    CHECK(pixels[(size_t)(layout.items[0].y + layout.icon_size - 8) * 320u +
                 (size_t)(layout.items[0].x + layout.icon_size - 8)] ==
          items[0].tile_color);

    /* Curved paths must produce both solid and antialiased edge coverage. */
    uint32_t solid_icon_pixels = 0u;
    uint32_t blended_icon_pixels = 0u;
    for (int32_t y = layout.items[0].y + 4;
         y < layout.items[0].y + layout.icon_size - 4; ++y) {
        for (int32_t x = layout.items[0].x + 4;
             x < layout.items[0].x + layout.icon_size - 4; ++x) {
            const uint32_t pixel = pixels[(size_t)y * 320u + (size_t)x];
            if (pixel == items[0].glyph_color) ++solid_icon_pixels;
            else if (pixel != UINT32_C(0xff080b10)) ++blended_icon_pixels;
        }
    }
    CHECK(solid_icon_pixels > 100u);
    CHECK(blended_icon_pixels > 0u);
    uint32_t unhovered_pixels[320u * 240u];
    memcpy(unhovered_pixels, pixels, sizeof(unhovered_pixels));
    CHECK(hios_gfx_dock_set_hovered(&dock, 2u) == HIOS_GFX_OK);
    CHECK(hios_gfx_dock_render(
          &surface, &dock, &HIOS_GFX_DOCK_DARK,
          workspace, sizeof(workspace)) == HIOS_GFX_OK);
    CHECK(memcmp(unhovered_pixels, pixels, sizeof(unhovered_pixels)) != 0);
    CHECK(dock.hovered_app_id == 2u);
    CHECK(hios_gfx_dock_set_hovered(&dock, 0u) == HIOS_GFX_OK);

    hios_gfx_dock_t before_invalid = dock;
    memcpy(invalid_items, items, sizeof(items));
    invalid_items[1].app_id = invalid_items[0].app_id;
    CHECK(hios_gfx_dock_init(&dock, invalid_items, 5u) ==
          HIOS_GFX_CORRUPT_STATE);
    CHECK(memcmp(&dock, &before_invalid, sizeof(dock)) == 0);
    memcpy(invalid_items, items, sizeof(items));
    invalid_items[1].tile_color = UINT32_C(0x10112233);
    CHECK(hios_gfx_dock_init(&dock, invalid_items, 5u) ==
          HIOS_GFX_CORRUPT_STATE);
    CHECK(memcmp(&dock, &before_invalid, sizeof(dock)) == 0);
    CHECK(hios_gfx_dock_init(&dock, items, 0u) == HIOS_GFX_BAD_ARGUMENT);
    CHECK(hios_gfx_dock_init(&dock, items, HIOS_GFX_DOCK_MAX_ITEMS + 1u) ==
          HIOS_GFX_BAD_ARGUMENT);

    puts("HIOS_GFX_DOCK_TESTS_PASSED");
    printf("HIOS_GFX_DOCK_CHECKS=%u\n", checks);
    return 0;
}
