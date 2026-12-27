/* HIOS private VFS recovery snapshot store. SPDX-License-Identifier: MIT. */
#include "hios_vfs_recovery_store.h"
#include <stdint.h>
#include <string.h>
static int overlap(const void *a,size_t an,const void *b,size_t bn){
 uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
 if(an>UINTPTR_MAX-x||bn>UINTPTR_MAX-y)return 1;
 return x<y+bn&&y<x+an;
}
static int valid_header(const hios_vfs_recovery_store_t *s,size_t n){
 return s&&n>=sizeof(*s)&&s->magic==HIOS_VFS_RECOVERY_STORE_MAGIC&&
 s->version==HIOS_VFS_RECOVERY_STORE_VERSION&&s->generation!=0u&&
 s->state<=HIOS_VFS_RECOVERY_STORE_STATE_RETIRED;
}
static int valid_entry(const hios_jbd2_plan_entry_t *e){
 if(e->reserved[0]||e->reserved[1])return 0;
 if(e->kind==HIOS_JBD2_PLAN_DATA)
  return e->disposition==HIOS_JBD2_PLAN_DISPOSITION_ACTIVE||
         e->disposition==HIOS_JBD2_PLAN_DISPOSITION_REVOKED;
 return e->kind==HIOS_JBD2_PLAN_REVOKE&&
        e->disposition==HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_init(
 hios_vfs_recovery_store_t *s,size_t n){
 if(!s||n<sizeof(*s))return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 memset(s,0,sizeof(*s));s->magic=HIOS_VFS_RECOVERY_STORE_MAGIC;
 s->version=HIOS_VFS_RECOVERY_STORE_VERSION;s->generation=1u;
 s->state=HIOS_VFS_RECOVERY_STORE_STATE_EMPTY;return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_commit(
 hios_vfs_recovery_store_t *s,size_t n,const hios_ext4_recovery_snapshot_t *sum,
 const hios_jbd2_plan_entry_t *entries,uint32_t count){
 if(!valid_header(s,n)||!sum||(count&&!entries))return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 if(s->state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED)return HIOS_VFS_RECOVERY_STORE_RETIRED;
 if(s->state!=HIOS_VFS_RECOVERY_STORE_STATE_EMPTY)return HIOS_VFS_RECOVERY_STORE_BAD_STATE;
 if(count>HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES)return HIOS_VFS_RECOVERY_STORE_CAPACITY;
 if(sum->magic!=HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC||
    sum->version!=HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION||sum->entry_count!=count||
    sum->empty>1u||sum->reserved[0]||sum->reserved[1]||sum->reserved[2]||
    (sum->empty&&(count||sum->transactions_committed)))
  return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
 size_t eb=(size_t)count*sizeof(entries[0]);
 if(overlap(s,sizeof(*s),sum,sizeof(*sum))||overlap(s,sizeof(*s),entries,eb)||
    overlap(sum,sizeof(*sum),entries,eb))return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 for(uint32_t i=0;i<count;i++){
  if(!valid_entry(&entries[i]))return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
  for(uint32_t j=i+1u;j<count;j++)
   if(entries[i].target_block==entries[j].target_block&&
      entries[i].sequence==entries[j].sequence&&entries[i].kind==entries[j].kind)
    return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
 }
 memset(&s->summary,0,sizeof(s->summary));memset(s->entries,0,sizeof(s->entries));
 s->summary=*sum;if(eb)memcpy(s->entries,entries,eb);
 __asm__ volatile("" ::: "memory");
 s->state=HIOS_VFS_RECOVERY_STORE_STATE_READY;
 return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_read_summary(
 const hios_vfs_recovery_store_t *s,size_t n,hios_ext4_recovery_snapshot_t *out){
 if(!valid_header(s,n)||!out||overlap(s,sizeof(*s),out,sizeof(*out)))
  return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 if(s->state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED)return HIOS_VFS_RECOVERY_STORE_RETIRED;
 if(s->state!=HIOS_VFS_RECOVERY_STORE_STATE_READY)return HIOS_VFS_RECOVERY_STORE_EMPTY;
 if(s->summary.magic!=HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC||
    s->summary.version!=HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION||
    s->summary.entry_count>HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES)
  return HIOS_VFS_RECOVERY_STORE_BAD_STATE;
 *out=s->summary;return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_read_entry(
 const hios_vfs_recovery_store_t *s,size_t n,uint32_t ix,hios_jbd2_plan_entry_t *out){
 if(!valid_header(s,n)||!out||overlap(s,sizeof(*s),out,sizeof(*out)))
  return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 if(s->state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED)return HIOS_VFS_RECOVERY_STORE_RETIRED;
 if(s->state!=HIOS_VFS_RECOVERY_STORE_STATE_READY)return HIOS_VFS_RECOVERY_STORE_EMPTY;
 if(ix>=s->summary.entry_count)return HIOS_VFS_RECOVERY_STORE_OUT_OF_RANGE;
 if(!valid_entry(&s->entries[ix]))return HIOS_VFS_RECOVERY_STORE_BAD_STATE;
 *out=s->entries[ix];return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_clear(
 hios_vfs_recovery_store_t *s,size_t n){
 if(!valid_header(s,n))return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 if(s->state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED)return HIOS_VFS_RECOVERY_STORE_RETIRED;
 uint32_t next=s->generation+1u;memset(&s->summary,0,sizeof(s->summary));
 memset(s->entries,0,sizeof(s->entries));
 if(!next){s->state=HIOS_VFS_RECOVERY_STORE_STATE_RETIRED;return HIOS_VFS_RECOVERY_STORE_RETIRED;}
 s->generation=next;s->state=HIOS_VFS_RECOVERY_STORE_STATE_EMPTY;
 return HIOS_VFS_RECOVERY_STORE_OK;
}
