#ifndef HIOS_TERMINAL_BOOT_FONT_H
#define HIOS_TERMINAL_BOOT_FONT_H
#include "hios_graphics.h"
#ifdef __cplusplus
extern "C" {
#endif
int hios_terminal_boot_font_init(void);
const hios_gfx_a8_font_t *hios_terminal_boot_font(void);
#ifdef __cplusplus
}
#endif
#endif
