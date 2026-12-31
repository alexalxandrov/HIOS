#include "hios_terminal_input.h"
#include <stdbool.h>
#include <string.h>
#define KEY_ENTER 0x28u
#define KEY_BACKSPACE 0x2au
#define KEY_DELETE 0x4cu
#define KEY_HOME 0x4au
#define KEY_END 0x4du
#define KEY_RIGHT 0x4fu
#define KEY_LEFT 0x50u
#define KEY_DOWN 0x51u
#define KEY_UP 0x52u
static bool allowed_scalar(uint32_t cp) {
 if (cp > 0x10ffffu || (cp >= 0xd800u && cp <= 0xdfffu) ||
     cp < 0x20u || (cp >= 0x7fu && cp <= 0x9fu)) return false;
 if (cp == 0x061cu || cp == 0x200eu || cp == 0x200fu ||
     (cp >= 0x202au && cp <= 0x202eu) || (cp >= 0x2066u && cp <= 0x2069u)) return false;
 return true;
}
static size_t encode(uint32_t cp, char out[4]) {
 if (cp <= 0x7fu) { out[0]=(char)cp; return 1u; }
 if (cp <= 0x7ffu) { out[0]=(char)(0xc0u|(cp>>6u)); out[1]=(char)(0x80u|(cp&0x3fu)); return 2u; }
 if (cp <= 0xffffu) { out[0]=(char)(0xe0u|(cp>>12u)); out[1]=(char)(0x80u|((cp>>6u)&0x3fu)); out[2]=(char)(0x80u|(cp&0x3fu)); return 3u; }
 out[0]=(char)(0xf0u|(cp>>18u)); out[1]=(char)(0x80u|((cp>>12u)&0x3fu));
 out[2]=(char)(0x80u|((cp>>6u)&0x3fu)); out[3]=(char)(0x80u|(cp&0x3fu)); return 4u;
}
static size_t prev_boundary(const char *s,size_t p) {
 if (p==0u) return 0u;
 --p;
 while (p>0u && (((unsigned char)s[p]&0xc0u)==0x80u)) --p;
 return p;
}
static size_t next_boundary(const char *s,size_t n,size_t p) {
 if (p>=n) return n;
 ++p;
 while (p<n && (((unsigned char)s[p]&0xc0u)==0x80u)) ++p;
 return p;
}
static void load_history(hios_terminal_line_editor_t *e,uint8_t position) {
 const uint8_t newest=(uint8_t)((e->history_next+HIOS_TERMINAL_HISTORY_DEPTH-1u)%HIOS_TERMINAL_HISTORY_DEPTH);
 const uint8_t idx=(uint8_t)((newest+HIOS_TERMINAL_HISTORY_DEPTH-position)%HIOS_TERMINAL_HISTORY_DEPTH);
 const size_t n=strlen(e->history[idx]); memcpy(e->line,e->history[idx],n+1u);
 e->length=n; e->cursor=n; e->history_position=position;
}
void hios_terminal_line_editor_init(hios_terminal_line_editor_t *e) {
 if (e != NULL) { memset(e,0,sizeof(*e)); e->history_position=UINT8_MAX; }
}
static void save_history(hios_terminal_line_editor_t *e) {
 if (e->length==0u) return;
 if (e->history_count!=0u) {
  const uint8_t last=(uint8_t)((e->history_next+HIOS_TERMINAL_HISTORY_DEPTH-1u)%HIOS_TERMINAL_HISTORY_DEPTH);
  if (strcmp(e->history[last],e->line)==0) return;
 }
 memcpy(e->history[e->history_next],e->line,e->length+1u);
 e->history_next=(uint8_t)((e->history_next+1u)%HIOS_TERMINAL_HISTORY_DEPTH);
 if (e->history_count<HIOS_TERMINAL_HISTORY_DEPTH) ++e->history_count;
}
static hios_terminal_editor_status_t insert(hios_terminal_line_editor_t *e,uint32_t cp) {
 if (!allowed_scalar(cp)) return HIOS_TERMINAL_EDITOR_BAD_EVENT;
 char bytes[4]; const size_t n=encode(cp,bytes);
 if (e->length+n>=HIOS_TERMINAL_LINE_CAPACITY) return HIOS_TERMINAL_EDITOR_LINE_FULL;
 memmove(&e->line[e->cursor+n],&e->line[e->cursor],e->length-e->cursor+1u);
 memcpy(&e->line[e->cursor],bytes,n); e->length+=n; e->cursor+=n;
 e->history_position=UINT8_MAX; return HIOS_TERMINAL_EDITOR_OK;
}
static void erase_previous(hios_terminal_line_editor_t *e) {
 if (e->cursor==0u) return;
 const size_t start=prev_boundary(e->line,e->cursor);
 memmove(&e->line[start],&e->line[e->cursor],e->length-e->cursor+1u);
 e->length-=e->cursor-start; e->cursor=start; e->history_position=UINT8_MAX;
}
static void erase_next(hios_terminal_line_editor_t *e) {
 if (e->cursor>=e->length) return;
 const size_t end=next_boundary(e->line,e->length,e->cursor);
 memmove(&e->line[e->cursor],&e->line[end],e->length-end+1u);
 e->length-=end-e->cursor; e->history_position=UINT8_MAX;
}
hios_terminal_editor_status_t hios_terminal_line_editor_feed(
 hios_terminal_line_editor_t *e,const hios_input_event_t *event,uint32_t *action) {
 if(e==NULL||event==NULL||action==NULL) return HIOS_TERMINAL_EDITOR_BAD_ARGUMENT;
 *action=0u;
 if(e->length>=HIOS_TERMINAL_LINE_CAPACITY||e->cursor>e->length||e->submitted!=0u||
    e->history_count>HIOS_TERMINAL_HISTORY_DEPTH||
    e->history_next>=HIOS_TERMINAL_HISTORY_DEPTH||
    (e->history_position!=UINT8_MAX&&e->history_position>=e->history_count)||
    e->line[e->length]!='\\0')
  return HIOS_TERMINAL_EDITOR_BAD_ARGUMENT;
 if(event->flags!=0u) return HIOS_TERMINAL_EDITOR_BAD_EVENT;
 if(event->type==HIOS_INPUT_EVENT_TEXT) {
  hios_terminal_editor_status_t r=insert(e,event->data.text.codepoint);
  if(r==HIOS_TERMINAL_EDITOR_OK) *action=HIOS_TERMINAL_EDITOR_CHANGED;
  return r;
 }
 if(event->type!=HIOS_INPUT_EVENT_KEY) return HIOS_TERMINAL_EDITOR_OK;
 if(event->data.key.reserved!=0u||event->data.key.pressed>1u) return HIOS_TERMINAL_EDITOR_BAD_EVENT;
 if(event->data.key.pressed==0u) return HIOS_TERMINAL_EDITOR_OK;
 switch(event->data.key.usage) {
 case KEY_ENTER:
  memcpy(e->submitted_line,e->line,e->length+1u); e->submitted_length=e->length;
  e->submitted=1u; save_history(e); e->line[0]='\0'; e->length=0u; e->cursor=0u;
  e->history_position=UINT8_MAX; *action=HIOS_TERMINAL_EDITOR_SUBMITTED; return HIOS_TERMINAL_EDITOR_OK;
 case KEY_BACKSPACE:
  if(e->cursor!=0u) { erase_previous(e); *action=HIOS_TERMINAL_EDITOR_CHANGED; }
  return HIOS_TERMINAL_EDITOR_OK;
 case KEY_DELETE:
  if(e->cursor<e->length) { erase_next(e); *action=HIOS_TERMINAL_EDITOR_CHANGED; }
  return HIOS_TERMINAL_EDITOR_OK;
 case KEY_LEFT:
  if(e->cursor!=0u) { e->cursor=prev_boundary(e->line,e->cursor); *action=HIOS_TERMINAL_EDITOR_CHANGED; }
  return HIOS_TERMINAL_EDITOR_OK;
 case KEY_RIGHT:
  if(e->cursor<e->length) { e->cursor=next_boundary(e->line,e->length,e->cursor); *action=HIOS_TERMINAL_EDITOR_CHANGED; }
  return HIOS_TERMINAL_EDITOR_OK;
 case KEY_HOME: e->cursor=0u; *action=HIOS_TERMINAL_EDITOR_CHANGED; return HIOS_TERMINAL_EDITOR_OK;
 case KEY_END: e->cursor=e->length; *action=HIOS_TERMINAL_EDITOR_CHANGED; return HIOS_TERMINAL_EDITOR_OK;
 case KEY_UP:
  if(e->history_count==0u) return HIOS_TERMINAL_EDITOR_OK;
  if(e->history_position==UINT8_MAX) { memcpy(e->draft,e->line,e->length+1u); e->history_position=0u; }
  else if((uint8_t)(e->history_position+1u)<e->history_count) ++e->history_position;
  else return HIOS_TERMINAL_EDITOR_OK;
  load_history(e,e->history_position); *action=HIOS_TERMINAL_EDITOR_CHANGED; return HIOS_TERMINAL_EDITOR_OK;
 case KEY_DOWN:
  if(e->history_position==UINT8_MAX) return HIOS_TERMINAL_EDITOR_OK;
  if(e->history_position==0u) { memcpy(e->line,e->draft,sizeof(e->line)); e->length=strlen(e->line); e->cursor=e->length; e->history_position=UINT8_MAX; }
  else { --e->history_position; load_history(e,e->history_position); }
  *action=HIOS_TERMINAL_EDITOR_CHANGED; return HIOS_TERMINAL_EDITOR_OK;
 default: return HIOS_TERMINAL_EDITOR_OK;
 }
}
hios_terminal_editor_status_t hios_terminal_line_editor_take_line(
 hios_terminal_line_editor_t *e,char *dst,size_t cap,size_t *length) {
 if(e==NULL||dst==NULL||length==NULL) return HIOS_TERMINAL_EDITOR_BAD_ARGUMENT;
 if(e->submitted==0u) return HIOS_TERMINAL_EDITOR_NOT_SUBMITTED;
 if(e->submitted!=1u||e->submitted_length>=HIOS_TERMINAL_LINE_CAPACITY||
    e->submitted_line[e->submitted_length]!='\\0'||
    e->history_next>=HIOS_TERMINAL_HISTORY_DEPTH||
    e->history_count>HIOS_TERMINAL_HISTORY_DEPTH) return HIOS_TERMINAL_EDITOR_BAD_ARGUMENT;
    e->submitted_line[e->submitted_length]!='\0') return HIOS_TERMINAL_EDITOR_BAD_ARGUMENT;
 if(cap<=e->submitted_length) return HIOS_TERMINAL_EDITOR_BUFFER_TOO_SMALL;
 memcpy(dst,e->submitted_line,e->submitted_length+1u); *length=e->submitted_length;
 e->submitted=0u; e->submitted_line[0]='\0'; e->submitted_length=0u; return HIOS_TERMINAL_EDITOR_OK;
}
hios_terminal_builtin_t hios_terminal_builtin_resolve(const char *line,size_t length) {
 if(line==NULL) return HIOS_TERMINAL_BUILTIN_INVALID;
 size_t start=0u,end=length;
 while(start<end&&(line[start]==' '||line[start]=='\t')) ++start;
 while(end>start&&(line[end-1u]==' '||line[end-1u]=='\t')) --end;
#define MATCH(s,id) (end-start==sizeof(s)-1u && memcmp(&line[start],s,sizeof(s)-1u)==0 ? id : HIOS_TERMINAL_BUILTIN_INVALID)
 hios_terminal_builtin_t id=MATCH("help",HIOS_TERMINAL_BUILTIN_HELP);
 if(id!=HIOS_TERMINAL_BUILTIN_INVALID) return id;
 id=MATCH("clear",HIOS_TERMINAL_BUILTIN_CLEAR); if(id!=HIOS_TERMINAL_BUILTIN_INVALID) return id;
 id=MATCH("version",HIOS_TERMINAL_BUILTIN_VERSION); if(id!=HIOS_TERMINAL_BUILTIN_INVALID) return id;
 id=MATCH("status",HIOS_TERMINAL_BUILTIN_STATUS); if(id!=HIOS_TERMINAL_BUILTIN_INVALID) return id;
 id=MATCH("logs",HIOS_TERMINAL_BUILTIN_LOGS); if(id!=HIOS_TERMINAL_BUILTIN_INVALID) return id;
 id=MATCH("mem",HIOS_TERMINAL_BUILTIN_MEM); if(id!=HIOS_TERMINAL_BUILTIN_INVALID) return id;
 id=MATCH("ps",HIOS_TERMINAL_BUILTIN_PS);
#undef MATCH
 return id;
}
