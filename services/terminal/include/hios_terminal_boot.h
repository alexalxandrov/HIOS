#ifndef HIOS_TERMINAL_BOOT_H
#define HIOS_TERMINAL_BOOT_H
#include "hios_graphics.h"
#include "hios_display_service.h"
#include "hios_input.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HIOS_TERMINAL_BOOT_MAX_LOG_LINES 64u
#define HIOS_TERMINAL_BOOT_LOG_LINE_BYTES 128u
int hios_terminal_boot_start(
    hios_gfx_surface_t *surface, const hios_display_mode_t *mode,
    const char *const *boot_log_lines, size_t boot_log_count,
    int input_available);
int hios_terminal_boot_handle_input(const hios_input_event_t *event);
int hios_terminal_boot_is_ready(void);
int hios_terminal_boot_desktop_requested(void);
void hios_terminal_boot_request_desktop(void);
uint32_t hios_terminal_boot_columns(void);
uint32_t hios_terminal_boot_rows(void);
#ifdef __cplusplus
}
#endif
#endif
