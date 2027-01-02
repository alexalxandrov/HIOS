/* HIOS graphics/input focus router. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GFX_INPUT_ROUTER_H
#define HIOS_GFX_INPUT_ROUTER_H
#include <stdint.h>
#include "hios_gfx_scene.h"
#include "hios_input.h"
#ifdef __cplusplus
extern "C" {
#endif
#define HIOS_GFX_INPUT_ROUTER_MAGIC UINT32_C(0x48474952)
#define HIOS_GFX_INPUT_ROUTER_MAX_KEYS 256u
#define HIOS_GFX_INPUT_ROUTER_MAX_DIMENSION 4096u
typedef enum {
 HIOS_GFX_INPUT_ROUTER_OK=0, HIOS_GFX_INPUT_ROUTER_BAD_ARGUMENT=-1,
 HIOS_GFX_INPUT_ROUTER_BAD_STATE=-2, HIOS_GFX_INPUT_ROUTER_BAD_EVENT=-3,
 HIOS_GFX_INPUT_ROUTER_BAD_SEQUENCE=-4, HIOS_GFX_INPUT_ROUTER_BAD_DEVICE=-5
} hios_gfx_input_router_status_t;
typedef enum {
 HIOS_GFX_INPUT_ACTION_NONE=0, HIOS_GFX_INPUT_ACTION_DEVICE_ADDED=1,
 HIOS_GFX_INPUT_ACTION_DEVICE_REMOVED=2, HIOS_GFX_INPUT_ACTION_POINTER_MOTION=3,
 HIOS_GFX_INPUT_ACTION_POINTER_BUTTON=4, HIOS_GFX_INPUT_ACTION_POINTER_SCROLL=5,
 HIOS_GFX_INPUT_ACTION_FOCUS_CHANGED=6, HIOS_GFX_INPUT_ACTION_KEY=7,
 HIOS_GFX_INPUT_ACTION_TEXT=8
} hios_gfx_input_action_t;
/* Single-owner state: one pointer and keyboard device. Key-up goes to the
 * same generation-tagged window that received key-down, despite focus changes. */
typedef struct {
 uint32_t magic,width,height;
 int32_t pointer_x_16_16,pointer_y_16_16;
 uint64_t last_sequence,last_timestamp_ns;
 uint32_t pointer_device_id,keyboard_device_id;
 hios_gfx_window_t pointer_capture;
 hios_gfx_window_t key_targets[HIOS_GFX_INPUT_ROUTER_MAX_KEYS];
 uint8_t left_button_down,reserved[7];
} hios_gfx_input_router_t;
/* Coordinates are integer screen pixels; local coordinates may be negative
 * during a captured drag. */
typedef struct {
 hios_gfx_input_action_t action;
 hios_gfx_window_t target_window,focused_window;
 int32_t pointer_x,pointer_y,local_x,local_y;
 int32_t delta_x_16_16,delta_y_16_16;
 uint32_t modifiers,codepoint;
 uint16_t button,key_usage;
 uint8_t pressed,consumed,focus_changed,reserved;
} hios_gfx_input_result_t;
hios_gfx_input_router_status_t hios_gfx_input_router_init(
 hios_gfx_input_router_t *,const hios_gfx_scene_t *,int32_t,int32_t);
/* Consumes broker-assigned events in strictly increasing sequence order.
 * Returns a window token only; trusted code must still resolve it to an
 * authorized per-app endpoint. */
hios_gfx_input_router_status_t hios_gfx_input_router_process(
 hios_gfx_input_router_t *,hios_gfx_scene_t *,const hios_input_event_t *,
 hios_gfx_input_result_t *);
#ifdef __cplusplus
}
#endif
#endif
