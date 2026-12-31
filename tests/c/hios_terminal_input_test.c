#include "hios_terminal_input.h"
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(v) do { ++checks; if (!(v)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#v); return 1; } } while (0)
static hios_terminal_editor_status_t text_event(hios_terminal_line_editor_t *e,uint32_t cp,uint32_t *a) {
 hios_input_event_t event; memset(&event,0,sizeof(event)); event.type=HIOS_INPUT_EVENT_TEXT;
 event.data.text.codepoint=cp; return hios_terminal_line_editor_feed(e,&event,a);
}
static hios_terminal_editor_status_t key_event(hios_terminal_line_editor_t *e,uint16_t usage,uint32_t *a) {
 hios_input_event_t event; memset(&event,0,sizeof(event)); event.type=HIOS_INPUT_EVENT_KEY;
 event.data.key.usage=usage; event.data.key.pressed=1u;
 return hios_terminal_line_editor_feed(e,&event,a);
}
int main(void) {
 hios_terminal_line_editor_t e; uint32_t action=0u; char out[HIOS_TERMINAL_LINE_CAPACITY]; size_t n=0u;
 hios_terminal_line_editor_init(&e);
 CHECK(e.history_position==UINT8_MAX);
 CHECK(text_event(&e,'h',&action)==HIOS_TERMINAL_EDITOR_OK && action==HIOS_TERMINAL_EDITOR_CHANGED);
 CHECK(text_event(&e,'e',&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(text_event(&e,'l',&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(text_event(&e,'p',&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(e.length==4u && e.cursor==4u);
 CHECK(key_event(&e,0x50u,&action)==HIOS_TERMINAL_EDITOR_OK && e.cursor==3u);
 CHECK(text_event(&e,'X',&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(strcmp(e.line,"helXp")==0);
 CHECK(key_event(&e,0x2au,&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(strcmp(e.line,"help")==0);
 CHECK(hios_terminal_builtin_resolve(e.line,e.length)==HIOS_TERMINAL_BUILTIN_HELP);
 CHECK(hios_terminal_builtin_resolve(" help  ",7u)==HIOS_TERMINAL_BUILTIN_HELP);
 CHECK(hios_terminal_builtin_resolve("help /",6u)==HIOS_TERMINAL_BUILTIN_INVALID);
 CHECK(hios_terminal_builtin_resolve("exec",4u)==HIOS_TERMINAL_BUILTIN_INVALID);
 CHECK(key_event(&e,0x28u,&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(action==HIOS_TERMINAL_EDITOR_SUBMITTED);
 CHECK(hios_terminal_line_editor_take_line(&e,out,sizeof(out),&n)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(n==4u && strcmp(out,"help")==0);
 CHECK(hios_terminal_line_editor_take_line(&e,out,sizeof(out),&n)==HIOS_TERMINAL_EDITOR_NOT_SUBMITTED);
 /* Unicode insertion and deletion operate on whole codepoints. */
 CHECK(text_event(&e,0x0444u,&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(e.length==2u && e.cursor==2u);
 CHECK(key_event(&e,0x2au,&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(e.length==0u && e.line[0]=='\0');
 CHECK(text_event(&e,0x202eu,&action)==HIOS_TERMINAL_EDITOR_BAD_EVENT);
 /* Fixed history supports up/down and restores an unsent draft. */
 CHECK(text_event(&e,'p',&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(text_event(&e,'s',&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(key_event(&e,0x28u,&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(hios_terminal_line_editor_take_line(&e,out,sizeof(out),&n)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(strcmp(out,"ps")==0);
 CHECK(text_event(&e,'d',&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(text_event(&e,'r',&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(key_event(&e,0x52u,&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(strcmp(e.line,"ps")==0);
 CHECK(key_event(&e,0x51u,&action)==HIOS_TERMINAL_EDITOR_OK);
 CHECK(strcmp(e.line,"dr")==0);
 CHECK(key_event(&e,0x4au,&action)==HIOS_TERMINAL_EDITOR_OK && e.cursor==0u);
 CHECK(key_event(&e,0x4du,&action)==HIOS_TERMINAL_EDITOR_OK && e.cursor==2u);
 /* Corrupted editor metadata must fail closed rather than index beyond history. */
 {
  hios_terminal_line_editor_t damaged=e;
  damaged.history_next=HIOS_TERMINAL_HISTORY_DEPTH;
  CHECK(text_event(&damaged,'x',&action)==HIOS_TERMINAL_EDITOR_BAD_ARGUMENT);
  damaged=e; damaged.history_position=(uint8_t)(damaged.history_count+1u);
  CHECK(text_event(&damaged,'x',&action)==HIOS_TERMINAL_EDITOR_BAD_ARGUMENT);
  damaged=e; damaged.line[damaged.length]='X';
  CHECK(text_event(&damaged,'x',&action)==HIOS_TERMINAL_EDITOR_BAD_ARGUMENT);
 }
 /* Invalid key-down state and overlong line input are bounded. */
 {
  hios_input_event_t bad; memset(&bad,0,sizeof(bad));
  bad.type=HIOS_INPUT_EVENT_KEY; bad.data.key.usage=0x28u; bad.data.key.pressed=2u;
  CHECK(hios_terminal_line_editor_feed(&e,&bad,&action)==HIOS_TERMINAL_EDITOR_BAD_EVENT);
  hios_terminal_line_editor_init(&e);
  for(size_t i=0u;i<HIOS_TERMINAL_LINE_CAPACITY-1u;i++)
   CHECK(text_event(&e,'A',&action)==HIOS_TERMINAL_EDITOR_OK);
  CHECK(e.length==HIOS_TERMINAL_LINE_CAPACITY-1u);
  CHECK(text_event(&e,'B',&action)==HIOS_TERMINAL_EDITOR_LINE_FULL);
  CHECK(e.line[e.length]=='\0');
 }
 /* HID Set-1 usage to Unicode translation uses the active EN/RU layout. */
 {
  hios_terminal_line_editor_init(&e);
  hios_input_event_t event; memset(&event,0,sizeof(event));
  event.type=HIOS_INPUT_EVENT_KEY; event.data.key.pressed=1u;
  event.data.key.usage=0x14u; /* Q */
  CHECK(hios_terminal_line_editor_feed(&e,&event,&action)==HIOS_TERMINAL_EDITOR_OK);
  CHECK(strcmp(e.line,"q")==0);
  CHECK(event.data.key.modifiers==0u);
  hios_terminal_line_editor_init(&e);
  event.data.key.modifiers=UINT32_C(1)<<1u;
  CHECK(hios_terminal_line_editor_feed(&e,&event,&action)==HIOS_TERMINAL_EDITOR_OK);
  CHECK(strcmp(e.line,"Q")==0);
  hios_terminal_line_editor_init(&e);
  event.data.key.usage=0x39u; event.data.key.modifiers=0u;
  CHECK(hios_terminal_line_editor_feed(&e,&event,&action)==HIOS_TERMINAL_EDITOR_OK);
  CHECK(e.caps_lock==1u);
  event.data.key.usage=0x14u;
  CHECK(hios_terminal_line_editor_feed(&e,&event,&action)==HIOS_TERMINAL_EDITOR_OK);
  CHECK(strcmp(e.line,"Q")==0);
  CHECK(hios_terminal_line_editor_toggle_layout(&e)==HIOS_TERMINAL_LAYOUT_RU);
  CHECK(hios_terminal_line_editor_layout(&e)==HIOS_TERMINAL_LAYOUT_RU);
  hios_terminal_line_editor_init(&e);
  CHECK(hios_terminal_line_editor_toggle_layout(&e)==HIOS_TERMINAL_LAYOUT_RU);
  event.data.key.usage=0x14u; event.data.key.modifiers=0u;
  CHECK(hios_terminal_line_editor_feed(&e,&event,&action)==HIOS_TERMINAL_EDITOR_OK);
  CHECK(e.length==2u && (unsigned char)e.line[0]==0xd0u && (unsigned char)e.line[1]==0xb9u);
  event.data.key.usage=0x04u;
  CHECK(hios_terminal_line_editor_feed(&e,&event,&action)==HIOS_TERMINAL_EDITOR_OK);
  CHECK(e.length==4u && (unsigned char)e.line[2]==0xd1u && (unsigned char)e.line[3]==0x84u);
  event.data.key.usage=0x04u; event.data.key.modifiers=UINT32_C(1)<<1u;
  CHECK(hios_terminal_line_editor_feed(&e,&event,&action)==HIOS_TERMINAL_EDITOR_OK);
  CHECK(e.length==6u && (unsigned char)e.line[4]==0xd0u && (unsigned char)e.line[5]==0xa4u);
 }
 CHECK(hios_terminal_builtin_resolve("layout",6u)==HIOS_TERMINAL_BUILTIN_LAYOUT);
 CHECK(hios_terminal_builtin_resolve("desktop",7u)==HIOS_TERMINAL_BUILTIN_DESKTOP);
 puts("HIOS_TERMINAL_INPUT_TESTS_PASSED");
 printf("HIOS_TERMINAL_INPUT_CHECKS=%u\n",checks);
 return 0;
}
