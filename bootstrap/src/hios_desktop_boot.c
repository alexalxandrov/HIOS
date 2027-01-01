/*
 * HIOS Stage 1 static desktop renderer.
 *
 * The initial root task is the only writer of the validated GOP scanout
 * mapping. All visual composition happens in bounded, caller-owned software
 * surfaces; no physical address or seL4 capability enters the graphics API.
 *
 * The HIOS seL4 handoff extension preserves the six Multiboot2 GOP channel
 * mask bytes. Stage 1 validates the exact RGBX/BGRX layout and packs full-color
 * pixels into the selected scanout byte order before presentation.
 *
 * SPDX-License-Identifier: MIT
 */
#include "hios_desktop_boot.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "hios_gfx_control_center.h"
#include "hios_gfx_desktop_shell.h"
#include "hios_gfx_damage.h"
#include "hios_gfx_launcher.h"
#include "hios_gfx_menu_controller.h"
#include "hios_gfx_menu_popover.h"
#include "hios_gfx_scene.h"
#include "hios_gfx_wallpaper.h"
#include "hios_gfx_window_chrome.h"
#include "hios_glass.h"

#define HIOS_DESKTOP_BOOT_MAX_WIDTH 1920u
#define HIOS_DESKTOP_BOOT_MAX_HEIGHT 1080u
#define HIOS_DESKTOP_BOOT_MAX_PIXELS \
    (HIOS_DESKTOP_BOOT_MAX_WIDTH * HIOS_DESKTOP_BOOT_MAX_HEIGHT)
#define HIOS_DESKTOP_BOOT_WINDOW_MAX_WIDTH 1120u
#define HIOS_DESKTOP_BOOT_WINDOW_MAX_HEIGHT 720u
#define HIOS_DESKTOP_BOOT_WORKSPACE_BYTES (256u * 1024u)
#define HIOS_DESKTOP_BOOT_MENU_COUNT 4u

/* Render directly into the one GOP mapping; no full-screen BSS staging copies. */
static _Alignas(16) uint8_t render_workspace[HIOS_DESKTOP_BOOT_WORKSPACE_BYTES];

#define HIOS_DESKTOP_BOOT_GLYPH_COUNT 43u

static const uint8_t glyph_rows_5x7[HIOS_DESKTOP_BOOT_GLYPH_COUNT][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* space */
    {0x0e,0x11,0x11,0x1f,0x11,0x11,0x11}, /* A */
    {0x1e,0x11,0x11,0x1e,0x11,0x11,0x1e}, /* B */
    {0x0f,0x10,0x10,0x10,0x10,0x10,0x0f}, /* C */
    {0x1e,0x11,0x11,0x11,0x11,0x11,0x1e}, /* D */
    {0x1f,0x10,0x10,0x1e,0x10,0x10,0x1f}, /* E */
    {0x1f,0x10,0x10,0x1e,0x10,0x10,0x10}, /* F */
    {0x0f,0x10,0x10,0x17,0x11,0x11,0x0f}, /* G */
    {0x11,0x11,0x11,0x1f,0x11,0x11,0x11}, /* H */
    {0x1f,0x04,0x04,0x04,0x04,0x04,0x1f}, /* I */
    {0x07,0x02,0x02,0x02,0x12,0x12,0x0c}, /* J */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* K */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1f}, /* L */
    {0x11,0x1b,0x15,0x15,0x11,0x11,0x11}, /* M */
    {0x11,0x19,0x19,0x15,0x13,0x13,0x11}, /* N */
    {0x0e,0x11,0x11,0x11,0x11,0x11,0x0e}, /* O */
    {0x1e,0x11,0x11,0x1e,0x10,0x10,0x10}, /* P */
    {0x0e,0x11,0x11,0x11,0x15,0x12,0x0d}, /* Q */
    {0x1e,0x11,0x11,0x1e,0x14,0x12,0x11}, /* R */
    {0x0f,0x10,0x10,0x0e,0x01,0x01,0x1e}, /* S */
    {0x1f,0x04,0x04,0x04,0x04,0x04,0x04}, /* T */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0e}, /* U */
    {0x11,0x11,0x11,0x11,0x11,0x0a,0x04}, /* V */
    {0x11,0x11,0x11,0x15,0x15,0x15,0x0a}, /* W */
    {0x11,0x11,0x0a,0x04,0x0a,0x11,0x11}, /* X */
    {0x11,0x11,0x0a,0x04,0x04,0x04,0x04}, /* Y */
    {0x1f,0x01,0x02,0x04,0x08,0x10,0x1f}, /* Z */
    {0x0e,0x11,0x13,0x15,0x19,0x11,0x0e}, /* 0 */
    {0x04,0x0c,0x04,0x04,0x04,0x04,0x0e}, /* 1 */
    {0x0e,0x11,0x01,0x02,0x04,0x08,0x1f}, /* 2 */
    {0x1e,0x01,0x01,0x0e,0x01,0x01,0x1e}, /* 3 */
    {0x02,0x06,0x0a,0x12,0x1f,0x02,0x02}, /* 4 */
    {0x1f,0x10,0x10,0x1e,0x01,0x01,0x1e}, /* 5 */
    {0x0e,0x10,0x10,0x1e,0x11,0x11,0x0e}, /* 6 */
    {0x1f,0x01,0x02,0x04,0x08,0x08,0x08}, /* 7 */
    {0x0e,0x11,0x11,0x0e,0x11,0x11,0x0e}, /* 8 */
    {0x0e,0x11,0x11,0x0f,0x01,0x01,0x0e}, /* 9 */
    {0x01,0x02,0x02,0x04,0x08,0x08,0x10}, /* / */
    {0x00,0x04,0x04,0x00,0x04,0x04,0x00}, /* : */
    {0x00,0x00,0x00,0x00,0x00,0x0c,0x0c}, /* . */
    {0x00,0x00,0x00,0x1f,0x00,0x00,0x00}, /* - */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1f}, /* _ */
    {0x0e,0x11,0x01,0x02,0x04,0x00,0x04}  /* ? fallback */
};

/* The gfx font keeps its original sorted A-Z/space glyph contract.
 * draw_scaled_text uses the separate extended glyph_rows_5x7 table above. */
static uint8_t glyph_bitmaps[27][7];
static hios_gfx_glyph_t glyphs[27];
static hios_gfx_font_t boot_font;
static bool boot_font_ready;

static int desktop_boot_fail(const char *step, int status)
{
    printf("HIOS_DESKTOP_STAGE1_ERROR step=%s status=%d\n", step, status);
    fflush(stdout);
    return -1;
}

static hios_gfx_surface_t screen_surface;

static hios_display_mode_t boot_display_mode;
static size_t boot_scanout_bytes;
static uint32_t boot_window_x, boot_window_y;
static uint32_t boot_window_width, boot_window_height;
static uint32_t boot_window_restore_x, boot_window_restore_y;
static uint32_t boot_window_restore_width, boot_window_restore_height;
static int boot_window_visible = 1;
static int boot_window_minimized;
static int boot_window_zoomed;
static int boot_window_dragging;
static int32_t boot_window_drag_offset_x, boot_window_drag_offset_y;
static int boot_desktop_ready;
static int boot_keyboard_ready = -1;
static int boot_pointer_ready = -1;
static uint32_t boot_active_app_id;
static hios_file_manager_snapshot_t boot_file_manager_snapshot;
static int boot_file_manager_snapshot_valid;
static int boot_file_manager_shell_active;
static uint32_t boot_file_manager_selection;
static hios_desktop_file_manager_action_t boot_file_manager_action;
static int boot_file_manager_action_pending;
static char boot_file_manager_preview[65];
static int boot_file_manager_preview_valid;
static int32_t pointer_x, pointer_y;
static int64_t pointer_x_16_16, pointer_y_16_16;
static int pointer_caps_lock, pointer_caps_key_down;
#define HIOS_BOOT_POINTER_WIDTH 12u
#define HIOS_BOOT_POINTER_HEIGHT 18u
static uint32_t pointer_backup[HIOS_BOOT_POINTER_WIDTH * HIOS_BOOT_POINTER_HEIGHT];
static uint32_t pointer_backup_width, pointer_backup_height;
static int32_t pointer_backup_x, pointer_backup_y;
static int pointer_backup_valid;
#define HIOS_BOOT_DOCK_BACKUP_WIDTH 512u
#define HIOS_BOOT_DOCK_BACKUP_HEIGHT 96u
#define HIOS_BOOT_DOCK_BACKUP_BYTES \
    (HIOS_BOOT_DOCK_BACKUP_WIDTH * HIOS_BOOT_DOCK_BACKUP_HEIGHT * sizeof(uint32_t))
_Static_assert(HIOS_BOOT_DOCK_BACKUP_BYTES <= HIOS_DESKTOP_BOOT_WORKSPACE_BYTES,
               "Dock underlay must fit the bounded boot render workspace");
static uint32_t dock_underlay_x, dock_underlay_y;
static uint32_t dock_underlay_width, dock_underlay_height;
static int dock_underlay_valid;
static uint32_t full_frame_redraw_count, partial_dock_redraw_count;
static uint32_t partial_window_redraw_count;

static void pointer_restore(void);
static void pointer_draw(void);
static int redraw_desktop(void);
static int redraw_dock_hover(void);
static int redraw_window_drag_region(
    uint32_t old_x, uint32_t old_y, uint32_t new_x, uint32_t new_y);
static int capture_dock_underlay(void);
static int restore_dock_underlay(void);
static uint32_t count_chromatic_scanout_samples(void);


/* The boot preview uses the documented opaque dark fallback: geometry and
 * palette stay coherent while live blur is disabled. The 256 KiB scratch ceiling
 * is chosen so root BSS leaves the initial-task stack/child-VSpace guard region
 * untouched; the regular desktop retains its independent live-blur profiles. */
static hios_gfx_glass_style_t boot_panel_glass;
static hios_gfx_glass_style_t boot_menubar_glass;
static hios_gfx_glass_style_t boot_dock_glass;
static hios_gfx_glass_style_t boot_control_center_glass;
static hios_gfx_glass_style_t boot_popover_glass;
static hios_gfx_glass_style_t boot_launcher_glass;
static hios_gfx_glass_style_t boot_window_glass;
static hios_gfx_menubar_style_t boot_menubar_style;
static hios_gfx_dock_style_t boot_dock_style;
static hios_gfx_control_center_style_t boot_control_center_style;
static hios_gfx_menu_popover_style_t boot_popover_style;
static hios_gfx_launcher_style_t boot_launcher_style;
static hios_gfx_window_chrome_style_t boot_window_style;

static hios_gfx_menubar_t menubar;
static hios_gfx_menu_popover_t popovers[HIOS_DESKTOP_BOOT_MENU_COUNT];
static hios_gfx_menu_popover_t *popover_ptrs[HIOS_DESKTOP_BOOT_MENU_COUNT];
static hios_gfx_menu_controller_t menu_controller;
static hios_gfx_dock_t dock;
static hios_gfx_control_center_t control_center;
static hios_gfx_launcher_t launcher;
static hios_gfx_desktop_shell_t desktop_shell;

static const hios_gfx_dock_item_t dock_items[] = {
    { 1u, HIOS_GFX_DOCK_ITEM_RUNNING, UINT32_C(0xff405c78),
      UINT32_C(0xfff4f7fb), HIOS_GFX_DOCK_ICON_GRID, {0u,0u,0u} },
    { 2u, 0u, UINT32_C(0xff345c72),
      UINT32_C(0xfff4f7fb), HIOS_GFX_DOCK_ICON_FILES, {0u,0u,0u} },
    { 3u, 0u, UINT32_C(0xff4d526d),
      UINT32_C(0xfff4f7fb), HIOS_GFX_DOCK_ICON_BROWSER, {0u,0u,0u} },
    { 4u, 0u, UINT32_C(0xff46515d),
      UINT32_C(0xfff4f7fb), HIOS_GFX_DOCK_ICON_TERMINAL, {0u,0u,0u} },
    { 5u, 0u, UINT32_C(0xff5b526d),
      UINT32_C(0xfff4f7fb), HIOS_GFX_DOCK_ICON_SETTINGS, {0u,0u,0u} },
    { 6u, 0u, UINT32_C(0xff4e5660),
      UINT32_C(0xfff4f7fb), HIOS_GFX_DOCK_ICON_TRASH, {0u,0u,0u} }
};

/* Keep the Dock's model visible in OVMF failure evidence without weakening
 * validation or attempting to repair an unexpected state. */
static void log_dock_state(
    const char *stage, int status, uint32_t app_id, int running,
    bool include_items)
{
    printf("HIOS_DESKTOP_DOCK_DIAGNOSTIC stage=%s magic=0x%08x"
           " expected_magic=0x%08x count=%u hovered=%u status=%d"
           " app_id=%u requested_running=%d\\n",
           stage, (unsigned)dock.magic, (unsigned)HIOS_GFX_DOCK_MAGIC,
           (unsigned)dock.count, (unsigned)dock.hovered_app_id, status,
           (unsigned)app_id, running);
    if (!include_items) return;

    uint32_t item_count = dock.count;
    if (item_count > HIOS_GFX_DOCK_MAX_ITEMS)
        item_count = HIOS_GFX_DOCK_MAX_ITEMS;
    for (uint32_t i = 0u; i < item_count; ++i) {
        const hios_gfx_dock_item_t *item = &dock.items[i];
        printf("HIOS_DESKTOP_DOCK_ITEM index=%u app_id=%u flags=0x%08x"
               " tile=0x%08x glyph=0x%08x icon=%u reserved=%u/%u/%u\\n",
               (unsigned)i, (unsigned)item->app_id, (unsigned)item->flags,
               (unsigned)item->tile_color, (unsigned)item->glyph_color,
               (unsigned)item->icon_kind, (unsigned)item->reserved[0],
               (unsigned)item->reserved[1], (unsigned)item->reserved[2]);
    }
}

static const char *const menu_labels[HIOS_DESKTOP_BOOT_MENU_COUNT] = {
    "HIOS", "FILE", "VIEW", "HELP"
};

static const char *const popover_labels[HIOS_DESKTOP_BOOT_MENU_COUNT] = {
    "ABOUT HIOS", "OPEN FILE", "FULL SCREEN", "HELP"
};

static const char *const launcher_labels[] = {
    "FILES", "TERMINAL", "SETTINGS", "ACTIVITY"
};

static const char *const launcher_details[] = {
    "FILE MANAGER", "SYSTEM CONSOLE", "SYSTEM SETTINGS", "SYSTEM STATUS"
};

static size_t text_length(const char *text)
{
    size_t length = 0u;
    if (text == NULL) return 0u;
    while (text[length] != '\0') ++length;
    return length;
}

static bool ascii_text_valid(const char *text)
{
    if (text == NULL) return false;
    for (size_t i = 0u; text[i] != '\0'; ++i)
        if (text[i] != ' ' && (text[i] < 'A' || text[i] > 'Z'))
            return false;
    return true;
}

static int copy_codepoints(
    uint32_t *destination, size_t capacity,
    const char *text, size_t *length_out)
{
    if (destination == NULL || length_out == NULL ||
        !ascii_text_valid(text))
        return -1;
    const size_t length = text_length(text);
    if (length == 0u || length > capacity) return -1;
    for (size_t i = 0u; i < length; ++i)
        destination[i] = (uint32_t)(uint8_t)text[i];
    *length_out = length;
    return 0;
}

static int initialize_font(void)
{
    if (boot_font_ready) return 0;
    for (uint32_t i = 0u; i < 27u; ++i) {
        for (uint32_t row = 0u; row < 7u; ++row)
            glyph_bitmaps[i][row] = (uint8_t)(glyph_rows_5x7[i][row] << 3);
        glyphs[i] = (hios_gfx_glyph_t) {
            .codepoint = i == 0u ? 32u : 64u + i,
            .width = 5u,
            .height = 7u,
            .stride_bytes = 1u,
            .advance = 6u,
            .bearing_x = 0,
            .bearing_y = 7,
            .bitmap = glyph_bitmaps[i],
            .bitmap_bytes = sizeof(glyph_bitmaps[i])
        };
    }
    boot_font = (hios_gfx_font_t) {
        .glyphs = glyphs,
        .glyph_count = 27u,
        .line_height = 9u
    };
    boot_font_ready = true;
    return 0;
}

static int glyph_index(char character)
{
    if (character == ' ') return 0;
    if (character >= 'a' && character <= 'z')
        character = (char)(character - 'a' + 'A');
    if (character >= 'A' && character <= 'Z')
        return (int)(character - 'A') + 1;
    if (character >= '0' && character <= '9')
        return (int)(character - '0') + 27;
    switch (character) {
    case '/': return 37;
    case ':': return 38;
    case '.': return 39;
    case '-': return 40;
    case '_': return 41;
    default: return 42;
    }
}

static bool render_text_valid(const char *text)
{
    if (text == NULL) return false;
    /*
     * Text is bounded before drawing. Unsupported bytes are rendered through
     * the fallback glyph in glyph_index(), so UTF-8 names cannot abort Stage 1.
     */
    for (size_t i = 0u; text[i] != '\0'; ++i) {
        if (i >= 112u) return false;
    }
    return true;
}

static int draw_scaled_text(
    hios_gfx_surface_t *surface, const char *text,
    int32_t x, int32_t top, uint32_t scale, uint32_t color)
{
    if (surface == NULL || text == NULL || scale == 0u ||
        scale > 4u || !render_text_valid(text))
        return -1;
    int64_t pen_x = x;
    for (size_t i = 0u; text[i] != '\0'; ++i) {
        const int index = glyph_index(text[i]);
        for (uint32_t gy = 0u; gy < 7u; ++gy) {
            const uint8_t bits = glyph_rows_5x7[index][gy];
            for (uint32_t gx = 0u; gx < 5u; ++gx) {
                if ((bits & (uint8_t)(1u << (4u - gx))) == 0u) continue;
                const int64_t px = pen_x + (int64_t)gx * scale;
                const int64_t py = (int64_t)top + (int64_t)gy * scale;
                if (px < INT32_MIN || px > INT32_MAX ||
                    py < INT32_MIN || py > INT32_MAX)
                    return -1;
                const hios_gfx_status_t status = hios_gfx_fill_rect(
                    surface, (int32_t)px, (int32_t)py,
                    (int32_t)scale, (int32_t)scale, color);
                if (status != HIOS_GFX_OK) return -1;
            }
        }
        pen_x += (int64_t)6u * scale;
        if (pen_x > INT32_MAX) return -1;
    }
    return 0;
}

static int initialize_boot_styles(void)
{
    boot_panel_glass = HIOS_GFX_GLASS_DARK_PANEL;
    boot_panel_glass.blur_radius = 0u;

    boot_menubar_glass = *HIOS_GFX_MENUBAR_DARK.background;
    boot_menubar_glass.blur_radius = 0u;
    boot_menubar_style = HIOS_GFX_MENUBAR_DARK;
    boot_menubar_style.background = &boot_menubar_glass;

    boot_dock_glass = *HIOS_GFX_DOCK_DARK.panel;
    boot_dock_glass.blur_radius = 0u;
    boot_dock_style = HIOS_GFX_DOCK_DARK;
    boot_dock_style.panel = &boot_dock_glass;

    boot_control_center_glass = *HIOS_GFX_CONTROL_CENTER_DARK.background;
    boot_control_center_glass.blur_radius = 0u;
    boot_control_center_style = HIOS_GFX_CONTROL_CENTER_DARK;
    boot_control_center_style.background = &boot_control_center_glass;

    boot_popover_glass = *HIOS_GFX_MENU_POPOVER_DARK.background;
    boot_popover_glass.blur_radius = 0u;
    boot_popover_style = HIOS_GFX_MENU_POPOVER_DARK;
    boot_popover_style.background = &boot_popover_glass;

    boot_launcher_glass = *HIOS_GFX_LAUNCHER_DARK.background;
    boot_launcher_glass.blur_radius = 0u;
    boot_launcher_style = HIOS_GFX_LAUNCHER_DARK;
    boot_launcher_style.background = &boot_launcher_glass;

    boot_window_glass = *HIOS_GFX_WINDOW_CHROME_DARK.glass;
    boot_window_glass.blur_radius = 0u;
    boot_window_style = HIOS_GFX_WINDOW_CHROME_DARK;
    boot_window_style.glass = &boot_window_glass;
    return 0;
}

static int initialize_menu_and_shell(void)
{
    hios_gfx_menubar_config_t bar_config;
    memset(&bar_config, 0, sizeof(bar_config));
    bar_config.active_app_id = 1u;
    size_t active_length = 0u;
    if (copy_codepoints(bar_config.active_app_label,
                        HIOS_GFX_MENUBAR_LABEL_CODEPOINTS,
                        "DESKTOP", &active_length) != 0)
        return -1;
    bar_config.active_app_label_length = (uint16_t)active_length;
    bar_config.menu_count = HIOS_DESKTOP_BOOT_MENU_COUNT;
    for (uint32_t i = 0u; i < HIOS_DESKTOP_BOOT_MENU_COUNT; ++i) {
        bar_config.menus[i].menu_id = i + 1u;
        size_t length = 0u;
        if (copy_codepoints(bar_config.menus[i].label,
                            HIOS_GFX_MENUBAR_LABEL_CODEPOINTS,
                            menu_labels[i], &length) != 0)
            return -1;
        bar_config.menus[i].label_length = (uint16_t)length;
    }
    bar_config.status_count = 1u;
    bar_config.status[0].item_id = 50u;
    bar_config.status[0].icon_kind = HIOS_GFX_MENUBAR_ICON_CONTROL_CENTER;

    if (hios_gfx_menubar_init(&menubar, &bar_config) != HIOS_GFX_OK)
        return -1;

    for (uint32_t i = 0u; i < HIOS_DESKTOP_BOOT_MENU_COUNT; ++i) {
        hios_gfx_menu_popover_config_t config;
        memset(&config, 0, sizeof(config));
        config.menu_id = i + 1u;
        config.item_count = 1u;
        config.items[0].item_id = 100u + i;
        config.items[0].flags = 0u;
        size_t length = 0u;
        if (copy_codepoints(config.items[0].label,
                            HIOS_GFX_MENU_POPOVER_LABEL_CODEPOINTS,
                            popover_labels[i], &length) != 0)
            return -1;
        config.items[0].label_length = (uint16_t)length;
        if (hios_gfx_menu_popover_init(&popovers[i], &config) != HIOS_GFX_OK)
            return -1;
        popover_ptrs[i] = &popovers[i];
    }

    if (hios_gfx_menu_controller_init(
            &menu_controller, &menubar, popover_ptrs,
            HIOS_DESKTOP_BOOT_MENU_COUNT) != HIOS_GFX_OK)
        return -1;

    if (hios_gfx_dock_init(&dock, dock_items,
                           sizeof(dock_items) / sizeof(dock_items[0])) !=
        HIOS_GFX_OK)
        return -1;

    hios_gfx_control_center_config_t control_config;
    memset(&control_config, 0, sizeof(control_config));
    size_t title_length = 0u;
    if (copy_codepoints(control_config.title,
                        HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS,
                        "CONTROL CENTER", &title_length) != 0)
        return -1;
    control_config.title_length = (uint16_t)title_length;
    control_config.toggle_count = 2u;
    control_config.toggles[0].id = 201u;
    control_config.toggles[0].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_WIFI;
    control_config.toggles[0].label_length = 7u;
    (void)copy_codepoints(control_config.toggles[0].label,
                          HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS,
                          "NETWORK", &title_length);
    control_config.toggles[1].id = 202u;
    control_config.toggles[1].icon_kind = HIOS_GFX_CONTROL_CENTER_ICON_DISPLAY;
    control_config.toggles[1].label_length = 7u;
    (void)copy_codepoints(control_config.toggles[1].label,
                          HIOS_GFX_CONTROL_CENTER_LABEL_CODEPOINTS,
                          "DISPLAY", &title_length);
    if (hios_gfx_control_center_init(
            &control_center, &control_config) != HIOS_GFX_OK)
        return -1;

    hios_gfx_launcher_config_t launcher_config;
    memset(&launcher_config, 0, sizeof(launcher_config));
    launcher_config.app_count = 4u;
    for (uint32_t i = 0u; i < launcher_config.app_count; ++i) {
        hios_gfx_launcher_app_t *app = &launcher_config.apps[i];
        app->app_id = 1001u + i;
        app->flags = 0u;
        app->tile_color = UINT32_C(0xff304d69) + (i * UINT32_C(0x00040404));
        app->glyph_color = UINT32_C(0xfff4f7fb);
        app->icon_kind = (uint8_t)(i + 1u);
        size_t label_length = 0u, detail_length = 0u;
        if (copy_codepoints(app->label,
                            HIOS_GFX_LAUNCHER_LABEL_CODEPOINTS,
                            launcher_labels[i], &label_length) != 0 ||
            copy_codepoints(app->detail,
                            HIOS_GFX_LAUNCHER_DETAIL_CODEPOINTS,
                            launcher_details[i], &detail_length) != 0)
            return -1;
        app->label_length = (uint16_t)label_length;
        app->detail_length = (uint16_t)detail_length;
    }
    if (hios_gfx_launcher_init(&launcher, &launcher_config) != HIOS_GFX_OK)
        return -1;

    if (hios_gfx_desktop_shell_init(
            &desktop_shell, &screen_surface, &boot_font,
            &menubar, &dock, &control_center, &menu_controller,
            &boot_menubar_style, &boot_dock_style,
            &boot_control_center_style, &boot_popover_style) !=
        HIOS_GFX_OK)
        return -1;
    if (hios_gfx_desktop_shell_attach_launcher(
            &desktop_shell, &launcher, &boot_launcher_style) !=
        HIOS_GFX_OK)
        return -1;
    return 0;
}

static int render_welcome_window(
    int32_t x, int32_t y, uint32_t width, uint32_t height)
{
    if (!boot_window_visible || boot_window_minimized) return 0;
    const uint32_t background = UINT32_C(0xff111a27);
    const int32_t titlebar_height =
        (int32_t)HIOS_GFX_WINDOW_CHROME_DARK.titlebar_height;
    if (width <= (uint32_t)titlebar_height || height <= (uint32_t)titlebar_height)
        return desktop_boot_fail("welcome_geometry", -1);

    hios_gfx_status_t status = hios_gfx_fill_rect(
        &screen_surface, x, y + titlebar_height,
        (int32_t)width, (int32_t)height - titlebar_height, background);
    if (status != HIOS_GFX_OK)
        return desktop_boot_fail("welcome_body_fill", (int)status);

    const char *window_title = "WELCOME TO HIOS";
    const char *headline = "WELCOME TO HIOS";
    const char *subtitle = "NATIVE DESKTOP PREVIEW";
    const char *const *card_titles = NULL;
    const char *const *card_lines = NULL;
    static const char *const home_titles[3] = {
        "DISPLAY", "GRAPHICS", "SECURITY"
    };
    static const char *const home_lines[3] = {
        "GOP READY", "CPU SOFTWARE", "NO DEVICE CAPS"
    };
    char files_title_text[3][64] = {
        "EMPTY DIRECTORY", "NO ENTRIES", "VFS READY"
    };
    char files_line_text[3][64] = {
        "0 ITEMS", "PATH /", "READ-ONLY SCAN"
    };
    char files_subtitle[112] = "VIRTUAL FILESYSTEM NOT CONNECTED";
    const char *files_titles[3] = {
        files_title_text[0], files_title_text[1], files_title_text[2]
    };
    const char *files_lines[3] = {
        files_line_text[0], files_line_text[1], files_line_text[2]
    };
    if (boot_file_manager_snapshot_valid != 0) {
        (void)snprintf(files_subtitle, sizeof(files_subtitle),
                       "LIVE VFS: %.96s",
                       boot_file_manager_snapshot.current_path);
        const uint32_t first_entry =
            (boot_file_manager_selection / 3u) * 3u;
        for (size_t i = 0u; i < 3u; ++i) {
            const uint32_t entry_index = first_entry + (uint32_t)i;
            if (entry_index < boot_file_manager_snapshot.entry_count) {
                const hios_file_manager_snapshot_entry_t *entry =
                    &boot_file_manager_snapshot.entries[entry_index];
                (void)snprintf(files_title_text[i],
                               sizeof(files_title_text[i]), "%c %.25s",
                               entry_index == boot_file_manager_selection ? '>' : ' ',
                               entry->name);
                (void)snprintf(files_line_text[i],
                               sizeof(files_line_text[i]), "%s %llu B",
                               entry->node_type == HIOS_FILE_MANAGER_NODE_DIRECTORY
                                   ? "DIR" : "FILE",
                               (unsigned long long)entry->size);
            } else if (boot_file_manager_snapshot.entry_count == 0u) {
                (void)snprintf(files_title_text[i],
                               sizeof(files_title_text[i]), "%s",
                               i == 0u ? "EMPTY DIRECTORY" : "NO ENTRY");
                (void)snprintf(files_line_text[i],
                               sizeof(files_line_text[i]), "%s",
                               i == 0u ? "0 ITEMS" : "VFS READY");
            } else {
                (void)snprintf(files_title_text[i],
                               sizeof(files_title_text[i]), "%s",
                               i == 2u && boot_file_manager_snapshot.truncated
                                   ? "MORE ENTRIES" : "VFS READY");
                (void)snprintf(files_line_text[i],
                               sizeof(files_line_text[i]), "%s",
                               i == 2u && boot_file_manager_snapshot.truncated
                                   ? "LISTING TRUNCATED" : "ROOT DIRECTORY");
            }
        }
        if (boot_file_manager_preview_valid != 0) {
            (void)snprintf(files_line_text[2], sizeof(files_line_text[2]),
                           "READ: %.55s", boot_file_manager_preview);
        }
    }
    static const char *const terminal_titles[3] = {
        "TERMINAL", "PROCESS", "SHELL"
    };
    static const char *const terminal_lines[3] = {
        "PREVIEW MODE", "NOT CONNECTED", "NO EXEC BACKEND"
    };
    static const char *const settings_titles[3] = {
        "SETTINGS", "DISPLAY", "INPUT"
    };
    static const char *const settings_lines[3] = {
        "LIVE MODE INFO", "GOP STATUS", "MOUSE AND KEYS"
    };
    static const char *const activity_titles[3] = {
        "ACTIVITY", "INPUT", "DISPLAY"
    };
    static const char *const activity_lines[3] = {
        "EVENT PIPELINE", "BROKER READY", "GOP READY"
    };
    static const char *const browser_titles[3] = {
        "BROWSER", "NETWORK", "WEB"
    };
    static const char *const browser_lines[3] = {
        "PREVIEW MODE", "NOT CONNECTED", "NO NETWORK BACKEND"
    };
    static const char *const trash_titles[3] = {
        "TRASH", "FILES", "STORAGE"
    };
    static const char *const trash_lines[3] = {
        "PREVIEW MODE", "NOT CONNECTED", "NO FILE BACKEND"
    };

    card_titles = home_titles;
    card_lines = home_lines;
    switch (boot_active_app_id) {
    case 1001u:
        window_title = "FILES";
        if (boot_file_manager_snapshot_valid != 0) {
            headline = "FILE MANAGER";
            subtitle = files_subtitle;
        } else {
            headline = "FILES PREVIEW";
            subtitle = "VIRTUAL FILESYSTEM NOT CONNECTED";
        }
        card_titles = files_titles;
        card_lines = files_lines;
        break;
    case 1002u:
        window_title = "TERMINAL";
        headline = "TERMINAL PREVIEW";
        subtitle = "COMMAND SERVICE NOT CONNECTED";
        card_titles = terminal_titles;
        card_lines = terminal_lines;
        break;
    case 1003u:
        window_title = "SETTINGS";
        headline = "SYSTEM SETTINGS";
        subtitle = "CURRENT BOOT CONFIGURATION";
        card_titles = settings_titles;
        card_lines = settings_lines;
        break;
    case 1004u:
        window_title = "ACTIVITY";
        headline = "ACTIVITY MONITOR";
        subtitle = "LIVE INPUT AND DISPLAY STATUS";
        card_titles = activity_titles;
        card_lines = activity_lines;
        break;
    case 1005u:
        window_title = "BROWSER";
        headline = "BROWSER PREVIEW";
        subtitle = "NETWORK SERVICE NOT CONNECTED";
        card_titles = browser_titles;
        card_lines = browser_lines;
        break;
    case 1006u:
        window_title = "TRASH";
        headline = "TRASH PREVIEW";
        subtitle = "FILE SERVICE NOT CONNECTED";
        card_titles = trash_titles;
        card_lines = trash_lines;
        break;
    default:
        break;
    }

    uint32_t title[32];
    size_t title_length = 0u;
    if (copy_codepoints(title, 32u, window_title, &title_length) != 0)
        return desktop_boot_fail("welcome_title_codepoints", -1);
    status = hios_gfx_draw_window_chrome(
        &screen_surface, x, y, (int32_t)width, (int32_t)height,
        &boot_font, title, title_length, &boot_window_style,
        render_workspace, sizeof(render_workspace));
    if (status != HIOS_GFX_OK)
        return desktop_boot_fail("welcome_chrome", (int)status);

    const uint32_t foreground = UINT32_C(0xfff1f5fa);
    const uint32_t muted = UINT32_C(0xffaebccd);
    const int32_t left = x + 40;
    const int32_t top = y + titlebar_height + 28;
    if (draw_scaled_text(&screen_surface, headline,
                         left, top, 3u, foreground) != 0)
        return desktop_boot_fail("welcome_title_text", -1);
    if (draw_scaled_text(&screen_surface, subtitle,
                         left + 2, top + 48, 1u, muted) != 0)
        return desktop_boot_fail("welcome_subtitle_text", -1);

    const int32_t rule_y = top + 78;
    status = hios_gfx_fill_rect(
        &screen_surface, left, rule_y, (int32_t)width - 80, 1,
        UINT32_C(0xff6b7d91));
    if (status != HIOS_GFX_OK)
        return desktop_boot_fail("welcome_separator", (int)status);

    const int32_t card_y = rule_y + 28;
    const int32_t card_height = 118;
    const int32_t card_gap = 14;
    const int32_t content_width = (int32_t)width - 80;
    const int32_t card_width = (content_width - 2 * card_gap) / 3;
    const int32_t card_x[3] = {
        left, left + card_width + card_gap,
        left + 2 * (card_width + card_gap)
    };
    for (unsigned i = 0u; i < 3u; ++i) {
        status = hios_gfx_draw_glass_panel(
            &screen_surface, card_x[i], card_y,
            card_width, card_height, &boot_panel_glass,
            render_workspace, sizeof(render_workspace));
        if (status != HIOS_GFX_OK)
            return desktop_boot_fail("welcome_card_glass", (int)status);
        if (draw_scaled_text(
                &screen_surface, card_titles[i],
                card_x[i] + 14, card_y + 28, 1u, foreground) != 0)
            return desktop_boot_fail("welcome_card_title", (int)i);
        if (draw_scaled_text(
                &screen_surface, card_lines[i],
                card_x[i] + 14, card_y + 68, 1u, muted) != 0)
            return desktop_boot_fail("welcome_card_detail", (int)i);
    }

    const char *input_status = "INPUT INITIALIZING";
    if (boot_keyboard_ready == 0) {
        input_status = "INPUT UNAVAILABLE";
    } else if (boot_keyboard_ready > 0 && boot_pointer_ready > 0) {
        input_status = "KEYBOARD AND POINTER READY";
    } else if (boot_keyboard_ready > 0) {
        input_status = "KEYBOARD READY MOUSE UNAVAILABLE";
    }
    const char *footer = boot_active_app_id == 0u
        ? input_status
        : (boot_active_app_id == 1001u &&
           boot_file_manager_snapshot_valid != 0
            ? "UP/DN SELECT ENTER DIR F4 READ N NEW S SAVE R RENAME DEL DELETE M DIR BS UP F5 REFRESH ESC EXIT"
            : "PREVIEW ONLY PRESS LAUNCHER TO RETURN");
    if (draw_scaled_text(
            &screen_surface, footer,
            left, y + (int32_t)height - 28, 1u, muted) != 0)
        return desktop_boot_fail("welcome_footer", -1);
    return 0;
}

static int pack_surface_region_for_scanout(
    hios_gfx_surface_t *surface, uint32_t pixel_format,
    uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    if (surface == NULL || surface->pixels == NULL ||
        (pixel_format != HIOS_DISPLAY_PIXEL_BGRX8888 &&
         pixel_format != HIOS_DISPLAY_PIXEL_RGBX8888) ||
        x > surface->width || y > surface->height ||
        width > surface->width - x || height > surface->height - y)
        return -1;

    for (uint32_t row_index = y; row_index < y + height; ++row_index) {
        uint32_t *row = surface->pixels +
            (size_t)row_index * surface->stride_pixels + x;
        for (uint32_t column = 0u; column < width; ++column) {
            const uint32_t argb = row[column];
            const uint32_t red = (argb >> 16) & 0xffu;
            const uint32_t green = (argb >> 8) & 0xffu;
            const uint32_t blue = argb & 0xffu;
            row[column] = pixel_format == HIOS_DISPLAY_PIXEL_BGRX8888
                ? (red << 16) | (green << 8) | blue
                : (blue << 16) | (green << 8) | red;
        }
    }
    return 0;
}

static int pack_surface_for_scanout(
    hios_gfx_surface_t *surface, uint32_t pixel_format)
{
    if (surface == NULL) return -1;
    return pack_surface_region_for_scanout(
        surface, pixel_format, 0u, 0u, surface->width, surface->height);
}

static uint32_t *dock_underlay_workspace(void)
{
    return (uint32_t *)(void *)render_workspace;
}

static int boot_glass_workspace_is_unused(void)
{
    return boot_panel_glass.blur_radius == 0u &&
        boot_menubar_glass.blur_radius == 0u &&
        boot_dock_glass.blur_radius == 0u &&
        boot_control_center_glass.blur_radius == 0u &&
        boot_popover_glass.blur_radius == 0u &&
        boot_launcher_glass.blur_radius == 0u &&
        boot_window_glass.blur_radius == 0u;
}

static int capture_dock_underlay(void)
{
    hios_gfx_dock_layout_t layout;
    if (!boot_glass_workspace_is_unused() ||
        hios_gfx_dock_layout(&dock, &boot_dock_style,
            screen_surface.width, screen_surface.height, &layout) != HIOS_GFX_OK ||
        layout.width <= 0 || layout.height <= 0 ||
        (uint32_t)layout.width > HIOS_BOOT_DOCK_BACKUP_WIDTH ||
        (uint32_t)layout.height > HIOS_BOOT_DOCK_BACKUP_HEIGHT ||
        layout.x < 0 || layout.y < 0 ||
        (uint32_t)layout.x > screen_surface.width ||
        (uint32_t)layout.y > screen_surface.height ||
        (uint32_t)layout.width > screen_surface.width - (uint32_t)layout.x ||
        (uint32_t)layout.height > screen_surface.height - (uint32_t)layout.y)
        return -1;

    for (uint32_t row = 0u; row < (uint32_t)layout.height; ++row) {
        const uint32_t *source = screen_surface.pixels +
            ((size_t)(uint32_t)layout.y + row) * screen_surface.stride_pixels +
            (uint32_t)layout.x;
        memcpy(&dock_underlay_workspace()[(size_t)row * HIOS_BOOT_DOCK_BACKUP_WIDTH],
               source, (size_t)(uint32_t)layout.width * sizeof(uint32_t));
    }
    dock_underlay_x = (uint32_t)layout.x;
    dock_underlay_y = (uint32_t)layout.y;
    dock_underlay_width = (uint32_t)layout.width;
    dock_underlay_height = (uint32_t)layout.height;
    dock_underlay_valid = 1;
    return 0;
}

static int restore_dock_underlay(void)
{
    if (!dock_underlay_valid || dock_underlay_width == 0u ||
        dock_underlay_height == 0u ||
        dock_underlay_width > HIOS_BOOT_DOCK_BACKUP_WIDTH ||
        dock_underlay_height > HIOS_BOOT_DOCK_BACKUP_HEIGHT ||
        dock_underlay_x > screen_surface.width ||
        dock_underlay_y > screen_surface.height ||
        dock_underlay_width > screen_surface.width - dock_underlay_x ||
        dock_underlay_height > screen_surface.height - dock_underlay_y)
        return -1;

    for (uint32_t row = 0u; row < dock_underlay_height; ++row) {
        uint32_t *destination = screen_surface.pixels +
            ((size_t)dock_underlay_y + row) * screen_surface.stride_pixels +
            dock_underlay_x;
        memcpy(destination,
               &dock_underlay_workspace()[(size_t)row * HIOS_BOOT_DOCK_BACKUP_WIDTH],
               (size_t)dock_underlay_width * sizeof(uint32_t));
    }
    return 0;
}

static int verify_scanout_samples(
    const hios_display_mode_t *mode,
    const hios_gfx_surface_t *surface,
    const void *mapped_framebuffer,
    uint64_t *checksum_out,
    uint32_t *samples_out)
{
    static const uint32_t fractions[][2] = {
        {0u,0u}, {1u,0u}, {0u,1u}, {1u,1u},
        {1u,2u}, {1u,3u}, {2u,1u}, {3u,2u}, {1u,1u}
    };
    if (mode == NULL || surface == NULL || mapped_framebuffer == NULL ||
        checksum_out == NULL || samples_out == NULL)
        return -1;

    const volatile uint8_t *scanout =
        (const volatile uint8_t *)mapped_framebuffer;
    uint64_t checksum = UINT64_C(1469598103934665603);
    uint32_t samples = 0u;
    for (size_t i = 0u; i < sizeof(fractions) / sizeof(fractions[0]); ++i) {
        uint32_t x = fractions[i][0] == 0u ? 0u :
            (uint32_t)(((uint64_t)(fractions[i][0]) * (mode->width - 1u)) /
                       (fractions[i][1] == 0u ? 1u : fractions[i][1]));
        uint32_t y = fractions[i][1] == 0u ? 0u :
            (uint32_t)(((uint64_t)(fractions[i][1]) * (mode->height - 1u)) /
                       (fractions[i][0] == 0u ? 1u : fractions[i][0]));
        if (i == 4u) { x = mode->width / 4u; y = mode->height / 4u; }
        if (i == 5u) { x = mode->width / 2u; y = mode->height / 2u; }
        if (i == 6u) { x = (mode->width * 3u) / 4u; y = mode->height / 2u; }
        if (i == 7u) { x = mode->width / 2u; y = (mode->height * 3u) / 4u; }
        if (i == 8u) { x = mode->width / 2u; y = mode->height - 2u; }
        if (x >= mode->width) x = mode->width - 1u;
        if (y >= mode->height) y = mode->height - 1u;

        const uint32_t expected = surface->pixels[
            (size_t)y * surface->stride_pixels + x];
        const size_t offset = (size_t)y * mode->stride_bytes + (size_t)x * 4u;
        const uint8_t actual0 = scanout[offset];
        const uint8_t actual1 = scanout[offset + 1u];
        const uint8_t actual2 = scanout[offset + 2u];
        const uint8_t actual_reserved = scanout[offset + 3u];
        if (actual0 != (uint8_t)expected ||
            actual1 != (uint8_t)(expected >> 8) ||
            actual2 != (uint8_t)(expected >> 16) ||
            actual_reserved != 0u)
            return -1;

        const uint8_t values[4] = {
            actual0, actual1, actual2, actual_reserved
        };
        for (unsigned byte = 0u; byte < 4u; ++byte) {
            checksum ^= values[byte];
            checksum *= UINT64_C(1099511628211);
        }
        ++samples;
    }
    *checksum_out = checksum;
    *samples_out = samples;
    return 0;
}

int hios_desktop_boot_render(
    const hios_display_mode_t *mode,
    void *mapped_framebuffer,
    size_t mapped_bytes,
    uint64_t *readback_checksum_out,
    uint32_t *readback_samples_out)
{
    if (mode == NULL || mapped_framebuffer == NULL ||
        readback_checksum_out == NULL || readback_samples_out == NULL ||
        initialize_font() != 0)
        return desktop_boot_fail("arguments_or_font", -1);

    hios_display_validation_t validation;
    if (hios_display_validate_mode(mode, &validation) != HIOS_DISPLAY_OK ||
        mode->width > HIOS_DESKTOP_BOOT_MAX_WIDTH ||
        mode->height > HIOS_DESKTOP_BOOT_MAX_HEIGHT ||
        mode->width < 800u || mode->height < 600u ||
        mapped_bytes != validation.mapping_bytes ||
        (mode->stride_bytes % sizeof(uint32_t)) != 0u)
        return desktop_boot_fail("mode_validation", -1);

    /* GOP is the render target itself. The root task remains its sole owner. */
    if (initialize_boot_styles() != 0)
        return desktop_boot_fail("boot_styles", -1);
    puts("HIOS_DESKTOP_STAGE1_STEP boot_styles_ready");

    hios_gfx_status_t gfx_status = hios_gfx_surface_init(
        &screen_surface, mode->width, mode->height,
        mode->stride_bytes / sizeof(uint32_t),
        HIOS_GFX_ARGB8888_PREMULTIPLIED,
        mapped_framebuffer, mapped_bytes);
    if (gfx_status != HIOS_GFX_OK)
        return desktop_boot_fail("surface_init", (int)gfx_status);
    puts("HIOS_DESKTOP_STAGE1_STEP scanout_surface_ready");

    gfx_status = hios_gfx_wallpaper_render(
        &screen_surface, &HIOS_GFX_WALLPAPER_DARK);
    if (gfx_status != HIOS_GFX_OK)
        return desktop_boot_fail("wallpaper", (int)gfx_status);
    puts("HIOS_DESKTOP_STAGE1_STEP wallpaper_ready");

    uint32_t window_width = (mode->width * 65u) / 100u;
    uint32_t window_height = (mode->height * 65u) / 100u;
    if (window_width > HIOS_DESKTOP_BOOT_WINDOW_MAX_WIDTH)
        window_width = HIOS_DESKTOP_BOOT_WINDOW_MAX_WIDTH;
    if (window_height > HIOS_DESKTOP_BOOT_WINDOW_MAX_HEIGHT)
        window_height = HIOS_DESKTOP_BOOT_WINDOW_MAX_HEIGHT;
    if (window_width < 720u || window_height < 420u)
        return desktop_boot_fail("window_geometry", -1);
    printf("HIOS_DESKTOP_STAGE1_WINDOW x=%u y=%u width=%u height=%u workspace=%u\n",
           (unsigned)((mode->width - window_width) / 2u),
           (unsigned)((mode->height - window_height) / 2u),
           window_width, window_height, HIOS_DESKTOP_BOOT_WORKSPACE_BYTES);

    const int32_t window_x = (int32_t)((mode->width - window_width) / 2u);
    const int32_t window_y = (int32_t)((mode->height - window_height) / 2u);
    boot_display_mode = *mode;
    boot_scanout_bytes = mapped_bytes;
    boot_window_x = (uint32_t)window_x;
    boot_window_y = (uint32_t)window_y;
    boot_window_width = window_width;
    boot_window_height = window_height;
    boot_window_restore_x = boot_window_x;
    boot_window_restore_y = boot_window_y;
    boot_window_restore_width = boot_window_width;
    boot_window_restore_height = boot_window_height;
    int render_status = render_welcome_window(
        window_x, window_y, window_width, window_height);
    if (render_status != 0)
        return desktop_boot_fail("welcome_window", render_status);
    puts("HIOS_DESKTOP_STAGE1_STEP welcome_window_ready");
    render_status = initialize_menu_and_shell();
    if (render_status != 0)
        return desktop_boot_fail("shell_models", render_status);
    puts("HIOS_DESKTOP_STAGE1_STEP shell_models_ready");

    hios_gfx_dock_layout_t boot_dock_layout;
    gfx_status = hios_gfx_dock_layout(
        &dock, &boot_dock_style, mode->width, mode->height,
        &boot_dock_layout);
    if (gfx_status != HIOS_GFX_OK || boot_dock_layout.count < 2u)
        return desktop_boot_fail("dock_input_layout", (int)gfx_status);
    if (capture_dock_underlay() != 0)
        return desktop_boot_fail("dock_underlay_capture", -1);
    gfx_status = hios_gfx_desktop_shell_render(
        &desktop_shell, render_workspace, sizeof(render_workspace));
    if (gfx_status != HIOS_GFX_OK)
        return desktop_boot_fail("shell_render", (int)gfx_status);
    puts("HIOS_DESKTOP_STAGE1_STEP shell_render_ready");
    printf("HIOS_INPUT_DOCK_TARGET app_id=2 x=%d y=%d screen=%ux%u\n",
           boot_dock_layout.items[1].x + boot_dock_layout.items[1].width / 2,
           boot_dock_layout.items[1].y + boot_dock_layout.items[1].height / 2,
           (unsigned)mode->width, (unsigned)mode->height);

    pointer_x = (int32_t)(mode->width / 2u);
    pointer_y = (int32_t)(mode->height / 2u);
    pointer_x_16_16 = (int64_t)pointer_x * 65536;
    pointer_y_16_16 = (int64_t)pointer_y * 65536;
    if (pack_surface_for_scanout(&screen_surface, mode->pixel_format) != 0)
        return desktop_boot_fail("scanout_pixel_format", -1);
    pointer_draw();
    puts("HIOS_DESKTOP_STAGE1_STEP pixel_format_ready");
    const hios_display_status_t display_status = hios_display_present_direct(
        mode, &screen_surface, mapped_framebuffer, mapped_bytes);
    if (display_status != HIOS_DISPLAY_OK)
        return desktop_boot_fail("direct_scanout_validate", (int)display_status);
    puts("HIOS_DESKTOP_STAGE1_STEP direct_scanout_valid");
    const int readback_status = verify_scanout_samples(
        mode, &screen_surface, mapped_framebuffer,
        readback_checksum_out, readback_samples_out);
    if (readback_status != 0)
        return desktop_boot_fail("sample_readback", readback_status);
    boot_desktop_ready = 1;
    return 0;
}

static void pointer_restore(void)
{
    if (!pointer_backup_valid || screen_surface.pixels == NULL) return;
    for (uint32_t y = 0u; y < pointer_backup_height; ++y) {
        uint32_t *row = screen_surface.pixels +
            (size_t)(uint32_t)pointer_backup_y * screen_surface.stride_pixels +
            (size_t)y * screen_surface.stride_pixels;
        for (uint32_t x = 0u; x < pointer_backup_width; ++x)
            row[(uint32_t)pointer_backup_x + x] =
                pointer_backup[y * HIOS_BOOT_POINTER_WIDTH + x];
    }
    pointer_backup_valid = 0;
}

static void pointer_draw(void)
{
    static const char shape[HIOS_BOOT_POINTER_HEIGHT][HIOS_BOOT_POINTER_WIDTH + 1u] = {
        "#...........",
        "##..........",
        "#+#.........",
        "#++#........",
        "#+++ #......",
        "#++++#......",
        "#+++++#.....",
        "#++++++#....",
        "#+++++++#...",
        "#++++++++#..",
        "#+++++++++#.",
        "#+++++++####",
        "#++#++#.....",
        "#+##++#.....",
        "##.#++#.....",
        "#...#++#....",
        "....####....",
        ".....##....."
    };
    if (screen_surface.pixels == NULL ||
        screen_surface.width == 0u || screen_surface.height == 0u ||
        boot_pointer_ready <= 0)
        return;

    uint32_t x0 = pointer_x < 0 ? 0u : (uint32_t)pointer_x;
    uint32_t y0 = pointer_y < 0 ? 0u : (uint32_t)pointer_y;
    if (x0 >= screen_surface.width || y0 >= screen_surface.height) return;
    uint32_t draw_width = screen_surface.width - x0;
    uint32_t draw_height = screen_surface.height - y0;
    if (draw_width > HIOS_BOOT_POINTER_WIDTH) draw_width = HIOS_BOOT_POINTER_WIDTH;
    if (draw_height > HIOS_BOOT_POINTER_HEIGHT) draw_height = HIOS_BOOT_POINTER_HEIGHT;

    pointer_backup_x = (int32_t)x0;
    pointer_backup_y = (int32_t)y0;
    pointer_backup_width = draw_width;
    pointer_backup_height = draw_height;
    for (uint32_t y = 0u; y < draw_height; ++y) {
        uint32_t *row = screen_surface.pixels +
            (size_t)(y0 + y) * screen_surface.stride_pixels + x0;
        for (uint32_t x = 0u; x < draw_width; ++x) {
            pointer_backup[y * HIOS_BOOT_POINTER_WIDTH + x] = row[x];
            if (shape[y][x] == '#') row[x] = UINT32_C(0x00000000);
            else if (shape[y][x] == '+') row[x] = UINT32_C(0x00ffffff);
        }
    }
    pointer_backup_valid = 1;
}

static uint32_t count_chromatic_scanout_samples(void)
{
    if (screen_surface.pixels == NULL ||
        screen_surface.width == 0u || screen_surface.height == 0u)
        return 0u;
    static const uint32_t x_percent[] = {5u, 25u, 50u, 75u, 95u};
    static const uint32_t y_percent[] = {10u, 50u, 90u};
    uint32_t chromatic = 0u;
    for (size_t yi = 0u; yi < sizeof(y_percent) / sizeof(y_percent[0]); ++yi) {
        const uint32_t y = (uint32_t)(
            (uint64_t)(screen_surface.height - 1u) * y_percent[yi] / 100u);
        const uint32_t *row = screen_surface.pixels +
            (size_t)y * screen_surface.stride_pixels;
        for (size_t xi = 0u; xi < sizeof(x_percent) / sizeof(x_percent[0]); ++xi) {
            const uint32_t x = (uint32_t)(
                (uint64_t)(screen_surface.width - 1u) * x_percent[xi] / 100u);
            const uint32_t pixel = row[x];
            const uint32_t red = (pixel >> 16) & 0xffu;
            const uint32_t green = (pixel >> 8) & 0xffu;
            const uint32_t blue = pixel & 0xffu;
            const uint32_t maximum = red > green
                ? (red > blue ? red : blue)
                : (green > blue ? green : blue);
            const uint32_t minimum = red < green
                ? (red < blue ? red : blue)
                : (green < blue ? green : blue);
            if (maximum - minimum >= 8u) ++chromatic;
        }
    }
    return chromatic;
}

static int redraw_desktop(void)
{
    if (!boot_desktop_ready) return -1;
    ++full_frame_redraw_count;
    pointer_restore();
    hios_gfx_status_t status = hios_gfx_wallpaper_render(
        &screen_surface, &HIOS_GFX_WALLPAPER_DARK);
    if (status != HIOS_GFX_OK)
        return desktop_boot_fail("input_wallpaper_redraw", (int)status);
    if (render_welcome_window(
            (int32_t)boot_window_x, (int32_t)boot_window_y,
            boot_window_width, boot_window_height) != 0)
        return desktop_boot_fail("input_window_redraw", -1);
    if (capture_dock_underlay() != 0)
        return desktop_boot_fail("dock_underlay_refresh", -1);
    status = hios_gfx_desktop_shell_render(
        &desktop_shell, render_workspace, sizeof(render_workspace));
    if (status != HIOS_GFX_OK)
        return desktop_boot_fail("input_shell_redraw", (int)status);
    if (pack_surface_for_scanout(
            &screen_surface, boot_display_mode.pixel_format) != 0)
        return desktop_boot_fail("input_pixel_format", -1);
    pointer_draw();
    const hios_display_status_t display_status = hios_display_present_direct(
        &boot_display_mode, &screen_surface, screen_surface.pixels,
        boot_scanout_bytes);
    if (display_status != HIOS_DISPLAY_OK)
        return desktop_boot_fail("input_scanout_validate", (int)display_status);
    static int input_redraw_color_verified;
    if (!input_redraw_color_verified) {
        const uint32_t chromatic_samples = count_chromatic_scanout_samples();
        printf("HIOS_DESKTOP_REDRAW_COLOR_CHECK chromatic_samples=%u/15"
               " pixel_format=%s\n",
               chromatic_samples,
               boot_display_mode.pixel_format == HIOS_DISPLAY_PIXEL_BGRX8888
                   ? "BGRX8888" : "RGBX8888");
        if (chromatic_samples < 12u)
            return desktop_boot_fail("input_redraw_lost_color", -1);
        input_redraw_color_verified = 1;
        log_dock_state("input_redraw_pass", HIOS_GFX_OK, 0u, 0, false);
    }
    return 0;
}

/* Dock hover is a small dirty rectangle; preserve the wallpaper/window below it. */
static int redraw_dock_hover(void)
{
    if (!boot_desktop_ready) return -1;
    if (!dock_underlay_valid) return redraw_desktop();
    pointer_restore();
    if (restore_dock_underlay() != 0)
        return desktop_boot_fail("dock_underlay_restore", -1);
    const hios_gfx_status_t status = hios_gfx_dock_render(
        &screen_surface, &dock, &boot_dock_style,
        render_workspace, sizeof(render_workspace));
    if (status != HIOS_GFX_OK)
        return desktop_boot_fail("dock_partial_render", (int)status);
    if (pack_surface_region_for_scanout(
            &screen_surface, boot_display_mode.pixel_format,
            dock_underlay_x, dock_underlay_y,
            dock_underlay_width, dock_underlay_height) != 0)
        return desktop_boot_fail("dock_partial_pixel_format", -1);
    ++partial_dock_redraw_count;
    pointer_draw();
    return 0;
}

static int redraw_window_drag_region(
    uint32_t old_x, uint32_t old_y, uint32_t new_x, uint32_t new_y)
{
    if (!boot_desktop_ready || boot_window_zoomed != 0 ||
        boot_window_visible == 0 || boot_window_minimized != 0)
        return redraw_desktop();

    hios_gfx_menubar_layout_t bar_layout;
    hios_gfx_dock_layout_t dock_layout;
    if (hios_gfx_menubar_layout(
            &menubar, &boot_menubar_style, &boot_font,
            screen_surface.width, screen_surface.height,
            &bar_layout) != HIOS_GFX_OK ||
        hios_gfx_dock_layout(
            &dock, &boot_dock_style, screen_surface.width,
            screen_surface.height, &dock_layout) != HIOS_GFX_OK)
        return redraw_desktop();

    const uint32_t safe_top = (uint32_t)(bar_layout.y + bar_layout.height);
    const uint32_t safe_bottom = (uint32_t)dock_layout.y;
    if (boot_window_width > screen_surface.width ||
        old_x > screen_surface.width - boot_window_width ||
        new_x > screen_surface.width - boot_window_width ||
        old_y < safe_top || new_y < safe_top ||
        old_y > safe_bottom || new_y > safe_bottom ||
        boot_window_height > safe_bottom - old_y ||
        boot_window_height > safe_bottom - new_y)
        return redraw_desktop();

    const uint32_t left = old_x < new_x ? old_x : new_x;
    const uint32_t top = old_y < new_y ? old_y : new_y;
    const uint32_t old_right = old_x + boot_window_width;
    const uint32_t new_right = new_x + boot_window_width;
    const uint32_t old_bottom = old_y + boot_window_height;
    const uint32_t new_bottom = new_y + boot_window_height;
    const uint32_t right = old_right > new_right ? old_right : new_right;
    const uint32_t bottom = old_bottom > new_bottom ? old_bottom : new_bottom;

    const hios_gfx_status_t wallpaper_status =
        hios_gfx_wallpaper_render_region(
            &screen_surface, &HIOS_GFX_WALLPAPER_DARK,
            left, top, right - left, bottom - top);
    if (wallpaper_status != HIOS_GFX_OK)
        return desktop_boot_fail("window_drag_wallpaper_region",
                                 (int)wallpaper_status);
    if (render_welcome_window(
            (int32_t)new_x, (int32_t)new_y,
            boot_window_width, boot_window_height) != 0)
        return desktop_boot_fail("window_drag_partial_render", -1);
    if (pack_surface_region_for_scanout(
            &screen_surface, boot_display_mode.pixel_format,
            left, top, right - left, bottom - top) != 0)
        return desktop_boot_fail("window_drag_partial_pixel_format", -1);

    ++partial_window_redraw_count;
    pointer_draw();
    return 0;
}

static uint32_t key_usage_to_ascii(uint16_t usage, uint32_t modifiers)
{
    static const char digits[] = "1234567890";
    static const char shifted_digits[] = "!@#$%^&*()";
    static const char letters[] = "abcdefghijklmnopqrstuvwxyz";
    const int shift = (modifiers & ((UINT32_C(1) << 1) |
                                   (UINT32_C(1) << 5))) != 0u;
    if (usage >= 0x04u && usage <= 0x1du) {
        char c = letters[usage - 0x04u];
        const int upper = shift != 0 ? !pointer_caps_lock : pointer_caps_lock;
        return (uint32_t)(upper ? c - ('a' - 'A') : c);
    }
    if (usage >= 0x1eu && usage <= 0x27u)
        return (uint32_t)(uint8_t)(shift
            ? shifted_digits[usage - 0x1eu]
            : digits[usage - 0x1eu]);
    switch (usage) {
    case 0x2cu: return ' ';
    case 0x2du: return shift ? '_' : '-';
    case 0x2eu: return shift ? '+' : '=';
    case 0x2fu: return shift ? '{' : '[';
    case 0x30u: return shift ? '}' : ']';
    case 0x31u: return shift ? '|' : '\\';
    case 0x33u: return shift ? ':' : ';';
    case 0x34u: return shift ? '"' : '\'';
    case 0x35u: return shift ? '~' : '`';
    case 0x36u: return shift ? '<' : ',';
    case 0x37u: return shift ? '>' : '.';
    case 0x38u: return shift ? '?' : '/';
    default: return 0u;
    }
}

void hios_desktop_boot_get_render_stats(hios_desktop_boot_render_stats_t *stats_out)
{
    if (stats_out == NULL) return;
    stats_out->full_frame_redraws = full_frame_redraw_count;
    stats_out->partial_dock_redraws = partial_dock_redraw_count;
    stats_out->partial_window_redraws = partial_window_redraw_count;
}

int hios_desktop_boot_set_input_status(int keyboard_ready, int pointer_ready)
{
    if ((keyboard_ready != 0 && keyboard_ready != 1) ||
        (pointer_ready != 0 && pointer_ready != 1) ||
        (pointer_ready != 0 && keyboard_ready == 0) ||
        !boot_desktop_ready)
        return -1;
    if (boot_keyboard_ready == keyboard_ready &&
        boot_pointer_ready == pointer_ready)
        return 0;
    boot_keyboard_ready = keyboard_ready;
    boot_pointer_ready = pointer_ready;
    return redraw_desktop();
}

static int set_active_app_preview(uint32_t app_id, uint32_t dock_id)
{
    const char *label = NULL;
    switch (app_id) {
    case 1001u: label = "FILES"; break;
    case 1002u: label = "TERMINAL"; break;
    case 1003u: label = "SETTINGS"; break;
    case 1004u: label = "ACTIVITY"; break;
    case 1005u: label = "BROWSER"; break;
    case 1006u: label = "TRASH"; break;
    default: return desktop_boot_fail("app_preview_id", (int)app_id);
    }

    for (uint32_t id = 1u; id <= 6u; ++id) {
        const hios_gfx_status_t status =
            hios_gfx_dock_set_running(&dock, id, id == dock_id);
        if (status != HIOS_GFX_OK) {
            log_dock_state("app_preview_failed", (int)status,
                           id, id == dock_id, true);
            return desktop_boot_fail("app_preview_dock_state", (int)status);
        }
    }

    size_t label_length = 0u;
    if (copy_codepoints(menubar.active_app_label,
                        HIOS_GFX_MENUBAR_LABEL_CODEPOINTS,
                        label, &label_length) != 0)
        return desktop_boot_fail("app_preview_menu_label", -1);
    menubar.active_app_id = app_id;
    menubar.active_app_label_length = (uint16_t)label_length;
    boot_active_app_id = app_id;
    boot_file_manager_shell_active = app_id == 1001u;
    printf("HIOS_APP_PREVIEW_OPEN app_id=%u dock_id=%u backend=%s\n",
           (unsigned)app_id, (unsigned)dock_id,
           app_id == 1001u && boot_file_manager_snapshot_valid != 0
               ? "live-vfs-file-manager" : "preview");
    return 0;
}

static int queue_file_manager_action_data(
    uint32_t opcode, const void *payload, size_t payload_length)
{
    if (boot_file_manager_snapshot_valid == 0 ||
        boot_file_manager_action_pending != 0 ||
        payload_length > HIOS_DESKTOP_FILE_MANAGER_ACTION_PAYLOAD_BYTES ||
        (payload == NULL && payload_length != 0u) ||
        (opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_REFRESH &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_ENTER &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_PARENT &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_READ &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_EXIT &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_CREATE &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_WRITE &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_RENAME &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_DELETE &&
         opcode != HIOS_DESKTOP_FILE_MANAGER_ACTION_MKDIR))
        return -1;
    if ((opcode == HIOS_DESKTOP_FILE_MANAGER_ACTION_ENTER ||
         opcode == HIOS_DESKTOP_FILE_MANAGER_ACTION_READ ||
         opcode == HIOS_DESKTOP_FILE_MANAGER_ACTION_WRITE ||
         opcode == HIOS_DESKTOP_FILE_MANAGER_ACTION_RENAME ||
         opcode == HIOS_DESKTOP_FILE_MANAGER_ACTION_DELETE) &&
        boot_file_manager_selection >= boot_file_manager_snapshot.entry_count)
        return -1;
    memset(&boot_file_manager_action, 0, sizeof(boot_file_manager_action));
    boot_file_manager_action.opcode = opcode;
    boot_file_manager_action.selected_index = boot_file_manager_selection;
    boot_file_manager_action.payload_length = (uint32_t)payload_length;
    if (payload_length != 0u)
        memcpy(boot_file_manager_action.payload, payload, payload_length);
    boot_file_manager_action_pending = 1;
    return 0;
}

static int queue_file_manager_action(uint32_t opcode)
{
    return queue_file_manager_action_data(opcode, NULL, 0u);
}

static int queue_file_manager_named_action(uint32_t opcode, const char *name)
{
    if (name == NULL) return -1;
    const size_t name_length = strlen(name);
    if (name_length == 0u || name_length > 63u) return -1;
    uint8_t payload[HIOS_DESKTOP_FILE_MANAGER_ACTION_PAYLOAD_BYTES];
    payload[0] = (uint8_t)name_length;
    memcpy(payload + 1u, name, name_length);
    return queue_file_manager_action_data(opcode, payload, name_length + 1u);
}

static int queue_file_manager_create_demo(void)
{
    static const char name[] = "new.txt";
    static const char contents[] = "HIOS created file\\n";
    uint8_t payload[HIOS_DESKTOP_FILE_MANAGER_ACTION_PAYLOAD_BYTES];
    const size_t name_length = sizeof(name) - 1u;
    const size_t data_length = sizeof(contents) - 1u;
    payload[0] = (uint8_t)name_length;
    memcpy(payload + 1u, name, name_length);
    memcpy(payload + 1u + name_length, contents, data_length);
    return queue_file_manager_action_data(
        HIOS_DESKTOP_FILE_MANAGER_ACTION_CREATE, payload,
        1u + name_length + data_length);
}

static int queue_file_manager_write_demo(void)
{
    static const char contents[] = "HIOS updated file\\n";
    return queue_file_manager_action_data(
        HIOS_DESKTOP_FILE_MANAGER_ACTION_WRITE,
        contents, sizeof(contents) - 1u);
}

int hios_desktop_boot_set_file_manager_snapshot(
    const hios_file_manager_snapshot_t *snapshot)
{
    if (snapshot == NULL ||
        snapshot->magic != HIOS_FILE_MANAGER_SNAPSHOT_MAGIC ||
        snapshot->version != HIOS_FILE_MANAGER_SNAPSHOT_VERSION ||
        snapshot->struct_size != sizeof(*snapshot) ||
        snapshot->app_id == 0u || snapshot->instance_id == 0u ||
        snapshot->generation == 0u ||
        snapshot->entry_count > HIOS_FILE_MANAGER_SNAPSHOT_MAX_ENTRIES ||
        snapshot->truncated > 1u ||
        snapshot->rpc_status != 0 || snapshot->fs_status != 0 ||
        snapshot->path_length == 0u ||
        snapshot->path_length > HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES ||
        snapshot->current_path[0] != '/' ||
        snapshot->current_path[snapshot->path_length] != '\0')
        return -1;
    for (uint32_t i = 0u; i < snapshot->entry_count; ++i) {
        const hios_file_manager_snapshot_entry_t *entry =
            &snapshot->entries[i];
        if (entry->name_length == 0u ||
            entry->name_length >= HIOS_FILE_MANAGER_SNAPSHOT_NAME_BYTES ||
            entry->name[entry->name_length] != '\0' ||
            memchr(entry->name, '\0', entry->name_length) != NULL ||
            memchr(entry->name, '/', entry->name_length) != NULL ||
            (entry->name_length == 1u && entry->name[0] == '.') ||
            (entry->name_length == 2u && entry->name[0] == '.' &&
             entry->name[1] == '.') ||
            (entry->node_type != HIOS_FILE_MANAGER_NODE_REGULAR &&
             entry->node_type != HIOS_FILE_MANAGER_NODE_DIRECTORY))
            return -1;
    }
    const int first_snapshot = boot_file_manager_snapshot_valid == 0;
    const int path_changed = first_snapshot ||
        strcmp(boot_file_manager_snapshot.current_path,
               snapshot->current_path) != 0;
    memcpy(&boot_file_manager_snapshot, snapshot, sizeof(*snapshot));
    boot_file_manager_snapshot_valid = 1;
    if (path_changed != 0) {
        boot_file_manager_selection = 0u;
        boot_file_manager_preview_valid = 0;
        memset(boot_file_manager_preview, 0, sizeof(boot_file_manager_preview));
    }
    if (boot_file_manager_snapshot.entry_count == 0u) {
        boot_file_manager_selection = 0u;
    } else if (boot_file_manager_selection >=
               boot_file_manager_snapshot.entry_count) {
        boot_file_manager_selection =
            boot_file_manager_snapshot.entry_count - 1u;
    }
    puts("HIOS_DESKTOP_FILES_LIVE snapshot_valid=1 root_mediated_display=1");
    boot_window_visible = 1;
    boot_window_minimized = 0;
    if (!boot_desktop_ready) {
        boot_active_app_id = 1001u;
        return 0;
    }
    /*
     * The first snapshot activates the Files app and must update the Dock,
     * menubar and window together. Later snapshots change only the contents
     * of the already-active Files window; repainting the full GOP framebuffer
     * for every VFS response is unnecessarily expensive, especially at
     * 1920x1080 under software emulation. Reuse the bounded window-region
     * redraw path and leave the unchanged shell surfaces untouched.
     */
    if (first_snapshot || boot_active_app_id != 1001u ||
        boot_file_manager_shell_active == 0) {
        if (set_active_app_preview(1001u, 2u) != 0)
            return -1;
        return redraw_desktop();
    }
    pointer_restore();
    if (redraw_window_drag_region(
            boot_window_x, boot_window_y,
            boot_window_x, boot_window_y) != 0)
        return -1;
    return 0;
}

int hios_desktop_boot_set_file_manager_preview(
    const uint8_t *data, size_t length)
{
    if ((data == NULL && length != 0u) ||
        length > HIOS_DESKTOP_FILE_MANAGER_ACTION_PAYLOAD_BYTES)
        return -1;
    const size_t shown = length < sizeof(boot_file_manager_preview) - 1u
        ? length : sizeof(boot_file_manager_preview) - 1u;
    memset(boot_file_manager_preview, 0, sizeof(boot_file_manager_preview));
    for (size_t i = 0u; i < shown; ++i) {
        const uint8_t value = data[i];
        boot_file_manager_preview[i] =
            value >= 0x20u && value <= 0x7eu ? (char)value : '.';
    }
    boot_file_manager_preview_valid = 1;
    if (boot_active_app_id != 1001u ||
        boot_file_manager_shell_active == 0 ||
        boot_window_visible == 0 || boot_window_minimized != 0 ||
        boot_window_zoomed != 0)
        return redraw_desktop();
    pointer_restore();
    return redraw_window_drag_region(
        boot_window_x, boot_window_y,
        boot_window_x, boot_window_y);
}

int hios_desktop_boot_take_file_manager_action(
    hios_desktop_file_manager_action_t *action_out)
{
    if (action_out == NULL) return -1;
    if (boot_file_manager_action_pending == 0) return 0;
    *action_out = boot_file_manager_action;
    memset(&boot_file_manager_action, 0, sizeof(boot_file_manager_action));
    boot_file_manager_action_pending = 0;
    return 1;
}

static int set_boot_window_zoomed(int zoomed)
{
    if (zoomed != 0 && zoomed != 1) return -1;
    if (boot_window_zoomed == zoomed) return 0;
    if (zoomed != 0) {
        boot_window_restore_x = boot_window_x;
        boot_window_restore_y = boot_window_y;
        boot_window_restore_width = boot_window_width;
        boot_window_restore_height = boot_window_height;
        const uint32_t margin_x = screen_surface.width / 32u;
        const uint32_t margin_top = screen_surface.height / 16u;
        const uint32_t margin_bottom = screen_surface.height / 10u;
        boot_window_x = margin_x;
        boot_window_y = margin_top;
        boot_window_width = screen_surface.width - 2u * margin_x;
        boot_window_height = screen_surface.height - margin_top - margin_bottom;
    } else {
        boot_window_x = boot_window_restore_x;
        boot_window_y = boot_window_restore_y;
        boot_window_width = boot_window_restore_width;
        boot_window_height = boot_window_restore_height;
    }
    boot_window_zoomed = zoomed;
    return 0;
}

/* Returns 1 when a click is consumed by the boot preview window. */
static int handle_boot_window_pointer_down(int32_t x, int32_t y)
{
    if (!boot_window_visible || boot_window_minimized) return 0;
    const int64_t right = (int64_t)boot_window_x + boot_window_width;
    const int64_t bottom = (int64_t)boot_window_y + boot_window_height;
    if (x < (int32_t)boot_window_x || (int64_t)x >= right ||
        y < (int32_t)boot_window_y || (int64_t)y >= bottom)
        return 0;

    const int32_t local_x = x - (int32_t)boot_window_x;
    const int32_t local_y = y - (int32_t)boot_window_y;
    hios_gfx_window_chrome_hit_t hit = HIOS_GFX_WINDOW_CHROME_HIT_NONE;
    const hios_gfx_status_t status = hios_gfx_window_chrome_hit_test(
        &boot_window_style, (int32_t)boot_window_width,
        (int32_t)boot_window_height, local_x, local_y, &hit);
    if (status != HIOS_GFX_OK)
        return desktop_boot_fail("window_chrome_hit_test", (int)status);

    switch (hit) {
    case HIOS_GFX_WINDOW_CHROME_HIT_CLOSE:
        if (boot_active_app_id == 1001u &&
            boot_file_manager_snapshot_valid != 0 &&
            queue_file_manager_action(
                HIOS_DESKTOP_FILE_MANAGER_ACTION_EXIT) != 0)
            return -1;
        boot_window_visible = 0;
        boot_window_dragging = 0;
        boot_active_app_id = 0u;
        return 1;
    case HIOS_GFX_WINDOW_CHROME_HIT_MINIMIZE:
        boot_window_minimized = 1;
        boot_window_dragging = 0;
        return 1;
    case HIOS_GFX_WINDOW_CHROME_HIT_ZOOM:
        if (set_boot_window_zoomed(!boot_window_zoomed) != 0)
            return desktop_boot_fail("window_zoom", -1);
        return 1;
    case HIOS_GFX_WINDOW_CHROME_HIT_TITLEBAR:
        boot_window_dragging = 1;
        boot_window_drag_offset_x = local_x;
        boot_window_drag_offset_y = local_y;
        return 2; /* Drag start changes input state, not the rendered frame. */
    default:
        if (boot_active_app_id == 1001u &&
            boot_file_manager_snapshot_valid != 0) {
            const int32_t titlebar =
                (int32_t)HIOS_GFX_WINDOW_CHROME_DARK.titlebar_height;
            const int32_t card_top = titlebar + 134;
            const int32_t card_bottom = card_top + 118;
            const int32_t content_width = (int32_t)boot_window_width - 80;
            const int32_t card_gap = 14;
            const int32_t card_width = (content_width - 2 * card_gap) / 3;
            const int32_t card_left = 40;
            if (local_y >= card_top && local_y < card_bottom &&
                card_width > 0 && local_x >= card_left &&
                local_x < card_left + 3 * card_width + 2 * card_gap) {
                const int32_t card_offset = local_x - card_left;
                const uint32_t card = (uint32_t)(
                    card_offset / (card_width + card_gap));
                if (card_offset % (card_width + card_gap) >= card_width)
                    return 0;
                const uint32_t index =
                    (boot_file_manager_selection / 3u) * 3u + card;
                if (index < boot_file_manager_snapshot.entry_count) {
                    boot_file_manager_selection = index;
                    if (boot_file_manager_snapshot.entries[index].node_type ==
                            HIOS_FILE_MANAGER_NODE_DIRECTORY &&
                        queue_file_manager_action(
                            HIOS_DESKTOP_FILE_MANAGER_ACTION_ENTER) != 0)
                        return -1;
                    return redraw_desktop();
                }
            }
        }
        return 0; /* Non-File-Manager window body remains non-interactive. */
    }
}

/* Keep at least the titlebar reachable while dragging beyond screen edges. */
static int move_boot_window_with_pointer(int32_t x, int32_t y)
{
    const uint32_t old_x = boot_window_x;
    const uint32_t old_y = boot_window_y;
    int64_t next_x = (int64_t)x - boot_window_drag_offset_x;
    int64_t next_y = (int64_t)y - boot_window_drag_offset_y;

    hios_gfx_menubar_layout_t bar_layout;
    hios_gfx_dock_layout_t dock_layout;
    if (boot_window_zoomed == 0 &&
        hios_gfx_menubar_layout(
            &menubar, &boot_menubar_style, &boot_font,
            screen_surface.width, screen_surface.height,
            &bar_layout) == HIOS_GFX_OK &&
        hios_gfx_dock_layout(
            &dock, &boot_dock_style, screen_surface.width,
            screen_surface.height, &dock_layout) == HIOS_GFX_OK &&
        boot_window_width <= screen_surface.width &&
        boot_window_height <= (uint32_t)dock_layout.y) {
        const int64_t min_x = 0;
        const int64_t max_x = (int64_t)screen_surface.width - boot_window_width;
        const int64_t min_y = (int64_t)bar_layout.y + bar_layout.height;
        const int64_t max_y = (int64_t)dock_layout.y - boot_window_height;
        if (max_y >= min_y) {
            if (next_x < min_x) next_x = min_x;
            if (next_x > max_x) next_x = max_x;
            if (next_y < min_y) next_y = min_y;
            if (next_y > max_y) next_y = max_y;
            const uint32_t new_x = (uint32_t)next_x;
            const uint32_t new_y = (uint32_t)next_y;
            if (new_x == old_x && new_y == old_y) {
                pointer_draw();
                return 0;
            }
            boot_window_x = new_x;
            boot_window_y = new_y;
            return redraw_window_drag_region(old_x, old_y, new_x, new_y);
        }
    }

    const int64_t max_x = screen_surface.width > 64u
        ? (int64_t)screen_surface.width - 64 : 0;
    const int64_t max_y = screen_surface.height > 24u
        ? (int64_t)screen_surface.height - 24 : 0;
    if (next_x < 0) next_x = 0;
    if (next_y < 0) next_y = 0;
    if (next_x > max_x) next_x = max_x;
    if (next_y > max_y) next_y = max_y;
    boot_window_x = (uint32_t)next_x;
    boot_window_y = (uint32_t)next_y;
    if (boot_window_x == old_x && boot_window_y == old_y) {
        pointer_draw();
        return 0;
    }
    return redraw_desktop();
}

static int handle_desktop_shell_action(
    const hios_gfx_desktop_event_t *event)
{
    if (event == NULL) return -1;
    if (event->kind == HIOS_GFX_DESKTOP_EVENT_DOCK_ITEM) {
        if (event->item_id == 1u) {
            const int open = launcher.open == 0u;
            const hios_gfx_status_t status =
                hios_gfx_launcher_set_open(&launcher, open);
            if (status != HIOS_GFX_OK)
                return desktop_boot_fail("dock_launcher_toggle", (int)status);
            return 0;
        }
        boot_window_visible = 1;
        boot_window_minimized = 0;
        switch (event->item_id) {
        case 2u: return set_active_app_preview(1001u, 2u);
        case 3u: return set_active_app_preview(1005u, 3u);
        case 4u: return set_active_app_preview(1002u, 4u);
        case 5u: return set_active_app_preview(1003u, 5u);
        case 6u: return set_active_app_preview(1006u, 6u);
        default: return desktop_boot_fail("dock_app_id", (int)event->item_id);
        }
    }
    if (event->kind == HIOS_GFX_DESKTOP_EVENT_APP_LAUNCH_REQUESTED) {
        boot_window_visible = 1;
        boot_window_minimized = 0;
        switch (event->item_id) {
        case 1001u: return set_active_app_preview(1001u, 2u);
        case 1002u: return set_active_app_preview(1002u, 4u);
        case 1003u: return set_active_app_preview(1003u, 5u);
        case 1004u: return set_active_app_preview(1004u, 0u);
        default: return desktop_boot_fail("launcher_app_id", (int)event->item_id);
        }
    }
    if (event->kind == HIOS_GFX_DESKTOP_EVENT_MENU_COMMAND) {
        switch (event->item_id) {
        case 100u: /* ABOUT HIOS */
            boot_window_visible = 1;
            boot_window_minimized = 0;
            return set_active_app_preview(1004u, 0u);
        case 101u: /* OPEN FILE */
            boot_window_visible = 1;
            boot_window_minimized = 0;
            return set_active_app_preview(1001u, 2u);
        case 102u: /* FULL SCREEN */
            return set_boot_window_zoomed(!boot_window_zoomed);
        case 103u: /* HELP */
            boot_window_visible = 1;
            boot_window_minimized = 0;
            return set_active_app_preview(1004u, 0u);
        default:
            return desktop_boot_fail("menu_command_id", (int)event->item_id);
        }
    }
    return 0;
}

int hios_desktop_boot_dispatch_input(const hios_input_event_t *event)
{
    if (event == NULL || !boot_desktop_ready) return -1;
    hios_gfx_desktop_event_t shell_event;
    memset(&shell_event, 0, sizeof(shell_event));

    if (event->type == HIOS_INPUT_EVENT_POINTER_MOTION) {
        pointer_restore();
        pointer_x_16_16 += event->data.pointer_motion.delta_x_16_16;
        pointer_y_16_16 += event->data.pointer_motion.delta_y_16_16;
        const int64_t max_x = (int64_t)(screen_surface.width - 1u) * 65536;
        const int64_t max_y = (int64_t)(screen_surface.height - 1u) * 65536;
        if (pointer_x_16_16 < 0) pointer_x_16_16 = 0;
        if (pointer_y_16_16 < 0) pointer_y_16_16 = 0;
        if (pointer_x_16_16 > max_x) pointer_x_16_16 = max_x;
        if (pointer_y_16_16 > max_y) pointer_y_16_16 = max_y;
        pointer_x = (int32_t)(pointer_x_16_16 >> 16);
        pointer_y = (int32_t)(pointer_y_16_16 >> 16);
        if (boot_window_dragging != 0)
            return move_boot_window_with_pointer(pointer_x, pointer_y);
        const hios_gfx_status_t status = hios_gfx_desktop_shell_pointer_move(
            &desktop_shell, pointer_x, pointer_y, &shell_event);
        if (status == HIOS_GFX_OK &&
            shell_event.kind == HIOS_GFX_DESKTOP_EVENT_WINDOW_DRAG_UPDATE)
            return redraw_desktop();
        if (status == HIOS_GFX_OK &&
            shell_event.kind == HIOS_GFX_DESKTOP_EVENT_DOCK_HOVER_CHANGED)
            return redraw_dock_hover();
        if (status != HIOS_GFX_OK && status != HIOS_GFX_NOT_FOUND)
            return desktop_boot_fail("input_pointer_move", (int)status);
        pointer_draw();
        return 0;
    }

    if (event->type == HIOS_INPUT_EVENT_POINTER_SCROLL) {
        if (launcher.open == 0u ||
            event->data.pointer_scroll.delta_y_16_16 == 0)
            return 0;
        /* Positive PS/2 wheel motion is the conventional scroll-up action. */
        const int direction =
            event->data.pointer_scroll.delta_y_16_16 > 0 ? -1 : 1;
        const hios_gfx_status_t status =
            hios_gfx_launcher_move_selection(&launcher, direction);
        if (status == HIOS_GFX_NOT_FOUND) return 0;
        if (status != HIOS_GFX_OK)
            return desktop_boot_fail("input_wheel_route", (int)status);
        return redraw_desktop();
    }

    if (event->type == HIOS_INPUT_EVENT_POINTER_BUTTON) {
        if (event->data.pointer_button.button != 1u) return 0;
        pointer_restore();
        if (event->data.pointer_button.pressed == 0u &&
            boot_window_dragging != 0) {
            boot_window_dragging = 0;
            pointer_draw();
            return 0;
        }
        const hios_gfx_status_t status =
            event->data.pointer_button.pressed != 0u
            ? hios_gfx_desktop_shell_pointer_down(
                &desktop_shell, pointer_x, pointer_y, &shell_event)
            : hios_gfx_desktop_shell_pointer_up(
                &desktop_shell, pointer_x, pointer_y, &shell_event);
        if (status != HIOS_GFX_OK && status != HIOS_GFX_NOT_FOUND)
            return desktop_boot_fail("input_pointer_route", (int)status);
        int visual_change = shell_event.kind != HIOS_GFX_DESKTOP_EVENT_NONE;
        if (event->data.pointer_button.pressed != 0u &&
            status == HIOS_GFX_OK) {
            const int action_status =
                handle_desktop_shell_action(&shell_event);
            if (action_status != 0) return action_status;
        } else if (event->data.pointer_button.pressed != 0u &&
                   status == HIOS_GFX_NOT_FOUND) {
            /*
             * Route menu/launcher/dock overlays first. The preview window is
             * the bottom layer and must not consume clicks through a popover.
             */
            const int window_action =
                handle_boot_window_pointer_down(pointer_x, pointer_y);
            if (window_action < 0) return window_action;
            if (window_action == 2) {
                pointer_draw();
                return 0;
            }
            visual_change = window_action > 0;
        }
        if (visual_change) return redraw_desktop();
        pointer_draw();
        return 0;
    }

    if (event->type != HIOS_INPUT_EVENT_KEY) return 0;
    const uint16_t usage = event->data.key.usage;
    const int pressed = event->data.key.pressed != 0u;
    if (usage == 0x39u) {
        if (pressed != 0 && pointer_caps_key_down == 0) {
            pointer_caps_lock = !pointer_caps_lock;
            pointer_caps_key_down = 1;
        } else if (pressed == 0) {
            pointer_caps_key_down = 0;
        }
        return 0;
    }
    if (pressed == 0) return 0;

    if (boot_active_app_id == 1001u &&
        boot_file_manager_snapshot_valid != 0) {
        if (usage == 0x52u || usage == 0x51u) {
            if (boot_file_manager_snapshot.entry_count == 0u) return 0;
            if (usage == 0x52u && boot_file_manager_selection > 0u)
                --boot_file_manager_selection;
            else if (usage == 0x51u &&
                     boot_file_manager_selection + 1u <
                         boot_file_manager_snapshot.entry_count)
                ++boot_file_manager_selection;
            return redraw_desktop();
        }
        if (usage == 0x28u) {
            if (boot_file_manager_selection >=
                boot_file_manager_snapshot.entry_count) return 0;
            if (boot_file_manager_snapshot.entries[
                    boot_file_manager_selection].node_type ==
                    HIOS_FILE_MANAGER_NODE_DIRECTORY)
                return queue_file_manager_action(
                    HIOS_DESKTOP_FILE_MANAGER_ACTION_ENTER);
            return redraw_desktop();
        }
        if (usage == 0x2au)
            return queue_file_manager_action(
                HIOS_DESKTOP_FILE_MANAGER_ACTION_PARENT);
        if (usage == 0x3eu)
            return queue_file_manager_action(
                HIOS_DESKTOP_FILE_MANAGER_ACTION_REFRESH);
        if (usage == 0x3du) {
            if (boot_file_manager_selection >=
                    boot_file_manager_snapshot.entry_count ||
                boot_file_manager_snapshot.entries[
                    boot_file_manager_selection].node_type !=
                    HIOS_FILE_MANAGER_NODE_REGULAR)
                return 0;
            return queue_file_manager_action(
                HIOS_DESKTOP_FILE_MANAGER_ACTION_READ);
        }
        if (usage == 0x11u)
            return queue_file_manager_create_demo();
        if (usage == 0x16u) {
            if (boot_file_manager_selection >=
                    boot_file_manager_snapshot.entry_count ||
                boot_file_manager_snapshot.entries[
                    boot_file_manager_selection].node_type !=
                    HIOS_FILE_MANAGER_NODE_REGULAR)
                return 0;
            return queue_file_manager_write_demo();
        }
        if (usage == 0x15u) {
            if (boot_file_manager_selection >=
                boot_file_manager_snapshot.entry_count) return 0;
            return queue_file_manager_named_action(
                HIOS_DESKTOP_FILE_MANAGER_ACTION_RENAME, "renamed.txt");
        }
        if (usage == 0x4cu) {
            if (boot_file_manager_selection >=
                boot_file_manager_snapshot.entry_count) return 0;
            return queue_file_manager_action(
                HIOS_DESKTOP_FILE_MANAGER_ACTION_DELETE);
        }
        if (usage == 0x10u)
            return queue_file_manager_named_action(
                HIOS_DESKTOP_FILE_MANAGER_ACTION_MKDIR, "newdir");
        if (usage == 0x29u)
            return queue_file_manager_action(
                HIOS_DESKTOP_FILE_MANAGER_ACTION_EXIT);
    }

    hios_gfx_desktop_key_t key = 0;
    switch (usage) {
    case 0x29u: key = HIOS_GFX_DESKTOP_KEY_ESCAPE; break;
    case 0x28u: key = HIOS_GFX_DESKTOP_KEY_ENTER; break;
    case 0x2bu: key = HIOS_GFX_DESKTOP_KEY_TAB; break;
    case 0x52u: key = HIOS_GFX_DESKTOP_KEY_UP; break;
    case 0x51u: key = HIOS_GFX_DESKTOP_KEY_DOWN; break;
    case 0x2au: key = HIOS_GFX_DESKTOP_KEY_BACKSPACE; break;
    case 0xe3u: case 0xe7u: key = HIOS_GFX_DESKTOP_KEY_LAUNCHER; break;
    default: break;
    }
    if (key != 0) {
        uint32_t shell_modifiers = 0u;
        if (key == HIOS_GFX_DESKTOP_KEY_TAB &&
            (event->data.key.modifiers & ((UINT32_C(1) << 1) |
                                          (UINT32_C(1) << 5))) != 0u)
            shell_modifiers = HIOS_GFX_DESKTOP_MOD_SHIFT;
        const hios_gfx_status_t status = hios_gfx_desktop_shell_key_down(
            &desktop_shell, key, shell_modifiers, &shell_event);
        if (status == HIOS_GFX_NOT_FOUND) return 0;
        if (status != HIOS_GFX_OK)
            return desktop_boot_fail("input_key_route", (int)status);
        const int action_status = handle_desktop_shell_action(&shell_event);
        if (action_status != 0) return action_status;
        return shell_event.kind == HIOS_GFX_DESKTOP_EVENT_NONE
            ? 0 : redraw_desktop();
    }

    const uint32_t codepoint =
        key_usage_to_ascii(usage, event->data.key.modifiers);
    if (codepoint != 0u && launcher.open != 0u) {
        const hios_gfx_status_t status = hios_gfx_desktop_shell_text_input(
            &desktop_shell, &codepoint, 1u, &shell_event);
        if (status == HIOS_GFX_NOT_FOUND) return 0;
        if (status != HIOS_GFX_OK)
            return desktop_boot_fail("input_text_route", (int)status);
        return shell_event.kind == HIOS_GFX_DESKTOP_EVENT_NONE
            ? 0 : redraw_desktop();
    }
    return 0;
}
