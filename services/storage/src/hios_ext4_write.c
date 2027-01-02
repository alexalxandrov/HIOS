/* HIOS bounded ext4/JBD2 mutation prototype. SPDX-License-Identifier: MIT. */
#include "hios_ext4_write.h"

#include <stdint.h>
#include <string.h>

#define EXT4_RECOVER UINT32_C(0x0004)
#define EXT4_MAGIC UINT16_C(0xef53)
#define EXT4_MODE_REGULAR UINT16_C(0x81a4)
#define EXT4_MODE_DIRECTORY UINT16_C(0x41ed)
#define EXT4_EXTENT_MAGIC UINT16_C(0xf30a)
#define EXT4_INODE_EXTENTS UINT32_C(0x00080000)
#define EXT4_ROOT_INODE 2u
#define EXT4_FIRST_NON_RESERVED_INODE 11u
#define EXT4_DIRENT_TYPE_REGULAR 1u
#define EXT4_DIRENT_TYPE_DIRECTORY 2u
#define JBD2_TAG_ESCAPE UINT32_C(0x00000001)
#define JBD2_TAG_SAME_UUID UINT32_C(0x00000002)
#define JBD2_TAG_LAST UINT32_C(0x00000008)
#define JBD2_MAGIC UINT32_C(0xc03b3998)
#define JBD2_DESCRIPTOR UINT32_C(1)
#define JBD2_COMMIT UINT32_C(2)
#define JBD2_HEADER_BYTES 12u
#define JBD2_COMMIT_CSUM_OFFSET 0x10u
#define EXT4_SB_BLOCK 1u
#define EXT4_SB_INCOMPAT_OFFSET 0x60u
#define EXT4_SB_FREE_BLOCKS_OFFSET 0x0cu
#define EXT4_SB_FREE_INODES_OFFSET 0x10u
#define EXT4_GD_FREE_BLOCKS_OFFSET 12u
#define EXT4_GD_FREE_INODES_OFFSET 14u
#define EXT4_GD_USED_DIRS_OFFSET 16u
#define EXT4_GD_INODE_TABLE_OFFSET 8u

static uint16_t read_le16(const uint8_t *p)
{return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));}
static uint32_t read_le32(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void write_le16(uint8_t *p,uint16_t v)
{p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void write_le32(uint8_t *p,uint32_t v)
{p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}

static uint32_t read_be32(const uint8_t *p)
{return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|(uint32_t)p[3];}
static void write_be16(uint8_t *p,uint16_t v)
{p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static void write_be32(uint8_t *p,uint32_t v)
{p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}

static uint32_t crc32c_update(uint32_t crc,const uint8_t *bytes,size_t length)
{
    for(size_t i=0u;i<length;i++){
        crc^=bytes[i];
        for(uint32_t bit=0u;bit<8u;bit++){
            const uint32_t mask=0u-(crc&1u);
            crc=(crc>>1u)^(UINT32_C(0x82f63b78)&mask);
        }
    }
    return crc;
}
static uint32_t jbd2_crc_seed(const uint8_t uuid[16])
{return crc32c_update(UINT32_MAX,uuid,16u);}
static uint32_t crc32c_zero_word(uint32_t seed,const uint8_t *bytes,
                                 size_t length,size_t offset)
{
    static const uint8_t zero[4]={0u,0u,0u,0u};
    if(offset>length||length-offset<4u)return 0u;
    uint32_t crc=crc32c_update(seed,bytes,offset);
    crc=crc32c_update(crc,zero,sizeof(zero));
    return crc32c_update(crc,bytes+offset+4u,length-offset-4u);
}
static int ranges_overlap(const void *a,size_t an,const void *b,size_t bn)
{
    const uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    if(an>UINTPTR_MAX-x||bn>UINTPTR_MAX-y)return 1;
    return x<y+bn&&y<x+an;
}

typedef struct {
    const void *address;
    size_t bytes;
} hios_ext4_memory_range_t;

/*
 * Every mutable writer workspace, journal plan, result and scalar output must
 * be disjoint from the borrowed volume/reader state and from every caller
 * input. This is checked before clearing or writing any output.
 */
static int hios_ext4_writer_buffers_disjoint(
    const hios_ext4_volume_t *volume,
    const hios_ext4_journal_reader_t *reader,
    const void *workspace, size_t workspace_bytes,
    const hios_jbd2_plan_entry_t *candidate_entries,
    const hios_jbd2_plan_entry_t *verified_entries,
    const void *name, size_t name_length,
    const void *input, size_t input_length,
    const void *scratch, size_t scratch_length,
    const hios_ext4_write_result_t *result,
    const void *scalar_output, size_t scalar_output_bytes)
{
    if (volume == NULL || reader == NULL || workspace == NULL ||
        candidate_entries == NULL || verified_entries == NULL ||
        result == NULL || (name == NULL && name_length != 0u) ||
        (input == NULL && input_length != 0u) ||
        (scratch == NULL && scratch_length != 0u) ||
        (scalar_output == NULL && scalar_output_bytes != 0u))
        return 0;

    const size_t plans_bytes = HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES *
        sizeof(candidate_entries[0]);
    const hios_ext4_memory_range_t ranges[] = {
        {volume, sizeof(*volume)},
        {reader, sizeof(*reader)},
        {reader->workspace, reader->workspace_bytes},
        {workspace, workspace_bytes},
        {candidate_entries, plans_bytes},
        {verified_entries, plans_bytes},
        {name, name_length},
        {input, input_length},
        {scratch, scratch_length},
        {result, sizeof(*result)},
        {scalar_output, scalar_output_bytes}
    };
    const size_t range_count = sizeof(ranges) / sizeof(ranges[0]);
    for (size_t i = 0u; i < range_count; ++i) {
        if (ranges[i].bytes != 0u && ranges[i].address == NULL)
            return 0;
        for (size_t j = i + 1u; j < range_count; ++j) {
            if (ranges_overlap(ranges[i].address, ranges[i].bytes,
                               ranges[j].address, ranges[j].bytes))
                return 0;
        }
    }
    return 1;
}
static int bitmap_bit(const uint8_t *bits,uint32_t bit)
{return (bits[bit/8u]&(uint8_t)(1u<<(bit%8u)))!=0u;}
static void set_bitmap_bit(uint8_t *bits,uint32_t bit)
{bits[bit/8u]|=(uint8_t)(1u<<(bit%8u));}
static uint32_t ring_next(const hios_jbd2_superblock_info_t *j,uint32_t block)
{
    ++block;
    return block>=j->max_length_blocks?j->first_log_block:block;
}
static int same_volume(const hios_ext4_volume_t *a,
                       const hios_ext4_volume_t *b)
{
    return a!=NULL&&b!=NULL&&a->magic==UINT32_C(0x48344556)&&
        b->magic==UINT32_C(0x48344556)&&a->device==b->device&&
        a->partition_start_lba==b->partition_start_lba&&
        a->partition_block_count==b->partition_block_count&&
        a->filesystem_block_count==b->filesystem_block_count&&
        a->block_size==b->block_size&&
        a->feature_compat==b->feature_compat&&
        a->feature_incompat==b->feature_incompat&&
        memcmp(a->uuid,b->uuid,16u)==0;
}
static hios_ext4_status_t map_journal_write_block(
    hios_ext4_journal_reader_t *reader,uint32_t journal_block,
    uint32_t *filesystem_block)
{
    return hios_ext4_journal_reader_map_journal_block(
        reader,journal_block,filesystem_block);
}
static int write_mapped_journal_block(
    hios_ext4_journal_reader_t *reader,
    hios_ext4_write_fs_block_fn write_fn,void *context,
    uint32_t journal_block,const void *bytes,uint32_t block_size)
{
    uint32_t physical=0u;
    if(map_journal_write_block(reader,journal_block,&physical)!=HIOS_EXT4_OK)
        return -1;
    return write_fn(context,physical,bytes,block_size);
}
static hios_ext4_status_t validate_free_ordered_target(
    hios_ext4_journal_reader_t *reader,uint32_t target,
    void *scratch,size_t scratch_bytes)
{
    const hios_ext4_volume_t *v=&reader->volume;
    if(target<v->first_data_block||target>=v->filesystem_block_count||
       v->blocks_per_group==0u)return HIOS_EXT4_OUT_OF_RANGE;
    const uint64_t rel=(uint64_t)target-v->first_data_block;
    const uint32_t group=(uint32_t)(rel/v->blocks_per_group);
    if(group>=v->group_count)return HIOS_EXT4_CORRUPT_METADATA;
    hios_ext4_group_info_t info;
    hios_ext4_status_t status=hios_ext4_group_audit(
        v,group,reader->workspace,reader->workspace_bytes,&info);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,info.block_bitmap_block,scratch,scratch_bytes);
    if(status!=HIOS_EXT4_OK)return status;
    const uint32_t bit=(uint32_t)(rel%v->blocks_per_group);
    return bitmap_bit((const uint8_t *)scratch,bit)
        ? HIOS_EXT4_CORRUPT_METADATA : HIOS_EXT4_OK;
}
static hios_ext4_status_t make_superblock_recover(
    hios_ext4_journal_reader_t *reader,
    void *block,size_t block_bytes,int set)
{
    if(block_bytes!=reader->volume.block_size)return HIOS_EXT4_BAD_ARGUMENT;
    hios_ext4_status_t status=hios_ext4_journal_reader_read_filesystem_block(
        reader,EXT4_SB_BLOCK,block,block_bytes);
    if(status!=HIOS_EXT4_OK)return status;
    uint8_t *sb=block;
    if(read_le16(sb+0x38u)!=EXT4_MAGIC||
       (read_le32(sb+EXT4_SB_INCOMPAT_OFFSET)&~EXT4_RECOVER)!=
            reader->volume.feature_incompat||
       (read_le32(sb+EXT4_SB_INCOMPAT_OFFSET)&EXT4_RECOVER)!=(set?0u:EXT4_RECOVER))
        return HIOS_EXT4_CORRUPT_METADATA;
    uint32_t incompat=read_le32(sb+EXT4_SB_INCOMPAT_OFFSET);
    if(set)incompat|=EXT4_RECOVER;else incompat&=~EXT4_RECOVER;
    write_le32(sb+EXT4_SB_INCOMPAT_OFFSET,incompat);
    return HIOS_EXT4_OK;
}

static int hios_ext4_commit_buffers_disjoint(
    const hios_ext4_volume_t *volume,
    const hios_ext4_journal_reader_t *reader,
    const hios_ext4_write_block_t *ordered_blocks,
    uint32_t ordered_count,
    const hios_ext4_write_block_t *metadata_blocks,
    uint32_t metadata_count,
    const void *workspace,
    size_t workspace_bytes,
    const hios_jbd2_plan_entry_t *candidate_entries,
    uint32_t candidate_capacity,
    const hios_jbd2_plan_entry_t *verified_entries,
    uint32_t verified_capacity,
    const hios_ext4_write_result_t *result,
    uint32_t block_size)
{
    if (volume == NULL || reader == NULL || workspace == NULL ||
        candidate_entries == NULL || verified_entries == NULL ||
        result == NULL ||
        (ordered_count != 0u && ordered_blocks == NULL) ||
        (metadata_count != 0u && metadata_blocks == NULL) ||
        ordered_count > HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS ||
        metadata_count == 0u ||
        metadata_count > HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES)
        return 0;

    const size_t candidate_bytes =
        (size_t)candidate_capacity * sizeof(candidate_entries[0]);
    const size_t verified_bytes =
        (size_t)verified_capacity * sizeof(verified_entries[0]);
    hios_ext4_memory_range_t ranges[
        9u + HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS +
        HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    size_t count = 0u;
    ranges[count++] = (hios_ext4_memory_range_t){volume, sizeof(*volume)};
    ranges[count++] = (hios_ext4_memory_range_t){reader, sizeof(*reader)};
    ranges[count++] = (hios_ext4_memory_range_t){
        reader->workspace, reader->workspace_bytes};
    ranges[count++] = (hios_ext4_memory_range_t){workspace, workspace_bytes};
    ranges[count++] = (hios_ext4_memory_range_t){
        ordered_blocks,
        (size_t)ordered_count * sizeof(ordered_blocks[0])};
    ranges[count++] = (hios_ext4_memory_range_t){
        metadata_blocks,
        (size_t)metadata_count * sizeof(metadata_blocks[0])};
    ranges[count++] = (hios_ext4_memory_range_t){
        candidate_entries, candidate_bytes};
    ranges[count++] = (hios_ext4_memory_range_t){
        verified_entries, verified_bytes};
    ranges[count++] = (hios_ext4_memory_range_t){result, sizeof(*result)};

    for (uint32_t i = 0u; i < metadata_count; ++i) {
        if (metadata_blocks[i].block_bytes == NULL)
            return 0;
        ranges[count++] = (hios_ext4_memory_range_t){
            metadata_blocks[i].block_bytes, block_size};
    }
    for (uint32_t i = 0u; i < ordered_count; ++i) {
        if (ordered_blocks[i].block_bytes == NULL)
            return 0;
        ranges[count++] = (hios_ext4_memory_range_t){
            ordered_blocks[i].block_bytes, block_size};
    }

    for (size_t i = 0u; i < count; ++i) {
        if (ranges[i].bytes != 0u && ranges[i].address == NULL)
            return 0;
        for (size_t j = i + 1u; j < count; ++j) {
            if (ranges_overlap(ranges[i].address, ranges[i].bytes,
                               ranges[j].address, ranges[j].bytes))
                return 0;
        }
    }
    return 1;
}

hios_ext4_status_t hios_ext4_journal_commit_blocks(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const hios_ext4_write_block_t *ordered_blocks,uint32_t ordered_count,
    const hios_ext4_write_block_t *metadata_blocks,uint32_t metadata_count,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,uint32_t candidate_capacity,
    hios_jbd2_plan_entry_t *verified_entries,uint32_t verified_capacity,
    hios_ext4_write_result_t *result)
{
    /*
     * Validate the result range before initializing it. In particular, result
     * must not alias any metadata/ordered payload: clearing an aliased result
     * would silently mutate caller input before the transaction is validated.
     */
    if(volume==NULL||reader==NULL||write_fs_block==NULL||flush==NULL||
       write_context==NULL||workspace==NULL||candidate_entries==NULL||
       verified_entries==NULL||result==NULL||
       (ordered_count!=0u&&ordered_blocks==NULL)||
       (metadata_count!=0u&&metadata_blocks==NULL)||
       ordered_count>HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS||
       metadata_count==0u||metadata_count>HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES||
       candidate_capacity<metadata_count||verified_capacity<metadata_count||
       candidate_capacity>HIOS_JBD2_MAX_PLAN_ENTRIES||
       verified_capacity>HIOS_JBD2_MAX_PLAN_ENTRIES||
       volume->block_size!=1024u)
        return HIOS_EXT4_BAD_ARGUMENT;

    const uint32_t bs=volume->block_size;
    const size_t scan_bytes=(size_t)bs*2u;
    const size_t plan_bytes=(size_t)candidate_capacity*sizeof(candidate_entries[0]);
    const size_t verified_bytes=(size_t)verified_capacity*sizeof(verified_entries[0]);
    if(!hios_ext4_commit_buffers_disjoint(
        volume,reader,ordered_blocks,ordered_count,
        metadata_blocks,metadata_count,workspace,workspace_bytes,
        candidate_entries,candidate_capacity,
        verified_entries,verified_capacity,result,bs))
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(result,0,sizeof(*result));

    if(!same_volume(volume,&reader->volume)||reader->magic!=UINT32_C(0x484a5231)||
       reader->volume.recovery_required!=0u||volume->recovery_required!=0u||
       volume->feature_compat!=UINT32_C(0x0004)||
       volume->inode_size!=128u||volume->group_count==0u||
       volume->group_count>HIOS_EXT4_MAX_GROUPS)
        return HIOS_EXT4_BAD_ARGUMENT;

    if(workspace_bytes<(size_t)bs*4u||reader->workspace_bytes<(size_t)bs*2u)
        return HIOS_EXT4_BUFFER_TOO_SMALL;
    for(uint32_t i=0u;i<metadata_count;i++){
        if(metadata_blocks[i].block_bytes==NULL||
           metadata_blocks[i].target_block<volume->first_data_block||
           metadata_blocks[i].target_block>=volume->filesystem_block_count)
            return HIOS_EXT4_BAD_ARGUMENT;
        for(uint32_t j=0u;j<i;j++)
            if(metadata_blocks[i].target_block==metadata_blocks[j].target_block)
                return HIOS_EXT4_BAD_ARGUMENT;
        for(uint32_t j=0u;j<ordered_count;j++)
            if(metadata_blocks[i].target_block==ordered_blocks[j].target_block)
                return HIOS_EXT4_BAD_ARGUMENT;
    }
    for(uint32_t i=0u;i<ordered_count;i++){
        if(ordered_blocks[i].block_bytes==NULL)
            return HIOS_EXT4_BAD_ARGUMENT;
        for(uint32_t j=0u;j<i;j++)
            if(ordered_blocks[i].target_block==ordered_blocks[j].target_block)
                return HIOS_EXT4_BAD_ARGUMENT;
    }

    uint8_t *scan_workspace=(uint8_t *)workspace;
    uint8_t *scratch=(uint8_t *)workspace+scan_bytes;
    uint8_t *data_scratch=scratch+bs;
    if(ranges_overlap(scratch,(size_t)bs*2u,reader->workspace,
                      reader->workspace_bytes))
        return HIOS_EXT4_BAD_ARGUMENT;
    for(uint32_t i=0u;i<ordered_count;i++){
        hios_ext4_status_t free_status=validate_free_ordered_target(
            reader,ordered_blocks[i].target_block,data_scratch,bs);
        if(free_status!=HIOS_EXT4_OK)return free_status;
    }

    if(hios_ext4_journal_reader_read_block(
            reader,0u,scratch,bs)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    hios_jbd2_superblock_info_t jbd2;
    hios_jbd2_status_t jstatus=hios_jbd2_parse_superblock(
        scratch,bs,bs,reader->info.file_bytes,reader->info.filesystem_uuid,&jbd2);
    if(jstatus!=HIOS_JBD2_OK)return HIOS_EXT4_CORRUPT_METADATA;
    const uint32_t checksum_features=jbd2.feature_incompat&
        (HIOS_JBD2_INCOMPAT_CSUM_V2|HIOS_JBD2_INCOMPAT_CSUM_V3);
    if(jbd2.start_block!=0u||jbd2.checksum_verified==0u||
       checksum_features!=HIOS_JBD2_INCOMPAT_CSUM_V2||
       jbd2.feature_incompat!=(HIOS_JBD2_INCOMPAT_REVOKE|HIOS_JBD2_INCOMPAT_CSUM_V2)||
       jbd2.sequence==0u||jbd2.sequence==UINT32_MAX)
        return HIOS_EXT4_UNSUPPORTED;
    const uint32_t ring_capacity=jbd2.max_length_blocks-jbd2.first_log_block;
    if(metadata_count+2u>=ring_capacity)
        return HIOS_EXT4_UNSUPPORTED;

    /*
     * Check home-target allocation and journal self-aliasing before the
     * first on-disk side effect. An empty journal has s_start == 0; the
     * manifest validator accepts that state and uses first_log_block only
     * as a neutral ordering reference for these prospective targets.
     */
    memset(candidate_entries,0,plan_bytes);
    for(uint32_t i=0u;i<metadata_count;i++){
        candidate_entries[i].sequence=jbd2.sequence;
        candidate_entries[i].target_block=metadata_blocks[i].target_block;
        candidate_entries[i].journal_block=jbd2.first_log_block;
        candidate_entries[i].kind=HIOS_JBD2_PLAN_DATA;
        candidate_entries[i].disposition=HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
    }
    hios_ext4_status_t status=hios_ext4_journal_reader_validate_manifest_targets(
        reader,&jbd2,candidate_entries,metadata_count);
    if(status!=HIOS_EXT4_OK)return status;

    hios_jbd2_scan_request_t scan_request;
    memset(&scan_request,0,sizeof(scan_request));
    scan_request.superblock=&jbd2;
    scan_request.filesystem_block_count=(uint32_t)volume->filesystem_block_count;
    scan_request.max_scan_blocks=ring_capacity;
    scan_request.context=reader;
    scan_request.read_block=hios_ext4_journal_reader_read_block;
    scan_request.workspace=scan_workspace;
    scan_request.workspace_bytes=scan_bytes;
    hios_jbd2_scan_result_t scan_result;
    jstatus=hios_jbd2_scan_log(&scan_request,&scan_result);
    if(jstatus!=HIOS_JBD2_OK||scan_result.empty==0u||
       scan_result.reached_end==0u||scan_result.incomplete_tail!=0u||
       scan_result.scan_limit_reached!=0u)
        return HIOS_EXT4_NEEDS_RECOVERY;

    /* Publish RECOVER before any ordered-data or journal write. */
    status=make_superblock_recover(reader,scratch,bs,1);
    if(status!=HIOS_EXT4_OK)return status;
    volume->recovery_required=1u;
    reader->volume.recovery_required=1u;
    if(write_fs_block(write_context,EXT4_SB_BLOCK,scratch,bs)!=0||
       flush(write_context)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    ++result->durable_flushes;

    for(uint32_t i=0u;i<ordered_count;i++){
        if(write_fs_block(write_context,ordered_blocks[i].target_block,
                          ordered_blocks[i].block_bytes,bs)!=0)
            return HIOS_EXT4_BLOCK_ERROR;
        ++result->ordered_blocks_written;
    }
    if(flush(write_context)!=0)return HIOS_EXT4_BLOCK_ERROR;
    ++result->durable_flushes;

    /* Build one JBD2 descriptor with v2 16-bit DATA checksums. */
    memset(scratch,0,bs);
    write_be32(scratch,JBD2_MAGIC);
    write_be32(scratch+4u,JBD2_DESCRIPTOR);
    write_be32(scratch+8u,jbd2.sequence);
    uint32_t offset=JBD2_HEADER_BYTES;
    const uint32_t tail=bs-4u;
    const uint32_t seed=jbd2_crc_seed(jbd2.uuid);
    uint8_t sequence_bytes[4];
    write_be32(sequence_bytes,jbd2.sequence);
    for(uint32_t i=0u;i<metadata_count;i++){
        const uint8_t *source=metadata_blocks[i].block_bytes;
        uint32_t flags=0u;
        if(i!=0u)flags|=JBD2_TAG_SAME_UUID;
        if(i+1u==metadata_count)flags|=JBD2_TAG_LAST;
        if(read_be32(source)==JBD2_MAGIC)flags|=JBD2_TAG_ESCAPE;
        const uint32_t tag_bytes=offset;
        if(tag_bytes>tail||8u>tail-tag_bytes)
            return HIOS_EXT4_UNSUPPORTED;
        write_be32(scratch+offset,metadata_blocks[i].target_block);
        uint32_t crc=crc32c_update(seed,sequence_bytes,sizeof(sequence_bytes));
        if((flags&JBD2_TAG_ESCAPE)!=0u){
            memcpy(data_scratch,source,bs);
            memset(data_scratch,0,4u);
            crc=crc32c_update(crc,data_scratch,bs);
        }else{
            crc=crc32c_update(crc,source,bs);
        }
        write_be16(scratch+offset+4u,(uint16_t)crc);
        write_be16(scratch+offset+6u,(uint16_t)flags);
        offset+=8u;
        if(i==0u){
            if(offset>tail||16u>tail-offset)return HIOS_EXT4_UNSUPPORTED;
            memcpy(scratch+offset,jbd2.uuid,16u);
            offset+=16u;
        }
    }
    if(offset>tail)return HIOS_EXT4_UNSUPPORTED;
    write_be32(scratch+tail,crc32c_zero_word(seed,scratch,bs,tail));
    const uint32_t first_log=jbd2.first_log_block;
    if(write_mapped_journal_block(reader,write_fs_block,write_context,
            first_log,scratch,bs)!=0)
        return HIOS_EXT4_BLOCK_ERROR;

    uint32_t log_block=ring_next(&jbd2,first_log);
    for(uint32_t i=0u;i<metadata_count;i++){
        const uint8_t *source=metadata_blocks[i].block_bytes;
        if((metadata_blocks[i].target_block==EXT4_SB_BLOCK)&&
           ((read_le32(source+EXT4_SB_INCOMPAT_OFFSET)&EXT4_RECOVER)==0u))
            return HIOS_EXT4_CORRUPT_METADATA;
        if(read_be32(source)==JBD2_MAGIC){
            memcpy(data_scratch,source,bs);
            memset(data_scratch,0,4u);
            source=data_scratch;
        }
        if(write_mapped_journal_block(reader,write_fs_block,write_context,
                log_block,source,bs)!=0)
            return HIOS_EXT4_BLOCK_ERROR;
        log_block=ring_next(&jbd2,log_block);
    }
    memset(scratch,0,bs);
    write_be32(scratch,JBD2_MAGIC);
    write_be32(scratch+4u,JBD2_COMMIT);
    write_be32(scratch+8u,jbd2.sequence);
    write_be32(scratch+JBD2_COMMIT_CSUM_OFFSET,
               crc32c_zero_word(seed,scratch,bs,JBD2_COMMIT_CSUM_OFFSET));
    if(write_mapped_journal_block(reader,write_fs_block,write_context,
            log_block,scratch,bs)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    if(flush(write_context)!=0)return HIOS_EXT4_BLOCK_ERROR;
    ++result->durable_flushes;

    /* Publish s_start only after the complete transaction is durable. */
    if(hios_ext4_journal_reader_read_block(reader,0u,scratch,bs)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    write_be32(scratch+0x1cu,first_log);
    const uint32_t head=ring_next(&jbd2,log_block);
    write_be32(scratch+0x58u,head);
    write_be32(scratch+HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,0u);
    /* JBD2 superblock CRC uses the unseeded CRC32C initial value;
       UUID-derived seed is reserved for descriptor/data/commit records. */
    write_be32(scratch+HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
        crc32c_zero_word(UINT32_MAX,scratch,HIOS_JBD2_SUPERBLOCK_BYTES,
                         HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET));
    hios_jbd2_superblock_info_t active_jbd2;
    jstatus=hios_jbd2_parse_superblock(
        scratch,bs,bs,reader->info.file_bytes,reader->info.filesystem_uuid,
        &active_jbd2);
    if(jstatus!=HIOS_JBD2_OK||active_jbd2.start_block!=first_log||
       active_jbd2.sequence!=jbd2.sequence)
        return HIOS_EXT4_CORRUPT_METADATA;
    if(write_mapped_journal_block(reader,write_fs_block,write_context,
            0u,scratch,bs)!=0||flush(write_context)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    ++result->durable_flushes;

    /* Independently scan and rebuild the candidate manifest from the image. */
    memset(&scan_result,0,sizeof(scan_result));
    memset(candidate_entries,0,plan_bytes);
    scan_request.superblock=&active_jbd2;
    scan_request.plan_entries=candidate_entries;
    scan_request.plan_capacity=candidate_capacity;
    scan_request.validate_data_target=hios_ext4_journal_reader_validate_data_target;
    jstatus=hios_jbd2_scan_log(&scan_request,&scan_result);
    if(jstatus!=HIOS_JBD2_OK||scan_result.plan_entry_count!=metadata_count||
       scan_result.plan_complete==0u||scan_result.reached_end==0u||
       scan_result.incomplete_tail!=0u||scan_result.scan_limit_reached!=0u)
        return HIOS_EXT4_CORRUPT_METADATA;

    hios_ext4_recovery_snapshot_t summary;
    memset(&summary,0,sizeof(summary));
    status=hios_ext4_journal_reader_build_recovery_snapshot(
        reader,ring_capacity,scan_workspace,scan_bytes,
        candidate_entries,scan_result.plan_entry_count,
        verified_entries,verified_capacity,&summary);
    if(status!=HIOS_EXT4_OK||summary.entry_count!=metadata_count||
       summary.empty!=0u)
        return status==HIOS_EXT4_OK?HIOS_EXT4_CORRUPT_METADATA:status;

    /* Checkpoint only the fresh, revalidated manifest, never caller arrays. */
    for(uint32_t i=0u;i<summary.entry_count;i++){
        const hios_jbd2_plan_entry_t *entry=&verified_entries[i];
        if(entry->kind!=HIOS_JBD2_PLAN_DATA||
           entry->disposition!=HIOS_JBD2_PLAN_DISPOSITION_ACTIVE)
            continue;
        if(hios_ext4_journal_reader_read_block(
                reader,entry->journal_block,data_scratch,bs)!=0)
            return HIOS_EXT4_BLOCK_ERROR;
        if((entry->tag_flags&JBD2_TAG_ESCAPE)!=0u){
            if(read_be32(data_scratch)!=0u)return HIOS_EXT4_CORRUPT_METADATA;
            write_be32(data_scratch,JBD2_MAGIC);
        }
        if(write_fs_block(write_context,entry->target_block,data_scratch,bs)!=0)
            return HIOS_EXT4_BLOCK_ERROR;
        ++result->metadata_blocks_checkpointed;
    }
    if(flush(write_context)!=0)return HIOS_EXT4_BLOCK_ERROR;
    ++result->durable_flushes;

    if(hios_ext4_journal_reader_read_block(reader,0u,scratch,bs)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    hios_jbd2_superblock_info_t empty_jbd2;
    jstatus=hios_jbd2_mark_empty_after_replay(
        scratch,bs,bs,reader->info.file_bytes,reader->info.filesystem_uuid,
        summary.last_committed_sequence+1u,&empty_jbd2);
    if(jstatus!=HIOS_JBD2_OK||
       write_mapped_journal_block(reader,write_fs_block,write_context,
                                  0u,scratch,bs)!=0||
       flush(write_context)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    ++result->durable_flushes;

    status=make_superblock_recover(reader,scratch,bs,0);
    if(status!=HIOS_EXT4_OK||
       write_fs_block(write_context,EXT4_SB_BLOCK,scratch,bs)!=0||
       flush(write_context)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    ++result->durable_flushes;
    volume->recovery_required=0u;
    reader->volume.recovery_required=0u;

    result->metadata_blocks_journaled=metadata_count;
    result->transaction_sequence=summary.last_committed_sequence;
    return HIOS_EXT4_OK;
}

static uint32_t align4(uint32_t value)
{return (value+3u)&~UINT32_C(3);}
static uint64_t ceil_div_u64_local(uint64_t n,uint64_t d)
{return n/d+(n%d!=0u);}

static void make_new_extent_inode(
    uint8_t *raw,uint32_t size,uint32_t physical,uint16_t block_count)
{
    memset(raw,0,128u);
    write_le16(raw,EXT4_MODE_REGULAR);
    write_le32(raw+4u,size);
    write_le16(raw+26u,1u);
    write_le32(raw+28u,(uint32_t)block_count*2u);
    write_le32(raw+32u,EXT4_INODE_EXTENTS);
    write_le32(raw+100u,1u);
    write_le16(raw+40u,EXT4_EXTENT_MAGIC);
    write_le16(raw+42u,1u);
    write_le16(raw+44u,4u);
    write_le16(raw+46u,0u);
    write_le32(raw+52u,0u);
    write_le16(raw+56u,block_count);
    write_le16(raw+58u,0u);
    write_le32(raw+60u,physical);
}

static hios_ext4_status_t add_root_dirent(
    uint8_t *directory,uint32_t block_size,uint32_t inode,
    const char *name,size_t name_length,uint8_t file_type)
{
    const uint32_t needed=align4(8u+(uint32_t)name_length);
    uint32_t offset=0u;
    while(offset<block_size){
        if(block_size-offset<8u)return HIOS_EXT4_CORRUPT_METADATA;
        uint8_t *entry=directory+offset;
        const uint32_t old_inode=read_le32(entry);
        const uint16_t rec_len=read_le16(entry+4u);
        const uint8_t old_name_len=entry[6];
        if(rec_len<8u||(rec_len&3u)!=0u||rec_len>block_size-offset||
           old_name_len>rec_len-8u)
            return HIOS_EXT4_CORRUPT_METADATA;
        if(old_inode==0u&&rec_len>=needed){
            write_le32(entry,inode);
            entry[6]=(uint8_t)name_length;
            entry[7]=file_type;
            memcpy(entry+8u,name,name_length);
            memset(entry+8u+name_length,0,rec_len-8u-(uint32_t)name_length);
            return HIOS_EXT4_OK;
        }
        const uint32_t minimum=align4(8u+old_name_len);
        if(old_inode!=0u&&rec_len>=minimum&&rec_len-minimum>=needed){
            const uint32_t remainder=rec_len-minimum;
            write_le16(entry+4u,(uint16_t)minimum);
            uint8_t *created=entry+minimum;
            memset(created,0,remainder);
            write_le32(created,inode);
            write_le16(created+4u,(uint16_t)remainder);
            created[6]=(uint8_t)name_length;
            created[7]=file_type;
            memcpy(created+8u,name,name_length);
            return HIOS_EXT4_OK;
        }
        offset+=rec_len;
    }
    return HIOS_EXT4_NO_SPACE;
}

static void make_new_directory_inode(uint8_t *raw,uint32_t physical)
{
    memset(raw,0,128u);
    write_le16(raw,EXT4_MODE_DIRECTORY);
    write_le32(raw+4u,1024u);
    write_le16(raw+26u,2u);
    write_le32(raw+28u,2u);
    write_le32(raw+32u,EXT4_INODE_EXTENTS);
    write_le32(raw+100u,1u);
    write_le16(raw+40u,EXT4_EXTENT_MAGIC);
    write_le16(raw+42u,1u);
    write_le16(raw+44u,4u);
    write_le16(raw+46u,0u);
    write_le32(raw+52u,0u);
    write_le16(raw+56u,1u);
    write_le16(raw+58u,0u);
    write_le32(raw+60u,physical);
}

static void make_directory_block(uint8_t *block,uint32_t block_size,
                                 uint32_t inode,uint32_t parent_inode)
{
    memset(block,0,block_size);
    write_le32(block,inode);
    write_le16(block+4u,12u);
    block[6]=1u;
    block[7]=EXT4_DIRENT_TYPE_DIRECTORY;
    block[8]='.';
    write_le32(block+12u,parent_inode);
    write_le16(block+16u,(uint16_t)(block_size-12u));
    block[18]=2u;
    block[19]=EXT4_DIRENT_TYPE_DIRECTORY;
    block[20]='.';
    block[21]='.';
}

static hios_ext4_status_t remove_root_dirent(
    uint8_t *directory,uint32_t block_size,uint32_t inode,
    const char *name,size_t name_length,uint8_t expected_type)
{
    uint32_t found=UINT32_MAX;
    uint32_t offset=0u;
    while(offset<block_size){
        if(block_size-offset<8u)return HIOS_EXT4_CORRUPT_METADATA;
        uint8_t *entry=directory+offset;
        const uint32_t entry_inode=read_le32(entry);
        const uint16_t rec_len=read_le16(entry+4u);
        const uint8_t entry_name_len=entry[6];
        if(rec_len<8u||(rec_len&3u)!=0u||rec_len>block_size-offset||
           entry_name_len>rec_len-8u)
            return HIOS_EXT4_CORRUPT_METADATA;
        if(entry_inode==inode&&entry_name_len==name_length&&
           entry[7]==expected_type&&
           memcmp(entry+8u,name,name_length)==0){
            if(found!=UINT32_MAX)return HIOS_EXT4_CORRUPT_METADATA;
            found=offset;
        }
        offset+=rec_len;
    }
    if(offset!=block_size||found==UINT32_MAX)
        return HIOS_EXT4_CORRUPT_METADATA;
    const uint16_t rec_len=read_le16(directory+found+4u);
    memset(directory+found,0,rec_len);
    write_le16(directory+found+4u,rec_len);
    return HIOS_EXT4_OK;
}

static hios_ext4_status_t hios_ext4_parent_directory_block(
    const hios_ext4_volume_t *volume, hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number, void *workspace, size_t workspace_bytes,
    uint32_t *directory_block_out);
static int valid_ext4_component_name(const char *name, size_t length);


hios_ext4_status_t hios_ext4_create_file_at(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,size_t name_length,const void *data,size_t data_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t *inode_number_out,hios_ext4_write_result_t *result)
{
    if(volume==NULL||reader==NULL||parent_inode_number==0u||name==NULL||data==NULL||
       name_length==0u||name_length>255u||data_length==0u||
       write_fs_block==NULL||flush==NULL||write_context==NULL||
       workspace==NULL||candidate_entries==NULL||verified_entries==NULL||
       inode_number_out==NULL||result==NULL||
       !same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;
    if(!valid_ext4_component_name(name,name_length))
        return HIOS_EXT4_BAD_ARGUMENT;
    if(!hios_ext4_writer_buffers_disjoint(
        volume,reader,workspace,(size_t)volume->block_size*16u,
        candidate_entries,verified_entries,name,name_length,data,data_length,
        NULL,0u,result,inode_number_out,sizeof(*inode_number_out)))
        return HIOS_EXT4_BAD_ARGUMENT;
    *inode_number_out=0u;
    memset(result,0,sizeof(*result));
    const uint32_t bs=volume->block_size;
    if(bs!=1024u||data_length>(size_t)bs*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS||workspace_bytes<(size_t)bs*16u||
       volume->group_count==0u||volume->group_count>HIOS_EXT4_MAX_GROUPS||
       volume->inode_size!=128u||
       volume->feature_compat!=UINT32_C(0x0004)||
       volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_UNSUPPORTED;
    const size_t plans_bytes=HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES*
        sizeof(candidate_entries[0]);
    if(ranges_overlap(workspace,(size_t)bs*16u,reader,sizeof(*reader))||
       ranges_overlap(workspace,(size_t)bs*16u,reader->workspace,reader->workspace_bytes)||
       ranges_overlap(candidate_entries,plans_bytes,verified_entries,plans_bytes)||
       ranges_overlap(candidate_entries,plans_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(verified_entries,plans_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(data,data_length,workspace,(size_t)bs*16u)||
       ranges_overlap(name,name_length,workspace,(size_t)bs*16u))
        return HIOS_EXT4_BAD_ARGUMENT;

    uint32_t parent_dir_block=0u;
    hios_ext4_status_t parent_status=hios_ext4_parent_directory_block(
        volume,reader,parent_inode_number,workspace,(size_t)bs*2u,&parent_dir_block);
    if(parent_status!=HIOS_EXT4_OK)return parent_status;

    uint32_t existing_inode=0u;
    hios_ext4_status_t lookup=hios_ext4_lookup(
        volume,parent_inode_number,name,name_length,&existing_inode,
        workspace,(size_t)bs*2u);
    if(lookup==HIOS_EXT4_OK)return HIOS_EXT4_ALREADY_EXISTS;
    if(lookup!=HIOS_EXT4_NOT_FOUND)return lookup;

    const uint32_t required_blocks=(uint32_t)ceil_div_u64_local(data_length,bs);
    if(required_blocks==0u||required_blocks>HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS)
        return HIOS_EXT4_UNSUPPORTED;
    hios_ext4_group_info_t group;
    uint32_t allocation_group=UINT32_MAX;
    uint32_t block_bit=UINT32_MAX;
    uint32_t inode_bit=UINT32_MAX;
    hios_ext4_status_t status=HIOS_EXT4_NO_SPACE;
    uint8_t *updates=(uint8_t *)workspace+(size_t)bs*2u;
    uint8_t *block_bitmap=updates;
    uint8_t *inode_bitmap=updates+bs;
    uint8_t *inode_table=updates+(size_t)bs*2u;
    uint8_t *directory=updates+(size_t)bs*3u;
    uint8_t *group_desc=updates+(size_t)bs*4u;
    uint8_t *super=updates+(size_t)bs*5u;
    uint8_t *ordered_data=(uint8_t *)workspace+(size_t)bs*8u;
    void *transaction_workspace=(uint8_t *)workspace+(size_t)bs*12u;

    if(volume->free_block_count==0u||volume->free_inode_count==0u)
        return HIOS_EXT4_NO_SPACE;

    /*
     * Keep each new file's inode and data block in the same block group.
     * This keeps the transaction bounded to one block bitmap, one inode
     * bitmap, one inode table, and one group descriptor even for multi-group
     * filesystems. The parent directory remains in group zero.
     */
    for(uint32_t candidate_group=0u;
        candidate_group<volume->group_count;candidate_group++){
        status=hios_ext4_group_audit(
            volume,candidate_group,workspace,(size_t)bs,&group);
        if(status!=HIOS_EXT4_OK)return status;
        if(group.free_blocks_count==0u||group.free_inodes_count==0u)
            continue;
        status=hios_ext4_journal_reader_read_filesystem_block(
            reader,group.block_bitmap_block,block_bitmap,bs);
        if(status!=HIOS_EXT4_OK)return status;
        status=hios_ext4_journal_reader_read_filesystem_block(
            reader,group.inode_bitmap_block,inode_bitmap,bs);
        if(status!=HIOS_EXT4_OK)return status;
        block_bit=UINT32_MAX;
        uint32_t free_run=0u;
        for(uint32_t bit=0u;bit<group.blocks_in_group;bit++){
            if(!bitmap_bit(block_bitmap,bit)){
                if(free_run==0u)block_bit=bit;
                ++free_run;
                if(free_run==required_blocks)break;
            }else{
                free_run=0u;
                block_bit=UINT32_MAX;
            }
        }
        if(free_run<required_blocks)block_bit=UINT32_MAX;
        inode_bit=UINT32_MAX;
        const uint32_t first_inode_bit=candidate_group==0u
            ? EXT4_FIRST_NON_RESERVED_INODE-1u : 0u;
        for(uint32_t bit=first_inode_bit;bit<group.inodes_in_group;bit++)
            if(!bitmap_bit(inode_bitmap,bit)){inode_bit=bit;break;}
        if(block_bit!=UINT32_MAX&&inode_bit!=UINT32_MAX){
            allocation_group=candidate_group;
            break;
        }
    }
    if(allocation_group==UINT32_MAX)return HIOS_EXT4_NO_SPACE;

    const uint64_t block64=(uint64_t)volume->first_data_block+
        (uint64_t)allocation_group*volume->blocks_per_group+block_bit;
    if(block64>=volume->filesystem_block_count||block64>UINT32_MAX)
        return HIOS_EXT4_CORRUPT_METADATA;
    const uint32_t new_block=(uint32_t)block64;
    const uint64_t inode_number64=(uint64_t)allocation_group*
        volume->inodes_per_group+inode_bit+1u;
    if(inode_number64>volume->inode_count||inode_number64>UINT32_MAX)
        return HIOS_EXT4_CORRUPT_METADATA;
    const uint32_t new_inode=(uint32_t)inode_number64;

    const uint64_t new_inode_byte=(uint64_t)inode_bit*volume->inode_size;
    const uint32_t inode_table_offset=(uint32_t)(new_inode_byte/bs);
    const uint32_t inode_byte_offset=(uint32_t)(new_inode_byte%bs);
    const uint32_t inode_table_block=group.inode_table_block+inode_table_offset;
    if(inode_table_offset>=ceil_div_u64_local(
        (uint64_t)volume->inodes_per_group*volume->inode_size,bs))
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t gd_byte_offset=(uint64_t)allocation_group*32u;
    const uint32_t gd_block=volume->gdt_start_block+
        (uint32_t)(gd_byte_offset/bs);
    const uint32_t gd_offset=(uint32_t)(gd_byte_offset%bs);
    const uint32_t sb_block=EXT4_SB_BLOCK;

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,inode_table_block,inode_table,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,parent_dir_block,directory,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,gd_block,group_desc,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,sb_block,super,bs);
    if(status!=HIOS_EXT4_OK)return status;

    if(read_le16(super+0x38u)!=EXT4_MAGIC||
       (read_le32(super+EXT4_SB_INCOMPAT_OFFSET)&EXT4_RECOVER)!=0u||
       read_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET)!=volume->free_block_count||
       read_le32(super+EXT4_SB_FREE_INODES_OFFSET)!=volume->free_inode_count)
        return HIOS_EXT4_CORRUPT_METADATA;

    for(uint32_t block_index=0u;block_index<required_blocks;block_index++)
        set_bitmap_bit(block_bitmap,block_bit+block_index);
    set_bitmap_bit(inode_bitmap,inode_bit);
    make_new_extent_inode(inode_table+inode_byte_offset,
                          (uint32_t)data_length,new_block,
                          (uint16_t)required_blocks);

    status=add_root_dirent(directory,bs,new_inode,name,name_length,EXT4_DIRENT_TYPE_REGULAR);
    if(status!=HIOS_EXT4_OK)return status;

    const uint32_t gd_free_blocks=read_le16(group_desc+gd_offset+EXT4_GD_FREE_BLOCKS_OFFSET);
    const uint32_t gd_free_inodes=read_le16(group_desc+gd_offset+EXT4_GD_FREE_INODES_OFFSET);
    if(gd_free_blocks<required_blocks||gd_free_inodes==0u||
       volume->free_block_count<required_blocks||volume->free_inode_count==0u)
        return HIOS_EXT4_CORRUPT_METADATA;
    write_le16(group_desc+gd_offset+EXT4_GD_FREE_BLOCKS_OFFSET,
               (uint16_t)(gd_free_blocks-required_blocks));
    write_le16(group_desc+gd_offset+EXT4_GD_FREE_INODES_OFFSET,
               (uint16_t)(gd_free_inodes-1u));
    write_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET,
               volume->free_block_count-required_blocks);
    write_le32(super+EXT4_SB_FREE_INODES_OFFSET,
               volume->free_inode_count-1u);
    write_le32(super+EXT4_SB_INCOMPAT_OFFSET,
        read_le32(super+EXT4_SB_INCOMPAT_OFFSET)|EXT4_RECOVER);
    memset(ordered_data,0,(size_t)bs*required_blocks);
    memcpy(ordered_data,data,data_length);
    hios_ext4_write_block_t ordered[HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS];
    memset(ordered,0,sizeof(ordered));
    for(uint32_t block_index=0u;block_index<required_blocks;block_index++){
        ordered[block_index].target_block=new_block+block_index;
        ordered[block_index].block_bytes=ordered_data+(size_t)block_index*bs;
    }
    const hios_ext4_write_block_t metadata[6]={
        {group.block_bitmap_block,block_bitmap},
        {group.inode_bitmap_block,inode_bitmap},
        {inode_table_block,inode_table},
        {parent_dir_block,directory},
        {gd_block,group_desc},
        {sb_block,super}
    };
    status=hios_ext4_journal_commit_blocks(
        volume,reader,ordered,required_blocks,metadata,6u,
        write_fs_block,flush,write_context,
        transaction_workspace,(size_t)bs*4u,
        candidate_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        verified_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,result);
    if(status!=HIOS_EXT4_OK)return status;

    volume->free_block_count-=required_blocks;
    --volume->free_inode_count;
    reader->volume.free_block_count=volume->free_block_count;
    reader->volume.free_inode_count=volume->free_inode_count;

    *inode_number_out=new_inode;
    return HIOS_EXT4_OK;
}


hios_ext4_status_t hios_ext4_create_file(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const char *name,size_t name_length,const void *data,size_t data_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t *inode_number_out,hios_ext4_write_result_t *result)
{
    return hios_ext4_create_file_at(
        volume,reader,EXT4_ROOT_INODE,name,name_length,data,data_length,
        write_fs_block,flush,write_context,workspace,workspace_bytes,
        candidate_entries,verified_entries,inode_number_out,result);
}


static void clear_bitmap_bit(uint8_t *bits,uint32_t bit)
{
    bits[bit/8u]&=(uint8_t)~(1u<<(bit%8u));
}

static int valid_ext4_component_name(const char *name,size_t length)
{
    if(name==NULL||length==0u||length>255u||
       (length==1u&&name[0]=='.')||
       (length==2u&&name[0]=='.'&&name[1]=='.'))
        return 0;
    for(size_t i=0u;i<length;i++)
        if(name[i]=='\0'||name[i]=='/')return 0;
    return 1;
}


static hios_ext4_status_t hios_ext4_parent_directory_block(
    const hios_ext4_volume_t *volume, hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number, void *workspace, size_t workspace_bytes,
    uint32_t *directory_block_out)
{
    if (directory_block_out != NULL) *directory_block_out = 0u;
    if (volume == NULL || reader == NULL || workspace == NULL ||
        directory_block_out == NULL || parent_inode_number == 0u ||
        parent_inode_number > volume->inodes_per_group ||
        !same_volume(volume,&reader->volume))
        return HIOS_EXT4_UNSUPPORTED;
    const uint32_t bs = volume->block_size;
    if (workspace_bytes < (size_t)bs * 2u || bs != 1024u)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    hios_ext4_inode_t parent;
    hios_ext4_status_t status = hios_ext4_inode_read(
        volume, parent_inode_number, workspace, workspace_bytes, &parent);
    if (status != HIOS_EXT4_OK) return status;
    if ((parent.mode & UINT16_C(0xf000)) !=
            (EXT4_MODE_DIRECTORY & UINT16_C(0xf000)))
        return HIOS_EXT4_NOT_DIRECTORY;
    if (parent.size != bs || parent.links_count < 2u ||
        parent.blocks_512 != 2u || parent.flags != EXT4_INODE_EXTENTS)
        return HIOS_EXT4_UNSUPPORTED;

    const uint8_t *extent = parent.extent_root;
    if (read_le16(extent) != EXT4_EXTENT_MAGIC ||
        read_le16(extent + 2u) != 1u || read_le16(extent + 6u) != 0u ||
        read_le32(extent + 12u) != 0u || read_le16(extent + 16u) != 1u ||
        read_le16(extent + 18u) != 0u)
        return HIOS_EXT4_UNSUPPORTED;

    int hole = 1;
    uint32_t block = 0u;
    status = hios_ext4_inode_map_block(
        volume, parent_inode_number, 0u, workspace, workspace_bytes,
        &block, &hole);
    if (status != HIOS_EXT4_OK) return status;
    if (hole || block < volume->first_data_block ||
        block >= volume->filesystem_block_count ||
        (block - volume->first_data_block) / volume->blocks_per_group != 0u)
        return HIOS_EXT4_CORRUPT_METADATA;

    hios_ext4_group_info_t group;
    status = hios_ext4_group_audit(volume,0u,workspace,bs,&group);
    if(status!=HIOS_EXT4_OK)return status;
    status = hios_ext4_journal_reader_read_filesystem_block(
        reader,group.block_bitmap_block,workspace,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status = hios_ext4_journal_reader_read_filesystem_block(
        reader,group.inode_bitmap_block,(uint8_t *)workspace+bs,bs);
    if(status!=HIOS_EXT4_OK)return status;

    const uint32_t block_bit = block - volume->first_data_block;
    const uint32_t inode_bit = parent_inode_number - 1u;
    if(block_bit>=group.blocks_in_group||inode_bit>=group.inodes_in_group||
       !bitmap_bit((const uint8_t *)workspace,block_bit)||
       !bitmap_bit((const uint8_t *)workspace+bs,inode_bit))
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint32_t inode_table_blocks=(uint32_t)ceil_div_u64_local(
        (uint64_t)volume->inodes_per_group*volume->inode_size,bs);
    const uint32_t gdt_blocks=(uint32_t)ceil_div_u64_local(
        (uint64_t)volume->group_count*32u,bs);
    if(block==EXT4_SB_BLOCK||
       block==group.block_bitmap_block||
       block==group.inode_bitmap_block||
       (block>=group.inode_table_block&&
        block-group.inode_table_block<inode_table_blocks)||
       (block>=volume->gdt_start_block&&
        block-volume->gdt_start_block<gdt_blocks))
        return HIOS_EXT4_CORRUPT_METADATA;

    *directory_block_out = block;
    return HIOS_EXT4_OK;
}


hios_ext4_status_t hios_ext4_overwrite_file_at(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,size_t name_length,const void *data,size_t data_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    if(volume==NULL||reader==NULL||parent_inode_number==0u||!valid_ext4_component_name(name,name_length)||
       (data==NULL&&data_length!=0u)||write_fs_block==NULL||flush==NULL||
       write_context==NULL||workspace==NULL||candidate_entries==NULL||
       verified_entries==NULL||result==NULL||
       !same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;

    if(!hios_ext4_writer_buffers_disjoint(
        volume,reader,workspace,(size_t)volume->block_size*16u,
        candidate_entries,verified_entries,name,name_length,data,data_length,
        NULL,0u,result,NULL,0u))
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(result,0,sizeof(*result));
    const uint32_t bs=volume->block_size;
    if(bs!=1024u||data_length>(size_t)bs*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS||
       workspace_bytes<(size_t)bs*16u||
       volume->group_count==0u||volume->group_count>HIOS_EXT4_MAX_GROUPS||
       volume->inode_size!=128u||volume->feature_compat!=UINT32_C(0x0004)||
       volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_UNSUPPORTED;

    const size_t plan_bytes=HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES*
        sizeof(candidate_entries[0]);
    if(ranges_overlap(workspace,(size_t)bs*16u,reader,sizeof(*reader))||
       ranges_overlap(workspace,(size_t)bs*16u,reader->workspace,
                      reader->workspace_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,verified_entries,plan_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(verified_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(data,data_length,workspace,(size_t)bs*16u)||
       ranges_overlap(name,name_length,workspace,(size_t)bs*16u))
        return HIOS_EXT4_BAD_ARGUMENT;

    const uint32_t new_block_count=(uint32_t)ceil_div_u64_local(data_length,bs);
    if(new_block_count>HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS)
        return HIOS_EXT4_UNSUPPORTED;

    uint32_t parent_dir_block=0u;
    hios_ext4_status_t status=hios_ext4_parent_directory_block(
        volume,reader,parent_inode_number,workspace,(size_t)bs*2u,&parent_dir_block);
    if(status!=HIOS_EXT4_OK)return status;
    uint32_t inode_number=0u;
    status=hios_ext4_lookup(
        volume,parent_inode_number,name,name_length,&inode_number,
        workspace,(size_t)bs*2u);
    if(status!=HIOS_EXT4_OK)return status;
    if(inode_number<EXT4_FIRST_NON_RESERVED_INODE||
       inode_number>volume->inode_count)
        return HIOS_EXT4_UNSUPPORTED;

    const uint32_t group_number=(inode_number-1u)/volume->inodes_per_group;
    const uint32_t inode_bit=(inode_number-1u)%volume->inodes_per_group;
    if(group_number>=volume->group_count)
        return HIOS_EXT4_CORRUPT_METADATA;

    hios_ext4_inode_t inode;
    status=hios_ext4_inode_read(
        volume,inode_number,workspace,(size_t)bs*2u,&inode);
    if(status!=HIOS_EXT4_OK)return status;
    if((inode.mode&UINT16_C(0xf000))!=(EXT4_MODE_REGULAR&UINT16_C(0xf000))||
       inode.size>(uint64_t)bs*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS||
       inode.links_count!=1u||
       inode.blocks_512>(uint32_t)HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS*2u||
       (inode.blocks_512%2u)!=0u||inode.flags!=EXT4_INODE_EXTENTS)
        return HIOS_EXT4_UNSUPPORTED;

    const uint32_t old_block_count=inode.blocks_512/2u;
    uint32_t old_block=0u;
    if(old_block_count==0u){
        if(inode.size!=0u)return HIOS_EXT4_CORRUPT_METADATA;
        for(size_t i=0u;i<sizeof(inode.extent_root);i++)
            if(inode.extent_root[i]!=0u)return HIOS_EXT4_CORRUPT_METADATA;
    }else{
        const uint8_t *extent=inode.extent_root;
        if(inode.size==0u||read_le16(extent)!=EXT4_EXTENT_MAGIC||
           read_le16(extent+2u)!=1u||read_le16(extent+6u)!=0u||
           read_le32(extent+12u)!=0u||
           read_le16(extent+16u)!=old_block_count||
           read_le16(extent+18u)!=0u||
           inode.size<((uint64_t)old_block_count-1u)*bs+1u||
           inode.size>(uint64_t)old_block_count*bs)
            return HIOS_EXT4_UNSUPPORTED;

        int old_hole=1;
        status=hios_ext4_inode_map_block(
            volume,inode_number,0u,workspace,(size_t)bs*2u,
            &old_block,&old_hole);
        if(status!=HIOS_EXT4_OK)return status;
        if(old_hole||old_block<volume->first_data_block||
           old_block>=volume->filesystem_block_count||
           old_block_count>volume->filesystem_block_count-old_block)
            return HIOS_EXT4_CORRUPT_METADATA;
        const uint32_t old_group=(old_block-volume->first_data_block)/
            volume->blocks_per_group;
        if(old_group!=group_number)
            return HIOS_EXT4_UNSUPPORTED;
        uint32_t mapped_block=0u;
        for(uint32_t index=1u;index<old_block_count;index++){
            int is_hole=1;
            status=hios_ext4_inode_map_block(
                volume,inode_number,index,workspace,(size_t)bs*2u,
                &mapped_block,&is_hole);
            if(status!=HIOS_EXT4_OK)return status;
            if(is_hole||mapped_block!=old_block+index)
                return HIOS_EXT4_UNSUPPORTED;
        }
    }

    hios_ext4_group_info_t group;
    status=hios_ext4_group_audit(
        volume,group_number,workspace,(size_t)bs,&group);
    if(status!=HIOS_EXT4_OK)return status;

    const uint32_t old_bit=old_block_count==0u?0u:
        old_block-volume->first_data_block-
        group_number*volume->blocks_per_group;
    if(old_block_count!=0u&&
       (old_bit>=group.blocks_in_group||
        old_block_count>group.blocks_in_group-old_bit))
        return HIOS_EXT4_CORRUPT_METADATA;

    uint8_t *updates=(uint8_t *)workspace+(size_t)bs*2u;
    uint8_t *block_bitmap=updates;
    uint8_t *inode_table=updates+bs;
    uint8_t *group_desc=updates+(size_t)bs*2u;
    uint8_t *super=updates+(size_t)bs*3u;
    uint8_t *ordered_data=(uint8_t *)workspace+(size_t)bs*8u;
    void *transaction_workspace=(uint8_t *)workspace+(size_t)bs*12u;

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,group.block_bitmap_block,block_bitmap,bs);
    if(status!=HIOS_EXT4_OK)return status;
    for(uint32_t index=0u;index<old_block_count;index++)
        if(!bitmap_bit(block_bitmap,old_bit+index))
            return HIOS_EXT4_CORRUPT_METADATA;

    uint32_t new_bit=0u;
    uint32_t new_block=0u;
    if(new_block_count!=0u){
        uint32_t free_run=0u;
        for(uint32_t bit=0u;bit<group.blocks_in_group;bit++){
            if(!bitmap_bit(block_bitmap,bit)){
                if(free_run==0u)new_bit=bit;
                ++free_run;
                if(free_run==new_block_count)break;
            }else{
                free_run=0u;
                new_bit=0u;
            }
        }
        if(free_run<new_block_count)
            return HIOS_EXT4_NO_SPACE;

        const uint64_t new_block64=(uint64_t)volume->first_data_block+
            (uint64_t)group_number*volume->blocks_per_group+new_bit;
        if(new_block64>=volume->filesystem_block_count||
           new_block_count>volume->filesystem_block_count-new_block64||
           new_block64>UINT32_MAX)
            return HIOS_EXT4_CORRUPT_METADATA;
        new_block=(uint32_t)new_block64;
    }

    const uint64_t inode_byte=(uint64_t)inode_bit*volume->inode_size;
    const uint32_t inode_table_offset=(uint32_t)(inode_byte/bs);
    const uint32_t inode_byte_offset=(uint32_t)(inode_byte%bs);
    if(inode_table_offset>=ceil_div_u64_local(
        (uint64_t)volume->inodes_per_group*volume->inode_size,bs))
        return HIOS_EXT4_CORRUPT_METADATA;
    const uint32_t inode_table_block=group.inode_table_block+inode_table_offset;
    const uint64_t gd_byte_offset=(uint64_t)group_number*32u;
    const uint32_t gd_block=volume->gdt_start_block+
        (uint32_t)(gd_byte_offset/bs);
    const uint32_t gd_offset=(uint32_t)(gd_byte_offset%bs);

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,inode_table_block,inode_table,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,gd_block,group_desc,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,EXT4_SB_BLOCK,super,bs);
    if(status!=HIOS_EXT4_OK)return status;

    const uint32_t gd_free_blocks=read_le16(
        group_desc+gd_offset+EXT4_GD_FREE_BLOCKS_OFFSET);
    const uint32_t gd_free_inodes=read_le16(
        group_desc+gd_offset+EXT4_GD_FREE_INODES_OFFSET);
    const uint32_t sb_free_blocks=read_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET);
    const uint32_t sb_free_inodes=read_le32(super+EXT4_SB_FREE_INODES_OFFSET);
    if(read_le16(super+0x38u)!=EXT4_MAGIC||
       (read_le32(super+EXT4_SB_INCOMPAT_OFFSET)&EXT4_RECOVER)!=0u||
       sb_free_blocks!=volume->free_block_count||
       sb_free_inodes!=volume->free_inode_count||
       gd_free_blocks!=group.free_blocks_count||
       gd_free_inodes!=group.free_inodes_count||
       gd_free_blocks>group.blocks_in_group-old_block_count||
       gd_free_inodes>group.inodes_in_group)
        return HIOS_EXT4_CORRUPT_METADATA;

    for(uint32_t index=0u;index<new_block_count;index++)
        set_bitmap_bit(block_bitmap,new_bit+index);
    for(uint32_t index=0u;index<old_block_count;index++)
        clear_bitmap_bit(block_bitmap,old_bit+index);

    uint8_t *raw_inode=inode_table+inode_byte_offset;
    if(read_le16(raw_inode+0x00u)!=EXT4_MODE_REGULAR||
       read_le32(raw_inode+0x04u)!=inode.size||
       read_le32(raw_inode+0x1cu)!=inode.blocks_512||
       read_le32(raw_inode+0x20u)!=EXT4_INODE_EXTENTS)
        return HIOS_EXT4_CORRUPT_METADATA;
    write_le32(raw_inode+0x04u,(uint32_t)data_length);
    write_le32(raw_inode+0x1cu,new_block_count*2u);
    memset(raw_inode+40u,0u,60u);
    if(new_block_count!=0u){
        write_le16(raw_inode+40u,EXT4_EXTENT_MAGIC);
        write_le16(raw_inode+42u,1u);
        write_le16(raw_inode+44u,4u);
        write_le16(raw_inode+46u,0u);
        write_le32(raw_inode+52u,0u);
        write_le16(raw_inode+56u,(uint16_t)new_block_count);
        write_le16(raw_inode+58u,0u);
        write_le32(raw_inode+60u,new_block);
    }

    const uint64_t new_free_group=(uint64_t)gd_free_blocks+
        old_block_count-new_block_count;
    const uint64_t new_free_volume=(uint64_t)sb_free_blocks+
        old_block_count-new_block_count;
    if(new_free_group>group.blocks_in_group||
       new_free_volume>volume->filesystem_block_count||
       new_free_volume>UINT32_MAX)
        return HIOS_EXT4_CORRUPT_METADATA;
    write_le16(group_desc+gd_offset+EXT4_GD_FREE_BLOCKS_OFFSET,
               (uint16_t)new_free_group);
    write_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET,(uint32_t)new_free_volume);
    write_le32(super+EXT4_SB_INCOMPAT_OFFSET,
        read_le32(super+EXT4_SB_INCOMPAT_OFFSET)|EXT4_RECOVER);

    memset(ordered_data,0,(size_t)bs*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS);
    if(data_length!=0u)memcpy(ordered_data,data,data_length);
    hios_ext4_write_block_t ordered[HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS];
    memset(ordered,0,sizeof(ordered));
    for(uint32_t index=0u;index<new_block_count;index++){
        ordered[index].target_block=new_block+index;
        ordered[index].block_bytes=ordered_data+(size_t)index*bs;
    }
    const hios_ext4_write_block_t metadata[4]={
        {group.block_bitmap_block,block_bitmap},
        {inode_table_block,inode_table},
        {gd_block,group_desc},
        {EXT4_SB_BLOCK,super}
    };

    status=hios_ext4_journal_commit_blocks(
        volume,reader,ordered,new_block_count,metadata,4u,
        write_fs_block,flush,write_context,
        transaction_workspace,(size_t)bs*4u,
        candidate_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        verified_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,result);
    if(status!=HIOS_EXT4_OK)return status;

    volume->free_block_count=(uint32_t)new_free_volume;
    reader->volume.free_block_count=volume->free_block_count;

    return HIOS_EXT4_OK;
}



hios_ext4_status_t hios_ext4_overwrite_file(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const char *name,size_t name_length,const void *data,size_t data_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    return hios_ext4_overwrite_file_at(
        volume,reader,EXT4_ROOT_INODE,name,name_length,data,data_length,
        write_fs_block,flush,write_context,workspace,workspace_bytes,
        candidate_entries,verified_entries,result);
}

hios_ext4_status_t hios_ext4_create_directory_at(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t *inode_number_out,hios_ext4_write_result_t *result)
{
    if(volume==NULL||reader==NULL||parent_inode_number==0u||!valid_ext4_component_name(name,name_length)||
       write_fs_block==NULL||flush==NULL||write_context==NULL||
       workspace==NULL||candidate_entries==NULL||verified_entries==NULL||
       inode_number_out==NULL||result==NULL||!same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;
    if(!hios_ext4_writer_buffers_disjoint(
        volume,reader,workspace,(size_t)volume->block_size*16u,
        candidate_entries,verified_entries,name,name_length,NULL,0u,
        NULL,0u,result,inode_number_out,sizeof(*inode_number_out)))
        return HIOS_EXT4_BAD_ARGUMENT;
    *inode_number_out=0u;
    memset(result,0,sizeof(*result));
    const uint32_t bs=volume->block_size;
    if(bs!=1024u||workspace_bytes<(size_t)bs*16u||
       volume->group_count==0u||volume->group_count>HIOS_EXT4_MAX_GROUPS||
       volume->inode_size!=128u||volume->feature_compat!=UINT32_C(0x0004)||
       volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_UNSUPPORTED;

    const size_t plan_bytes=HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES*
        sizeof(candidate_entries[0]);
    if(ranges_overlap(workspace,(size_t)bs*16u,reader,sizeof(*reader))||
       ranges_overlap(workspace,(size_t)bs*16u,reader->workspace,reader->workspace_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,verified_entries,plan_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(verified_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(name,name_length,workspace,(size_t)bs*16u))
        return HIOS_EXT4_BAD_ARGUMENT;

    uint32_t duplicate=0u;
    hios_ext4_status_t status=hios_ext4_lookup(
        volume,parent_inode_number,name,name_length,&duplicate,
        workspace,(size_t)bs*2u);
    if(status==HIOS_EXT4_OK)return HIOS_EXT4_ALREADY_EXISTS;
    if(status!=HIOS_EXT4_NOT_FOUND)return status;

    /* The first bounded directory backend keeps the root and children in group zero. */
    hios_ext4_group_info_t group;
    status=hios_ext4_group_audit(volume,0u,workspace,bs,&group);
    if(status!=HIOS_EXT4_OK)return status;
    if(group.free_blocks_count==0u||group.free_inodes_count==0u||
       volume->free_block_count==0u||volume->free_inode_count==0u||
       group.used_dirs_count==(uint16_t)0xffffu)
        return HIOS_EXT4_NO_SPACE;

    uint8_t *updates=(uint8_t *)workspace+(size_t)bs*2u;
    uint8_t *block_bitmap=updates;
    uint8_t *inode_bitmap=updates+bs;
    uint8_t *child_inode_table=updates+(size_t)bs*2u;
    uint8_t *parent_directory=updates+(size_t)bs*3u;
    uint8_t *group_desc=updates+(size_t)bs*4u;
    uint8_t *super=updates+(size_t)bs*5u;
    /* Reuse the first scratch block after parsing; +8 blocks belongs to ordered data. */
    uint8_t *parent_inode_table=(uint8_t *)workspace;
    uint8_t *ordered_data=(uint8_t *)workspace+(size_t)bs*8u;
    void *transaction_workspace=(uint8_t *)workspace+(size_t)bs*12u;

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,group.block_bitmap_block,block_bitmap,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,group.inode_bitmap_block,inode_bitmap,bs);
    if(status!=HIOS_EXT4_OK)return status;

    uint32_t block_bit=UINT32_MAX,inode_bit=UINT32_MAX;
    for(uint32_t bit=0u;bit<group.blocks_in_group;bit++)
        if(!bitmap_bit(block_bitmap,bit)){block_bit=bit;break;}
    for(uint32_t bit=EXT4_FIRST_NON_RESERVED_INODE-1u;
        bit<group.inodes_in_group;bit++)
        if(!bitmap_bit(inode_bitmap,bit)){inode_bit=bit;break;}
    if(block_bit==UINT32_MAX||inode_bit==UINT32_MAX)
        return HIOS_EXT4_NO_SPACE;

    const uint64_t block64=(uint64_t)volume->first_data_block+block_bit;
    const uint64_t inode64=(uint64_t)inode_bit+1u;
    if(block64>=volume->filesystem_block_count||block64>UINT32_MAX||
       inode64>volume->inode_count||inode64>UINT32_MAX)
        return HIOS_EXT4_CORRUPT_METADATA;
    const uint32_t directory_block=(uint32_t)block64;
    const uint32_t new_inode=(uint32_t)inode64;

    const uint64_t child_byte=(uint64_t)inode_bit*volume->inode_size;
    const uint32_t child_table_offset=(uint32_t)(child_byte/bs);
    const uint32_t child_inode_offset=(uint32_t)(child_byte%bs);
    const uint32_t child_table_block=group.inode_table_block+child_table_offset;
    if(parent_inode_number>volume->inodes_per_group)
        return HIOS_EXT4_UNSUPPORTED;
    const uint64_t parent_byte=(uint64_t)(parent_inode_number-1u)*volume->inode_size;
    const uint32_t parent_table_offset=(uint32_t)(parent_byte/bs);
    const uint32_t parent_inode_offset=(uint32_t)(parent_byte%bs);
    const uint32_t parent_table_block=group.inode_table_block+parent_table_offset;
    if(child_table_offset>=ceil_div_u64_local(
        (uint64_t)volume->inodes_per_group*volume->inode_size,bs)||
       parent_table_offset>=ceil_div_u64_local(
        (uint64_t)volume->inodes_per_group*volume->inode_size,bs))
        return HIOS_EXT4_CORRUPT_METADATA;

    uint32_t parent_dir_block=0u;
    int parent_hole=1;
    status=hios_ext4_inode_map_block(
        volume,parent_inode_number,0u,workspace,(size_t)bs*2u,
        &parent_dir_block,&parent_hole);
    if(status!=HIOS_EXT4_OK)return status;
    if(parent_hole||parent_dir_block==directory_block)
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint32_t gd_block=volume->gdt_start_block;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,child_table_block,child_inode_table,bs);
    if(status!=HIOS_EXT4_OK)return status;
    if(parent_table_block==child_table_block){
        parent_inode_table=child_inode_table;
    }else{
        status=hios_ext4_journal_reader_read_filesystem_block(
            reader,parent_table_block,parent_inode_table,bs);
        if(status!=HIOS_EXT4_OK)return status;
    }
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,parent_dir_block,parent_directory,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,gd_block,group_desc,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,EXT4_SB_BLOCK,super,bs);
    if(status!=HIOS_EXT4_OK)return status;

    uint8_t *parent_inode=parent_inode_table+parent_inode_offset;
    const uint16_t parent_links=read_le16(parent_inode+26u);
    const uint32_t gd_free_blocks=read_le16(
        group_desc+EXT4_GD_FREE_BLOCKS_OFFSET);
    const uint32_t gd_free_inodes=read_le16(
        group_desc+EXT4_GD_FREE_INODES_OFFSET);
    const uint32_t used_dirs=read_le16(
        group_desc+EXT4_GD_USED_DIRS_OFFSET);
    if((read_le16(parent_inode)&UINT16_C(0xf000))!=
            (EXT4_MODE_DIRECTORY&UINT16_C(0xf000))||
       parent_links<2u||parent_links==(uint16_t)0xffffu||
       read_le16(super+0x38u)!=EXT4_MAGIC||
       (read_le32(super+EXT4_SB_INCOMPAT_OFFSET)&EXT4_RECOVER)!=0u||
       read_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET)!=volume->free_block_count||
       read_le32(super+EXT4_SB_FREE_INODES_OFFSET)!=volume->free_inode_count||
       gd_free_blocks!=group.free_blocks_count||
       gd_free_inodes!=group.free_inodes_count||
       used_dirs!=group.used_dirs_count||
       gd_free_blocks==0u||gd_free_inodes==0u)
        return HIOS_EXT4_CORRUPT_METADATA;

    set_bitmap_bit(block_bitmap,block_bit);
    set_bitmap_bit(inode_bitmap,inode_bit);
    make_new_directory_inode(
        child_inode_table+child_inode_offset,directory_block);
    write_le16(parent_inode+26u,(uint16_t)(parent_links+1u));
    status=add_root_dirent(parent_directory,bs,new_inode,name,name_length,
                           EXT4_DIRENT_TYPE_DIRECTORY);
    if(status!=HIOS_EXT4_OK)return status;
    make_directory_block(ordered_data,bs,new_inode,parent_inode_number);

    write_le16(group_desc+EXT4_GD_FREE_BLOCKS_OFFSET,
               (uint16_t)(gd_free_blocks-1u));
    write_le16(group_desc+EXT4_GD_FREE_INODES_OFFSET,
               (uint16_t)(gd_free_inodes-1u));
    write_le16(group_desc+EXT4_GD_USED_DIRS_OFFSET,(uint16_t)(used_dirs+1u));
    write_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET,
               volume->free_block_count-1u);
    write_le32(super+EXT4_SB_FREE_INODES_OFFSET,
               volume->free_inode_count-1u);
    write_le32(super+EXT4_SB_INCOMPAT_OFFSET,
        read_le32(super+EXT4_SB_INCOMPAT_OFFSET)|EXT4_RECOVER);

    const hios_ext4_write_block_t ordered={
        .target_block=directory_block,.block_bytes=ordered_data
    };
    hios_ext4_write_block_t metadata[7];
    uint32_t metadata_count=0u;
    metadata[metadata_count++]=(hios_ext4_write_block_t){group.block_bitmap_block,block_bitmap};
    metadata[metadata_count++]=(hios_ext4_write_block_t){group.inode_bitmap_block,inode_bitmap};
    metadata[metadata_count++]=(hios_ext4_write_block_t){child_table_block,child_inode_table};
    if(parent_table_block!=child_table_block)
        metadata[metadata_count++]=(hios_ext4_write_block_t){parent_table_block,parent_inode_table};
    metadata[metadata_count++]=(hios_ext4_write_block_t){parent_dir_block,parent_directory};
    metadata[metadata_count++]=(hios_ext4_write_block_t){gd_block,group_desc};
    metadata[metadata_count++]=(hios_ext4_write_block_t){EXT4_SB_BLOCK,super};
    status=hios_ext4_journal_commit_blocks(
        volume,reader,&ordered,1u,metadata,metadata_count,
        write_fs_block,flush,write_context,
        transaction_workspace,(size_t)bs*4u,
        candidate_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        verified_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,result);
    if(status!=HIOS_EXT4_OK)return status;

    --volume->free_block_count;
    --volume->free_inode_count;
    reader->volume.free_block_count=volume->free_block_count;
    reader->volume.free_inode_count=volume->free_inode_count;

    *inode_number_out=new_inode;
    return HIOS_EXT4_OK;
}


hios_ext4_status_t hios_ext4_create_directory(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const char *name,size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t *inode_number_out,hios_ext4_write_result_t *result)
{
    return hios_ext4_create_directory_at(
        volume,reader,EXT4_ROOT_INODE,name,name_length,
        write_fs_block,flush,write_context,workspace,workspace_bytes,
        candidate_entries,verified_entries,inode_number_out,result);
}


hios_ext4_status_t hios_ext4_remove_directory_at(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    if(volume==NULL||reader==NULL||parent_inode_number==0u||!valid_ext4_component_name(name,name_length)||
       write_fs_block==NULL||flush==NULL||write_context==NULL||
       workspace==NULL||candidate_entries==NULL||verified_entries==NULL||
       result==NULL||!same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;
    if(!hios_ext4_writer_buffers_disjoint(
        volume,reader,workspace,(size_t)volume->block_size*16u,
        candidate_entries,verified_entries,name,name_length,NULL,0u,
        NULL,0u,result,NULL,0u))
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(result,0,sizeof(*result));
    const uint32_t bs=volume->block_size;
    if(bs!=1024u||workspace_bytes<(size_t)bs*16u||
       volume->group_count==0u||volume->group_count>HIOS_EXT4_MAX_GROUPS||
       volume->inode_size!=128u||volume->feature_compat!=UINT32_C(0x0004)||
       volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_UNSUPPORTED;

    const size_t plan_bytes=HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES*
        sizeof(candidate_entries[0]);
    if(ranges_overlap(workspace,(size_t)bs*16u,reader,sizeof(*reader))||
       ranges_overlap(workspace,(size_t)bs*16u,reader->workspace,reader->workspace_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,verified_entries,plan_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(verified_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(name,name_length,workspace,(size_t)bs*16u))
        return HIOS_EXT4_BAD_ARGUMENT;

    uint32_t inode_number=0u;
    hios_ext4_status_t status=hios_ext4_lookup(
        volume,parent_inode_number,name,name_length,&inode_number,
        workspace,(size_t)bs*2u);
    if(status!=HIOS_EXT4_OK)return status;
    if(inode_number<EXT4_FIRST_NON_RESERVED_INODE||
       inode_number>volume->inode_count)
        return HIOS_EXT4_UNSUPPORTED;
    const uint32_t inode_group=(inode_number-1u)/volume->inodes_per_group;
    const uint32_t inode_bit=(inode_number-1u)%volume->inodes_per_group;
    if(inode_group!=0u)
        return HIOS_EXT4_UNSUPPORTED;

    hios_ext4_inode_t inode;
    status=hios_ext4_inode_read(
        volume,inode_number,workspace,(size_t)bs*2u,&inode);
    if(status!=HIOS_EXT4_OK)return status;
    if((inode.mode&UINT16_C(0xf000))!=
            (EXT4_MODE_DIRECTORY&UINT16_C(0xf000)))
        return HIOS_EXT4_NOT_DIRECTORY;
    if(inode.size!=bs||inode.links_count!=2u||
       inode.blocks_512!=2u||inode.flags!=EXT4_INODE_EXTENTS)
        return HIOS_EXT4_UNSUPPORTED;

    const uint8_t *extent=inode.extent_root;
    if(read_le16(extent)!=EXT4_EXTENT_MAGIC||
       read_le16(extent+2u)!=1u||read_le16(extent+6u)!=0u||
       read_le32(extent+12u)!=0u||read_le16(extent+16u)!=1u||
       read_le16(extent+18u)!=0u)
        return HIOS_EXT4_UNSUPPORTED;
    uint32_t directory_block=0u;
    int directory_hole=1;
    status=hios_ext4_inode_map_block(
        volume,inode_number,0u,workspace,(size_t)bs*2u,
        &directory_block,&directory_hole);
    if(status!=HIOS_EXT4_OK)return status;
    if(directory_hole||directory_block<volume->first_data_block||
       directory_block>=volume->filesystem_block_count||
       (directory_block-volume->first_data_block)/volume->blocks_per_group!=0u)
        return HIOS_EXT4_CORRUPT_METADATA;

    hios_ext4_group_info_t group;
    status=hios_ext4_group_audit(volume,0u,workspace,bs,&group);
    if(status!=HIOS_EXT4_OK)return status;
    const uint32_t block_bit=directory_block-volume->first_data_block;
    if(block_bit>=group.blocks_in_group||inode_bit>=group.inodes_in_group)
        return HIOS_EXT4_CORRUPT_METADATA;

    uint8_t *updates=(uint8_t *)workspace+(size_t)bs*2u;
    uint8_t *block_bitmap=updates;
    uint8_t *inode_bitmap=updates+bs;
    uint8_t *child_inode_table=updates+(size_t)bs*2u;
    uint8_t *directory_contents=updates+(size_t)bs*3u;
    uint8_t *group_desc=updates+(size_t)bs*4u;
    uint8_t *super=updates+(size_t)bs*5u;
    uint8_t *parent_inode_table=updates+(size_t)bs*6u;
    void *transaction_workspace=(uint8_t *)workspace+(size_t)bs*12u;

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,group.block_bitmap_block,block_bitmap,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,group.inode_bitmap_block,inode_bitmap,bs);
    if(status!=HIOS_EXT4_OK)return status;
    if(!bitmap_bit(block_bitmap,block_bit)||!bitmap_bit(inode_bitmap,inode_bit))
        return HIOS_EXT4_CORRUPT_METADATA;

    uint32_t child_table_block=0u;
    uint32_t child_table_offset=0u;
    uint32_t child_inode_offset=0u;
    const uint64_t child_byte=(uint64_t)inode_bit*volume->inode_size;
    child_table_offset=(uint32_t)(child_byte/bs);
    child_inode_offset=(uint32_t)(child_byte%bs);
    if(child_table_offset>=ceil_div_u64_local(
        (uint64_t)volume->inodes_per_group*volume->inode_size,bs))
        return HIOS_EXT4_CORRUPT_METADATA;
    child_table_block=group.inode_table_block+child_table_offset;

    if(parent_inode_number>volume->inodes_per_group)
        return HIOS_EXT4_UNSUPPORTED;
    const uint64_t parent_byte=(uint64_t)(parent_inode_number-1u)*volume->inode_size;
    const uint32_t parent_table_offset=(uint32_t)(parent_byte/bs);
    const uint32_t parent_inode_offset=(uint32_t)(parent_byte%bs);
    const uint32_t parent_table_block=group.inode_table_block+parent_table_offset;
    const uint32_t gd_block=volume->gdt_start_block;

    uint32_t parent_dir_block=0u;
    int parent_hole=1;
    status=hios_ext4_inode_map_block(
        volume,parent_inode_number,0u,workspace,(size_t)bs*2u,
        &parent_dir_block,&parent_hole);
    if(status!=HIOS_EXT4_OK)return status;
    if(parent_hole||parent_dir_block==directory_block)
        return HIOS_EXT4_CORRUPT_METADATA;

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,child_table_block,child_inode_table,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,directory_block,directory_contents,bs);
    if(status!=HIOS_EXT4_OK)return status;
    if(parent_table_block==child_table_block){
        parent_inode_table=child_inode_table;
    }else{
        status=hios_ext4_journal_reader_read_filesystem_block(
            reader,parent_table_block,parent_inode_table,bs);
        if(status!=HIOS_EXT4_OK)return status;
    }
    uint8_t *parent_inode=parent_inode_table+parent_inode_offset;
    const uint16_t parent_links=read_le16(parent_inode+26u);
    if((read_le16(parent_inode)&UINT16_C(0xf000))!=
            (EXT4_MODE_DIRECTORY&UINT16_C(0xf000))||parent_links<3u)
        return HIOS_EXT4_CORRUPT_METADATA;

    uint8_t seen_dot=0u,seen_dotdot=0u;
    uint32_t offset=0u;
    while(offset<bs){
        if(bs-offset<8u)return HIOS_EXT4_CORRUPT_METADATA;
        const uint8_t *entry=directory_contents+offset;
        const uint32_t child=read_le32(entry);
        const uint16_t rec_len=read_le16(entry+4u);
        const uint8_t name_len=entry[6];
        if(rec_len<8u||(rec_len&3u)!=0u||rec_len>bs-offset||
           name_len>rec_len-8u)
            return HIOS_EXT4_CORRUPT_METADATA;
        if(child!=0u){
            if(name_len==1u&&entry[8]=='.'&&child==inode_number&&
               entry[7]==EXT4_DIRENT_TYPE_DIRECTORY&&seen_dot==0u){
                seen_dot=1u;
            }else if(name_len==2u&&entry[8]=='.'&&entry[9]=='.'&&
                     child==parent_inode_number&&
                     entry[7]==EXT4_DIRENT_TYPE_DIRECTORY&&seen_dotdot==0u){
                seen_dotdot=1u;
            }else{
                return HIOS_EXT4_NOT_EMPTY;
            }
        }
        offset+=rec_len;
    }
    if(offset!=bs||seen_dot==0u||seen_dotdot==0u)
        return HIOS_EXT4_CORRUPT_METADATA;

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,parent_dir_block,directory_contents,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,gd_block,group_desc,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,EXT4_SB_BLOCK,super,bs);
    if(status!=HIOS_EXT4_OK)return status;

    const uint32_t gd_free_blocks=read_le16(group_desc+EXT4_GD_FREE_BLOCKS_OFFSET);
    const uint32_t gd_free_inodes=read_le16(group_desc+EXT4_GD_FREE_INODES_OFFSET);
    const uint32_t used_dirs=read_le16(group_desc+EXT4_GD_USED_DIRS_OFFSET);
    const uint32_t sb_free_blocks=read_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET);
    const uint32_t sb_free_inodes=read_le32(super+EXT4_SB_FREE_INODES_OFFSET);
    if(read_le16(super+0x38u)!=EXT4_MAGIC||
       (read_le32(super+EXT4_SB_INCOMPAT_OFFSET)&EXT4_RECOVER)!=0u||
       sb_free_blocks!=volume->free_block_count||
       sb_free_inodes!=volume->free_inode_count||
       gd_free_blocks!=group.free_blocks_count||
       gd_free_inodes!=group.free_inodes_count||
       used_dirs!=group.used_dirs_count||used_dirs<=1u||
       gd_free_blocks>=group.blocks_in_group||
       gd_free_inodes>=group.inodes_in_group)
        return HIOS_EXT4_CORRUPT_METADATA;

    status=remove_root_dirent(
        directory_contents,bs,inode_number,name,name_length,
        EXT4_DIRENT_TYPE_DIRECTORY);
    if(status!=HIOS_EXT4_OK)return status;
    clear_bitmap_bit(block_bitmap,block_bit);
    clear_bitmap_bit(inode_bitmap,inode_bit);
    memset(child_inode_table+child_inode_offset,0,volume->inode_size);
    write_le16(parent_inode+26u,(uint16_t)(parent_links-1u));
    write_le16(group_desc+EXT4_GD_FREE_BLOCKS_OFFSET,
               (uint16_t)(gd_free_blocks+1u));
    write_le16(group_desc+EXT4_GD_FREE_INODES_OFFSET,
               (uint16_t)(gd_free_inodes+1u));
    write_le16(group_desc+EXT4_GD_USED_DIRS_OFFSET,(uint16_t)(used_dirs-1u));
    write_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET,sb_free_blocks+1u);
    write_le32(super+EXT4_SB_FREE_INODES_OFFSET,sb_free_inodes+1u);
    write_le32(super+EXT4_SB_INCOMPAT_OFFSET,
        read_le32(super+EXT4_SB_INCOMPAT_OFFSET)|EXT4_RECOVER);

    hios_ext4_write_block_t metadata[7];
    uint32_t metadata_count=0u;
    metadata[metadata_count++]=(hios_ext4_write_block_t){group.block_bitmap_block,block_bitmap};
    metadata[metadata_count++]=(hios_ext4_write_block_t){group.inode_bitmap_block,inode_bitmap};
    metadata[metadata_count++]=(hios_ext4_write_block_t){child_table_block,child_inode_table};
    if(parent_table_block!=child_table_block)
        metadata[metadata_count++]=(hios_ext4_write_block_t){parent_table_block,parent_inode_table};
    metadata[metadata_count++]=(hios_ext4_write_block_t){parent_dir_block,directory_contents};
    metadata[metadata_count++]=(hios_ext4_write_block_t){gd_block,group_desc};
    metadata[metadata_count++]=(hios_ext4_write_block_t){EXT4_SB_BLOCK,super};
    status=hios_ext4_journal_commit_blocks(
        volume,reader,NULL,0u,metadata,metadata_count,
        write_fs_block,flush,write_context,
        transaction_workspace,(size_t)bs*4u,
        candidate_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        verified_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,result);
    if(status!=HIOS_EXT4_OK)return status;

    ++volume->free_block_count;
    ++volume->free_inode_count;
    reader->volume.free_block_count=volume->free_block_count;
    reader->volume.free_inode_count=volume->free_inode_count;

    return HIOS_EXT4_OK;
}


hios_ext4_status_t hios_ext4_remove_directory(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const char *name,size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    return hios_ext4_remove_directory_at(
        volume,reader,EXT4_ROOT_INODE,name,name_length,
        write_fs_block,flush,write_context,workspace,workspace_bytes,
        candidate_entries,verified_entries,result);
}

hios_ext4_status_t hios_ext4_rename_file_at(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *old_name,size_t old_name_length,
    const char *new_name,size_t new_name_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    if(volume==NULL||reader==NULL||parent_inode_number==0u||
       !valid_ext4_component_name(old_name,old_name_length)||
       !valid_ext4_component_name(new_name,new_name_length)||
       write_fs_block==NULL||flush==NULL||write_context==NULL||
       workspace==NULL||candidate_entries==NULL||verified_entries==NULL||
       result==NULL||!same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;
    if(old_name_length==new_name_length&&
       memcmp(old_name,new_name,old_name_length)==0)
        return HIOS_EXT4_OK;

    if(!hios_ext4_writer_buffers_disjoint(
        volume,reader,workspace,(size_t)volume->block_size*16u,
        candidate_entries,verified_entries,old_name,old_name_length,
        new_name,new_name_length,NULL,0u,result,NULL,0u))
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(result,0,sizeof(*result));
    const uint32_t bs=volume->block_size;
    if(bs!=1024u||workspace_bytes<(size_t)bs*16u||
       volume->group_count==0u||volume->group_count>HIOS_EXT4_MAX_GROUPS||
       volume->inode_size!=128u||volume->feature_compat!=UINT32_C(0x0004)||
       volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_UNSUPPORTED;

    const size_t plan_bytes=HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES*
        sizeof(candidate_entries[0]);
    if(ranges_overlap(workspace,(size_t)bs*16u,reader,sizeof(*reader))||
       ranges_overlap(workspace,(size_t)bs*16u,reader->workspace,reader->workspace_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,verified_entries,plan_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(verified_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(old_name,old_name_length,workspace,(size_t)bs*16u)||
       ranges_overlap(new_name,new_name_length,workspace,(size_t)bs*16u)||
       ranges_overlap(old_name,old_name_length,new_name,new_name_length))
        return HIOS_EXT4_BAD_ARGUMENT;

    uint32_t source_inode=0u,destination_inode=0u;
    hios_ext4_status_t status=hios_ext4_lookup(
        volume,parent_inode_number,old_name,old_name_length,&source_inode,
        workspace,(size_t)bs*2u);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_lookup(
        volume,parent_inode_number,new_name,new_name_length,&destination_inode,
        workspace,(size_t)bs*2u);
    if(status==HIOS_EXT4_OK)return HIOS_EXT4_ALREADY_EXISTS;
    if(status!=HIOS_EXT4_NOT_FOUND)return status;
    hios_ext4_inode_t source;
    status=hios_ext4_inode_read(
        volume,source_inode,workspace,(size_t)bs*2u,&source);
    if(status!=HIOS_EXT4_OK)return status;
    if((source.mode&UINT16_C(0xf000))!=
            (EXT4_MODE_REGULAR&UINT16_C(0xf000)))
        return HIOS_EXT4_NOT_REGULAR;

    uint32_t parent_dir_block=0u;
    status=hios_ext4_parent_directory_block(
        volume,reader,parent_inode_number,workspace,(size_t)bs*2u,&parent_dir_block);
    if(status!=HIOS_EXT4_OK)return status;

    uint8_t *directory=(uint8_t *)workspace+(size_t)bs*2u;
    uint8_t *super=(uint8_t *)workspace+(size_t)bs*3u;
    void *transaction_workspace=(uint8_t *)workspace+(size_t)bs*12u;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,parent_dir_block,directory,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,EXT4_SB_BLOCK,super,bs);
    if(status!=HIOS_EXT4_OK)return status;

    uint32_t found=UINT32_MAX,offset=0u;
    while(offset<bs){
        if(bs-offset<8u)return HIOS_EXT4_CORRUPT_METADATA;
        uint8_t *entry=directory+offset;
        const uint32_t entry_inode=read_le32(entry);
        const uint16_t rec_len=read_le16(entry+4u);
        const uint8_t entry_name_len=entry[6];
        if(rec_len<8u||(rec_len&3u)!=0u||rec_len>bs-offset||
           entry_name_len>rec_len-8u)
            return HIOS_EXT4_CORRUPT_METADATA;
        if(entry_inode==source_inode&&entry_name_len==old_name_length&&
           entry[7]==EXT4_DIRENT_TYPE_REGULAR&&
           memcmp(entry+8u,old_name,old_name_length)==0){
            if(found!=UINT32_MAX)return HIOS_EXT4_CORRUPT_METADATA;
            found=offset;
        }
        offset+=rec_len;
    }
    if(offset!=bs||found==UINT32_MAX)
        return HIOS_EXT4_CORRUPT_METADATA;
    uint8_t *target=directory+found;
    uint16_t record_length=read_le16(target+4u);
    const uint32_t needed=align4(8u+(uint32_t)new_name_length);
    if(needed>record_length){
        const uint32_t next_offset=found+record_length;
        const uint32_t extra=needed-record_length;
        if(next_offset+8u>bs)return HIOS_EXT4_NO_SPACE;
        uint8_t *next=directory+next_offset;
        const uint16_t next_length=read_le16(next+4u);
        const uint8_t next_name_length=next[6];
        if(next_length<8u||(next_length&3u)!=0u||
           next_length>bs-next_offset||
           next_name_length>next_length-8u)
            return HIOS_EXT4_CORRUPT_METADATA;
        const uint32_t next_minimum=align4(
            8u+(uint32_t)next_name_length);
        if(next_length<next_minimum+extra)
            return HIOS_EXT4_NO_SPACE;
        /*
         * The next dirent's start moves together with the bytes consumed by
         * the enlarged previous record. Shrinking rec_len without moving the
         * record leaves the directory cursor in the middle of its header.
         */
        memmove(next+extra,next,(size_t)(next_length-extra));
        write_le16(next+extra+4u,(uint16_t)(next_length-extra));
        record_length=(uint16_t)(record_length+extra);
        write_le16(target+4u,record_length);
    }
    if(read_le16(super+0x38u)!=EXT4_MAGIC||
       (read_le32(super+EXT4_SB_INCOMPAT_OFFSET)&EXT4_RECOVER)!=0u)
        return HIOS_EXT4_CORRUPT_METADATA;
    target[6]=(uint8_t)new_name_length;
    memcpy(target+8u,new_name,new_name_length);
    memset(target+8u+new_name_length,0,
           (size_t)record_length-8u-new_name_length);
    write_le32(super+EXT4_SB_INCOMPAT_OFFSET,
        read_le32(super+EXT4_SB_INCOMPAT_OFFSET)|EXT4_RECOVER);

    const hios_ext4_write_block_t metadata[2]={
        {parent_dir_block,directory},
        {EXT4_SB_BLOCK,super}
    };
    status=hios_ext4_journal_commit_blocks(
        volume,reader,NULL,0u,metadata,2u,
        write_fs_block,flush,write_context,
        transaction_workspace,(size_t)bs*4u,
        candidate_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        verified_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,result);
    return status;
}


hios_ext4_status_t hios_ext4_rename_file(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const char *old_name,size_t old_name_length,
    const char *new_name,size_t new_name_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    return hios_ext4_rename_file_at(
        volume,reader,EXT4_ROOT_INODE,old_name,old_name_length,
        new_name,new_name_length,write_fs_block,flush,write_context,
        workspace,workspace_bytes,candidate_entries,verified_entries,result);
}

hios_ext4_status_t hios_ext4_append_file_at(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,size_t name_length,const void *append_data,
    size_t append_length,void *replacement_buffer,
    size_t replacement_capacity,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    if(volume==NULL||reader==NULL||parent_inode_number==0u||!valid_ext4_component_name(name,name_length)||
       (append_data==NULL&&append_length!=0u)||replacement_buffer==NULL||
       write_fs_block==NULL||flush==NULL||write_context==NULL||
       workspace==NULL||candidate_entries==NULL||verified_entries==NULL||
       result==NULL||!same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;
    const uint32_t bs=volume->block_size;
    if(bs!=1024u||workspace_bytes<(size_t)bs*16u||
       replacement_capacity<(size_t)bs*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS||
       volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_UNSUPPORTED;
    if(!hios_ext4_writer_buffers_disjoint(
        volume,reader,workspace,(size_t)volume->block_size*16u,
        candidate_entries,verified_entries,name,name_length,
        append_data,append_length,replacement_buffer,
        (size_t)volume->block_size*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS,
        result,NULL,0u))
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(result,0,sizeof(*result));
    const size_t plan_bytes=HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES*
        sizeof(candidate_entries[0]);
    const size_t replacement_bytes=(size_t)bs*
        HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS;
    if(ranges_overlap(replacement_buffer,replacement_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(replacement_buffer,replacement_bytes,reader,sizeof(*reader))||
       ranges_overlap(replacement_buffer,replacement_bytes,reader->workspace,
                      reader->workspace_bytes)||
       ranges_overlap(replacement_buffer,replacement_bytes,candidate_entries,plan_bytes)||
       ranges_overlap(replacement_buffer,replacement_bytes,verified_entries,plan_bytes)||
       (append_length!=0u&&
        (ranges_overlap(append_data,append_length,replacement_buffer,replacement_bytes)||
         ranges_overlap(append_data,append_length,workspace,(size_t)bs*16u)||
         ranges_overlap(append_data,append_length,reader,sizeof(*reader))||
         ranges_overlap(append_data,append_length,candidate_entries,plan_bytes)||
         ranges_overlap(append_data,append_length,verified_entries,plan_bytes))))
        return HIOS_EXT4_BAD_ARGUMENT;

    uint32_t inode_number=0u;
    hios_ext4_status_t status=hios_ext4_lookup(
        volume,parent_inode_number,name,name_length,&inode_number,
        workspace,(size_t)bs*2u);
    if(status!=HIOS_EXT4_OK)return status;
    hios_ext4_inode_t inode;
    status=hios_ext4_inode_read(
        volume,inode_number,workspace,(size_t)bs*2u,&inode);
    if(status!=HIOS_EXT4_OK)return status;
    if((inode.mode&UINT16_C(0xf000))!=(EXT4_MODE_REGULAR&UINT16_C(0xf000)))
        return HIOS_EXT4_NOT_REGULAR;
    if(inode.size>(uint64_t)replacement_bytes||
       append_length>(size_t)(replacement_bytes-inode.size))
        return HIOS_EXT4_OUT_OF_RANGE;
    if(append_length==0u)return HIOS_EXT4_OK;

    size_t bytes_read=0u;
    if(inode.size!=0u){
        status=hios_ext4_read(
            volume,inode_number,0u,replacement_buffer,(size_t)inode.size,
            &bytes_read,workspace,(size_t)bs*2u);
        if(status!=HIOS_EXT4_OK)return status;
        if(bytes_read!=(size_t)inode.size)return HIOS_EXT4_CORRUPT_METADATA;
    }
    memcpy((uint8_t *)replacement_buffer+(size_t)inode.size,
           append_data,append_length);
    return hios_ext4_overwrite_file_at(
        volume,reader,parent_inode_number,name,name_length,replacement_buffer,
        (size_t)inode.size+append_length,
        write_fs_block,flush,write_context,workspace,workspace_bytes,
        candidate_entries,verified_entries,result);
}


hios_ext4_status_t hios_ext4_append_file(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const char *name,size_t name_length,const void *append_data,
    size_t append_length,void *replacement_buffer,
    size_t replacement_capacity,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    return hios_ext4_append_file_at(
        volume,reader,EXT4_ROOT_INODE,name,name_length,append_data,
        append_length,replacement_buffer,replacement_capacity,
        write_fs_block,flush,write_context,workspace,workspace_bytes,
        candidate_entries,verified_entries,result);
}

hios_ext4_status_t hios_ext4_truncate_file_at(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,size_t name_length,uint64_t new_size,
    void *replacement_buffer,size_t replacement_capacity,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    if(volume==NULL||reader==NULL||parent_inode_number==0u||!valid_ext4_component_name(name,name_length)||
       replacement_buffer==NULL||write_fs_block==NULL||flush==NULL||
       write_context==NULL||workspace==NULL||candidate_entries==NULL||
       verified_entries==NULL||result==NULL||
       !same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;
    const uint32_t bs=volume->block_size;
    if(bs!=1024u||workspace_bytes<(size_t)bs*16u||
       replacement_capacity<(size_t)bs*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS||
       volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_UNSUPPORTED;
    if(!hios_ext4_writer_buffers_disjoint(
        volume,reader,workspace,(size_t)volume->block_size*16u,
        candidate_entries,verified_entries,name,name_length,NULL,0u,
        replacement_buffer,
        (size_t)volume->block_size*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS,
        result,NULL,0u))
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(result,0,sizeof(*result));
    const size_t plan_bytes=HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES*
        sizeof(candidate_entries[0]);
    const size_t replacement_bytes=(size_t)bs*
        HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS;
    if(ranges_overlap(replacement_buffer,replacement_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(replacement_buffer,replacement_bytes,reader,sizeof(*reader))||
       ranges_overlap(replacement_buffer,replacement_bytes,reader->workspace,
                      reader->workspace_bytes)||
       ranges_overlap(replacement_buffer,replacement_bytes,candidate_entries,plan_bytes)||
       ranges_overlap(replacement_buffer,replacement_bytes,verified_entries,plan_bytes))
        return HIOS_EXT4_BAD_ARGUMENT;

    uint32_t inode_number=0u;
    hios_ext4_status_t status=hios_ext4_lookup(
        volume,parent_inode_number,name,name_length,&inode_number,
        workspace,(size_t)bs*2u);
    if(status!=HIOS_EXT4_OK)return status;
    hios_ext4_inode_t inode;
    status=hios_ext4_inode_read(
        volume,inode_number,workspace,(size_t)bs*2u,&inode);
    if(status!=HIOS_EXT4_OK)return status;
    if((inode.mode&UINT16_C(0xf000))!=(EXT4_MODE_REGULAR&UINT16_C(0xf000)))
        return HIOS_EXT4_NOT_REGULAR;
    if(new_size>inode.size||new_size>replacement_bytes)
        return HIOS_EXT4_OUT_OF_RANGE;
    if(new_size==inode.size)return HIOS_EXT4_OK;
    if(new_size==0u){
        return hios_ext4_overwrite_file_at(
            volume,reader,parent_inode_number,name,name_length,NULL,0u,
            write_fs_block,flush,write_context,workspace,workspace_bytes,
            candidate_entries,verified_entries,result);
    }

    size_t bytes_read=0u;
    status=hios_ext4_read(
        volume,inode_number,0u,replacement_buffer,(size_t)new_size,
        &bytes_read,workspace,(size_t)bs*2u);
    if(status!=HIOS_EXT4_OK)return status;
    if(bytes_read!=(size_t)new_size)return HIOS_EXT4_CORRUPT_METADATA;
    return hios_ext4_overwrite_file_at(
        volume,reader,parent_inode_number,name,name_length,replacement_buffer,(size_t)new_size,
        write_fs_block,flush,write_context,workspace,workspace_bytes,
        candidate_entries,verified_entries,result);
}


hios_ext4_status_t hios_ext4_truncate_file(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const char *name,size_t name_length,uint64_t new_size,
    void *replacement_buffer,size_t replacement_capacity,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,hios_ext4_write_result_t *result)
{
    return hios_ext4_truncate_file_at(
        volume,reader,EXT4_ROOT_INODE,name,name_length,new_size,
        replacement_buffer,replacement_capacity,write_fs_block,flush,
        write_context,workspace,workspace_bytes,candidate_entries,
        verified_entries,result);
}

hios_ext4_status_t hios_ext4_unlink_file_at(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result)
{
    if(volume==NULL||reader==NULL||parent_inode_number==0u||!valid_ext4_component_name(name,name_length)||
       write_fs_block==NULL||flush==NULL||write_context==NULL||
       workspace==NULL||candidate_entries==NULL||verified_entries==NULL||
       result==NULL||!same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;
    const uint32_t bs=volume->block_size;
    if(bs!=1024u||workspace_bytes<(size_t)bs*16u||
       volume->group_count==0u||volume->group_count>HIOS_EXT4_MAX_GROUPS||
       volume->inode_size!=128u||
       volume->feature_compat!=UINT32_C(0x0004)||
       volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_UNSUPPORTED;

    if(!hios_ext4_writer_buffers_disjoint(
        volume,reader,workspace,(size_t)volume->block_size*16u,
        candidate_entries,verified_entries,name,name_length,NULL,0u,
        NULL,0u,result,NULL,0u))
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(result,0,sizeof(*result));
    const size_t plan_bytes=HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES*
        sizeof(candidate_entries[0]);
    if(ranges_overlap(workspace,(size_t)bs*16u,reader,sizeof(*reader))||
       ranges_overlap(workspace,(size_t)bs*16u,reader->workspace,reader->workspace_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,verified_entries,plan_bytes)||
       ranges_overlap(candidate_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(verified_entries,plan_bytes,workspace,(size_t)bs*16u)||
       ranges_overlap(name,name_length,workspace,(size_t)bs*16u))
        return HIOS_EXT4_BAD_ARGUMENT;

    uint32_t inode_number=0u;
    hios_ext4_status_t status=hios_ext4_lookup(
        volume,parent_inode_number,name,name_length,&inode_number,
        workspace,(size_t)bs*2u);
    if(status!=HIOS_EXT4_OK)return status;
    if(inode_number<EXT4_FIRST_NON_RESERVED_INODE||
       inode_number>volume->inode_count)
        return HIOS_EXT4_UNSUPPORTED;
    const uint32_t inode_group=(inode_number-1u)/volume->inodes_per_group;
    const uint32_t inode_group_bit=(inode_number-1u)%volume->inodes_per_group;
    if(inode_group>=volume->group_count)
        return HIOS_EXT4_CORRUPT_METADATA;

    hios_ext4_inode_t inode;
    status=hios_ext4_inode_read(
        volume,inode_number,workspace,(size_t)bs*2u,&inode);
    if(status!=HIOS_EXT4_OK)return status;
    if((inode.mode&UINT16_C(0xf000))!=(EXT4_MODE_REGULAR&UINT16_C(0xf000))||
       inode.size>(uint64_t)bs*HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS||
       inode.links_count!=1u||
       inode.blocks_512>(uint32_t)HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS*2u||
       (inode.blocks_512%2u)!=0u||inode.flags!=EXT4_INODE_EXTENTS)
        return HIOS_EXT4_UNSUPPORTED;

    const uint32_t data_block_count=inode.blocks_512/2u;
    const uint8_t *extent=inode.extent_root;
    uint32_t data_block=0u;
    if(inode.size==0u){
        if(data_block_count!=0u)return HIOS_EXT4_CORRUPT_METADATA;
        for(size_t i=0u;i<sizeof(inode.extent_root);i++)
            if(extent[i]!=0u)return HIOS_EXT4_CORRUPT_METADATA;
    }else{
        if(data_block_count==0u||
           read_le16(extent)!=EXT4_EXTENT_MAGIC||
           read_le16(extent+2u)!=1u||read_le16(extent+6u)!=0u||
           read_le32(extent+12u)!=0u||
           read_le16(extent+16u)!=data_block_count||
           read_le16(extent+18u)!=0u||
           inode.size<((uint64_t)data_block_count-1u)*bs+1u||
           inode.size>(uint64_t)data_block_count*bs)
            return HIOS_EXT4_UNSUPPORTED;

        int data_hole=1;
        status=hios_ext4_inode_map_block(
            volume,inode_number,0u,workspace,(size_t)bs*2u,
            &data_block,&data_hole);
        if(status!=HIOS_EXT4_OK)return status;
        if(data_hole||data_block<volume->first_data_block||
           data_block>=volume->filesystem_block_count||
           data_block_count>volume->filesystem_block_count-data_block)
            return HIOS_EXT4_CORRUPT_METADATA;
        uint32_t mapped_block=0u;
        for(uint32_t block_index=1u;block_index<data_block_count;block_index++){
            int block_hole=1;
            status=hios_ext4_inode_map_block(
                volume,inode_number,block_index,workspace,(size_t)bs*2u,
                &mapped_block,&block_hole);
            if(status!=HIOS_EXT4_OK)return status;
            if(block_hole||mapped_block!=data_block+block_index)
                return HIOS_EXT4_UNSUPPORTED;
        }
    }

    const uint32_t data_group=data_block_count==0u?inode_group:
        (data_block-volume->first_data_block)/volume->blocks_per_group;
    if(data_group!=inode_group)
        return HIOS_EXT4_UNSUPPORTED;

    hios_ext4_group_info_t group;
    status=hios_ext4_group_audit(
        volume,inode_group,workspace,(size_t)bs,&group);
    if(status!=HIOS_EXT4_OK)return status;
    const uint32_t data_bit=data_block_count==0u?0u:
        data_block-volume->first_data_block-
        inode_group*volume->blocks_per_group;
    const uint32_t inode_bit=inode_group_bit;
    if(data_bit>=group.blocks_in_group||
       data_block_count>group.blocks_in_group-data_bit||
       inode_bit>=group.inodes_in_group)
        return HIOS_EXT4_CORRUPT_METADATA;

    uint8_t *updates=(uint8_t *)workspace+(size_t)bs*2u;
    uint8_t *block_bitmap=updates;
    uint8_t *inode_bitmap=updates+bs;
    uint8_t *inode_table=updates+(size_t)bs*2u;
    uint8_t *directory=updates+(size_t)bs*3u;
    uint8_t *group_desc=updates+(size_t)bs*4u;
    uint8_t *super=updates+(size_t)bs*5u;
    void *transaction_workspace=(uint8_t *)workspace+(size_t)bs*12u;

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,group.block_bitmap_block,block_bitmap,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,group.inode_bitmap_block,inode_bitmap,bs);
    if(status!=HIOS_EXT4_OK)return status;
    if(!bitmap_bit(inode_bitmap,inode_bit))
        return HIOS_EXT4_CORRUPT_METADATA;
    for(uint32_t block_index=0u;block_index<data_block_count;block_index++)
        if(!bitmap_bit(block_bitmap,data_bit+block_index))
            return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t inode_byte=(uint64_t)inode_bit*volume->inode_size;
    const uint32_t inode_table_offset=(uint32_t)(inode_byte/bs);
    const uint32_t inode_byte_offset=(uint32_t)(inode_byte%bs);
    const uint32_t inode_table_block=group.inode_table_block+inode_table_offset;
    if(inode_table_offset>=ceil_div_u64_local(
        (uint64_t)volume->inodes_per_group*volume->inode_size,bs))
        return HIOS_EXT4_CORRUPT_METADATA;

    uint32_t parent_dir_block=0u;
    status=hios_ext4_parent_directory_block(
        volume,reader,parent_inode_number,workspace,(size_t)bs*2u,&parent_dir_block);
    if(status!=HIOS_EXT4_OK)return status;

    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,inode_table_block,inode_table,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,parent_dir_block,directory,bs);
    if(status!=HIOS_EXT4_OK)return status;
    const uint64_t gd_byte_offset=(uint64_t)inode_group*32u;
    const uint32_t gd_block=volume->gdt_start_block+
        (uint32_t)(gd_byte_offset/bs);
    const uint32_t gd_offset=(uint32_t)(gd_byte_offset%bs);
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,gd_block,group_desc,bs);
    if(status!=HIOS_EXT4_OK)return status;
    status=hios_ext4_journal_reader_read_filesystem_block(
        reader,EXT4_SB_BLOCK,super,bs);
    if(status!=HIOS_EXT4_OK)return status;

    const uint32_t gd_free_blocks=read_le16(group_desc+gd_offset+EXT4_GD_FREE_BLOCKS_OFFSET);
    const uint32_t gd_free_inodes=read_le16(group_desc+gd_offset+EXT4_GD_FREE_INODES_OFFSET);
    const uint32_t sb_free_blocks=read_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET);
    const uint32_t sb_free_inodes=read_le32(super+EXT4_SB_FREE_INODES_OFFSET);
    if(read_le16(super+0x38u)!=EXT4_MAGIC||
       (read_le32(super+EXT4_SB_INCOMPAT_OFFSET)&EXT4_RECOVER)!=0u||
       sb_free_blocks!=volume->free_block_count||
       sb_free_inodes!=volume->free_inode_count||
       gd_free_blocks!=group.free_blocks_count||
       gd_free_inodes!=group.free_inodes_count||
       gd_free_blocks>group.blocks_in_group-data_block_count||
       gd_free_inodes>=group.inodes_in_group||
       sb_free_blocks>volume->filesystem_block_count-data_block_count||
       sb_free_inodes>=volume->inode_count)
        return HIOS_EXT4_CORRUPT_METADATA;

    uint32_t found_offset=UINT32_MAX;
    uint32_t offset=0u;
    while(offset<bs){
        if(bs-offset<8u)return HIOS_EXT4_CORRUPT_METADATA;
        uint8_t *entry=directory+offset;
        const uint32_t entry_inode=read_le32(entry);
        const uint16_t rec_len=read_le16(entry+4u);
        const uint8_t entry_name_len=entry[6];
        if(rec_len<8u||(rec_len&3u)!=0u||rec_len>bs-offset||
           entry_name_len>rec_len-8u)
            return HIOS_EXT4_CORRUPT_METADATA;
        if(entry_inode==inode_number&&entry_name_len==name_length&&
           memcmp(entry+8u,name,name_length)==0){
            if(found_offset!=UINT32_MAX)return HIOS_EXT4_CORRUPT_METADATA;
            found_offset=offset;
        }
        offset+=rec_len;
    }
    if(offset!=bs||found_offset==UINT32_MAX)
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint32_t record_length=read_le16(directory+found_offset+4u);
    memset(directory+found_offset,0,record_length);
    write_le16(directory+found_offset+4u,(uint16_t)record_length);
    memset(inode_table+inode_byte_offset,0,volume->inode_size);
    for(uint32_t block_index=0u;block_index<data_block_count;block_index++)
        clear_bitmap_bit(block_bitmap,data_bit+block_index);
    clear_bitmap_bit(inode_bitmap,inode_bit);

    write_le16(group_desc+gd_offset+EXT4_GD_FREE_BLOCKS_OFFSET,
               (uint16_t)(gd_free_blocks+data_block_count));
    write_le16(group_desc+gd_offset+EXT4_GD_FREE_INODES_OFFSET,
               (uint16_t)(gd_free_inodes+1u));
    write_le32(super+EXT4_SB_FREE_BLOCKS_OFFSET,sb_free_blocks+data_block_count);
    write_le32(super+EXT4_SB_FREE_INODES_OFFSET,sb_free_inodes+1u);
    write_le32(super+EXT4_SB_INCOMPAT_OFFSET,
        read_le32(super+EXT4_SB_INCOMPAT_OFFSET)|EXT4_RECOVER);

    const hios_ext4_write_block_t metadata[6]={
        {group.block_bitmap_block,block_bitmap},
        {group.inode_bitmap_block,inode_bitmap},
        {inode_table_block,inode_table},
        {parent_dir_block,directory},
        {gd_block,group_desc},
        {EXT4_SB_BLOCK,super}
    };
    status=hios_ext4_journal_commit_blocks(
        volume,reader,NULL,0u,metadata,6u,
        write_fs_block,flush,write_context,
        transaction_workspace,(size_t)bs*4u,
        candidate_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        verified_entries,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,result);
    if(status!=HIOS_EXT4_OK)return status;

    volume->free_block_count+=data_block_count;
    ++volume->free_inode_count;
    reader->volume.free_block_count=volume->free_block_count;
    reader->volume.free_inode_count=volume->free_inode_count;

    return HIOS_EXT4_OK;
}


hios_ext4_status_t hios_ext4_unlink_file(
    hios_ext4_volume_t *volume,hios_ext4_journal_reader_t *reader,
    const char *name,size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,hios_ext4_flush_fn flush,
    void *write_context,void *workspace,size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result)
{
    return hios_ext4_unlink_file_at(
        volume,reader,EXT4_ROOT_INODE,name,name_length,
        write_fs_block,flush,write_context,workspace,workspace_bytes,
        candidate_entries,verified_entries,result);
}

hios_ext4_status_t hios_ext4_sync(
    const hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes)
{
    if(volume==NULL||reader==NULL||flush==NULL||write_context==NULL||
       workspace==NULL||!same_volume(volume,&reader->volume))
        return HIOS_EXT4_BAD_ARGUMENT;
    const uint32_t bs=volume->block_size;
    if(bs<HIOS_JBD2_SUPERBLOCK_BYTES||bs>HIOS_EXT4_MAX_BLOCK_SIZE||
       workspace_bytes<(size_t)bs*2u||
       ranges_overlap(workspace,(size_t)bs*2u,reader,sizeof(*reader))||
       ranges_overlap(workspace,(size_t)bs*2u,reader->workspace,
                      reader->workspace_bytes)||
       ranges_overlap(workspace,(size_t)bs*2u,volume,sizeof(*volume)))
        return HIOS_EXT4_BAD_ARGUMENT;
    if(volume->recovery_required!=0u||reader->volume.recovery_required!=0u)
        return HIOS_EXT4_NEEDS_RECOVERY;
    if(volume->feature_compat!=UINT32_C(0x0004))
        return HIOS_EXT4_UNSUPPORTED;

    if(hios_ext4_journal_reader_read_block(reader,0u,workspace,bs)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    hios_jbd2_superblock_info_t jbd2;
    if(hios_jbd2_parse_superblock(
        workspace,bs,bs,reader->info.file_bytes,
        reader->info.filesystem_uuid,&jbd2)!=HIOS_JBD2_OK||
       jbd2.error_code!=0u||
       jbd2.checksum_verified==0u||
       jbd2.feature_incompat!=
          (HIOS_JBD2_INCOMPAT_REVOKE|HIOS_JBD2_INCOMPAT_CSUM_V2))
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint32_t ring_capacity=jbd2.max_length_blocks-jbd2.first_log_block;
    if(ring_capacity==0u||ring_capacity>HIOS_JBD2_MAX_SCAN_BLOCKS)
        return HIOS_EXT4_UNSUPPORTED;
    hios_jbd2_scan_request_t request;
    memset(&request,0,sizeof(request));
    request.superblock=&jbd2;
    if(volume->filesystem_block_count>UINT32_MAX)
        return HIOS_EXT4_UNSUPPORTED;
    request.filesystem_block_count=(uint32_t)volume->filesystem_block_count;
    request.max_scan_blocks=ring_capacity;
    request.context=reader;
    request.read_block=hios_ext4_journal_reader_read_block;
    request.workspace=workspace;
    request.workspace_bytes=workspace_bytes;
    hios_jbd2_scan_result_t scan;
    const hios_jbd2_status_t scan_status=hios_jbd2_scan_log(&request,&scan);
    if(scan_status==HIOS_JBD2_IO_ERROR)return HIOS_EXT4_BLOCK_ERROR;
    if(scan_status!=HIOS_JBD2_OK)return HIOS_EXT4_CORRUPT_METADATA;
    if(scan.empty==0u||scan.reached_end==0u||scan.incomplete_tail!=0u||
       scan.scan_limit_reached!=0u||scan.plan_entry_count!=0u)
        return HIOS_EXT4_NEEDS_RECOVERY;
    return flush(write_context)==0?HIOS_EXT4_OK:HIOS_EXT4_BLOCK_ERROR;
}

hios_ext4_status_t hios_ext4_unmount(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes)
{
    if(volume==NULL||reader==NULL||
       ranges_overlap(volume,sizeof(*volume),reader,sizeof(*reader)))
        return HIOS_EXT4_BAD_ARGUMENT;
    const hios_ext4_status_t status=hios_ext4_sync(
        volume,reader,flush,write_context,workspace,workspace_bytes);
    if(status!=HIOS_EXT4_OK)return status;
    memset(reader,0,sizeof(*reader));
    memset(volume,0,sizeof(*volume));
    return HIOS_EXT4_OK;
}
