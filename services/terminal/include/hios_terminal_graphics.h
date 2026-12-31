/* HIOS terminal-to-software-surface renderer. SPDX-License-Identifier: MIT. */
#ifndef HIOS_TERMINAL_GRAPHICS_H
#define HIOS_TERMINAL_GRAPHICS_H
#include "hios_graphics.h"
#include "hios_terminal.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Font glyphs are sorted by Unicode scalar and contain '?' as the fallback.
 * This routine paints only the caller-owned ARGB8888 surface; it acquires no
 * scanout or device authority. */
hios_gfx_status_t hios_terminal_render(
    const hios_terminal_t *, hios_gfx_surface_t *,
    const hios_gfx_a8_font_t *, uint32_t cell_width, uint32_t cell_height);
#ifdef __cplusplus
}
#endif
#endif
