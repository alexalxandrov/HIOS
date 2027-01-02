/* HIOS graphics/input focus router. SPDX-License-Identifier: MIT. */
#include "hios_gfx_input_router.h"
#include <limits.h>
#include <string.h>
#define HID_TAB UINT16_C(0x2b)
#define HID_LEFT_SHIFT UINT32_C(0x02)
#define HID_RIGHT_SHIFT UINT32_C(0x20)
#define FIXED_ONE INT64_C(65536)

static int overlap(const void *ap,size_t an,const void *bp,size_t bn)
{
 uintptr_t a=(uintptr_t)ap,b=(uintptr_t)bp;
 if(an>UINTPTR_MAX-a||bn>UINTPTR_MAX-b)return 1;
 return a<b+bn&&b<a+an;
}
static int dimensions(const hios_gfx_scene_t *s,uint32_t *w,uint32_t *h)
{
 if(!s||!w||!h||s->magic!=HIOS_GFX_SCENE_MAGIC||!s->compositor||
    !s->damage||!s->compositor->target||s->damage->magic!=HIOS_GFX_DAMAGE_MAGIC)
  return 0;
 *w=s->compositor->target->width; *h=s->compositor->target->height;
 return *w&&*h&&*w<=4096u&&*h<=4096u&&s->damage->width==*w&&s->damage->height==*h;
}
static int valid_router(const hios_gfx_input_router_t *r,const hios_gfx_scene_t *s)
{
 uint32_t w=0,h=0;
 if(!r||!dimensions(s,&w,&h)||r->magic!=HIOS_GFX_INPUT_ROUTER_MAGIC||
    r->width!=w||r->height!=h||r->left_button_down>1u)return 0;
 return r->pointer_x_16_16>=0&&
  (int64_t)r->pointer_x_16_16<(int64_t)w*FIXED_ONE&&
  r->pointer_y_16_16>=0&&
  (int64_t)r->pointer_y_16_16<(int64_t)h*FIXED_ONE;
}
static int output_aliases(const hios_gfx_scene_t *s,const hios_gfx_input_router_t *r,
 const hios_input_event_t *e,const hios_gfx_input_result_t *o)
{
 return overlap(o,sizeof(*o),s,sizeof(*s))||overlap(o,sizeof(*o),r,sizeof(*r))||
  overlap(o,sizeof(*o),e,sizeof(*e))||
  overlap(o,sizeof(*o),s->compositor,sizeof(*s->compositor))||
  overlap(o,sizeof(*o),s->damage,sizeof(*s->damage));
}
static int valid_codepoint(uint32_t c)
{
 return c!=0u&&c<=0x10ffffu&&!(c>=0xd800u&&c<=0xdfffu)&&c!=0x7fu&&
  (c>=0x20u||c==0x09u||c==0x0au||c==0x0du);
}
static int bind_device(uint32_t *slot,uint32_t id)
{
 if(!slot||!id)return 0;
 if(!*slot){*slot=id;return 1;}
 return *slot==id;
}
static int32_t pixel(int32_t fixed){return (int32_t)((uint32_t)fixed>>16);}
static int32_t clamp_i32(int64_t v)
{
 if(v<INT32_MIN)return INT32_MIN;
 if(v>INT32_MAX)return INT32_MAX;
 return (int32_t)v;
}
static void set_pointer(const hios_gfx_input_router_t *r,hios_gfx_input_result_t *o)
{
 o->pointer_x=pixel(r->pointer_x_16_16); o->pointer_y=pixel(r->pointer_y_16_16);
}
static hios_gfx_status_t set_target(const hios_gfx_scene_t *s,hios_gfx_window_t token,
 hios_gfx_input_result_t *o)
{
 if(!token){o->target_window=0;o->local_x=0;o->local_y=0;return HIOS_GFX_OK;}
 hios_gfx_scene_window_info_t info;
 hios_gfx_status_t st=hios_gfx_scene_get_info(s,token,&info);
 if(st!=HIOS_GFX_OK)return st;
 o->target_window=token;
 o->local_x=clamp_i32((int64_t)o->pointer_x-info.x);
 o->local_y=clamp_i32((int64_t)o->pointer_y-info.y);
 return HIOS_GFX_OK;
}
static hios_gfx_status_t hit_target(const hios_gfx_scene_t *s,hios_gfx_input_result_t *o)
{
 hios_gfx_window_t hit=0;
 hios_gfx_status_t st=hios_gfx_scene_hit_test(s,o->pointer_x,o->pointer_y,&hit);
 if(st==HIOS_GFX_NOT_FOUND)return set_target(s,0,o);
 return st==HIOS_GFX_OK?set_target(s,hit,o):st;
}
static void move_axis(int32_t *p,int32_t d,uint32_t extent)
{
 int64_t n=(int64_t)*p+d,maximum=(int64_t)extent*FIXED_ONE-1;
 if (n < 0) n = 0;
 if (n > maximum) n = maximum;
 *p = (int32_t)n;
}
hios_gfx_input_router_status_t hios_gfx_input_router_init(
 hios_gfx_input_router_t *r,const hios_gfx_scene_t *s,int32_t x,int32_t y)
{
 uint32_t w=0,h=0;
 if(!r||!dimensions(s,&w,&h)||x<0||y<0||(uint32_t)x>=w||(uint32_t)y>=h||
    overlap(r,sizeof(*r),s,sizeof(*s))||
    overlap(r,sizeof(*r),s->compositor,sizeof(*s->compositor))||
    overlap(r,sizeof(*r),s->damage,sizeof(*s->damage)))
  return HIOS_GFX_INPUT_ROUTER_BAD_ARGUMENT;
 memset(r,0,sizeof(*r));r->magic=HIOS_GFX_INPUT_ROUTER_MAGIC;
 r->width=w;r->height=h;
 r->pointer_x_16_16=(int32_t)((int64_t)x*FIXED_ONE);
 r->pointer_y_16_16=(int32_t)((int64_t)y*FIXED_ONE);
 return HIOS_GFX_INPUT_ROUTER_OK;
}
hios_gfx_input_router_status_t hios_gfx_input_router_process(
 hios_gfx_input_router_t *r,hios_gfx_scene_t *s,const hios_input_event_t *e,
 hios_gfx_input_result_t *out)
{
 if(!r||!s||!e||!out||!valid_router(r,s)||output_aliases(s,r,e,out)||
    overlap(r,sizeof(*r),e,sizeof(*e))||
    overlap(e,sizeof(*e),s,sizeof(*s))||
    overlap(e,sizeof(*e),s->compositor,sizeof(*s->compositor))||
    overlap(e,sizeof(*e),s->damage,sizeof(*s->damage)))
  return HIOS_GFX_INPUT_ROUTER_BAD_ARGUMENT;
 if(!e->timestamp_ns||!e->sequence||!e->device_id||e->flags)
  return HIOS_GFX_INPUT_ROUTER_BAD_EVENT;
 if(e->sequence<=r->last_sequence||e->timestamp_ns<r->last_timestamp_ns)
  return HIOS_GFX_INPUT_ROUTER_BAD_SEQUENCE;

 hios_gfx_input_router_t next=*r;
 hios_gfx_input_result_t o;memset(&o,0,sizeof(o));set_pointer(&next,&o);
 o.focused_window=s->focused_window;
 hios_gfx_status_t st=HIOS_GFX_OK;
 switch(e->type){
 case HIOS_INPUT_EVENT_DEVICE_ADDED:{
  uint32_t c=e->data.device.capabilities;
  if(!c||(c&~HIOS_INPUT_CAP_ALL))return HIOS_GFX_INPUT_ROUTER_BAD_EVENT;
  if((c&HIOS_INPUT_CAP_POINTER)&&!bind_device(&next.pointer_device_id,e->device_id))
   return HIOS_GFX_INPUT_ROUTER_BAD_DEVICE;
  if((c&HIOS_INPUT_CAP_KEYBOARD)&&!bind_device(&next.keyboard_device_id,e->device_id))
   return HIOS_GFX_INPUT_ROUTER_BAD_DEVICE;
  o.action=HIOS_GFX_INPUT_ACTION_DEVICE_ADDED;break;
 }
 case HIOS_INPUT_EVENT_DEVICE_REMOVED:{
  uint32_t c=e->data.device.capabilities;
  if(!c||(c&~HIOS_INPUT_CAP_ALL))return HIOS_GFX_INPUT_ROUTER_BAD_EVENT;
  if((c&HIOS_INPUT_CAP_POINTER)&&next.pointer_device_id==e->device_id){
   next.pointer_device_id=0;next.left_button_down=0;next.pointer_capture=0;
  }
  if((c&HIOS_INPUT_CAP_KEYBOARD)&&next.keyboard_device_id==e->device_id){
   next.keyboard_device_id=0;memset(next.key_targets,0,sizeof(next.key_targets));
  }
  o.action=HIOS_GFX_INPUT_ACTION_DEVICE_REMOVED;break;
 }
 case HIOS_INPUT_EVENT_POINTER_MOTION:
  if(!bind_device(&next.pointer_device_id,e->device_id))
   return HIOS_GFX_INPUT_ROUTER_BAD_DEVICE;
  move_axis(&next.pointer_x_16_16,e->data.pointer_motion.delta_x_16_16,next.width);
  move_axis(&next.pointer_y_16_16,e->data.pointer_motion.delta_y_16_16,next.height);
  o.action=HIOS_GFX_INPUT_ACTION_POINTER_MOTION;set_pointer(&next,&o);
  if(next.left_button_down&&next.pointer_capture){
   st=set_target(s,next.pointer_capture,&o);
   if(st==HIOS_GFX_NOT_FOUND){
    next.pointer_capture=0;next.left_button_down=0;st=hit_target(s,&o);
   }
  }else st=hit_target(s,&o);
  break;
 case HIOS_INPUT_EVENT_POINTER_BUTTON:{
  if(!bind_device(&next.pointer_device_id,e->device_id))
   return HIOS_GFX_INPUT_ROUTER_BAD_DEVICE;
  uint16_t b=e->data.pointer_button.button;uint8_t pressed=e->data.pointer_button.pressed;
  if(!b||b>5u||pressed>1u||e->data.pointer_button.reserved)
   return HIOS_GFX_INPUT_ROUTER_BAD_EVENT;
  o.action=HIOS_GFX_INPUT_ACTION_POINTER_BUTTON;o.button=b;o.pressed=pressed;
  set_pointer(&next,&o);
  if(b==1u&&pressed&&!next.left_button_down){
   hios_gfx_window_t old=s->focused_window,new_focus=0;
   st=hit_target(s,&o);if(st!=HIOS_GFX_OK)break;
   if(o.target_window){
    hios_gfx_scene_window_info_t info;
    st=hios_gfx_scene_get_info(s,o.target_window,&info);if(st!=HIOS_GFX_OK)break;
    if((info.flags&(HIOS_GFX_SCENE_WINDOW_VISIBLE|HIOS_GFX_SCENE_WINDOW_FOCUSABLE))==
       (HIOS_GFX_SCENE_WINDOW_VISIBLE|HIOS_GFX_SCENE_WINDOW_FOCUSABLE))
     new_focus=o.target_window;
   }
   st=hios_gfx_scene_focus(s,new_focus);if(st!=HIOS_GFX_OK)break;
   o.focus_changed=old!=new_focus;next.pointer_capture=o.target_window;
   next.left_button_down=1;
  }else if(b==1u&&!pressed){
   if(next.left_button_down&&next.pointer_capture){
    st=set_target(s,next.pointer_capture,&o);
    if(st==HIOS_GFX_NOT_FOUND)st=hit_target(s,&o);
   }else st=hit_target(s,&o);
   next.pointer_capture=0;next.left_button_down=0;
  }else if(b!=1u||!next.left_button_down)st=hit_target(s,&o);
  else if(next.pointer_capture)st=set_target(s,next.pointer_capture,&o);
  else st=hit_target(s,&o);
  break;
 }
 case HIOS_INPUT_EVENT_POINTER_SCROLL:
  if(!bind_device(&next.pointer_device_id,e->device_id))
   return HIOS_GFX_INPUT_ROUTER_BAD_DEVICE;
  o.action=HIOS_GFX_INPUT_ACTION_POINTER_SCROLL;
  o.delta_x_16_16=e->data.pointer_scroll.delta_x_16_16;
  o.delta_y_16_16=e->data.pointer_scroll.delta_y_16_16;
  set_pointer(&next,&o);st=hit_target(s,&o);break;
 case HIOS_INPUT_EVENT_KEY:{
  if(!bind_device(&next.keyboard_device_id,e->device_id))
   return HIOS_GFX_INPUT_ROUTER_BAD_DEVICE;
  uint16_t u=e->data.key.usage;uint8_t pressed=e->data.key.pressed;
  uint32_t mods=e->data.key.modifiers;
  if(!u||u>=HIOS_GFX_INPUT_ROUTER_MAX_KEYS||pressed>1u||
     e->data.key.reserved||(mods&~HIOS_INPUT_MODIFIER_MASK))
   return HIOS_GFX_INPUT_ROUTER_BAD_EVENT;
  o.key_usage=u;o.pressed=pressed;o.modifiers=mods;
  if(u==HID_TAB){
   o.consumed=1;
   if(pressed){
    hios_gfx_window_t target=0;
    int reverse=(mods&(HID_LEFT_SHIFT|HID_RIGHT_SHIFT))!=0;
    st=hios_gfx_scene_cycle_focus(s,reverse,&target);
    if(st==HIOS_GFX_NOT_FOUND){st=HIOS_GFX_OK;o.action=HIOS_GFX_INPUT_ACTION_NONE;}
    else if(st==HIOS_GFX_OK){o.action=HIOS_GFX_INPUT_ACTION_FOCUS_CHANGED;
     o.target_window=target;o.focus_changed=1;}
   }
  }else if(pressed){
   hios_gfx_window_t target=next.key_targets[u];
   if(!target){target=s->focused_window;if(target)next.key_targets[u]=target;}
   if(target){
    st=set_target(s,target,&o);
    if(st==HIOS_GFX_OK)o.action=HIOS_GFX_INPUT_ACTION_KEY;
    else if(st==HIOS_GFX_NOT_FOUND){next.key_targets[u]=0;st=HIOS_GFX_OK;}
   }
  }else{
   hios_gfx_window_t target=next.key_targets[u];next.key_targets[u]=0;
   if(target){
    st=set_target(s,target,&o);
    if(st==HIOS_GFX_OK)o.action=HIOS_GFX_INPUT_ACTION_KEY;
    else if(st==HIOS_GFX_NOT_FOUND)st=HIOS_GFX_OK;
   }
  }
  break;
 }
 case HIOS_INPUT_EVENT_TEXT:
  if(!bind_device(&next.keyboard_device_id,e->device_id))
   return HIOS_GFX_INPUT_ROUTER_BAD_DEVICE;
  if(!valid_codepoint(e->data.text.codepoint))return HIOS_GFX_INPUT_ROUTER_BAD_EVENT;
  o.codepoint=e->data.text.codepoint;
  if(s->focused_window){
   st=set_target(s,s->focused_window,&o);
   if(st==HIOS_GFX_OK)o.action=HIOS_GFX_INPUT_ACTION_TEXT;
  }
  break;
 default:return HIOS_GFX_INPUT_ROUTER_BAD_EVENT;
 }
 if(st!=HIOS_GFX_OK)
  return (st==HIOS_GFX_BAD_ARGUMENT||st==HIOS_GFX_BAD_GEOMETRY)?
   HIOS_GFX_INPUT_ROUTER_BAD_EVENT:HIOS_GFX_INPUT_ROUTER_BAD_STATE;
 next.last_sequence=e->sequence;next.last_timestamp_ns=e->timestamp_ns;
 o.focused_window=s->focused_window;set_pointer(&next,&o);
 *r=next;*out=o;return HIOS_GFX_INPUT_ROUTER_OK;
}
