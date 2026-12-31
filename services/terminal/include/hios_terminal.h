/* HIOS bounded terminal core. SPDX-License-Identifier: MIT. */
#ifndef HIOS_TERMINAL_H
#define HIOS_TERMINAL_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HIOS_TERMINAL_MAX_COLUMNS 160u
#define HIOS_TERMINAL_MAX_ROWS 60u
#define HIOS_TERMINAL_MAX_CSI_PARAMS 8u
#define HIOS_TERMINAL_MAX_CSI_VALUE 999u
#define HIOS_TERMINAL_MAX_WRITE_BYTES 65536u
#define HIOS_TERMINAL_ATTR_BOLD UINT8_C(0x01)
#define HIOS_TERMINAL_ATTR_INVERSE UINT8_C(0x02)
#define HIOS_TERMINAL_DEFAULT_FG UINT32_C(0xffe6e8eb)
#define HIOS_TERMINAL_DEFAULT_BG UINT32_C(0xff111318)
#define HIOS_TERMINAL_COLOR_BLACK UINT32_C(0xff1d1f21)
#define HIOS_TERMINAL_COLOR_RED UINT32_C(0xffcc6666)
#define HIOS_TERMINAL_COLOR_GREEN UINT32_C(0xffb5bd68)
#define HIOS_TERMINAL_COLOR_YELLOW UINT32_C(0xfff0c674)
#define HIOS_TERMINAL_COLOR_BLUE UINT32_C(0xff81a2be)
#define HIOS_TERMINAL_COLOR_MAGENTA UINT32_C(0xffb294bb)
#define HIOS_TERMINAL_COLOR_CYAN UINT32_C(0xff8abeb7)
#define HIOS_TERMINAL_COLOR_WHITE UINT32_C(0xffc5c8c6)
#define HIOS_TERMINAL_COLOR_BRIGHT_BLACK UINT32_C(0xff666666)
#define HIOS_TERMINAL_COLOR_BRIGHT_RED UINT32_C(0xffd54e53)
#define HIOS_TERMINAL_COLOR_BRIGHT_GREEN UINT32_C(0xffb9ca4a)
#define HIOS_TERMINAL_COLOR_BRIGHT_YELLOW UINT32_C(0xffe7c547)
#define HIOS_TERMINAL_COLOR_BRIGHT_BLUE UINT32_C(0xff7aa6da)
#define HIOS_TERMINAL_COLOR_BRIGHT_MAGENTA UINT32_C(0xffc397d8)
#define HIOS_TERMINAL_COLOR_BRIGHT_CYAN UINT32_C(0xff70c0b1)
#define HIOS_TERMINAL_COLOR_BRIGHT_WHITE UINT32_C(0xffeaeaea)
typedef enum {
    HIOS_TERMINAL_OK = 0, HIOS_TERMINAL_BAD_ARGUMENT = -1,
    HIOS_TERMINAL_BAD_DIMENSIONS = -2, HIOS_TERMINAL_BUFFER_TOO_SMALL = -3,
    HIOS_TERMINAL_INVALID_UTF8 = -4, HIOS_TERMINAL_UNSUPPORTED_ESCAPE = -5,
    HIOS_TERMINAL_MALFORMED_ESCAPE = -6, HIOS_TERMINAL_BAD_CONTROL = -7,
    HIOS_TERMINAL_RESOURCE_LIMIT = -8, HIOS_TERMINAL_INCOMPLETE_INPUT = -9
} hios_terminal_status_t;
typedef struct {
    uint32_t codepoint, foreground, background;
    uint8_t attributes, reserved[3];
} hios_terminal_cell_t;
typedef enum {
    HIOS_TERMINAL_PARSE_NORMAL = 0,
    HIOS_TERMINAL_PARSE_ESCAPE = 1,
    HIOS_TERMINAL_PARSE_CSI = 2,
    HIOS_TERMINAL_PARSE_CONTROL_STRING = 3,
    HIOS_TERMINAL_PARSE_CONTROL_STRING_ESCAPE = 4,
    HIOS_TERMINAL_PARSE_CSI_IGNORE = 5
} hios_terminal_parse_state_t;
typedef struct {
    hios_terminal_cell_t *cells;
    size_t cell_capacity;
    hios_terminal_cell_t *scrollback;
    size_t scrollback_capacity, scrollback_head, scrollback_count;
    uint32_t columns, rows, cursor_x, cursor_y;
    uint32_t foreground, background;
    uint8_t attributes, wrap_pending;
    uint8_t utf8_expected, utf8_seen;
    uint32_t utf8_value, utf8_minimum;
    hios_terminal_parse_state_t parse_state;
    uint16_t csi_parameters[HIOS_TERMINAL_MAX_CSI_PARAMS];
    uint8_t csi_parameter_count, csi_have_digits, csi_private, csi_overflow;
    uint8_t control_string_bel_terminates;
    uint16_t csi_value;
} hios_terminal_t;
/* Caller owns all buffers. Scrollback capacity must be a whole number of rows. */
hios_terminal_status_t hios_terminal_init(
    hios_terminal_t *, uint32_t, uint32_t, hios_terminal_cell_t *, size_t,
    hios_terminal_cell_t *, size_t);
/* Incremental UTF-8 writer. Malformed input is discarded and reported. */
hios_terminal_status_t hios_terminal_write_utf8(
    hios_terminal_t *, const uint8_t *, size_t);
/* Rejects a partial UTF-8 or escape sequence at end of a logical stream. */
hios_terminal_status_t hios_terminal_finish_input(hios_terminal_t *);
void hios_terminal_clear(hios_terminal_t *);
const hios_terminal_cell_t *hios_terminal_history_line(
    const hios_terminal_t *, size_t oldest_line_index);
const hios_terminal_cell_t *hios_terminal_cell_at(
    const hios_terminal_t *, uint32_t column, uint32_t row);
#ifdef __cplusplus
}
#endif
#endif
