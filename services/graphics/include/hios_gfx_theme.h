/* HIOS-owned dark desktop design tokens. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_THEME_H
#define HIOS_GFX_THEME_H

#include <stdint.h>

/*
 * These are HIOS design values, not measurements copied from Apple's private
 * implementation. Packed colors use premultiplied ARGB8888 unless the alpha
 * channel is 0xff. Keep the palette dark-only and add tokens with tested users.
 */
#define HIOS_GFX_THEME_DARK_ONLY 1u

/* Liquid Glass-inspired panel material. */
#define HIOS_GFX_THEME_GLASS_PANEL_TINT UINT32_C(0xC0101724)
#define HIOS_GFX_THEME_GLASS_BORDER UINT32_C(0x80607080)
#define HIOS_GFX_THEME_GLASS_TOP_REFLECTION UINT32_C(0x40303840)
#define HIOS_GFX_THEME_GLASS_CORNER_RADIUS 12u
#define HIOS_GFX_THEME_GLASS_REFLECTION_HEIGHT 7u
#define HIOS_GFX_THEME_GLASS_BLUR_RADIUS 6u

/* Window titlebar geometry and control colors. */
#define HIOS_GFX_THEME_WINDOW_TITLEBAR_MIN_HEIGHT 28u
#define HIOS_GFX_THEME_WINDOW_TITLEBAR_HEIGHT 36u
#define HIOS_GFX_THEME_WINDOW_CONTROL_DIAMETER 12u
#define HIOS_GFX_THEME_WINDOW_CONTROL_BORDER_DIAMETER 14u
#define HIOS_GFX_THEME_WINDOW_CONTROL_FIRST_CENTER_X 18u
#define HIOS_GFX_THEME_WINDOW_CONTROL_CENTER_SPACING 18u
#define HIOS_GFX_THEME_WINDOW_TITLE_LEFT 76u
#define HIOS_GFX_THEME_WINDOW_TITLE_BASELINE 23u
#define HIOS_GFX_THEME_WINDOW_TITLE_RIGHT_PADDING 12u

#define HIOS_GFX_THEME_WINDOW_CLOSE_COLOR UINT32_C(0xffff625a)
#define HIOS_GFX_THEME_WINDOW_MINIMIZE_COLOR UINT32_C(0xffffbd44)
#define HIOS_GFX_THEME_WINDOW_MAXIMIZE_COLOR UINT32_C(0xff30d158)
#define HIOS_GFX_THEME_WINDOW_TITLE_COLOR UINT32_C(0xffe7edf5)
#define HIOS_GFX_THEME_WINDOW_SEPARATOR_COLOR UINT32_C(0x50303840)

/* Inactive-window colors are HIOS choices; geometry/material stays shared. */
#define HIOS_GFX_THEME_WINDOW_INACTIVE_CONTROL_COLOR UINT32_C(0xff87919d)
#define HIOS_GFX_THEME_WINDOW_INACTIVE_TITLE_COLOR UINT32_C(0xffb1bbc7)

#endif
