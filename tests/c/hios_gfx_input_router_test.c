/* HIOS graphics/input focus router tests. SPDX-License-Identifier: MIT. */
#include "hios_gfx_input_router.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(c) do { ++checks; if(!(c)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);return 1;} } while(0)
static void init_event(hios_input_event_t *e,uint64_t seq,uint32_t dev,uint16_t type)
{
 memset(e,0,sizeof(*e));e->timestamp_ns=seq*UINT64_C(1000);
 e->sequence=seq;e->device_id=dev;e->type=type;
}
int main(void)
{
 uint32_t tp[48]={0},ep[4]={0},ip[4]={0};
 hios_gfx_surface_t target,editor,inspector;
 hios_gfx_compositor_t compositor;hios_gfx_damage_t damage;
 hios_gfx_scene_t scene;hios_gfx_input_router_t router;
 hios_gfx_input_result_t out;hios_input_event_t e;
 hios_gfx_window_t ew=0,iw=0;
 CHECK(hios_gfx_surface_init(&target,8,6,8,HIOS_GFX_ARGB8888_PREMULTIPLIED,tp,sizeof(tp))==HIOS_GFX_OK);
 CHECK(hios_gfx_surface_init(&editor,2,2,2,HIOS_GFX_ARGB8888_PREMULTIPLIED,ep,sizeof(ep))==HIOS_GFX_OK);
 CHECK(hios_gfx_surface_init(&inspector,2,2,2,HIOS_GFX_ARGB8888_PREMULTIPLIED,ip,sizeof(ip))==HIOS_GFX_OK);
 CHECK(hios_gfx_compositor_init(&compositor,&target)==HIOS_GFX_OK);
 CHECK(hios_gfx_damage_init(&damage,8,6)==HIOS_GFX_OK);
 CHECK(hios_gfx_scene_init(&scene,&compositor,&damage)==HIOS_GFX_OK);
 CHECK(hios_gfx_scene_create_window(&scene,&editor,1,1,0,
  HIOS_GFX_SCENE_WINDOW_VISIBLE|HIOS_GFX_SCENE_WINDOW_FOCUSABLE,"Editor",6,&ew)==HIOS_GFX_OK);
 CHECK(hios_gfx_scene_create_window(&scene,&inspector,3,1,1,
  HIOS_GFX_SCENE_WINDOW_VISIBLE|HIOS_GFX_SCENE_WINDOW_FOCUSABLE,"Inspector",9,&iw)==HIOS_GFX_OK);
 CHECK(hios_gfx_input_router_init(&router,&scene,1,1)==HIOS_GFX_INPUT_ROUTER_OK);

 init_event(&e,1,1,HIOS_INPUT_EVENT_DEVICE_ADDED);
 e.data.device.capabilities=HIOS_INPUT_CAP_KEYBOARD;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 init_event(&e,2,2,HIOS_INPUT_EVENT_DEVICE_ADDED);
 e.data.device.capabilities=HIOS_INPUT_CAP_POINTER;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);

 init_event(&e,3,2,HIOS_INPUT_EVENT_POINTER_MOTION);
 e.data.pointer_motion.delta_x_16_16=2*65536;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_POINTER_MOTION&&out.pointer_x==3&&out.pointer_y==1);
 CHECK(out.target_window==iw&&out.local_x==0&&out.local_y==0);

 init_event(&e,4,2,HIOS_INPUT_EVENT_POINTER_BUTTON);
 e.data.pointer_button.button=1;e.data.pointer_button.pressed=1;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_POINTER_BUTTON&&out.target_window==iw&&out.focus_changed);
 CHECK(out.focused_window==iw);

 /* Motion and release remain captured by the pressed window outside its bounds. */
 init_event(&e,5,2,HIOS_INPUT_EVENT_POINTER_MOTION);
 e.data.pointer_motion.delta_x_16_16=4*65536;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.pointer_x==7&&out.target_window==iw&&out.local_x==4);
 init_event(&e,6,2,HIOS_INPUT_EVENT_POINTER_BUTTON);
 e.data.pointer_button.button=1;e.data.pointer_button.pressed=0;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.target_window==iw&&out.local_x==4);

 init_event(&e,7,2,HIOS_INPUT_EVENT_POINTER_MOTION);
 e.data.pointer_motion.delta_x_16_16=-4*65536;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.pointer_x==3&&out.target_window==iw);

 init_event(&e,8,1,HIOS_INPUT_EVENT_KEY);e.data.key.usage=0x2b;e.data.key.pressed=1;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.consumed&&out.focus_changed&&out.focused_window==ew);
 init_event(&e,9,1,HIOS_INPUT_EVENT_KEY);e.data.key.usage=4;e.data.key.pressed=1;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_KEY&&out.target_window==ew);
 init_event(&e,10,1,HIOS_INPUT_EVENT_KEY);
 e.data.key.usage=0x2b;e.data.key.pressed=1;e.data.key.modifiers=0x02;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.focused_window==iw);
 init_event(&e,11,1,HIOS_INPUT_EVENT_KEY);e.data.key.usage=4;e.data.key.pressed=0;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_KEY&&out.target_window==ew);

 init_event(&e,12,1,HIOS_INPUT_EVENT_TEXT);e.data.text.codepoint=0x0416;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_TEXT&&out.target_window==iw&&out.codepoint==0x0416);
 init_event(&e,13,2,HIOS_INPUT_EVENT_POINTER_SCROLL);e.data.pointer_scroll.delta_y_16_16=65536;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_POINTER_SCROLL&&out.target_window==iw&&out.delta_y_16_16==65536);

 init_event(&e,14,2,HIOS_INPUT_EVENT_POINTER_MOTION);
 e.data.pointer_motion.delta_x_16_16=INT32_MAX;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.pointer_x==7&&out.target_window==0);
 init_event(&e,15,2,HIOS_INPUT_EVENT_POINTER_BUTTON);
 e.data.pointer_button.button=1;e.data.pointer_button.pressed=1;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.focus_changed&&out.focused_window==0);

 init_event(&e,16,1,HIOS_INPUT_EVENT_TEXT);e.data.text.codepoint=0x0410;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_NONE&&out.target_window==0);
 init_event(&e,17,1,HIOS_INPUT_EVENT_KEY);e.data.key.usage=4;e.data.key.pressed=1;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_NONE);
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_BAD_SEQUENCE);

 init_event(&e,18,1,HIOS_INPUT_EVENT_TEXT);e.data.text.codepoint=0xd800;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_BAD_EVENT);
 init_event(&e,18,1,HIOS_INPUT_EVENT_KEY);e.flags=1;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_BAD_EVENT);
 init_event(&e,18,1,HIOS_INPUT_EVENT_DEVICE_REMOVED);
 e.data.device.capabilities=HIOS_INPUT_CAP_KEYBOARD;
 CHECK(hios_gfx_input_router_process(&router,&scene,&e,&out)==HIOS_GFX_INPUT_ROUTER_OK);
 CHECK(out.action==HIOS_GFX_INPUT_ACTION_DEVICE_REMOVED);
 printf("HIOS_GFX_INPUT_ROUTER_TESTS_PASSED checks=%u\n",checks);return 0;
}
