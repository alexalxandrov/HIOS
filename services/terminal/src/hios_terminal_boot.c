/* Transitional first-screen terminal owned by the trusted bootstrap task.
 * SPDX-License-Identifier: MIT.
 *
 * This Stage-1 console is intentionally confined to the root task until the
 * Display/Process Manager client-surface lifecycle can host it in its own TCB.
 * It has no VFS, block, device or arbitrary executable-loading interface.
 */
#include "hios_terminal_boot.h"
#include "hios_terminal.h"
#include "hios_terminal_graphics.h"
#include "hios_terminal_input.h"
#include "hios_terminal_boot_font.h"
#include "hios_display_service.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define HIOS_TERMINAL_BOOT_MAX_TRANSCRIPT 32768u
#define HIOS_TERMINAL_BOOT_CELL_WIDTH 12u
#define HIOS_TERMINAL_BOOT_CELL_HEIGHT 16u
#define HIOS_TERMINAL_BOOT_PROMPT "HIOS> "

static hios_terminal_t terminal;
static hios_terminal_line_editor_t editor;
static hios_terminal_cell_t cells[HIOS_TERMINAL_MAX_COLUMNS * HIOS_TERMINAL_MAX_ROWS];
static hios_gfx_surface_t *scanout_surface;
static hios_display_mode_t scanout_mode;
static size_t scanout_mapping_bytes;
static const hios_gfx_a8_font_t *boot_font;
static uint32_t columns, rows;
static char transcript[HIOS_TERMINAL_BOOT_MAX_TRANSCRIPT];
static size_t transcript_length;
static char boot_logs[HIOS_TERMINAL_BOOT_MAX_LOG_LINES][HIOS_TERMINAL_BOOT_LOG_LINE_BYTES];
static size_t boot_log_count;
static bool input_available, initialized, desktop_requested;

static void transcript_trim(size_t required)
{
    if (required >= HIOS_TERMINAL_BOOT_MAX_TRANSCRIPT) {
        transcript_length = 0u;
        transcript[0] = '\0';
        return;
    }
    if (transcript_length + required < HIOS_TERMINAL_BOOT_MAX_TRANSCRIPT) return;
    size_t remove = transcript_length + required -
                    (HIOS_TERMINAL_BOOT_MAX_TRANSCRIPT - 1u);
    size_t cut = remove;
    while (cut < transcript_length && transcript[cut - 1u] != '\n') ++cut;
    if (cut > transcript_length) cut = transcript_length;
    memmove(transcript, transcript + cut, transcript_length - cut);
    transcript_length -= cut;
    transcript[transcript_length] = '\0';
}
static void append_bytes(const char *bytes, size_t length)
{
    if (bytes == NULL || length == 0u) return;
    if (length >= HIOS_TERMINAL_BOOT_MAX_TRANSCRIPT) {
        bytes += length - (HIOS_TERMINAL_BOOT_MAX_TRANSCRIPT - 1u);
        length = HIOS_TERMINAL_BOOT_MAX_TRANSCRIPT - 1u;
        transcript_length = 0u;
    }
    transcript_trim(length);
    memcpy(transcript + transcript_length, bytes, length);
    transcript_length += length;
    transcript[transcript_length] = '\0';
}
static void append_text(const char *text)
{
    if (text != NULL) append_bytes(text, strlen(text));
}
static void append_boot_logs(void)
{
    append_text("BOOT LOG REPLAY\n");
    for (size_t i = 0u; i < boot_log_count; ++i) {
        append_text(boot_logs[i]);
        append_text("\n");
    }
}
static size_t utf8_prefix_length(const char *text, size_t length)
{
    size_t count = 0u;
    for (size_t i = 0u; i < length; ++i)
        if (((uint8_t)text[i] & 0xc0u) != 0x80u) ++count;
    return count;
}
static int render_screen(void)
{
    if (!initialized || scanout_surface == NULL || boot_font == NULL)
        return -1;
    hios_terminal_clear(&terminal);
    if (transcript_length != 0u &&
        hios_terminal_write_utf8(&terminal, (const uint8_t *)transcript,
                                 transcript_length) != HIOS_TERMINAL_OK)
        return -1;
    static const uint8_t prompt[] = HIOS_TERMINAL_BOOT_PROMPT;
    if (hios_terminal_write_utf8(&terminal, prompt, sizeof(prompt) - 1u) !=
        HIOS_TERMINAL_OK)
        return -1;
    if (editor.cursor > editor.length) return -1;
    if (hios_terminal_write_utf8(&terminal, (const uint8_t *)editor.line,
                                 editor.cursor) != HIOS_TERMINAL_OK)
        return -1;
    uint32_t cursor_x = terminal.cursor_x;
    uint32_t cursor_y = terminal.cursor_y;
    if (terminal.wrap_pending != 0u) {
        cursor_x = 0u;
        if (cursor_y + 1u < terminal.rows) ++cursor_y;
    }
    if (editor.cursor < editor.length &&
        hios_terminal_write_utf8(&terminal,
            (const uint8_t *)&editor.line[editor.cursor],
            editor.length - editor.cursor) != HIOS_TERMINAL_OK)
        return -1;
    (void)utf8_prefix_length(editor.line, editor.cursor);
    if (cursor_x < terminal.columns && cursor_y < terminal.rows) {
        hios_terminal_cell_t *cursor =
            &terminal.cells[(size_t)cursor_y * terminal.columns + cursor_x];
        cursor->attributes ^= HIOS_TERMINAL_ATTR_INVERSE;
    }
    if (hios_gfx_fill_rect(scanout_surface, 0, 0,
            (int32_t)scanout_surface->width, (int32_t)scanout_surface->height,
            HIOS_TERMINAL_DEFAULT_BG) != HIOS_GFX_OK)
        return -1;
    if (hios_terminal_render(&terminal, scanout_surface, boot_font,
            HIOS_TERMINAL_BOOT_CELL_WIDTH,
            HIOS_TERMINAL_BOOT_CELL_HEIGHT) != HIOS_GFX_OK)
        return -1;
    for (uint32_t y=0u; y<scanout_surface->height; ++y) {
        uint32_t *row=scanout_surface->pixels+(size_t)y*scanout_surface->stride_pixels;
        for (uint32_t x=0u; x<scanout_surface->width; ++x) {
            const uint32_t argb=row[x];
            const uint32_t red=(argb>>16u)&0xffu;
            const uint32_t green=(argb>>8u)&0xffu;
            const uint32_t blue=argb&0xffu;
            row[x]=scanout_mode.pixel_format==HIOS_DISPLAY_PIXEL_BGRX8888 ?
                (red<<16u)|(green<<8u)|blue :
                (blue<<16u)|(green<<8u)|red;
        }
    }
    return hios_display_present_direct(&scanout_mode,scanout_surface,
        scanout_surface->pixels,scanout_mapping_bytes)==HIOS_DISPLAY_OK ? 0 : -1;
}
static void command_help(void)
{
    append_text("BUILTINS: help clear version status logs mem ps layout desktop\n");
    append_text("No shell, scripts, path execution or package hooks are available.\n");
}
static void process_line(void)
{
    char command[HIOS_TERMINAL_LINE_CAPACITY];
    size_t length = 0u;
    if (hios_terminal_line_editor_take_line(&editor, command,
            sizeof(command), &length) != HIOS_TERMINAL_EDITOR_OK)
        return;
    append_text(HIOS_TERMINAL_BOOT_PROMPT);
    append_bytes(command, length);
    append_text("\n");
    if (length == 0u) return;
    switch (hios_terminal_builtin_resolve(command, length)) {
    case HIOS_TERMINAL_BUILTIN_HELP:
        command_help();
        break;
    case HIOS_TERMINAL_BUILTIN_CLEAR:
        transcript_length = 0u;
        transcript[0] = '\0';
        break;
    case HIOS_TERMINAL_BUILTIN_VERSION:
        append_text("HIOS DEVELOPMENT BUILD / SOURCE-BUILT / seL4 17.0.0\n");
        break;
    case HIOS_TERMINAL_BUILTIN_STATUS:
        append_text("BOOTSTRAP: READY\n");
        append_text("GRAPHICS: GOP SURFACE VALIDATED\n");
        append_text(input_available ? "KEYBOARD: PS/2 INPUT READY\n" :
                                     "KEYBOARD: UNAVAILABLE; SERIAL DIAGNOSTICS ACTIVE\n");
        break;
    case HIOS_TERMINAL_BUILTIN_LOGS:
        append_boot_logs();
        break;
    case HIOS_TERMINAL_BUILTIN_MEM:
        append_text("MEMORY REPORTING IS NOT YET EXPOSED TO THIS CONSOLE.\n");
        break;
    case HIOS_TERMINAL_BUILTIN_PS:
        append_text("PROCESS ENUMERATION IS NOT YET EXPOSED TO THIS CONSOLE.\n");
        break;
    case HIOS_TERMINAL_BUILTIN_LAYOUT: {
        const hios_terminal_layout_t layout =
            hios_terminal_line_editor_toggle_layout(&editor);
        append_text(layout == HIOS_TERMINAL_LAYOUT_RU ?
                    "KEYBOARD LAYOUT: RU\n" : "KEYBOARD LAYOUT: EN\n");
        break;
    }
    case HIOS_TERMINAL_BUILTIN_DESKTOP:
        if (input_available) {
            append_text("TERMINAL READY; STARTING DESKTOP SHELL.\n");
            desktop_requested = true;
        } else {
            append_text("DESKTOP HANDOFF DENIED: KEYBOARD INPUT IS UNAVAILABLE.\n");
        }
        break;
    case HIOS_TERMINAL_BUILTIN_INVALID:
    default:
        append_text("UNKNOWN BUILTIN. TYPE HELP.\n");
        break;
    }
}
int hios_terminal_boot_start(
    hios_gfx_surface_t *surface, const hios_display_mode_t *mode,
    const char *const *logs, size_t log_count, int keyboard_available)
{
    hios_display_validation_t display_validation;
    if (surface == NULL || mode == NULL || (logs == NULL && log_count != 0u) ||
        log_count > HIOS_TERMINAL_BOOT_MAX_LOG_LINES ||
        (keyboard_available != 0 && keyboard_available != 1) ||
        hios_display_validate_mode(mode,&display_validation)!=HIOS_DISPLAY_OK ||
        (mode->pixel_format!=HIOS_DISPLAY_PIXEL_BGRX8888 && mode->pixel_format!=HIOS_DISPLAY_PIXEL_RGBX8888) ||
        surface->pixels==NULL || surface->width!=mode->width || surface->height!=mode->height ||
        surface->stride_pixels*sizeof(uint32_t)!=mode->stride_bytes ||
        surface->buffer_bytes<display_validation.mapping_bytes)
        return -1;
    if (surface->width / HIOS_TERMINAL_BOOT_CELL_WIDTH < 40u ||
        surface->height / HIOS_TERMINAL_BOOT_CELL_HEIGHT < 20u)
        return -1;
    columns = surface->width / HIOS_TERMINAL_BOOT_CELL_WIDTH;
    rows = surface->height / HIOS_TERMINAL_BOOT_CELL_HEIGHT;
    if (columns > HIOS_TERMINAL_MAX_COLUMNS) columns = HIOS_TERMINAL_MAX_COLUMNS;
    if (rows > HIOS_TERMINAL_MAX_ROWS) rows = HIOS_TERMINAL_MAX_ROWS;
    if (hios_terminal_boot_font_init() != 0) return -1;
    boot_font = hios_terminal_boot_font();
    if (boot_font == NULL ||
        hios_terminal_init(&terminal, columns, rows, cells,
            HIOS_TERMINAL_MAX_COLUMNS * HIOS_TERMINAL_MAX_ROWS, NULL, 0u) !=
            HIOS_TERMINAL_OK)
        return -1;
    hios_terminal_line_editor_init(&editor);
    scanout_surface = surface;
    scanout_mode = *mode;
    scanout_mapping_bytes = (size_t)display_validation.mapping_bytes;
    input_available = keyboard_available != 0;
    desktop_requested = false;
    boot_log_count = log_count;
    for (size_t i = 0u; i < log_count; ++i) {
        if (logs[i] == NULL) return -1;
        size_t n = 0u;
        while (n + 1u < HIOS_TERMINAL_BOOT_LOG_LINE_BYTES && logs[i][n] != '\0') ++n;
        memcpy(boot_logs[i], logs[i], n);
        boot_logs[i][n] = '\0';
    }
    transcript_length = 0u;
    transcript[0] = '\0';
    append_text("HIOS TERMINAL - FIRST GRAPHICAL INTERFACE\n");
    append_text("SOURCE-BUILT SYSTEM / BOOTSTRAP CONSOLE\n");
    append_text("TYPE HELP FOR BUILTINS; DESKTOP IS STARTED EXPLICITLY.\n");
    append_text(input_available ? "INPUT ONLINE / LAYOUT EN\n\n" :
                                 "INPUT OFFLINE / SERIAL DIAGNOSTICS ACTIVE\n\n");
    append_boot_logs();
    append_text("\n");
    initialized = true;
    return render_screen();
}
int hios_terminal_boot_handle_input(const hios_input_event_t *event)
{
    if (!initialized || event == NULL) return -1;
    if (!input_available) return -1;
    uint32_t action = 0u;
    const hios_terminal_editor_status_t status =
        hios_terminal_line_editor_feed(&editor, event, &action);
    if (status == HIOS_TERMINAL_EDITOR_LINE_FULL) {
        append_text("\nINPUT LINE LIMIT REACHED.\n");
        return render_screen();
    }
    if (status != HIOS_TERMINAL_EDITOR_OK) return -1;
    if ((action & HIOS_TERMINAL_EDITOR_SUBMITTED) != 0u) {
        process_line();
        return render_screen();
    }
    if ((action & HIOS_TERMINAL_EDITOR_CHANGED) != 0u)
        return render_screen();
    return 0;
}
int hios_terminal_boot_is_ready(void) { return initialized ? 1 : 0; }
int hios_terminal_boot_desktop_requested(void)
{
    return desktop_requested ? 1 : 0;
}
void hios_terminal_boot_request_desktop(void)
{
    if (initialized && input_available) desktop_requested = true;
}
uint32_t hios_terminal_boot_columns(void) { return columns; }
uint32_t hios_terminal_boot_rows(void) { return rows; }
