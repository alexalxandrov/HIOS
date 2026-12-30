/* HIOS private VFS recovery snapshot store. SPDX-License-Identifier: MIT. */
#include "hios_vfs_recovery_store.h"
#include <stdint.h>
#include <string.h>
static int overlap(const void *a,size_t an,const void *b,size_t bn)
{
 uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
 if(an>UINTPTR_MAX-x||bn>UINTPTR_MAX-y)return 1;
 return x<y+bn&&y<x+an;
}
static uint32_t crc32c_update(uint32_t crc,const uint8_t *bytes,size_t count)
{
 for(size_t i=0;i<count;i++){
  crc^=bytes[i];
  for(uint32_t bit=0;bit<8u;bit++){
   const uint32_t mask=(uint32_t)-(int32_t)(crc&1u);
   crc=(crc>>1)^(UINT32_C(0x82f63b78)&mask);
  }
 }
 return crc;
}
static uint32_t seal_crc32c(const hios_vfs_recovery_store_t *s)
{
 uint32_t crc=UINT32_MAX;
 crc=crc32c_update(crc,(const uint8_t *)&s->magic,sizeof(s->magic));
 crc=crc32c_update(crc,(const uint8_t *)&s->version,sizeof(s->version));
 crc=crc32c_update(crc,(const uint8_t *)&s->generation,sizeof(s->generation));
 crc=crc32c_update(crc,(const uint8_t *)&s->state,sizeof(s->state));
 crc=crc32c_update(crc,(const uint8_t *)&s->binding,sizeof(s->binding));
 crc=crc32c_update(crc,(const uint8_t *)&s->summary,sizeof(s->summary));
 crc=crc32c_update(crc,(const uint8_t *)s->entries,sizeof(s->entries));
 return ~crc;
}
static int valid_entry(const hios_jbd2_plan_entry_t *e)
{
 if(e->reserved[0]||e->reserved[1])return 0;
 if(e->kind==HIOS_JBD2_PLAN_DATA)
  return e->disposition==HIOS_JBD2_PLAN_DISPOSITION_ACTIVE||
         e->disposition==HIOS_JBD2_PLAN_DISPOSITION_REVOKED;
 return e->kind==HIOS_JBD2_PLAN_REVOKE&&
        e->disposition==HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
}
static int valid_binding(const hios_vfs_recovery_binding_t *binding)
{
 return binding != NULL &&
        binding->volume_id != 0u &&
        binding->volume_generation != 0u &&
        binding->reserved == 0u &&
        binding->partition_block_count != 0u &&
        binding->mount_generation != 0u &&
        binding->partition_start_lba <=
            UINT64_MAX - binding->partition_block_count;
}
static int valid_snapshot(const hios_ext4_recovery_snapshot_t *sum,
                          const hios_jbd2_plan_entry_t *entries,uint32_t count)
{
 if(sum->magic!=HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC||
    sum->version!=HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION||
    sum->entry_count!=count||sum->empty>1u||
    sum->reserved[0]||sum->reserved[1]||sum->reserved[2]||
    (!sum->empty&&sum->journal_blocks_scanned==0u)||
    (sum->empty&&(count||sum->transactions_committed))||
    (count&&sum->transactions_committed==0u))return 0;
 for(uint32_t i=0;i<count;i++){
  if(!valid_entry(&entries[i]))return 0;
  for(uint32_t j=i+1u;j<count;j++)
   if(entries[i].target_block==entries[j].target_block&&
      entries[i].sequence==entries[j].sequence&&
      entries[i].kind==entries[j].kind)return 0;
 }
 return 1;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_init(
 hios_vfs_recovery_store_t *s,size_t n)
{
 if(!s||n<sizeof(*s))return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 /* A recognizable instance is never recycled; a new service life needs a fresh frame. */
 if(s->magic==HIOS_VFS_RECOVERY_STORE_MAGIC&&
    s->version==HIOS_VFS_RECOVERY_STORE_VERSION&&s->generation!=0u)
  return s->state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED
   ? HIOS_VFS_RECOVERY_STORE_RETIRED:HIOS_VFS_RECOVERY_STORE_BAD_STATE;
 memset(s,0,sizeof(*s));s->magic=HIOS_VFS_RECOVERY_STORE_MAGIC;
 s->version=HIOS_VFS_RECOVERY_STORE_VERSION;s->generation=1u;
 s->state=HIOS_VFS_RECOVERY_STORE_STATE_EMPTY;
 return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_validate(
 const hios_vfs_recovery_store_t *s,size_t n)
{
 if(!s||n<sizeof(*s))return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 if(s->magic!=HIOS_VFS_RECOVERY_STORE_MAGIC||
    s->version!=HIOS_VFS_RECOVERY_STORE_VERSION||s->generation==0u||
    s->state>HIOS_VFS_RECOVERY_STORE_STATE_RETIRED)
  return HIOS_VFS_RECOVERY_STORE_BAD_STATE;
 if(s->state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY||
    s->state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED){
  if(s->seal_crc32c!=0u)return HIOS_VFS_RECOVERY_STORE_BAD_STATE;
  return s->state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY
   ? HIOS_VFS_RECOVERY_STORE_EMPTY:HIOS_VFS_RECOVERY_STORE_RETIRED;
 }
 if(s->summary.entry_count>HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES||
    !valid_binding(&s->binding)||
    !valid_snapshot(&s->summary,s->entries,s->summary.entry_count)||
    s->seal_crc32c!=seal_crc32c(s))
  return HIOS_VFS_RECOVERY_STORE_INTEGRITY_ERROR;
 return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_commit(
 hios_vfs_recovery_store_t *s,size_t n,const hios_vfs_recovery_binding_t *binding,
 const hios_ext4_recovery_snapshot_t *sum,
 const hios_jbd2_plan_entry_t *entries,uint32_t count)
{
 if(!s||n<sizeof(*s)||!binding||!sum||(count&&!entries))
  return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 if(s->magic!=HIOS_VFS_RECOVERY_STORE_MAGIC||
    s->version!=HIOS_VFS_RECOVERY_STORE_VERSION||s->generation==0u)
  return HIOS_VFS_RECOVERY_STORE_BAD_STATE;
 if(s->state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED)
  return HIOS_VFS_RECOVERY_STORE_RETIRED;
 if(s->state!=HIOS_VFS_RECOVERY_STORE_STATE_EMPTY||s->seal_crc32c!=0u)
  return HIOS_VFS_RECOVERY_STORE_BAD_STATE;
 if(!valid_binding(binding))return HIOS_VFS_RECOVERY_STORE_INVALID_BINDING;
 if(count>HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES)return HIOS_VFS_RECOVERY_STORE_CAPACITY;
 if(!valid_snapshot(sum,entries,count))
  return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
 const size_t eb=(size_t)count*sizeof(entries[0]);
 if(overlap(s,sizeof(*s),binding,sizeof(*binding))||
    overlap(s,sizeof(*s),sum,sizeof(*sum))||
    overlap(s,sizeof(*s),entries,eb)||
    overlap(binding,sizeof(*binding),sum,sizeof(*sum))||
    overlap(binding,sizeof(*binding),entries,eb)||
    overlap(sum,sizeof(*sum),entries,eb))
  return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 memset(&s->binding,0,sizeof(s->binding));
 memset(&s->summary,0,sizeof(s->summary));
 memset(s->entries,0,sizeof(s->entries));
 s->binding=*binding;
 s->summary=*sum;
 if(eb)memcpy(s->entries,entries,eb);
 s->state=HIOS_VFS_RECOVERY_STORE_STATE_SEALED;
 s->seal_crc32c=seal_crc32c(s);
 __asm__ volatile("" ::: "memory");
 return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_read_binding(
 const hios_vfs_recovery_store_t *s,size_t n,hios_vfs_recovery_binding_t *out)
{
 if(!s||n<sizeof(*s)||!out||overlap(s,sizeof(*s),out,sizeof(*out)))
  return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 const hios_vfs_recovery_store_status_t status=
  hios_vfs_recovery_store_validate(s,n);
 if(status!=HIOS_VFS_RECOVERY_STORE_OK)return status;
 *out=s->binding;return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_match_binding(
 const hios_vfs_recovery_store_t *s,size_t n,
 const hios_vfs_recovery_binding_t *expected)
{
 if(!s||n<sizeof(*s)||!expected||
    overlap(s,sizeof(*s),expected,sizeof(*expected)))
  return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 if(!valid_binding(expected))
  return HIOS_VFS_RECOVERY_STORE_INVALID_BINDING;
 const hios_vfs_recovery_store_status_t status=
  hios_vfs_recovery_store_validate(s,n);
 if(status!=HIOS_VFS_RECOVERY_STORE_OK)return status;
 if(s->binding.volume_id!=expected->volume_id||
    s->binding.volume_generation!=expected->volume_generation||
    s->binding.partition_start_lba!=expected->partition_start_lba||
    s->binding.partition_block_count!=expected->partition_block_count||
    s->binding.mount_generation!=expected->mount_generation)
  return HIOS_VFS_RECOVERY_STORE_PROVENANCE_MISMATCH;
 return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_read_summary(
 const hios_vfs_recovery_store_t *s,size_t n,hios_ext4_recovery_snapshot_t *out)
{
 if(!s||n<sizeof(*s)||!out||overlap(s,sizeof(*s),out,sizeof(*out)))
  return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 const hios_vfs_recovery_store_status_t status=
  hios_vfs_recovery_store_validate(s,n);
 if(status!=HIOS_VFS_RECOVERY_STORE_OK)return status;
 *out=s->summary;return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_read_entry(
 const hios_vfs_recovery_store_t *s,size_t n,uint32_t index,
 hios_jbd2_plan_entry_t *out)
{
 if(!s||n<sizeof(*s)||!out||overlap(s,sizeof(*s),out,sizeof(*out)))
  return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 const hios_vfs_recovery_store_status_t status=
  hios_vfs_recovery_store_validate(s,n);
 if(status!=HIOS_VFS_RECOVERY_STORE_OK)return status;
 if(index>=s->summary.entry_count)return HIOS_VFS_RECOVERY_STORE_OUT_OF_RANGE;
 *out=s->entries[index];return HIOS_VFS_RECOVERY_STORE_OK;
}
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_clear(
 hios_vfs_recovery_store_t *s,size_t n)
{
 if(!s||n<sizeof(*s))return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
 if(s->magic!=HIOS_VFS_RECOVERY_STORE_MAGIC||
    s->version!=HIOS_VFS_RECOVERY_STORE_VERSION||s->generation==0u||
    s->state>HIOS_VFS_RECOVERY_STORE_STATE_RETIRED)
  return HIOS_VFS_RECOVERY_STORE_BAD_STATE;
 if(s->state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED)
  return HIOS_VFS_RECOVERY_STORE_RETIRED;
 memset(&s->binding,0,sizeof(s->binding));
 memset(&s->summary,0,sizeof(s->summary));
 memset(s->entries,0,sizeof(s->entries));s->seal_crc32c=0u;
 if(s->generation!=UINT32_MAX)++s->generation;
 __asm__ volatile("" ::: "memory");
 s->state=HIOS_VFS_RECOVERY_STORE_STATE_RETIRED;
 __asm__ volatile("" ::: "memory");
 return HIOS_VFS_RECOVERY_STORE_OK;
}
