/* HIOS terminal-core regression tests. SPDX-License-Identifier: MIT. */
#include "hios_terminal.h"
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(v) do { ++checks; if (!(v)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #v); return 1; \
} } while (0)
#define CELLS (8u * 3u)
int main(void)
{
    hios_terminal_t t;
    hios_terminal_cell_t cells[CELLS], history[16u];
    memset(cells, 0xa5, sizeof(cells));
    memset(history, 0x5a, sizeof(history));
    CHECK(hios_terminal_init(NULL, 8u, 3u, cells, CELLS, history, 16u) ==
          HIOS_TERMINAL_BAD_ARGUMENT);
    CHECK(hios_terminal_init(&t, 0u, 3u, cells, CELLS, history, 16u) ==
          HIOS_TERMINAL_BAD_DIMENSIONS);
    CHECK(hios_terminal_init(&t, HIOS_TERMINAL_MAX_COLUMNS + 1u, 3u,
          cells, CELLS, history, 16u) == HIOS_TERMINAL_BAD_DIMENSIONS);
    CHECK(hios_terminal_init(&t, 8u, 3u, cells, CELLS - 1u,
          history, 16u) == HIOS_TERMINAL_BUFFER_TOO_SMALL);
    CHECK(hios_terminal_init(&t, 8u, 3u, cells, CELLS,
          history, 15u) == HIOS_TERMINAL_BAD_DIMENSIONS);
    CHECK(hios_terminal_init(&t, 8u, 3u, cells, CELLS,
          history, 16u) == HIOS_TERMINAL_OK);
    CHECK(hios_terminal_cell_at(&t, 0u, 0u)->codepoint == ' ');
    CHECK(hios_terminal_cell_at(&t, 8u, 0u) == NULL);
    CHECK(hios_terminal_history_line(&t, 0u) == NULL);

    {
        static const uint8_t text[] = "HIOS\r\nBOOT";
        CHECK(hios_terminal_write_utf8(&t, text, sizeof(text) - 1u) == HIOS_TERMINAL_OK);
        CHECK(hios_terminal_cell_at(&t, 0u, 0u)->codepoint == 'H');
        CHECK(hios_terminal_cell_at(&t, 3u, 0u)->codepoint == 'S');
        CHECK(hios_terminal_cell_at(&t, 0u, 1u)->codepoint == 'B');
        CHECK(hios_terminal_cell_at(&t, 3u, 1u)->codepoint == 'T');
        CHECK(t.cursor_x == 4u && t.cursor_y == 1u);
    }

    /* Split UTF-8 sequence and Cyrillic U+0444. */
    hios_terminal_clear(&t);
    {
        const uint8_t a[] = { 0xd1u }, b[] = { 0x84u };
        CHECK(hios_terminal_write_utf8(&t, a, sizeof(a)) == HIOS_TERMINAL_OK);
        CHECK(hios_terminal_write_utf8(&t, b, sizeof(b)) == HIOS_TERMINAL_OK);
        CHECK(hios_terminal_cell_at(&t, 0u, 0u)->codepoint == 0x0444u);
    }

    {
        const uint8_t bad_lead[] = { 0x80u };
        const uint8_t overlong[] = { 0xc0u, 0xafu };
        const uint8_t surrogate[] = { 0xedu, 0xa0u, 0x80u };
        const uint8_t too_large[] = { 0xf4u, 0x90u, 0x80u, 0x80u };
        const uint8_t c1[] = { 0xc2u, 0x85u };
        const uint8_t bidi[] = { 0xe2u, 0x80u, 0xaeu };
        CHECK(hios_terminal_write_utf8(&t, bad_lead, sizeof(bad_lead)) ==
              HIOS_TERMINAL_INVALID_UTF8);
        CHECK(hios_terminal_write_utf8(&t, overlong, sizeof(overlong)) ==
              HIOS_TERMINAL_INVALID_UTF8);
        CHECK(hios_terminal_write_utf8(&t, surrogate, sizeof(surrogate)) ==
              HIOS_TERMINAL_INVALID_UTF8);
        CHECK(hios_terminal_write_utf8(&t, too_large, sizeof(too_large)) ==
              HIOS_TERMINAL_INVALID_UTF8);
        CHECK(hios_terminal_write_utf8(&t, c1, sizeof(c1)) ==
              HIOS_TERMINAL_BAD_CONTROL);
        CHECK(hios_terminal_write_utf8(&t, bidi, sizeof(bidi)) ==
              HIOS_TERMINAL_BAD_CONTROL);
    }
    {
        const uint8_t partial[] = { 0xe2u, 0x82u };
        CHECK(hios_terminal_write_utf8(&t, partial, sizeof(partial)) == HIOS_TERMINAL_OK);
        CHECK(hios_terminal_finish_input(&t) == HIOS_TERMINAL_INCOMPLETE_INPUT);
        CHECK(hios_terminal_finish_input(&t) == HIOS_TERMINAL_OK);
    }

    /* Bounded SGR subset, inverse, reset and clear-screen. */
    hios_terminal_clear(&t);
    {
        static const uint8_t ansi[] = "\033[31;44;1mR\033[0mN";
        CHECK(hios_terminal_write_utf8(&t, ansi, sizeof(ansi) - 1u) == HIOS_TERMINAL_OK);
        const hios_terminal_cell_t *r = hios_terminal_cell_at(&t, 0u, 0u);
        const hios_terminal_cell_t *n = hios_terminal_cell_at(&t, 1u, 0u);
        CHECK(r->codepoint == 'R' && r->foreground == HIOS_TERMINAL_COLOR_RED);
        CHECK(r->background == HIOS_TERMINAL_COLOR_BLUE);
        CHECK((r->attributes & HIOS_TERMINAL_ATTR_BOLD) != 0u);
        CHECK(n->codepoint == 'N' && n->foreground == HIOS_TERMINAL_DEFAULT_FG);
        CHECK(n->background == HIOS_TERMINAL_DEFAULT_BG && n->attributes == 0u);
        {
            static const uint8_t clear[] = "\033[2J";
            CHECK(hios_terminal_write_utf8(&t, clear, sizeof(clear) - 1u) == HIOS_TERMINAL_OK);
            CHECK(t.cursor_x == 0u && t.cursor_y == 0u);
            CHECK(hios_terminal_cell_at(&t, 0u, 0u)->codepoint == ' ');
        }
    }
    {
        static const uint8_t osc[] = "A\033]0;not-a-command\007B";
        CHECK(hios_terminal_write_utf8(&t, osc, sizeof(osc) - 1u) ==
              HIOS_TERMINAL_UNSUPPORTED_ESCAPE);
        CHECK(hios_terminal_cell_at(&t, 0u, 0u)->codepoint == 'A');
        CHECK(hios_terminal_cell_at(&t, 1u, 0u)->codepoint == 'B');
        CHECK(t.parse_state == HIOS_TERMINAL_PARSE_NORMAL);
    }
    {
        hios_terminal_clear(&t);
        static const uint8_t dcs[] = "\033Pignored\007still-ignored\033\\Y";
        CHECK(hios_terminal_write_utf8(&t, dcs, sizeof(dcs) - 1u) ==
              HIOS_TERMINAL_UNSUPPORTED_ESCAPE);
        CHECK(hios_terminal_cell_at(&t, 0u, 0u)->codepoint == 'Y');
        CHECK(t.parse_state == HIOS_TERMINAL_PARSE_NORMAL);
    }
    {
        hios_terminal_clear(&t);
        static const uint8_t private_csi[] = "\033[?25hZ";
        CHECK(hios_terminal_write_utf8(&t, private_csi, sizeof(private_csi) - 1u) ==
              HIOS_TERMINAL_UNSUPPORTED_ESCAPE);
        CHECK(hios_terminal_cell_at(&t, 0u, 0u)->codepoint == 'Z');
    }
    {
        static const uint8_t too_many[] = "\033[1;2;3;4;5;6;7;8;9mQ";
        static const uint8_t incomplete[] = "\033[31";
        CHECK(hios_terminal_write_utf8(&t, too_many, sizeof(too_many) - 1u) ==
              HIOS_TERMINAL_RESOURCE_LIMIT);
        CHECK(hios_terminal_write_utf8(&t, incomplete, sizeof(incomplete) - 1u) ==
              HIOS_TERMINAL_OK);
        CHECK(hios_terminal_finish_input(&t) == HIOS_TERMINAL_INCOMPLETE_INPUT);
        CHECK(t.parse_state == HIOS_TERMINAL_PARSE_NORMAL);
    }

    hios_terminal_clear(&t);
    {
        static const uint8_t editing[] = "AB\bC\tD";
        CHECK(hios_terminal_write_utf8(&t, editing, sizeof(editing) - 1u) == HIOS_TERMINAL_OK);
        CHECK(hios_terminal_cell_at(&t, 0u, 0u)->codepoint == 'A');
        CHECK(hios_terminal_cell_at(&t, 1u, 0u)->codepoint == 'C');
        CHECK(hios_terminal_cell_at(&t, 2u, 0u)->codepoint == ' ');
        CHECK(hios_terminal_cell_at(&t, 7u, 0u)->codepoint == ' ');
        CHECK(hios_terminal_cell_at(&t, 0u, 1u)->codepoint == 'D');
    }
    hios_terminal_clear(&t);
    {
        static const uint8_t lines[] = "L1\r\nL2\r\nL3\r\nL4\r\nL5\r\n";
        CHECK(hios_terminal_write_utf8(&t, lines, sizeof(lines) - 1u) == HIOS_TERMINAL_OK);
        CHECK(t.scrollback_count == 2u);
        CHECK(hios_terminal_history_line(&t, 0u)[0].codepoint == 'L');
        CHECK(hios_terminal_history_line(&t, 0u)[1].codepoint == '2');
        CHECK(hios_terminal_history_line(&t, 1u)[1].codepoint == '3');
        CHECK(hios_terminal_history_line(&t, 2u) == NULL);
    }
    {
        uint8_t oversized[HIOS_TERMINAL_MAX_WRITE_BYTES + 1u];
        memset(oversized, 'X', sizeof(oversized));
        CHECK(hios_terminal_write_utf8(&t, oversized, sizeof(oversized)) ==
              HIOS_TERMINAL_RESOURCE_LIMIT);
        CHECK(hios_terminal_init(&t, 8u, 3u, cells, CELLS, cells, CELLS) ==
              HIOS_TERMINAL_BAD_ARGUMENT);
    }
    puts("HIOS_TERMINAL_CORE_TESTS_PASSED");
    printf("HIOS_TERMINAL_CORE_CHECKS=%u\n", checks);
    return 0;
}
