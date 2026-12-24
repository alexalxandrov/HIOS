/* HIOS software graphics regression tests. SPDX-License-Identifier: MIT. */
#include "hios_graphics.h"
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); return 1; } } while (0)
int main(void)
{
 uint32_t target_pixels[8u*6u], panel_pixels[4u*4u], popup_pixels[2u*2u];
 hios_gfx_surface_t target,panel,popup,overlap; hios_gfx_compositor_t compositor;
 memset(target_pixels,0xa5,sizeof(target_pixels)); memset(panel_pixels,0,sizeof(panel_pixels)); memset(popup_pixels,0,sizeof(popup_pixels));
 CHECK(hios_gfx_surface_init(&target,8,6,8,1,target_pixels,sizeof(target_pixels))==HIOS_GFX_OK);
 CHECK(hios_gfx_surface_init(&panel,4,4,4,1,panel_pixels,sizeof(panel_pixels))==HIOS_GFX_OK);
 CHECK(hios_gfx_surface_init(&popup,2,2,2,1,popup_pixels,sizeof(popup_pixels))==HIOS_GFX_OK);
 CHECK(hios_gfx_surface_init(&target,8,6,8,1,target_pixels,4)==HIOS_GFX_BUFFER_TOO_SMALL);
 CHECK(hios_gfx_surface_init(&target,8,6,7,1,target_pixels,sizeof(target_pixels))==HIOS_GFX_BAD_GEOMETRY);
 CHECK(hios_gfx_surface_init(&target,8,6,8,99,target_pixels,sizeof(target_pixels))==HIOS_GFX_UNSUPPORTED_FORMAT);
 CHECK(hios_gfx_surface_init(&target,8,6,8,1,target_pixels,sizeof(target_pixels))==HIOS_GFX_OK);
 CHECK(hios_gfx_fill_rect(&panel,-2,-1,4,3,0xffff0000u)==HIOS_GFX_OK);
 CHECK(panel_pixels[0]==0xffff0000u && panel_pixels[1]==0xffff0000u);
 CHECK(panel_pixels[4]==0xffff0000u && panel_pixels[5]==0xffff0000u);
 CHECK(panel_pixels[6]==0u);
 CHECK(hios_gfx_fill_rect(&panel,0,0,1,1,0x80ff0000u)==HIOS_GFX_BAD_COLOR);
 CHECK(hios_gfx_fill_rect(&panel,0,0,-1,2,0u)==HIOS_GFX_BAD_GEOMETRY);
 CHECK(hios_gfx_fill_rect(&panel,100,100,5,5,0xff00ff00u)==HIOS_GFX_OK);
 CHECK(hios_gfx_fill_rect(&popup,0,0,2,2,0x80008000u)==HIOS_GFX_OK);
 CHECK(hios_gfx_compositor_init(&compositor,&target)==HIOS_GFX_OK);
 CHECK(hios_gfx_surface_init(&overlap,2,2,2,1,target_pixels+1,sizeof(uint32_t)*4)==HIOS_GFX_OK);
 CHECK(hios_gfx_compositor_add(&compositor,9,&overlap,0,0,0)==HIOS_GFX_BAD_ARGUMENT);
 CHECK(hios_gfx_compositor_add(&compositor,1,&panel,0,1,0)==HIOS_GFX_OK);
 CHECK(hios_gfx_compositor_add(&compositor,1,&popup,1,1,1)==HIOS_GFX_DUPLICATE_ID);
 CHECK(hios_gfx_compositor_add(&compositor,2,&popup,1,1,1)==HIOS_GFX_OK);
 CHECK(hios_gfx_compositor_compose(&compositor,0xff101010u)==HIOS_GFX_OK);
 CHECK(target_pixels[8]==0xffff0000u);
 CHECK(target_pixels[9]==0xff7f8000u);
 CHECK(target_pixels[0]==0xff101010u);
 CHECK(hios_gfx_compositor_remove(&compositor,99)==HIOS_GFX_NOT_FOUND);
 CHECK(hios_gfx_compositor_remove(&compositor,2)==HIOS_GFX_OK);
 CHECK(hios_gfx_compositor_compose(&compositor,0xff101010u)==HIOS_GFX_OK);
 CHECK(target_pixels[9]==0xffff0000u);
 CHECK(hios_gfx_compositor_compose(&compositor,0x00101010u)==HIOS_GFX_BAD_COLOR);
 puts("HIOS_GRAPHICS_TEST_PASS"); printf("HIOS_GRAPHICS_TEST_CHECKS=%u\n",checks); return 0;
}
