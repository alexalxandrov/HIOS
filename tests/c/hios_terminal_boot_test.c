#include "hios_terminal_boot.h"
#include "hios_terminal_boot_font.h"
#include "hios_terminal.h"
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(v) do { ++checks; if (!(v)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#v); return 1; } } while(0)
static int has_glyph(const hios_gfx_a8_font_t *font,uint32_t cp) {
 for(uint32_t i=0u;i<font->glyph_count;i++) if(font->glyphs[i].codepoint==cp) return 1;
 return 0;
}
static int key(uint16_t usage) {
 hios_input_event_t e; memset(&e,0,sizeof(e));
 e.type=HIOS_INPUT_EVENT_KEY; e.data.key.usage=usage; e.data.key.pressed=1u;
 return hios_terminal_boot_handle_input(&e);
}
int main(void) {
 uint32_t pixels[800u*600u+1024u]; memset(pixels,0,sizeof(pixels));
 hios_gfx_surface_t surface;
 hios_display_mode_t mode={.physical_base=0x100000u,
  .framebuffer_bytes=800u*4u*600u,.width=800u,.height=600u,
  .stride_bytes=800u*4u,.pixel_format=HIOS_DISPLAY_PIXEL_BGRX8888};
 CHECK(hios_gfx_surface_init(&surface,800u,600u,800u,
     HIOS_GFX_ARGB8888_PREMULTIPLIED,pixels,sizeof(pixels))==HIOS_GFX_OK);
 CHECK(hios_terminal_boot_font_init()==0);
 const hios_gfx_a8_font_t *font=hios_terminal_boot_font();
 CHECK(font!=NULL && font->line_height==16u);
 CHECK(has_glyph(font,'?') && has_glyph(font,'A') && has_glyph(font,'a'));
 CHECK(has_glyph(font,0x0401u) && has_glyph(font,0x0410u) &&
       has_glyph(font,0x0430u) && has_glyph(font,0x0451u));
 for(uint32_t i=1u;i<font->glyph_count;i++)
  CHECK(font->glyphs[i-1u].codepoint<font->glyphs[i].codepoint);
 const char *logs[]={"BOOTINFO VALIDATION PASS","GOP METADATA PARSE PASS"};
 CHECK(hios_terminal_boot_start(&surface,&mode,logs,2u,1)==0);
 CHECK(hios_terminal_boot_is_ready()==1);
 CHECK(hios_terminal_boot_columns()==66u && hios_terminal_boot_rows()==37u);
 CHECK(hios_terminal_boot_desktop_requested()==0);
 CHECK(pixels[0]==UINT32_C(0x00111318));
 CHECK(key(0x07u)==0); CHECK(key(0x08u)==0); CHECK(key(0x16u)==0);
 CHECK(key(0x0eu)==0); CHECK(key(0x17u)==0); CHECK(key(0x12u)==0);
 CHECK(key(0x13u)==0); CHECK(key(0x28u)==0);
 CHECK(hios_terminal_boot_desktop_requested()==1);
 CHECK(hios_terminal_boot_start(&surface,&mode,logs,2u,0)==0);
 CHECK(key(0x07u)!=0);
 CHECK(hios_terminal_boot_desktop_requested()==0);
 puts("HIOS_TERMINAL_BOOT_TESTS_PASSED");
 printf("HIOS_TERMINAL_BOOT_CHECKS=%u\n",checks);
 return 0;
}
