/* HIOS bounded ext4/JBD2 recovery replay. SPDX-License-Identifier: MIT. */
#include "hios_vfs_recovery_replay.h"
#include <stdint.h>
#include <string.h>

#define TAG_ESCAPE UINT32_C(0x00000001)
#define JBD2_MAGIC_BE UINT32_C(0xc03b3998)
#define EXT4_MAGIC_LE UINT16_C(0xef53)
#define EXT4_RECOVER UINT32_C(0x0004)
#define EXT4_VALID UINT16_C(0x0001)
#define EXT4_ERROR UINT16_C(0x0002)

static int ranges_overlap(const void *a,size_t an,const void *b,size_t bn)
{
    const uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    if(an>UINTPTR_MAX-x||bn>UINTPTR_MAX-y)return 1;
    return x<y+bn&&y<x+an;
}
static uint16_t get_le16(const uint8_t *p)
{return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));}
static uint32_t get_le32(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void put_le32(uint8_t *p,uint32_t v)
{p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static uint32_t get_be32(const uint8_t *p)
{return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|(uint32_t)p[3];}
static void put_be32(uint8_t *p,uint32_t v)
{p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}

static int summary_equal(const hios_ext4_recovery_snapshot_t *a,
                         const hios_ext4_recovery_snapshot_t *b)
{
    return a->magic==b->magic&&a->version==b->version&&
        a->entry_count==b->entry_count&&
        a->transactions_committed==b->transactions_committed&&
        a->journal_blocks_scanned==b->journal_blocks_scanned&&
        a->last_committed_sequence==b->last_committed_sequence&&
        a->empty==b->empty&&
        memcmp(a->filesystem_uuid,b->filesystem_uuid,16u)==0&&
        memcmp(a->journal_uuid,b->journal_uuid,16u)==0;
}

hios_vfs_recovery_store_status_t hios_vfs_recovery_replay_from_store(
    hios_vfs_recovery_store_t *store,size_t store_bytes,
    const hios_vfs_recovery_binding_t *expected_binding,
    hios_ext4_journal_reader_t *reader,uint32_t max_scan_blocks,
    void *scan_workspace,size_t scan_workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,uint32_t candidate_capacity,
    hios_jbd2_plan_entry_t *verified_entries,uint32_t verified_capacity,
    void *io_workspace,size_t io_workspace_bytes,
    hios_vfs_recovery_write_fs_block_fn write_fs_block,
    hios_vfs_recovery_flush_fn flush,void *write_context,
    hios_vfs_recovery_replay_result_t *result)
{
    if(store==NULL||expected_binding==NULL||reader==NULL||
       scan_workspace==NULL||candidate_entries==NULL||verified_entries==NULL||
       io_workspace==NULL||write_fs_block==NULL||flush==NULL||
       write_context==NULL||result==NULL||store_bytes<sizeof(*store)||
       reader->magic!=UINT32_C(0x484a5231)||
       reader->workspace==NULL||reader->workspace_bytes==0u||
       reader->volume.magic!=UINT32_C(0x48344556)||
       reader->volume.recovery_required==0u||reader->volume.device==NULL)
        return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;

    const uint32_t bs=reader->volume.block_size;
    if(bs<HIOS_JBD2_SUPERBLOCK_BYTES||bs>HIOS_EXT4_MAX_BLOCK_SIZE||
       scan_workspace_bytes<(size_t)bs*2u||io_workspace_bytes<bs||
       candidate_capacity==0u||
       candidate_capacity>HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES||
       verified_capacity<candidate_capacity||
       verified_capacity>HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES||
       max_scan_blocks==0u||max_scan_blocks>HIOS_JBD2_MAX_SCAN_BLOCKS||
       expected_binding->partition_start_lba!=reader->volume.partition_start_lba||
       expected_binding->partition_block_count!=reader->volume.partition_block_count)
        return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;

    const size_t cb=(size_t)candidate_capacity*sizeof(candidate_entries[0]);
    const size_t vb=(size_t)verified_capacity*sizeof(verified_entries[0]);
    const hios_block_device_t *device = reader->volume.device;
    const size_t device_bytes = sizeof(*device);
    if(ranges_overlap(result,sizeof(*result),store,store_bytes)||
       ranges_overlap(result,sizeof(*result),expected_binding,sizeof(*expected_binding))||
       ranges_overlap(result,sizeof(*result),reader,sizeof(*reader))||
       ranges_overlap(result,sizeof(*result),reader->workspace,reader->workspace_bytes)||
       ranges_overlap(result,sizeof(*result),device,device_bytes)||
       ranges_overlap(result,sizeof(*result),scan_workspace,scan_workspace_bytes)||
       ranges_overlap(result,sizeof(*result),io_workspace,io_workspace_bytes)||
       ranges_overlap(result,sizeof(*result),candidate_entries,cb)||
       ranges_overlap(result,sizeof(*result),verified_entries,vb)||
       ranges_overlap(store,store_bytes,expected_binding,sizeof(*expected_binding))||
       ranges_overlap(store,store_bytes,reader,sizeof(*reader))||
       ranges_overlap(store,store_bytes,reader->workspace,reader->workspace_bytes)||
       ranges_overlap(store,store_bytes,device,device_bytes)||
       ranges_overlap(store,store_bytes,scan_workspace,scan_workspace_bytes)||
       ranges_overlap(store,store_bytes,io_workspace,io_workspace_bytes)||
       ranges_overlap(store,store_bytes,candidate_entries,cb)||
       ranges_overlap(store,store_bytes,verified_entries,vb)||
       ranges_overlap(expected_binding,sizeof(*expected_binding),reader,sizeof(*reader))||
       ranges_overlap(expected_binding,sizeof(*expected_binding),reader->workspace,reader->workspace_bytes)||
       ranges_overlap(expected_binding,sizeof(*expected_binding),device,device_bytes)||
       ranges_overlap(expected_binding,sizeof(*expected_binding),scan_workspace,scan_workspace_bytes)||
       ranges_overlap(expected_binding,sizeof(*expected_binding),io_workspace,io_workspace_bytes)||
       ranges_overlap(reader,sizeof(*reader),device,device_bytes)||
       ranges_overlap(reader,sizeof(*reader),scan_workspace,scan_workspace_bytes)||
       ranges_overlap(reader,sizeof(*reader),io_workspace,io_workspace_bytes)||
       ranges_overlap(reader->workspace,reader->workspace_bytes,device,device_bytes)||
       ranges_overlap(reader->workspace,reader->workspace_bytes,scan_workspace,scan_workspace_bytes)||
       ranges_overlap(reader->workspace,reader->workspace_bytes,io_workspace,io_workspace_bytes)||
       ranges_overlap(scan_workspace,scan_workspace_bytes,device,device_bytes)||
       ranges_overlap(io_workspace,io_workspace_bytes,device,device_bytes)||
       ranges_overlap(scan_workspace,scan_workspace_bytes,io_workspace,io_workspace_bytes)||
       ranges_overlap(candidate_entries,cb,verified_entries,vb)||
       ranges_overlap(candidate_entries,cb,reader,sizeof(*reader))||
       ranges_overlap(candidate_entries,cb,reader->workspace,reader->workspace_bytes)||
       ranges_overlap(candidate_entries,cb,device,device_bytes)||
       ranges_overlap(candidate_entries,cb,scan_workspace,scan_workspace_bytes)||
       ranges_overlap(candidate_entries,cb,io_workspace,io_workspace_bytes)||
       ranges_overlap(verified_entries,vb,reader,sizeof(*reader))||
       ranges_overlap(verified_entries,vb,reader->workspace,reader->workspace_bytes)||
       ranges_overlap(verified_entries,vb,device,device_bytes)||
       ranges_overlap(verified_entries,vb,scan_workspace,scan_workspace_bytes)||
       ranges_overlap(verified_entries,vb,io_workspace,io_workspace_bytes))
        return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;

    memset(result,0,sizeof(*result));
    hios_vfs_recovery_store_status_t status=
        hios_vfs_recovery_store_validate(store,store_bytes);
    if(status!=HIOS_VFS_RECOVERY_STORE_OK)return status;
    status=hios_vfs_recovery_store_match_binding(store,store_bytes,expected_binding);
    if(status!=HIOS_VFS_RECOVERY_STORE_OK)
        return HIOS_VFS_RECOVERY_STORE_PROVENANCE_MISMATCH;

    hios_ext4_recovery_snapshot_t stored,fresh;
    status=hios_vfs_recovery_store_read_summary(store,store_bytes,&stored);
    if(status!=HIOS_VFS_RECOVERY_STORE_OK)return status;
    if(stored.magic!=HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC||
       stored.version!=HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION||
       stored.entry_count>candidate_capacity||
       stored.entry_count>verified_capacity)
        return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
    memset(candidate_entries,0,cb);
    memset(verified_entries,0,vb);
    for(uint32_t i=0u;i<stored.entry_count;i++){
        status=hios_vfs_recovery_store_read_entry(store,store_bytes,i,&candidate_entries[i]);
        if(status!=HIOS_VFS_RECOVERY_STORE_OK){
            memset(candidate_entries,0,cb);return status;
        }
    }

    memset(&fresh,0,sizeof(fresh));
    const hios_ext4_status_t verify=hios_ext4_journal_reader_build_recovery_snapshot(
        reader,max_scan_blocks,scan_workspace,scan_workspace_bytes,
        candidate_entries,stored.entry_count,verified_entries,verified_capacity,&fresh);
    if(verify!=HIOS_EXT4_OK||!summary_equal(&stored,&fresh)){
        memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
        memset(&fresh,0,sizeof(fresh));
        return verify==HIOS_EXT4_BLOCK_ERROR
            ? HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR
            : HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
    }

    if(hios_ext4_journal_reader_read_block(reader,0u,io_workspace,bs)!=0){
        memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
        return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
    }
    hios_jbd2_superblock_info_t current;
    if(hios_jbd2_parse_superblock(io_workspace,bs,bs,reader->info.file_bytes,
        reader->info.filesystem_uuid,&current)!=HIOS_JBD2_OK||
       current.error_code!=0u||
       ((fresh.empty!=0u)!=(current.start_block==0u))){
        memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
        return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
    }

    for(uint32_t i=0u;i<fresh.entry_count;i++){
        const hios_jbd2_plan_entry_t *e=&verified_entries[i];
        if(e->kind!=HIOS_JBD2_PLAN_DATA||
           e->disposition!=HIOS_JBD2_PLAN_DISPOSITION_ACTIVE)continue;
        if(e->target_block>=reader->volume.filesystem_block_count||
           hios_ext4_journal_reader_read_block(reader,e->journal_block,io_workspace,bs)!=0){
            memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
            return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
        }
        if((e->tag_flags&TAG_ESCAPE)!=0u){
            if(get_be32(io_workspace)!=0u){
                memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
                return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
            }
            put_be32(io_workspace,JBD2_MAGIC_BE);
        }
        if(write_fs_block(write_context,e->target_block,io_workspace,bs)!=0){
            memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
            return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
        }
        ++result->data_blocks_replayed;
    }

    /* Home blocks must be durable before JBD2 s_start can become zero. */
    if(flush(write_context)!=0){
        memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
        return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
    }

    if(fresh.empty==0u){
        if(fresh.last_committed_sequence==UINT32_MAX||
           hios_ext4_journal_reader_read_block(reader,0u,io_workspace,bs)!=0){
            memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
            return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
        }
        hios_jbd2_superblock_info_t updated;
        if(hios_jbd2_mark_empty_after_replay(
            io_workspace,bs,bs,reader->info.file_bytes,reader->info.filesystem_uuid,
            fresh.last_committed_sequence+1u,&updated)!=HIOS_JBD2_OK){
            memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
            return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
        }
        uint32_t journal_sb_fs_block=0u;
        if(hios_ext4_journal_reader_map_journal_block(
                reader,0u,&journal_sb_fs_block)!=HIOS_EXT4_OK||
           write_fs_block(write_context,journal_sb_fs_block,io_workspace,bs)!=0||
           flush(write_context)!=0){
            memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
            return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
        }
        result->last_committed_sequence=fresh.last_committed_sequence;
    }else{
        result->last_committed_sequence=current.sequence;
        result->journal_was_empty=1u;
    }

    const uint32_t sb_fs_block=HIOS_EXT4_SUPERBLOCK_OFFSET/bs;
    const uint32_t sb_offset=HIOS_EXT4_SUPERBLOCK_OFFSET%bs;
    if(hios_ext4_journal_reader_read_filesystem_block(
            reader,sb_fs_block,io_workspace,bs)!=HIOS_EXT4_OK){
        memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
        return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
    }
    uint8_t *super=(uint8_t *)io_workspace+sb_offset;
    const uint32_t feature_incompat=get_le32(super+0x60u);
    const uint16_t state=get_le16(super+0x3au);
    if(get_le16(super+0x38u)!=EXT4_MAGIC_LE||
       (feature_incompat&EXT4_RECOVER)==0u||
       (feature_incompat&~EXT4_RECOVER)!=reader->volume.feature_incompat||
       (state&EXT4_VALID)==0u||(state&EXT4_ERROR)!=0u){
        memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
        return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
    }
    put_le32(super+0x60u,feature_incompat&~EXT4_RECOVER);
    if(write_fs_block(write_context,sb_fs_block,io_workspace,bs)!=0||
       flush(write_context)!=0){
        memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
        return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
    }

    result->transactions_replayed=fresh.transactions_committed;
    result->ext4_recovery_flag_cleared=1u;
    memset(candidate_entries,0,cb);memset(verified_entries,0,vb);
    memset(&fresh,0,sizeof(fresh));
    return hios_vfs_recovery_store_clear(store,store_bytes);
}
