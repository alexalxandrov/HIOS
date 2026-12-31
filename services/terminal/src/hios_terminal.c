/* HIOS bounded terminal parser and fixed-cell state. SPDX-License-Identifier: MIT. */
#include "hios_terminal.h"
#include <stdbool.h>
#include <string.h>
static const uint32_t palette[16] = {
    HIOS_TERMINAL_COLOR_BLACK, HIOS_TERMINAL_COLOR_RED,
    HIOS_TERMINAL_COLOR_GREEN, HIOS_TERMINAL_COLOR_YELLOW,
    HIOS_TERMINAL_COLOR_BLUE, HIOS_TERMINAL_COLOR_MAGENTA,
    HIOS_TERMINAL_COLOR_CYAN, HIOS_TERMINAL_COLOR_WHITE,
    HIOS_TERMINAL_COLOR_BRIGHT_BLACK, HIOS_TERMINAL_COLOR_BRIGHT_RED,
    HIOS_TERMINAL_COLOR_BRIGHT_GREEN, HIOS_TERMINAL_COLOR_BRIGHT_YELLOW,
    HIOS_TERMINAL_COLOR_BRIGHT_BLUE, HIOS_TERMINAL_COLOR_BRIGHT_MAGENTA,
    HIOS_TERMINAL_COLOR_BRIGHT_CYAN, HIOS_TERMINAL_COLOR_BRIGHT_WHITE
};
static hios_terminal_cell_t blank_cell(const hios_terminal_t *t)
{
    hios_terminal_cell_t c;
    c.codepoint = (uint32_t)' '; c.foreground = t->foreground;
    c.background = t->background; c.attributes = t->attributes;
    memset(c.reserved, 0, sizeof(c.reserved)); return c;
}
static void fill_row(hios_terminal_t *t, uint32_t row)
{
    const hios_terminal_cell_t blank = blank_cell(t);
    hios_terminal_cell_t *dst = &t->cells[(size_t)row * t->columns];
    for (uint32_t x = 0u; x < t->columns; ++x) dst[x] = blank;
}
static void save_scrollback_row(hios_terminal_t *t)
{
    if (t->scrollback == NULL || t->scrollback_capacity == 0u) return;
    const size_t rows = t->scrollback_capacity / (size_t)t->columns;
    if (rows == 0u) return;
    hios_terminal_cell_t *dst = &t->scrollback[t->scrollback_head * t->columns];
    memcpy(dst, t->cells, (size_t)t->columns * sizeof(*dst));
    t->scrollback_head = (t->scrollback_head + 1u) % rows;
    if (t->scrollback_count < rows) ++t->scrollback_count;
}
static void scroll_up(hios_terminal_t *t)
{
    if (t->rows > 1u) {
        save_scrollback_row(t);
        memmove(t->cells, t->cells + t->columns,
            (size_t)(t->rows - 1u) * t->columns * sizeof(*t->cells));
    } else save_scrollback_row(t);
    fill_row(t, t->rows - 1u); t->cursor_y = t->rows - 1u;
}
static void line_feed(hios_terminal_t *t)
{
    t->wrap_pending = 0u;
    if (t->cursor_y + 1u < t->rows) ++t->cursor_y; else scroll_up(t);
}
static void put_codepoint(hios_terminal_t *t, uint32_t cp)
{
    if (t->wrap_pending != 0u) { t->cursor_x = 0u; line_feed(t); }
    const size_t i = (size_t)t->cursor_y * t->columns + t->cursor_x;
    t->cells[i].codepoint = cp; t->cells[i].foreground = t->foreground;
    t->cells[i].background = t->background; t->cells[i].attributes = t->attributes;
    memset(t->cells[i].reserved, 0, sizeof(t->cells[i].reserved));
    if (t->cursor_x + 1u == t->columns) t->wrap_pending = 1u;
    else ++t->cursor_x;
}
static void erase_cell(hios_terminal_t *t, uint32_t x, uint32_t y)
{
    t->cells[(size_t)y * t->columns + x] = blank_cell(t);
}
static void reset_csi(hios_terminal_t *t)
{
    memset(t->csi_parameters, 0, sizeof(t->csi_parameters));
    t->csi_parameter_count = 1u; t->csi_have_digits = 0u;
    t->csi_private = 0u; t->csi_overflow = 0u; t->csi_value = 0u;
}
static hios_terminal_status_t csi_add_parameter(hios_terminal_t *t)
{
    if (t->csi_parameter_count >= HIOS_TERMINAL_MAX_CSI_PARAMS) {
        t->parse_state = HIOS_TERMINAL_PARSE_CSI_IGNORE;
        return HIOS_TERMINAL_RESOURCE_LIMIT;
    }
    t->csi_parameters[t->csi_parameter_count] = 0u;
    ++t->csi_parameter_count; t->csi_have_digits = 0u; t->csi_value = 0u;
    return HIOS_TERMINAL_OK;
}
static hios_terminal_status_t apply_sgr(hios_terminal_t *t)
{
    for (uint8_t i = 0u; i < t->csi_parameter_count; ++i) {
        const uint16_t v = t->csi_parameters[i];
        if (v == 0u) { t->foreground = HIOS_TERMINAL_DEFAULT_FG;
            t->background = HIOS_TERMINAL_DEFAULT_BG; t->attributes = 0u; }
        else if (v == 1u) t->attributes |= HIOS_TERMINAL_ATTR_BOLD;
        else if (v == 22u) t->attributes &= (uint8_t)~HIOS_TERMINAL_ATTR_BOLD;
        else if (v == 7u) t->attributes |= HIOS_TERMINAL_ATTR_INVERSE;
        else if (v == 27u) t->attributes &= (uint8_t)~HIOS_TERMINAL_ATTR_INVERSE;
        else if (v >= 30u && v <= 37u) t->foreground = palette[v - 30u];
        else if (v == 39u) t->foreground = HIOS_TERMINAL_DEFAULT_FG;
        else if (v >= 40u && v <= 47u) t->background = palette[v - 40u];
        else if (v == 49u) t->background = HIOS_TERMINAL_DEFAULT_BG;
        else if (v >= 90u && v <= 97u) t->foreground = palette[v - 90u + 8u];
        else if (v >= 100u && v <= 107u) t->background = palette[v - 100u + 8u];
        else return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
    }
    return HIOS_TERMINAL_OK;
}
static hios_terminal_status_t execute_csi(hios_terminal_t *t, uint8_t final)
{
    if (t->csi_private != 0u || t->csi_overflow != 0u)
        return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
    if (final == (uint8_t)'m') return apply_sgr(t);
    if (final == (uint8_t)'J' && t->csi_parameter_count == 1u &&
        t->csi_parameters[0] == 2u) {
        hios_terminal_clear(t); return HIOS_TERMINAL_OK;
    }
    return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
}
static hios_terminal_status_t process_control(hios_terminal_t *t, uint8_t b)
{
    switch (b) {
    case 0x08u:
        if (t->wrap_pending != 0u) erase_cell(t, t->cursor_x, t->cursor_y);
        else if (t->cursor_x > 0u) { --t->cursor_x; erase_cell(t, t->cursor_x, t->cursor_y); }
        t->wrap_pending = 0u; return HIOS_TERMINAL_OK;
    case 0x09u: {
        const uint32_t target = ((t->cursor_x / 8u) + 1u) * 8u;
        do { put_codepoint(t, (uint32_t)' '); }
        while (t->wrap_pending == 0u && t->cursor_x < target &&
               t->cursor_x < t->columns);
        return HIOS_TERMINAL_OK;
    }
    case 0x0au: line_feed(t); return HIOS_TERMINAL_OK;
    case 0x0du: t->cursor_x = 0u; t->wrap_pending = 0u; return HIOS_TERMINAL_OK;
    case 0x1bu: t->parse_state = HIOS_TERMINAL_PARSE_ESCAPE;
        t->wrap_pending = 0u; return HIOS_TERMINAL_OK;
    default:
        if (b < 0x20u || b == 0x7fu) return HIOS_TERMINAL_BAD_CONTROL;
        put_codepoint(t, b); return HIOS_TERMINAL_OK;
    }
}
static hios_terminal_status_t process_ascii(hios_terminal_t *t, uint8_t b)
{
    switch (t->parse_state) {
    case HIOS_TERMINAL_PARSE_NORMAL: return process_control(t, b);
    case HIOS_TERMINAL_PARSE_ESCAPE:
        if (b == (uint8_t)'[') { reset_csi(t); t->parse_state = HIOS_TERMINAL_PARSE_CSI;
            return HIOS_TERMINAL_OK; }
        if (b == (uint8_t)']' || b == (uint8_t)'P' ||
            b == (uint8_t)'^' || b == (uint8_t)'_') {
            t->control_string_bel_terminates = (b == (uint8_t)']') ? 1u : 0u;
            t->parse_state = HIOS_TERMINAL_PARSE_CONTROL_STRING;
            return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
        }
        t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
        return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
    case HIOS_TERMINAL_PARSE_CSI:
        if (b >= 0x30u && b <= 0x39u) {
            const uint32_t v = (uint32_t)t->csi_value * 10u + (uint32_t)(b - 0x30u);
            if (v > HIOS_TERMINAL_MAX_CSI_VALUE) t->csi_overflow = 1u;
            else { t->csi_value = (uint16_t)v;
                t->csi_parameters[t->csi_parameter_count - 1u] = t->csi_value; }
            t->csi_have_digits = 1u; return HIOS_TERMINAL_OK;
        }
        if (b == (uint8_t)';') return csi_add_parameter(t);
        if (b >= 0x40u && b <= 0x7eu) {
            const hios_terminal_status_t r = execute_csi(t, b);
            t->parse_state = HIOS_TERMINAL_PARSE_NORMAL; return r;
        }
        if (b == (uint8_t)'?' || b == (uint8_t)'>' ||
            b == (uint8_t)'<' || b == (uint8_t)'!') {
            t->csi_private = 1u; return HIOS_TERMINAL_OK;
        }
        t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
        return HIOS_TERMINAL_MALFORMED_ESCAPE;
    case HIOS_TERMINAL_PARSE_CONTROL_STRING:
        if (b == 0x07u && t->control_string_bel_terminates != 0u)
            t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
        else if (b == 0x1bu) t->parse_state = HIOS_TERMINAL_PARSE_CONTROL_STRING_ESCAPE;
        return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
    case HIOS_TERMINAL_PARSE_CONTROL_STRING_ESCAPE:
        if (b == (uint8_t)'\\') t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
        else if (b != 0x1bu) t->parse_state = HIOS_TERMINAL_PARSE_CONTROL_STRING;
        return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
    case HIOS_TERMINAL_PARSE_CSI_IGNORE:
        if (b >= 0x40u && b <= 0x7eu) t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
        return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
    default:
        t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
        return HIOS_TERMINAL_MALFORMED_ESCAPE;
    }
}
static bool is_scalar(uint32_t cp)
{
    return cp <= UINT32_C(0x10ffff) &&
        !(cp >= UINT32_C(0xd800) && cp <= UINT32_C(0xdfff));
}
static bool is_terminal_text_scalar(uint32_t cp)
{
    if (!is_scalar(cp) || cp < 0x20u || (cp >= 0x7fu && cp <= 0x9fu)) return false;
    if (cp == 0x061cu || cp == 0x200eu || cp == 0x200fu ||
        (cp >= 0x202au && cp <= 0x202eu) || (cp >= 0x2066u && cp <= 0x2069u))
        return false;
    return true;
}
static hios_terminal_status_t process_byte(hios_terminal_t *t, uint8_t b)
{
    if (t->parse_state == HIOS_TERMINAL_PARSE_CONTROL_STRING ||
        t->parse_state == HIOS_TERMINAL_PARSE_CONTROL_STRING_ESCAPE) {
        if (b >= 0x80u) return HIOS_TERMINAL_UNSUPPORTED_ESCAPE;
        return process_ascii(t, b);
    }
    if (t->parse_state != HIOS_TERMINAL_PARSE_NORMAL) {
        if (b >= 0x80u) { t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
            return HIOS_TERMINAL_MALFORMED_ESCAPE; }
        return process_ascii(t, b);
    }
    if (t->utf8_expected != 0u) {
        if ((b & 0xc0u) != 0x80u) {
            t->utf8_expected = 0u; t->utf8_seen = 0u;
            t->utf8_value = 0u; t->utf8_minimum = 0u;
            return HIOS_TERMINAL_INVALID_UTF8;
        }
        t->utf8_value = (t->utf8_value << 6u) | (uint32_t)(b & 0x3fu);
        ++t->utf8_seen;
        if (t->utf8_seen == t->utf8_expected) {
            const uint32_t cp = t->utf8_value;
            const bool encoding_valid = cp >= t->utf8_minimum && is_scalar(cp);
            const bool text_valid = is_terminal_text_scalar(cp);
            t->utf8_expected = 0u; t->utf8_seen = 0u;
            t->utf8_value = 0u; t->utf8_minimum = 0u;
            if (!encoding_valid) return HIOS_TERMINAL_INVALID_UTF8;
            if (!text_valid) return HIOS_TERMINAL_BAD_CONTROL;
            put_codepoint(t, cp);
        }
        return HIOS_TERMINAL_OK;
    }
    if (b < 0x80u) return process_ascii(t, b);
    if (b >= 0xc2u && b <= 0xdfu) {
        t->utf8_expected = 1u; t->utf8_seen = 0u;
        t->utf8_value = (uint32_t)(b & 0x1fu); t->utf8_minimum = 0x80u;
        return HIOS_TERMINAL_OK;
    }
    if (b >= 0xe0u && b <= 0xefu) {
        t->utf8_expected = 2u; t->utf8_seen = 0u;
        t->utf8_value = (uint32_t)(b & 0x0fu); t->utf8_minimum = 0x800u;
        return HIOS_TERMINAL_OK;
    }
    if (b >= 0xf0u && b <= 0xf4u) {
        t->utf8_expected = 3u; t->utf8_seen = 0u;
        t->utf8_value = (uint32_t)(b & 0x07u); t->utf8_minimum = 0x10000u;
        return HIOS_TERMINAL_OK;
    }
    return HIOS_TERMINAL_INVALID_UTF8;
}
static bool ranges_overlap(const void *a, size_t an, const void *b, size_t bn)
{
    if (an == 0u || bn == 0u) return false;
    const uintptr_t as = (uintptr_t)a, bs = (uintptr_t)b;
    if (as > UINTPTR_MAX - an || bs > UINTPTR_MAX - bn) return true;
    return as < bs + bn && bs < as + an;
}
static bool terminal_storage_valid(const hios_terminal_t *t)
{
    if (t == NULL || t->cells == NULL || t->columns == 0u || t->rows == 0u ||
        t->columns > HIOS_TERMINAL_MAX_COLUMNS || t->rows > HIOS_TERMINAL_MAX_ROWS ||
        t->cursor_x >= t->columns || t->cursor_y >= t->rows ||
        t->wrap_pending > 1u || t->cell_capacity < (size_t)t->columns * t->rows)
        return false;
    if ((t->scrollback == NULL) != (t->scrollback_capacity == 0u)) return false;
    if (t->scrollback_capacity != 0u &&
        (t->scrollback_capacity % t->columns != 0u ||
         t->scrollback_head >= t->scrollback_capacity / t->columns ||
         t->scrollback_count > t->scrollback_capacity / t->columns)) return false;
    if (t->parse_state < HIOS_TERMINAL_PARSE_NORMAL ||
        t->parse_state > HIOS_TERMINAL_PARSE_CSI_IGNORE ||
        t->utf8_expected > 3u || t->utf8_seen > t->utf8_expected) return false;
    return true;
}
hios_terminal_status_t hios_terminal_init(
    hios_terminal_t *t, uint32_t columns, uint32_t rows,
    hios_terminal_cell_t *cells, size_t cell_capacity,
    hios_terminal_cell_t *scrollback, size_t scrollback_capacity)
{
    if (t == NULL || cells == NULL ||
        (scrollback == NULL && scrollback_capacity != 0u))
        return HIOS_TERMINAL_BAD_ARGUMENT;
    if (columns == 0u || rows == 0u || columns > HIOS_TERMINAL_MAX_COLUMNS ||
        rows > HIOS_TERMINAL_MAX_ROWS) return HIOS_TERMINAL_BAD_DIMENSIONS;
    const size_t required = (size_t)columns * rows;
    if (cell_capacity < required) return HIOS_TERMINAL_BUFFER_TOO_SMALL;
    if (scrollback_capacity != 0u &&
        (scrollback_capacity < columns || scrollback_capacity % columns != 0u))
        return HIOS_TERMINAL_BAD_DIMENSIONS;
    if (scrollback_capacity > SIZE_MAX / sizeof(*scrollback))
        return HIOS_TERMINAL_RESOURCE_LIMIT;
    if (ranges_overlap(t, sizeof(*t), cells, required * sizeof(*cells)) ||
        ranges_overlap(t, sizeof(*t), scrollback,
            scrollback_capacity * sizeof(*scrollback)) ||
        ranges_overlap(cells, required * sizeof(*cells), scrollback,
            scrollback_capacity * sizeof(*scrollback)))
        return HIOS_TERMINAL_BAD_ARGUMENT;
    memset(t, 0, sizeof(*t)); t->cells = cells; t->cell_capacity = cell_capacity;
    t->scrollback = scrollback; t->scrollback_capacity = scrollback_capacity;
    t->columns = columns; t->rows = rows;
    t->foreground = HIOS_TERMINAL_DEFAULT_FG;
    t->background = HIOS_TERMINAL_DEFAULT_BG;
    t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
    hios_terminal_clear(t); return HIOS_TERMINAL_OK;
}
hios_terminal_status_t hios_terminal_write_utf8(
    hios_terminal_t *t, const uint8_t *bytes, size_t byte_count)
{
    if (!terminal_storage_valid(t) || (bytes == NULL && byte_count != 0u))
        return HIOS_TERMINAL_BAD_ARGUMENT;
    if (byte_count > HIOS_TERMINAL_MAX_WRITE_BYTES)
        return HIOS_TERMINAL_RESOURCE_LIMIT;
    hios_terminal_status_t first = HIOS_TERMINAL_OK;
    for (size_t i = 0u; i < byte_count; ++i) {
        const hios_terminal_status_t r = process_byte(t, bytes[i]);
        if (r != HIOS_TERMINAL_OK && first == HIOS_TERMINAL_OK) first = r;
    }
    return first;
}
hios_terminal_status_t hios_terminal_finish_input(hios_terminal_t *t)
{
    if (!terminal_storage_valid(t)) return HIOS_TERMINAL_BAD_ARGUMENT;
    if (t->utf8_expected != 0u) {
        t->utf8_expected = 0u; t->utf8_seen = 0u;
        t->utf8_value = 0u; t->utf8_minimum = 0u;
        return HIOS_TERMINAL_INCOMPLETE_INPUT;
    }
    if (t->parse_state != HIOS_TERMINAL_PARSE_NORMAL) {
        t->parse_state = HIOS_TERMINAL_PARSE_NORMAL;
        return HIOS_TERMINAL_INCOMPLETE_INPUT;
    }
    return HIOS_TERMINAL_OK;
}
void hios_terminal_clear(hios_terminal_t *t)
{
    if (!terminal_storage_valid(t)) return;
    for (uint32_t y = 0u; y < t->rows; ++y) fill_row(t, y);
    t->cursor_x = 0u; t->cursor_y = 0u; t->wrap_pending = 0u;
}
const hios_terminal_cell_t *hios_terminal_history_line(
    const hios_terminal_t *t, size_t index)
{
    if (!terminal_storage_valid(t) || t->scrollback == NULL ||
        t->scrollback_capacity == 0u || index >= t->scrollback_count) return NULL;
    const size_t rows = t->scrollback_capacity / (size_t)t->columns;
    const size_t oldest = (t->scrollback_head + rows - t->scrollback_count) % rows;
    return &t->scrollback[((oldest + index) % rows) * t->columns];
}
const hios_terminal_cell_t *hios_terminal_cell_at(
    const hios_terminal_t *t, uint32_t x, uint32_t y)
{
    if (!terminal_storage_valid(t) || x >= t->columns || y >= t->rows) return NULL;
    return &t->cells[(size_t)y * t->columns + x];
}
