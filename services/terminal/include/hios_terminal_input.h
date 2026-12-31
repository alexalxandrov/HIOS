#ifndef HIOS_TERMINAL_INPUT_H
#define HIOS_TERMINAL_INPUT_H
#include "hios_input.h"
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HIOS_TERMINAL_LINE_CAPACITY 256u
#define HIOS_TERMINAL_HISTORY_DEPTH 8u
typedef enum { HIOS_TERMINAL_EDITOR_OK=0, HIOS_TERMINAL_EDITOR_BAD_ARGUMENT=-1,
 HIOS_TERMINAL_EDITOR_BAD_EVENT=-2, HIOS_TERMINAL_EDITOR_LINE_FULL=-3,
 HIOS_TERMINAL_EDITOR_NOT_SUBMITTED=-4, HIOS_TERMINAL_EDITOR_BUFFER_TOO_SMALL=-5
} hios_terminal_editor_status_t;
typedef enum { HIOS_TERMINAL_EDITOR_CHANGED=1u,
 HIOS_TERMINAL_EDITOR_SUBMITTED=2u } hios_terminal_editor_action_t;
typedef enum { HIOS_TERMINAL_BUILTIN_INVALID=0, HIOS_TERMINAL_BUILTIN_HELP=1,
 HIOS_TERMINAL_BUILTIN_CLEAR=2, HIOS_TERMINAL_BUILTIN_VERSION=3,
 HIOS_TERMINAL_BUILTIN_STATUS=4, HIOS_TERMINAL_BUILTIN_LOGS=5,
 HIOS_TERMINAL_BUILTIN_MEM=6, HIOS_TERMINAL_BUILTIN_PS=7,
 HIOS_TERMINAL_BUILTIN_LAYOUT=8, HIOS_TERMINAL_BUILTIN_DESKTOP=9
} hios_terminal_builtin_t;
typedef enum { HIOS_TERMINAL_LAYOUT_EN=0, HIOS_TERMINAL_LAYOUT_RU=1 }
 hios_terminal_layout_t;
typedef struct {
 char line[HIOS_TERMINAL_LINE_CAPACITY];
 char submitted_line[HIOS_TERMINAL_LINE_CAPACITY];
 char draft[HIOS_TERMINAL_LINE_CAPACITY];
 char history[HIOS_TERMINAL_HISTORY_DEPTH][HIOS_TERMINAL_LINE_CAPACITY];
 size_t length, cursor, submitted_length;
 uint8_t history_next, history_count, history_position, submitted;
 uint8_t layout, caps_lock, caps_lock_down, reserved_editor;
} hios_terminal_line_editor_t;
void hios_terminal_line_editor_init(hios_terminal_line_editor_t *);
hios_terminal_editor_status_t hios_terminal_line_editor_feed(
 hios_terminal_line_editor_t *, const hios_input_event_t *, uint32_t *);
hios_terminal_editor_status_t hios_terminal_line_editor_take_line(
 hios_terminal_line_editor_t *, char *, size_t, size_t *);
hios_terminal_builtin_t hios_terminal_builtin_resolve(const char *, size_t);
hios_terminal_layout_t hios_terminal_line_editor_toggle_layout(hios_terminal_line_editor_t *);
hios_terminal_layout_t hios_terminal_line_editor_layout(const hios_terminal_line_editor_t *);
#ifdef __cplusplus
}
#endif
#endif
