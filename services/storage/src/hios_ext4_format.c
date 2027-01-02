/* HIOS bounded multi-group ext4 formatter. SPDX-License-Identifier: MIT. */
#include "hios_ext4.h"

#include <stdint.h>
#include <string.h>

#define FORMAT_BLOCK_SIZE 1024u
#define FORMAT_GROUP_BLOCKS 8192u
#define FORMAT_MAX_GROUPS HIOS_EXT4_MAX_GROUPS
#define FORMAT_MAX_GDT_BLOCKS ((FORMAT_MAX_GROUPS * FORMAT_GROUP_DESC_BYTES) / FORMAT_BLOCK_SIZE)
#define FORMAT_INODES_PER_GROUP 128u
#define FORMAT_INODE_TABLE_BLOCKS 16u
#define FORMAT_RESERVED_INODES 10u
#define FORMAT_JOURNAL_INODE 8u
#define FORMAT_JOURNAL_BLOCKS 1024u
#define FORMAT_FIRST_DATA_BLOCK 1u
#define FORMAT_UUID_OFFSET 0x68u
#define FORMAT_FEATURE_EXTENTS UINT32_C(0x00080000)
#define FORMAT_FEATURE_COMPAT_HAS_JOURNAL UINT32_C(0x0004)
#define FORMAT_FEATURE_INCOMPAT UINT32_C(0x0042)
#define FORMAT_FEATURE_RO_COMPAT_SPARSE_SUPER UINT32_C(0x0001)
#define FORMAT_GROUP_DESC_BYTES 32u

static void write_le16(uint8_t *p,uint16_t v)
{p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void write_le32(uint8_t *p,uint32_t v)
{p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static uint64_t ceil_div_u64(uint64_t n,uint64_t d)
{return n/d+(n%d!=0u);}
static int uuid_is_zero(const uint8_t uuid[16])
{
    uint8_t value=0u;
    for(size_t i=0u;i<16u;i++)value|=uuid[i];
    return value==0u;
}
static int block_is_zero(const uint8_t *p,size_t n)
{
    uint8_t value=0u;
    for(size_t i=0u;i<n;i++)value|=p[i];
    return value==0u;
}
/*
 * Treat pointer-range overflow as overlap. This helper is used before any
 * caller-owned output is cleared or any workspace/device access is made.
 */
static int format_ranges_overlap(
    const void *a,size_t a_bytes,const void *b,size_t b_bytes)
{
    if(a==NULL||b==NULL||a_bytes==0u||b_bytes==0u)return 0;
    const uintptr_t a_start=(uintptr_t)a;
    const uintptr_t b_start=(uintptr_t)b;
    if((uintmax_t)a_bytes>(uintmax_t)UINTPTR_MAX-(uintmax_t)a_start||
       (uintmax_t)b_bytes>(uintmax_t)UINTPTR_MAX-(uintmax_t)b_start)
        return 1;
    const uintptr_t a_end=a_start+(uintptr_t)a_bytes;
    const uintptr_t b_end=b_start+(uintptr_t)b_bytes;
    return a_start<b_end&&b_start<a_end;
}
static int format_arguments_overlap(
    const hios_block_device_t *device,const uint8_t *uuid,
    void *workspace,size_t workspace_bytes,uint64_t *block_count_out)
{
    return format_ranges_overlap(device,sizeof(*device),uuid,16u)||
        format_ranges_overlap(device,sizeof(*device),block_count_out,
                              sizeof(*block_count_out))||
        format_ranges_overlap(uuid,16u,block_count_out,
                              sizeof(*block_count_out))||
        format_ranges_overlap(workspace,workspace_bytes,device,
                              sizeof(*device))||
        format_ranges_overlap(workspace,workspace_bytes,uuid,16u)||
        format_ranges_overlap(workspace,workspace_bytes,block_count_out,
                              sizeof(*block_count_out));
}
static int power_of_u32(uint32_t value,uint32_t base)
{
    if(value<base)return 0;
    while(value%base==0u)value/=base;
    return value==1u;
}
static int group_has_backup_super(uint32_t group)
{
    return group==0u||group==1u||
        power_of_u32(group,3u)||power_of_u32(group,5u)||
        power_of_u32(group,7u);
}
static int format_write(
    hios_ext4_write_fs_block_fn write_fn,void *context,
    uint32_t block,const uint8_t *bytes)
{
    return write_fn(context,block,bytes,FORMAT_BLOCK_SIZE);
}
static void make_extent_root(uint8_t *root,uint16_t length,uint32_t physical)
{
    write_le16(root+0u,UINT16_C(0xf30a));
    write_le16(root+2u,1u);
    write_le16(root+4u,4u);
    write_le16(root+6u,0u);
    write_le32(root+12u,0u);
    write_le16(root+16u,length);
    write_le16(root+18u,0u);
    write_le32(root+20u,physical);
}
static void make_root_inode(uint8_t *inode,uint32_t root_block)
{
    memset(inode,0,128u);
    write_le16(inode+0u,UINT16_C(0x41ed));
    write_le32(inode+4u,FORMAT_BLOCK_SIZE);
    write_le16(inode+26u,2u);
    write_le32(inode+28u,2u);
    write_le32(inode+32u,FORMAT_FEATURE_EXTENTS);
    write_le32(inode+100u,1u);
    make_extent_root(inode+40u,1u,root_block);
}
static void make_journal_inode(uint8_t *inode,uint32_t journal_start,uint32_t journal_blocks)
{
    memset(inode,0,128u);
    write_le16(inode+0u,UINT16_C(0x8180));
    write_le32(inode+4u,journal_blocks*FORMAT_BLOCK_SIZE);
    write_le16(inode+26u,1u);
    write_le32(inode+28u,journal_blocks*2u);
    write_le32(inode+32u,FORMAT_FEATURE_EXTENTS);
    write_le32(inode+100u,1u);
    make_extent_root(inode+40u,(uint16_t)journal_blocks,journal_start);
}
static void make_root_directory(uint8_t *block)
{
    memset(block,0,FORMAT_BLOCK_SIZE);
    write_le32(block+0u,2u);
    write_le16(block+4u,12u);
    block[6]=1u;block[7]=2u;block[8]='.';
    write_le32(block+12u,2u);
    write_le16(block+16u,(uint16_t)(FORMAT_BLOCK_SIZE-12u));
    block[18]=2u;block[19]=2u;block[20]='.';block[21]='.';
}
static void make_block_bitmap(
    uint8_t *bitmap,uint32_t valid_bits,uint32_t allocated_prefix)
{
    memset(bitmap,0xff,FORMAT_BLOCK_SIZE);
    for(uint32_t bit=allocated_prefix;bit<valid_bits;bit++)
        bitmap[bit/8u]&=(uint8_t)~(1u<<(bit%8u));
}
static void make_inode_bitmap(uint8_t *bitmap,uint32_t group)
{
    memset(bitmap,0xff,FORMAT_BLOCK_SIZE);
    /* ext4 reserves inode numbers 1..10 globally, only in group zero. */
    const uint32_t first_free_inode_bit=
        group==0u?FORMAT_RESERVED_INODES:0u;
    for(uint32_t bit=first_free_inode_bit;bit<FORMAT_INODES_PER_GROUP;bit++)
        bitmap[bit/8u]&=(uint8_t)~(1u<<(bit%8u));
}
static void make_group_descriptor(
    uint8_t *gdt,uint32_t group,
    uint32_t block_bitmap,uint32_t inode_bitmap,uint32_t inode_table,
    uint32_t free_blocks,uint32_t free_inodes,uint32_t used_dirs)
{
    uint8_t *d=gdt+(size_t)group*FORMAT_GROUP_DESC_BYTES;
    memset(d,0,FORMAT_GROUP_DESC_BYTES);
    write_le32(d+0u,block_bitmap);
    write_le32(d+4u,inode_bitmap);
    write_le32(d+8u,inode_table);
    write_le16(d+12u,(uint16_t)free_blocks);
    write_le16(d+14u,(uint16_t)free_inodes);
    write_le16(d+16u,(uint16_t)used_dirs);
}
static void make_ext4_superblock(
    uint8_t *super,const uint8_t uuid[16],
    uint32_t filesystem_blocks,uint32_t inode_count,
    uint32_t free_blocks,uint32_t free_inodes)
{
    memset(super,0,FORMAT_BLOCK_SIZE);
    write_le32(super+0x00u,inode_count);
    write_le32(super+0x04u,filesystem_blocks);
    write_le32(super+0x0cu,free_blocks);
    write_le32(super+0x10u,free_inodes);
    write_le32(super+0x14u,FORMAT_FIRST_DATA_BLOCK);
    write_le32(super+0x18u,0u);
    write_le32(super+0x1cu,0u);
    write_le32(super+0x20u,FORMAT_GROUP_BLOCKS);
    write_le32(super+0x24u,FORMAT_GROUP_BLOCKS);
    write_le32(super+0x28u,FORMAT_INODES_PER_GROUP);
    write_le16(super+0x38u,UINT16_C(0xef53));
    write_le16(super+0x3au,1u);
    write_le16(super+0x3cu,1u);
    write_le16(super+0x4cu,1u);
    write_le32(super+0x54u,FORMAT_RESERVED_INODES+1u);
    write_le16(super+0x58u,128u);
    write_le32(super+0x5cu,FORMAT_FEATURE_COMPAT_HAS_JOURNAL);
    write_le32(super+0x60u,FORMAT_FEATURE_INCOMPAT);
    write_le32(super+0x64u,FORMAT_FEATURE_RO_COMPAT_SPARSE_SUPER);
    write_le16(super+0x5au,0u);
    memcpy(super+FORMAT_UUID_OFFSET,uuid,16u);
    write_le32(super+0xe0u,FORMAT_JOURNAL_INODE);
    write_le16(super+0xfeu,FORMAT_GROUP_DESC_BYTES);
}

hios_ext4_status_t hios_ext4_format_blank_profile(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    const uint8_t filesystem_uuid[16],
    uint32_t journal_blocks,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    uint64_t *filesystem_block_count_out)
{
    if(format_arguments_overlap(device,filesystem_uuid,workspace,
                                 workspace_bytes,filesystem_block_count_out))
        return HIOS_EXT4_BAD_ARGUMENT;
    if(filesystem_block_count_out!=NULL)*filesystem_block_count_out=0u;
    if(device==NULL||filesystem_uuid==NULL||write_fs_block==NULL||
       flush==NULL||write_context==NULL||workspace==NULL||
       filesystem_block_count_out==NULL||uuid_is_zero(filesystem_uuid)||
       journal_blocks<16u||journal_blocks>HIOS_EXT4_MAX_JOURNAL_BLOCKS||
       journal_blocks>UINT16_MAX)
        return HIOS_EXT4_BAD_ARGUMENT;
    if(hios_block_device_validate(device)!=HIOS_BLOCK_OK||
       device->block_size>FORMAT_BLOCK_SIZE||
       FORMAT_BLOCK_SIZE%device->block_size!=0u||
       partition_start_lba>=device->block_count||
       partition_block_count==0u||
       partition_block_count>device->block_count-partition_start_lba)
        return HIOS_EXT4_BAD_GEOMETRY;

    if(partition_block_count>UINT64_MAX/device->block_size)
        return HIOS_EXT4_BAD_GEOMETRY;
    const uint64_t partition_bytes=partition_block_count*device->block_size;
    if(partition_bytes%FORMAT_BLOCK_SIZE!=0u)
        return HIOS_EXT4_BAD_GEOMETRY;
    const uint64_t filesystem_blocks=partition_bytes/FORMAT_BLOCK_SIZE;
    if(filesystem_blocks<=FORMAT_FIRST_DATA_BLOCK)
        return HIOS_EXT4_UNSUPPORTED;
    const uint64_t data_blocks=filesystem_blocks-FORMAT_FIRST_DATA_BLOCK;
    const uint64_t group_count64=ceil_div_u64(data_blocks,FORMAT_GROUP_BLOCKS);
    if(group_count64==0u||group_count64>FORMAT_MAX_GROUPS||
       filesystem_blocks>UINT32_MAX)
        return HIOS_EXT4_UNSUPPORTED;
    const uint32_t group_count=(uint32_t)group_count64;
    const uint32_t gdt_blocks=(uint32_t)ceil_div_u64(
        (uint64_t)group_count*FORMAT_GROUP_DESC_BYTES,FORMAT_BLOCK_SIZE);
    if(gdt_blocks==0u||gdt_blocks>FORMAT_MAX_GDT_BLOCKS||
       workspace_bytes<(size_t)(4u+gdt_blocks)*FORMAT_BLOCK_SIZE)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    const uint32_t block_bitmap0=FORMAT_FIRST_DATA_BLOCK+1u+gdt_blocks;
    const uint32_t inode_bitmap0=block_bitmap0+1u;
    const uint32_t inode_table0=inode_bitmap0+1u;
    const uint32_t journal_start=inode_table0+FORMAT_INODE_TABLE_BLOCKS;
    const uint32_t root_block=journal_start+journal_blocks;
    const uint64_t group0_valid=data_blocks<FORMAT_GROUP_BLOCKS?
        data_blocks:FORMAT_GROUP_BLOCKS;
    if((uint64_t)root_block>=FORMAT_FIRST_DATA_BLOCK+group0_valid)
        return HIOS_EXT4_UNSUPPORTED;

    const uint32_t sectors_per_fs_block=FORMAT_BLOCK_SIZE/device->block_size;
    uint8_t *base=(uint8_t *)workspace;
    for(uint64_t block=0u;block<filesystem_blocks;block++){
        const uint64_t lba=partition_start_lba+block*sectors_per_fs_block;
        uint32_t completed=0u;
        while(completed<sectors_per_fs_block){
            uint32_t chunk=sectors_per_fs_block-completed;
            if(chunk>device->max_transfer_blocks)chunk=device->max_transfer_blocks;
            const size_t offset=(size_t)completed*device->block_size;
            const size_t bytes=(size_t)chunk*device->block_size;
            if(hios_block_read(device,lba+completed,chunk,base+offset,bytes)!=
               HIOS_BLOCK_OK)
                return HIOS_EXT4_BLOCK_ERROR;
            completed+=chunk;
        }
        if(!block_is_zero(base,FORMAT_BLOCK_SIZE))
            return HIOS_EXT4_NOT_BLANK;
    }

    uint8_t *super=base;
    uint8_t *gdt=super+FORMAT_BLOCK_SIZE;
    uint8_t *block_bitmap=gdt+(size_t)gdt_blocks*FORMAT_BLOCK_SIZE;
    uint8_t *inode_bitmap=block_bitmap+FORMAT_BLOCK_SIZE;
    uint8_t *inode_table=inode_bitmap+FORMAT_BLOCK_SIZE;
    memset(gdt,0,(size_t)gdt_blocks*FORMAT_BLOCK_SIZE);

    uint64_t free_blocks_total=0u;
    uint64_t free_inodes_total=0u;
    for(uint32_t group=0u;group<group_count;group++){
        const uint64_t first=(uint64_t)FORMAT_FIRST_DATA_BLOCK+
            (uint64_t)group*FORMAT_GROUP_BLOCKS;
        const uint64_t remain=filesystem_blocks-first;
        const uint32_t valid=(uint32_t)(remain<FORMAT_GROUP_BLOCKS?
            remain:FORMAT_GROUP_BLOCKS);
        const int backup=group_has_backup_super(group);
        const uint32_t reserved_prefix=(group==0u)
            ? root_block-FORMAT_FIRST_DATA_BLOCK+1u
            : (backup?(1u+gdt_blocks+1u+1u+FORMAT_INODE_TABLE_BLOCKS)
                     :(1u+1u+FORMAT_INODE_TABLE_BLOCKS));
        if(valid<=reserved_prefix)
            return HIOS_EXT4_UNSUPPORTED;
        const uint32_t bitmap_block=(uint32_t)first+(backup?1u+gdt_blocks:0u);
        const uint32_t inode_bitmap_block=bitmap_block+1u;
        const uint32_t inode_table_block=inode_bitmap_block+1u;
        const uint32_t free_blocks=valid-reserved_prefix;
        const uint32_t free_inodes=FORMAT_INODES_PER_GROUP-
            (group==0u?FORMAT_RESERVED_INODES:0u);
        make_group_descriptor(gdt,group,bitmap_block,inode_bitmap_block,
            inode_table_block,free_blocks,free_inodes,group==0u?1u:0u);
        free_blocks_total+=free_blocks;
        free_inodes_total+=free_inodes;

        make_block_bitmap(block_bitmap,valid,reserved_prefix);
        if(format_write(write_fs_block,write_context,bitmap_block,block_bitmap)!=0)
            return HIOS_EXT4_BLOCK_ERROR;
        make_inode_bitmap(inode_bitmap,group);
        if(format_write(write_fs_block,write_context,inode_bitmap_block,inode_bitmap)!=0)
            return HIOS_EXT4_BLOCK_ERROR;
        if(group==0u){
            memset(inode_table,0,FORMAT_BLOCK_SIZE);
            make_root_inode(inode_table+128u,root_block);
            make_journal_inode(inode_table+7u*128u,journal_start,journal_blocks);
            if(format_write(write_fs_block,write_context,inode_table_block,inode_table)!=0)
                return HIOS_EXT4_BLOCK_ERROR;
        }
    }
    if(free_blocks_total>UINT32_MAX||free_inodes_total>UINT32_MAX)
        return HIOS_EXT4_UNSUPPORTED;

    for(uint32_t i=0u;i<gdt_blocks;i++)
        if(format_write(write_fs_block,write_context,2u+i,
                        gdt+(size_t)i*FORMAT_BLOCK_SIZE)!=0)
            return HIOS_EXT4_BLOCK_ERROR;

    /* Sparse-super groups receive a byte-identical copy of each GDT block. */
    for(uint32_t group=1u;group<group_count;group++){
        if(!group_has_backup_super(group))continue;
        const uint32_t first=FORMAT_FIRST_DATA_BLOCK+group*FORMAT_GROUP_BLOCKS;
        for(uint32_t i=0u;i<gdt_blocks;i++)
            if(format_write(write_fs_block,write_context,first+1u+i,
                            gdt+(size_t)i*FORMAT_BLOCK_SIZE)!=0)
                return HIOS_EXT4_BLOCK_ERROR;
    }

    make_root_directory(super);
    if(format_write(write_fs_block,write_context,root_block,super)!=0)
        return HIOS_EXT4_BLOCK_ERROR;

    hios_jbd2_superblock_info_t jbd2;
    if(hios_jbd2_initialize_empty_superblock(
        super,FORMAT_BLOCK_SIZE,FORMAT_BLOCK_SIZE,
        journal_blocks,filesystem_uuid,1u,&jbd2)!=HIOS_JBD2_OK||
       format_write(write_fs_block,write_context,journal_start,super)!=0)
        return HIOS_EXT4_BLOCK_ERROR;

    make_ext4_superblock(super,filesystem_uuid,(uint32_t)filesystem_blocks,
        group_count*FORMAT_INODES_PER_GROUP,(uint32_t)free_blocks_total,
        (uint32_t)free_inodes_total);
    for(uint32_t group=1u;group<group_count;group++){
        if(!group_has_backup_super(group))continue;
        write_le16(super+0x5au,(uint16_t)group);
        const uint32_t backup_block=FORMAT_FIRST_DATA_BLOCK+
            group*FORMAT_GROUP_BLOCKS;
        if(format_write(write_fs_block,write_context,backup_block,super)!=0)
            return HIOS_EXT4_BLOCK_ERROR;
    }
    if(flush(write_context)!=0)
        return HIOS_EXT4_BLOCK_ERROR;

    write_le16(super+0x5au,0u);
    if(format_write(write_fs_block,write_context,1u,super)!=0||
       flush(write_context)!=0)
        return HIOS_EXT4_BLOCK_ERROR;

    *filesystem_block_count_out=filesystem_blocks;
    return HIOS_EXT4_OK;
}

/* Preserve the established 1024-block host formatting profile. */
hios_ext4_status_t hios_ext4_format_blank(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    const uint8_t filesystem_uuid[16],
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    uint64_t *filesystem_block_count_out)
{
    return hios_ext4_format_blank_profile(
        device,partition_start_lba,partition_block_count,filesystem_uuid,
        FORMAT_JOURNAL_BLOCKS,write_fs_block,flush,write_context,
        workspace,workspace_bytes,filesystem_block_count_out);
}
