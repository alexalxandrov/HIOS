/* HIOS software graphics regression tests. SPDX-License-Identifier: MIT. */
#include "hios_graphics.h"
#include "hios_glass.h"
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

 {
  uint32_t glyph_pixels[8u*8u]={0}; uint8_t glyph_bits[3]={0xe0u,0x40u,0xe0u};
  hios_gfx_surface_t glyph_surface;
  hios_gfx_glyph_t glyphs[2]={
   {32u,0u,0u,0u,2u,0,0,0,0u},
   {65u,3u,3u,1u,4u,0,3,glyph_bits,sizeof(glyph_bits)}
  };
  hios_gfx_font_t font={glyphs,2u,5u};
  uint32_t text[]={65u,32u,65u,10u,65u}; int32_t final_x=0,final_y=0;
  CHECK(hios_gfx_surface_init(&glyph_surface,8,8,8,1,glyph_pixels,sizeof(glyph_pixels))==HIOS_GFX_OK);
  CHECK(hios_gfx_draw_glyph(&glyph_surface,&font,65u,1,3,0xffffffffu)==HIOS_GFX_OK);
  CHECK(glyph_pixels[1]==0xffffffffu && glyph_pixels[2]==0xffffffffu && glyph_pixels[3]==0xffffffffu);
  CHECK(glyph_pixels[8u+2u]==0xffffffffu && glyph_pixels[16u+1u]==0xffffffffu);
  CHECK(hios_gfx_draw_text(&glyph_surface,&font,text,5u,0,3,0xffffffffu,&final_x,&final_y)==HIOS_GFX_OK);
  CHECK(final_x==4 && final_y==8);
  CHECK(glyph_pixels[0]==0xffffffffu && glyph_pixels[8u+1u]==0xffffffffu);
  CHECK(glyph_pixels[5u*8u]==0xffffffffu && glyph_pixels[7u*8u+2u]==0xffffffffu);
  CHECK(hios_gfx_draw_glyph(&glyph_surface,&font,66u,0,3,0xffffffffu)==HIOS_GFX_NOT_FOUND);
  CHECK(hios_gfx_draw_text(&glyph_surface,&font,text,5u,0,3,0x80ffffffu,&final_x,&final_y)==HIOS_GFX_BAD_COLOR);
  CHECK(hios_gfx_draw_text(&glyph_surface,&font,text,HIOS_GFX_MAX_TEXT_CODEPOINTS+1u,0,3,0xffffffffu,&final_x,&final_y)==HIOS_GFX_BAD_ARGUMENT);
  hios_gfx_glyph_t invalid_glyphs[2]={glyphs[1],glyphs[0]};
  hios_gfx_font_t invalid_font={invalid_glyphs,2u,5u};
  CHECK(hios_gfx_draw_glyph(&glyph_surface,&invalid_font,65u,0,3,0xffffffffu)==HIOS_GFX_INVALID_FONT);

  /* The shared font path also accepts grayscale A8 coverage glyphs. */
  uint32_t a8_pixels[8u * 8u];
  for (size_t i = 0u; i < 8u * 8u; ++i)
      a8_pixels[i] = UINT32_C(0xff000000);
  const uint8_t a8_coverage[3] = { 0u, 128u, 255u };
  hios_gfx_glyph_t a8_glyph = {
      65u, 3u, 1u, (uint16_t)(3u | HIOS_GFX_GLYPH_STRIDE_A8),
      4u, 0, 1, a8_coverage, sizeof(a8_coverage)
  };
  hios_gfx_font_t a8_font = { &a8_glyph, 1u, 3u };
  hios_gfx_surface_t a8_surface;
  CHECK(hios_gfx_surface_init(
        &a8_surface, 8u, 8u, 8u, 1u, a8_pixels,
        sizeof(a8_pixels)) == HIOS_GFX_OK);
  CHECK(hios_gfx_draw_glyph(
        &a8_surface, &a8_font, 65u, 1, 1, UINT32_C(0xffffffff)) ==
        HIOS_GFX_OK);
  CHECK(a8_pixels[1] == UINT32_C(0xff000000));
  CHECK(a8_pixels[2] == UINT32_C(0xff808080));
  CHECK(a8_pixels[3] == UINT32_C(0xffffffff));
  uint32_t a8_text[] = { 65u };
  CHECK(hios_gfx_draw_text(
        &a8_surface, &a8_font, a8_text, 1u, 1, 1,
        UINT32_C(0xffffffff), &final_x, &final_y) == HIOS_GFX_OK);
  CHECK(final_x == 5 && final_y == 1);
 }

 {
  uint32_t source_pixels[2]={0x80400000u,0xff0080ffu};
  uint8_t scanout_bytes[12]; hios_gfx_surface_t source_surface;
  hios_gfx_scanout_t scanout={2u,1u,12u,HIOS_GFX_SCANOUT_RGBX8888,scanout_bytes,sizeof(scanout_bytes)};
  memset(scanout_bytes,0xaau,sizeof(scanout_bytes));
  CHECK(hios_gfx_surface_init(&source_surface,2u,1u,2u,1u,source_pixels,sizeof(source_pixels))==HIOS_GFX_OK);
  CHECK(hios_gfx_present(&source_surface,&scanout,0xff0000ffu)==HIOS_GFX_OK);
  CHECK(scanout_bytes[0]==64u && scanout_bytes[1]==0u && scanout_bytes[2]==127u && scanout_bytes[3]==0u);
  CHECK(scanout_bytes[4]==0u && scanout_bytes[5]==128u && scanout_bytes[6]==255u && scanout_bytes[7]==0u);
  CHECK(scanout_bytes[8]==0xaau && scanout_bytes[11]==0xaau);

  scanout.format=HIOS_GFX_SCANOUT_BGRX8888;
  CHECK(hios_gfx_present(&source_surface,&scanout,0xff0000ffu)==HIOS_GFX_OK);
  CHECK(scanout_bytes[0]==127u && scanout_bytes[1]==0u && scanout_bytes[2]==64u);
  CHECK(scanout_bytes[4]==255u && scanout_bytes[5]==128u && scanout_bytes[6]==0u);

  scanout.format=HIOS_GFX_SCANOUT_RGB565_LE; scanout.stride_bytes=6u;
  CHECK(hios_gfx_present(&source_surface,&scanout,0xff0000ffu)==HIOS_GFX_OK);
  CHECK(scanout_bytes[0]==0x0fu && scanout_bytes[1]==0x40u);
  CHECK(scanout_bytes[2]==0x1fu && scanout_bytes[3]==0x04u);

  scanout.stride_bytes=3u;
  CHECK(hios_gfx_present(&source_surface,&scanout,0xff0000ffu)==HIOS_GFX_BUFFER_TOO_SMALL);
  scanout.stride_bytes=6u; scanout.format=99u;
  CHECK(hios_gfx_present(&source_surface,&scanout,0xff0000ffu)==HIOS_GFX_UNSUPPORTED_FORMAT);
  scanout.format=HIOS_GFX_SCANOUT_RGB565_LE;
  CHECK(hios_gfx_present(&source_surface,&scanout,0x00101010u)==HIOS_GFX_BAD_COLOR);
  scanout.buffer=source_pixels; scanout.buffer_bytes=sizeof(source_pixels);
  CHECK(hios_gfx_present(&source_surface,&scanout,0xff0000ffu)==HIOS_GFX_BAD_ARGUMENT);

  scanout.buffer=scanout_bytes; scanout.buffer_bytes=sizeof(scanout_bytes);
  source_pixels[0]=0x00ff0000u;
  CHECK(hios_gfx_present(&source_surface,&scanout,0xff0000ffu)==HIOS_GFX_BAD_COLOR);
 }
 {
  uint32_t bad_pixels[1]={0x00ff0000u}; hios_gfx_surface_t bad_layer;
  hios_gfx_compositor_t bad_compositor; uint32_t out_pixels[1]={0};
  hios_gfx_surface_t out_surface;
  CHECK(hios_gfx_surface_init(&out_surface,1u,1u,1u,1u,out_pixels,sizeof(out_pixels))==HIOS_GFX_OK);
  CHECK(hios_gfx_surface_init(&bad_layer,1u,1u,1u,1u,bad_pixels,sizeof(bad_pixels))==HIOS_GFX_OK);
  CHECK(hios_gfx_compositor_init(&bad_compositor,&out_surface)==HIOS_GFX_OK);
  CHECK(hios_gfx_compositor_add(&bad_compositor,7u,&bad_layer,0,0,0)==HIOS_GFX_OK);
  CHECK(hios_gfx_compositor_compose(&bad_compositor,0xff000000u)==HIOS_GFX_BAD_COLOR);
 }

 {
  uint32_t backdrop[16u * 12u];
  uint32_t scratch[16u * 12u];
  hios_gfx_surface_t glass;
  memset(backdrop, 0, sizeof(backdrop));
  CHECK(hios_gfx_surface_init(&glass,16u,12u,16u,
      HIOS_GFX_ARGB8888_PREMULTIPLIED,backdrop,sizeof(backdrop))==HIOS_GFX_OK);
  for (uint32_t yy=0; yy<12u; ++yy) {
   for (uint32_t xx=0; xx<16u; ++xx) {
    backdrop[yy*16u+xx]=((xx+yy)&1u)?0xffb0b8c0u:0xff303840u;
   }
  }
  const size_t need=hios_gfx_blur_workspace_bytes(&glass,3,2,10,8,2u);
  CHECK(need>0u && need<=sizeof(scratch));
  CHECK(hios_gfx_blur_workspace_bytes(&glass,3,2,10,8,0u)==0u);
  const uint32_t outside_before=backdrop[0];
  CHECK(hios_gfx_blur_rect(&glass,3,2,10,8,2u,scratch,need-1u)==HIOS_GFX_BUFFER_TOO_SMALL);
  CHECK(backdrop[0]==outside_before);
  CHECK(hios_gfx_blur_rect(&glass,3,2,10,8,2u,scratch,need)==HIOS_GFX_OK);
  CHECK(backdrop[0]==outside_before);
  CHECK(backdrop[2u*16u+3u]!=0xffb0b8c0u);
  CHECK(hios_gfx_blur_rect(&glass,3,2,10,8,HIOS_GFX_GLASS_MAX_BLUR_RADIUS+1u,
                           scratch,sizeof(scratch))==HIOS_GFX_BAD_ARGUMENT);
  CHECK(hios_gfx_blur_rect(&glass,3,2,10,8,1u,backdrop,sizeof(backdrop))==HIOS_GFX_BAD_ARGUMENT);
  _Alignas(uint32_t) uint8_t misaligned_workspace[sizeof(scratch)+1u];
  CHECK(hios_gfx_blur_rect(&glass,3,2,10,8,1u,misaligned_workspace+1u,need)==HIOS_GFX_BAD_ARGUMENT);

  memset(backdrop,0,sizeof(backdrop));
  for(uint32_t yy=0;yy<12u;++yy) for(uint32_t xx=0;xx<16u;++xx)
    backdrop[yy*16u+xx]=0xff808080u;
  hios_gfx_glass_style_t dark=HIOS_GFX_GLASS_DARK_PANEL;
  dark.blur_radius=1u; dark.corner_radius=4u; dark.reflection_height=2u;
  CHECK(hios_gfx_draw_glass_panel(&glass,2,2,12,8,&dark,scratch,sizeof(scratch))==HIOS_GFX_OK);
  CHECK(backdrop[0]==0xff808080u);
  CHECK(backdrop[2u*16u+2u]==0xff808080u);
  CHECK(backdrop[5u*16u+8u]!=0xff808080u);
  CHECK((backdrop[5u*16u+8u] >> 24)==0xffu);
  CHECK(hios_gfx_draw_glass_panel(&glass,2,2,12,8,&dark,scratch,1u)==HIOS_GFX_BUFFER_TOO_SMALL);

  /* Rounded glass silhouettes must preserve partial 4x4 edge coverage. */
  for(uint32_t yy=0;yy<12u;++yy) for(uint32_t xx=0;xx<16u;++xx)
    backdrop[yy*16u+xx]=0xff808080u;
  hios_gfx_glass_style_t aa = {
    .tint=UINT32_C(0x80808080), .border=0u, .reflection=0u,
    .corner_radius=4u, .reflection_height=0u, .blur_radius=0u,
    .reserved={0u,0u,0u}
  };
  CHECK(hios_gfx_draw_glass_panel(&glass,2,2,12,8,&aa,NULL,0u)==HIOS_GFX_OK);
  CHECK(backdrop[2u*16u+2u]==0xff808080u);
  const uint32_t edge_pixel=backdrop[2u*16u+3u];
  CHECK(edge_pixel!=0xff808080u);
  CHECK((edge_pixel&0xffu)>0x80u && (edge_pixel&0xffu)<0xc0u);

  dark.corner_radius=100u;
  CHECK(hios_gfx_draw_glass_panel(&glass,2,2,12,8,&dark,scratch,sizeof(scratch))==HIOS_GFX_BAD_GEOMETRY);
 }

 {
  uint32_t aa_pixels[5u * 3u];
  const uint8_t aa_mask[6] = {0u, 128u, 255u, 64u, 192u, 0u};
  hios_gfx_surface_t aa_surface;
  memset(aa_pixels, 0, sizeof(aa_pixels));
  CHECK(hios_gfx_surface_init(&aa_surface, 5u, 3u, 5u,
      HIOS_GFX_ARGB8888_PREMULTIPLIED, aa_pixels, sizeof(aa_pixels)) == HIOS_GFX_OK);
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, -1, 1, 3u, 2u, 3u,
      aa_mask, sizeof(aa_mask), 0xffff8040u) == HIOS_GFX_OK);
  CHECK(aa_pixels[5u] == 0x80804020u);
  CHECK(aa_pixels[6u] == 0xffff8040u);
  CHECK(aa_pixels[10u] == 0xc0c06030u);
  CHECK(aa_pixels[11u] == 0u);
  aa_pixels[12u] = 0xff0000ffu;
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, 2, 2, 1u, 1u, 1u,
      aa_mask + 1u, 1u, 0xffff0000u) == HIOS_GFX_OK);
  CHECK(aa_pixels[12u] == 0xff80007fu);
  CHECK(aa_pixels[0] == 0u && aa_pixels[7u] == 0u);
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, 0, 0, 3u, 1u, 2u,
      aa_mask, sizeof(aa_mask), 0xffffffffu) == HIOS_GFX_BAD_ARGUMENT);
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, 0, 0, 3u, 1u, 3u,
      aa_mask, 2u, 0xffffffffu) == HIOS_GFX_BUFFER_TOO_SMALL);
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, 0, 0, 3u, 1u, 3u,
      aa_mask, sizeof(aa_mask), 0x80ffffffu) == HIOS_GFX_BAD_COLOR);
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, 0, 0, 3u, 1u, 3u,
      (const uint8_t *)aa_pixels, sizeof(aa_pixels), 0xffffffffu) == HIOS_GFX_BAD_ARGUMENT);
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, 0, 0, 3u, 1u,
      HIOS_GFX_MAX_DIMENSION + 1u, aa_mask, sizeof(aa_mask),
      0xffffffffu) == HIOS_GFX_BAD_GEOMETRY);
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, 0, 0, HIOS_GFX_MAX_DIMENSION + 1u,
      1u, HIOS_GFX_MAX_DIMENSION + 1u, aa_mask, sizeof(aa_mask),
      0xffffffffu) == HIOS_GFX_BAD_GEOMETRY);
  CHECK(hios_gfx_draw_coverage_mask(&aa_surface, 0, 0, 0u, 0u, 0u,
      NULL, 0u, 0xffffffffu) == HIOS_GFX_OK);
 }
 {
  uint32_t path_pixels[8u * 8u];
  hios_gfx_surface_t path_surface;
  hios_gfx_point_16_16_t rectangle[4] = {
   {1 * 65536, 1 * 65536}, {5 * 65536, 1 * 65536},
   {5 * 65536, 5 * 65536}, {1 * 65536, 5 * 65536}
  };
  int64_t path_workspace[HIOS_GFX_MAX_PATH_POINTS];
  memset(path_pixels, 0, sizeof(path_pixels));
  CHECK(hios_gfx_surface_init(&path_surface, 8u, 8u, 8u,
      HIOS_GFX_ARGB8888_PREMULTIPLIED, path_pixels, sizeof(path_pixels)) == HIOS_GFX_OK);
  const size_t path_need = hios_gfx_polygon_workspace_bytes(4u);
  CHECK(path_need == 4u * sizeof(int64_t));
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, rectangle, 4u,
      0xffffffffu, path_workspace, path_need - 1u) == HIOS_GFX_BUFFER_TOO_SMALL);
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, rectangle, 4u,
      0xffffffffu, path_workspace, path_need) == HIOS_GFX_OK);
  CHECK(path_pixels[2u * 8u + 2u] == 0xffffffffu);
  CHECK(path_pixels[0] == 0u && path_pixels[7u * 8u + 7u] == 0u);
  hios_gfx_point_16_16_t triangle[3] = {
   {1 * 65536, 1 * 65536}, {6 * 65536, 1 * 65536},
   {1 * 65536, 6 * 65536}
  };
  memset(path_pixels, 0, sizeof(path_pixels));
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, triangle, 3u,
      0xffffffffu, path_workspace, hios_gfx_polygon_workspace_bytes(3u)) == HIOS_GFX_OK);
  CHECK(path_pixels[2u * 8u + 2u] == 0xffffffffu);
  CHECK((path_pixels[2u * 8u + 4u] >> 24) > 0u &&
        (path_pixels[2u * 8u + 4u] >> 24) < 255u);
  CHECK(path_pixels[6u * 8u + 6u] == 0u);
  hios_gfx_point_16_16_t clipped[3] = {
   {-2 * 65536, -2 * 65536}, {3 * 65536, -2 * 65536},
   {-2 * 65536, 3 * 65536}
  };
  memset(path_pixels, 0, sizeof(path_pixels));
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, clipped, 3u,
      0xffffffffu, path_workspace, hios_gfx_polygon_workspace_bytes(3u)) == HIOS_GFX_OK);
  CHECK((path_pixels[0] >> 24) > 0u && (path_pixels[0] >> 24) < 255u);
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, triangle, 2u,
      0xffffffffu, path_workspace, path_need) == HIOS_GFX_BAD_ARGUMENT);
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, triangle, 3u,
      0x80ffffffu, path_workspace, path_need) == HIOS_GFX_BAD_COLOR);
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, triangle, 3u,
      0xffffffffu, (uint8_t *)path_workspace + 1u, path_need) == HIOS_GFX_BAD_ARGUMENT);
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, triangle, 3u,
      0xffffffffu, path_pixels, path_need) == HIOS_GFX_BAD_ARGUMENT);
  hios_gfx_point_16_16_t invalid[3] = {
   {INT32_MAX, 0}, {0, 65536}, {65536, 0}
  };
  CHECK(hios_gfx_fill_polygon_aa(&path_surface, invalid, 3u,
      0xffffffffu, path_workspace, hios_gfx_polygon_workspace_bytes(3u)) == HIOS_GFX_BAD_GEOMETRY);
 }
 {
  uint32_t curve_pixels[10u * 10u];
  hios_gfx_surface_t curve_surface;
  hios_gfx_path_command_t rounded_shape[6];
  uint64_t curve_workspace[HIOS_GFX_MAX_PATH_POINTS * 2u];
  memset(curve_pixels, 0, sizeof(curve_pixels));
  memset(rounded_shape, 0, sizeof(rounded_shape));
  CHECK(hios_gfx_surface_init(&curve_surface, 10u, 10u, 10u,
      HIOS_GFX_ARGB8888_PREMULTIPLIED, curve_pixels, sizeof(curve_pixels)) == HIOS_GFX_OK);
  rounded_shape[0].type = HIOS_GFX_PATH_MOVE_TO;
  rounded_shape[0].x1_16_16 = 2 * 65536;
  rounded_shape[0].y1_16_16 = 1 * 65536;
  rounded_shape[1].type = HIOS_GFX_PATH_LINE_TO;
  rounded_shape[1].x1_16_16 = 6 * 65536;
  rounded_shape[1].y1_16_16 = 1 * 65536;
  rounded_shape[2].type = HIOS_GFX_PATH_CUBIC_TO;
  rounded_shape[2].x1_16_16 = 7 * 65536;
  rounded_shape[2].y1_16_16 = 1 * 65536;
  rounded_shape[2].x2_16_16 = 8 * 65536;
  rounded_shape[2].y2_16_16 = 2 * 65536;
  rounded_shape[2].x3_16_16 = 8 * 65536;
  rounded_shape[2].y3_16_16 = 3 * 65536;
  rounded_shape[3].type = HIOS_GFX_PATH_LINE_TO;
  rounded_shape[3].x1_16_16 = 8 * 65536;
  rounded_shape[3].y1_16_16 = 7 * 65536;
  rounded_shape[4].type = HIOS_GFX_PATH_LINE_TO;
  rounded_shape[4].x1_16_16 = 2 * 65536;
  rounded_shape[4].y1_16_16 = 7 * 65536;
  rounded_shape[5].type = HIOS_GFX_PATH_CLOSE;
  const size_t curve_need = hios_gfx_path_workspace_bytes(6u);
  CHECK(curve_need == sizeof(curve_workspace));
  CHECK(hios_gfx_fill_path_aa(&curve_surface, rounded_shape, 6u,
      0xffffffffu, curve_workspace, curve_need) == HIOS_GFX_OK);
  CHECK(curve_pixels[4u * 10u + 4u] == 0xffffffffu);
  CHECK(curve_pixels[0] == 0u);
  CHECK(hios_gfx_path_workspace_bytes(HIOS_GFX_MAX_PATH_COMMANDS + 1u) == 0u);
  CHECK(hios_gfx_fill_path_aa(&curve_surface, rounded_shape, 5u,
      0xffffffffu, curve_workspace, curve_need) == HIOS_GFX_BAD_GEOMETRY);
  rounded_shape[5].type = 99u;
  CHECK(hios_gfx_fill_path_aa(&curve_surface, rounded_shape, 6u,
      0xffffffffu, curve_workspace, curve_need) == HIOS_GFX_BAD_ARGUMENT);
 }

 {
  static uint32_t large_pixels[1025u * 1025u];
  hios_gfx_surface_t large_surface;
  const hios_gfx_point_16_16_t large_rectangle[4] = {
   {0, 0}, {1025 * 65536, 0},
   {1025 * 65536, 1025 * 65536}, {0, 1025 * 65536}
  };
  int64_t large_workspace[4];
  CHECK(hios_gfx_surface_init(&large_surface, 1025u, 1025u, 1025u,
      HIOS_GFX_ARGB8888_PREMULTIPLIED, large_pixels, sizeof(large_pixels)) == HIOS_GFX_OK);
  CHECK(hios_gfx_fill_polygon_aa(&large_surface, large_rectangle, 4u,
      0xffffffffu, large_workspace, sizeof(large_workspace)) == HIOS_GFX_RESOURCE_LIMIT);
 }


 {
  uint32_t rounded_pixels[32u * 32u];
  hios_gfx_surface_t rounded_surface;
  uint64_t rounded_workspace[512];
  hios_gfx_glass_style_t blur_only = {
   .tint = 0u, .border = 0u, .reflection = 0u,
   .corner_radius = 12u, .reflection_height = 0u, .blur_radius = 1u,
   .reserved = {0u, 0u, 0u}
  };
  for (uint32_t yy = 0u; yy < 32u; ++yy)
   for (uint32_t xx = 0u; xx < 32u; ++xx)
    rounded_pixels[yy * 32u + xx] = (xx & 1u) ? 0xffffffffu : 0xff000000u;
  CHECK(hios_gfx_surface_init(&rounded_surface, 32u, 32u, 32u,
      HIOS_GFX_ARGB8888_PREMULTIPLIED, rounded_pixels, sizeof(rounded_pixels)) == HIOS_GFX_OK);
  const size_t rounded_need = hios_gfx_blur_workspace_bytes(
      &rounded_surface, 4, 4, 24, 24, 1u);
  CHECK(rounded_need <= sizeof(rounded_workspace));
  const uint32_t corner_before = rounded_pixels[4u * 32u + 4u];
  CHECK(hios_gfx_draw_glass_panel(&rounded_surface, 4, 4, 24, 24,
      &blur_only, rounded_workspace, sizeof(rounded_workspace)) == HIOS_GFX_OK);
  CHECK(rounded_pixels[4u * 32u + 4u] == corner_before);
  CHECK(rounded_pixels[16u * 32u + 16u] != 0xff000000u);
 }

 puts("HIOS_GRAPHICS_TEST_PASS"); printf("HIOS_GRAPHICS_TEST_CHECKS=%u\n",checks); return 0;
}
