/* HIOS blank-volume ext4 formatter. SPDX-License-Identifier: MIT. */
#include "hios_ext4.h"

#include <stdint.h>
#include <string.h>

#define FORMAT_BLOCK_SIZE 1024u
#define FORMAT_GROUP_BLOCKS 8192u
#define FORMAT_INODES 128u
#define FORMAT_JOURNAL_INODE 8u
#define FORMAT_JOURNAL_START 21u
#define FORMAT_JOURNAL_BLOCKS 128u
#define FORMAT_ROOT_BLOCK 149u
#define FORMAT_INODE_TABLE_START 5u
#define FORMAT_INODE_TABLE_BLOCKS 16u
#define FORMAT_UUID_OFFSET 0x68u
#define FORMAT_EXTENT_FLAG UINT32_C(0x00080000)
#define FORMAT_FEATURE_COMPAT_HAS_JOURNAL UINT32_C(0x0004)
#define FORMAT_FEATURE_INCOMPAT UINT32_C(0x0042)
#define FORMAT_FEATURE_RO_COMPAT UINT32_C(0x0001)

static void write_le16(uint8_t *p,uint16_t v)
{p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void write_le32(uint8_t *p,uint32_t v)
{p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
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
static int format_write(
    hios_ext4_write_fs_block_fn write_fn,void *context,
    uint32_t block,const uint8_t *bytes)
{
    return write_fn(context,block,bytes,FORMAT_BLOCK_SIZE);
}
static void make_extent_root(
    uint8_t *root,uint16_t length,uint32_t physical_block)
{
    write_le16(root+0u,UINT16_C(0xf30a));
    write_le16(root+2u,1u);
    write_le16(root+4u,4u);
    write_le16(root+6u,0u);
    write_le32(root+12u,0u);
    write_le16(root+16u,length);
    write_le16(root+18u,0u);
    write_le32(root+20u,physical_block);
}
static void make_root_inode(uint8_t *inode)
{
    write_le16(inode+0u,UINT16_C(0x41ed)); /* directory 0755 */
    write_le32(inode+4u,FORMAT_BLOCK_SIZE);
    write_le16(inode+26u,2u);
    write_le32(inode+28u,2u); /* one 1-KiB data block */
    write_le32(inode+32u,FORMAT_EXTENT_FLAG);
    write_le32(inode+100u,1u);
    make_extent_root(inode+40u,1u,FORMAT_ROOT_BLOCK);
}
static void make_journal_inode(uint8_t *inode)
{
    write_le16(inode+0u,UINT16_C(0x8180)); /* regular file 0600 */
    write_le32(inode+4u,FORMAT_JOURNAL_BLOCKS*FORMAT_BLOCK_SIZE);
    write_le16(inode+26u,1u);
    write_le32(inode+28u,FORMAT_JOURNAL_BLOCKS*2u);
    write_le32(inode+32u,FORMAT_EXTENT_FLAG);
    write_le32(inode+100u,1u);
    make_extent_root(inode+40u,(uint16_t)FORMAT_JOURNAL_BLOCKS,
                     FORMAT_JOURNAL_START);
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
static void make_group_descriptor(uint8_t *gdt,uint32_t free_blocks)
{
    memset(gdt,0,FORMAT_BLOCK_SIZE);
    write_le32(gdt+0u,3u);
    write_le32(gdt+4u,4u);
    write_le32(gdt+8u,FORMAT_INODE_TABLE_START);
    write_le16(gdt+12u,(uint16_t)free_blocks);
    write_le16(gdt+14u,(uint16_t)(FORMAT_INODES-10u));
    write_le16(gdt+16u,1u);
}
static void make_block_bitmap(uint8_t *bitmap,uint32_t valid_bits)
{
    memset(bitmap,0xff,FORMAT_BLOCK_SIZE);
    for(uint32_t bit=149u;bit<valid_bits;bit++)
        bitmap[bit/8u]&=(uint8_t)~(1u<<(bit%8u));
}
static void make_inode_bitmap(uint8_t *bitmap)
{
    memset(bitmap,0xff,FORMAT_BLOCK_SIZE);
    for(uint32_t bit=10u;bit<FORMAT_INODES;bit++)
        bitmap[bit/8u]&=(uint8_t)~(1u<<(bit%8u));
}
static void make_ext4_superblock(
    uint8_t *super,const uint8_t uuid[16],
    uint32_t filesystem_blocks,uint32_t free_blocks)
{
    memset(super,0,FORMAT_BLOCK_SIZE);
    write_le32(super+0x00u,FORMAT_INODES);
    write_le32(super+0x04u,filesystem_blocks);
    write_le32(super+0x0cu,free_blocks);
    write_le32(super+0x10u,FORMAT_INODES-10u);
    write_le32(super+0x14u,1u); /* first data block for 1-KiB filesystems */
    write_le32(super+0x18u,0u); /* log block size 0 = 1024 */
    write_le32(super+0x1cu,0u); /* log cluster size */
    write_le32(super+0x20u,FORMAT_GROUP_BLOCKS);
    write_le32(super+0x24u,FORMAT_GROUP_BLOCKS);
    write_le32(super+0x28u,FORMAT_INODES);
    write_le16(super+0x38u,UINT16_C(0xef53));
    write_le16(super+0x3au,1u); /* valid filesystem */
    write_le16(super+0x3cu,1u); /* continue on errors */
    write_le16(super+0x4cu,1u); /* dynamic revision */
    write_le32(super+0x54u,11u); /* first non-reserved inode */
    write_le16(super+0x58u,128u);
    write_le32(super+0x5cu,FORMAT_FEATURE_COMPAT_HAS_JOURNAL);
    write_le32(super+0x60u,FORMAT_FEATURE_INCOMPAT);
    write_le32(super+0x64u,FORMAT_FEATURE_RO_COMPAT);
    memcpy(super+FORMAT_UUID_OFFSET,uuid,16u);
    write_le32(super+0xe0u,FORMAT_JOURNAL_INODE);
    write_le16(super+0xfeu,32u); /* group descriptor size */
}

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
    if(filesystem_block_count_out!=NULL)*filesystem_block_count_out=0u;
    if(device==NULL||filesystem_uuid==NULL||write_fs_block==NULL||
       flush==NULL||write_context==NULL||workspace==NULL||
       filesystem_block_count_out==NULL||uuid_is_zero(filesystem_uuid))
        return HIOS_EXT4_BAD_ARGUMENT;
    if(hios_block_device_validate(device)!=HIOS_BLOCK_OK||
       device->block_size>FORMAT_BLOCK_SIZE||
       FORMAT_BLOCK_SIZE%device->block_size!=0u||
       partition_start_lba>=device->block_count||
       partition_block_count==0u||
       partition_block_count>device->block_count-partition_start_lba)
        return HIOS_EXT4_BAD_GEOMETRY;

    const size_t required_workspace=(size_t)FORMAT_BLOCK_SIZE*5u;
    if(workspace_bytes<required_workspace)
        return HIOS_EXT4_BUFFER_TOO_SMALL;
    const uint64_t bytes_per_sector=device->block_size;
    if(partition_block_count>UINT64_MAX/bytes_per_sector)
        return HIOS_EXT4_BAD_GEOMETRY;
    const uint64_t partition_bytes=partition_block_count*bytes_per_sector;
    if(partition_bytes%FORMAT_BLOCK_SIZE!=0u)
        return HIOS_EXT4_BAD_GEOMETRY;
    const uint64_t filesystem_blocks=partition_bytes/FORMAT_BLOCK_SIZE;
    if(filesystem_blocks<256u||filesystem_blocks>FORMAT_GROUP_BLOCKS)
        return HIOS_EXT4_UNSUPPORTED;
    const uint32_t valid_group_blocks=(uint32_t)filesystem_blocks-1u;
    const uint32_t free_blocks=valid_group_blocks-149u;
    const uint32_t sectors_per_fs_block=
        FORMAT_BLOCK_SIZE/device->block_size;

    uint8_t *scan=(uint8_t *)workspace;
    for(uint64_t block=0u;block<filesystem_blocks;block++){
        const uint64_t lba=partition_start_lba+block*sectors_per_fs_block;
        uint32_t sectors_done=0u;
        while(sectors_done<sectors_per_fs_block){
            uint32_t chunk=sectors_per_fs_block-sectors_done;
            if(chunk>device->max_transfer_blocks)
                chunk=device->max_transfer_blocks;
            const size_t offset=(size_t)sectors_done*device->block_size;
            const size_t bytes=(size_t)chunk*device->block_size;
            if(hios_block_read(device,lba+sectors_done,chunk,
                               scan+offset,bytes)!=HIOS_BLOCK_OK)
                return HIOS_EXT4_BLOCK_ERROR;
            sectors_done+=chunk;
        }
        if(!block_is_zero(scan,FORMAT_BLOCK_SIZE))
            return HIOS_EXT4_NOT_BLANK;
    }

    uint8_t *super=(uint8_t *)workspace;
    uint8_t *gdt=super+FORMAT_BLOCK_SIZE;
    uint8_t *block_bitmap=gdt+FORMAT_BLOCK_SIZE;
    uint8_t *inode_bitmap=block_bitmap+FORMAT_BLOCK_SIZE;
    uint8_t *inode_block=inode_bitmap+FORMAT_BLOCK_SIZE;

    make_group_descriptor(gdt,free_blocks);
    make_block_bitmap(block_bitmap,valid_group_blocks);
    make_inode_bitmap(inode_bitmap);
    memset(inode_block,0,FORMAT_BLOCK_SIZE);
    make_root_inode(inode_block+128u);
    make_journal_inode(inode_block+7u*128u);
    make_root_directory(super);

    if(format_write(write_fs_block,write_context,2u,gdt)!=0||
       format_write(write_fs_block,write_context,3u,block_bitmap)!=0||
       format_write(write_fs_block,write_context,4u,inode_bitmap)!=0||
       format_write(write_fs_block,write_context,5u,inode_block)!=0||
       format_write(write_fs_block,write_context,FORMAT_ROOT_BLOCK,super)!=0)
        return HIOS_EXT4_BLOCK_ERROR;

    hios_jbd2_superblock_info_t jbd2;
    hios_jbd2_status_t jbd_status=hios_jbd2_initialize_empty_superblock(
        super,FORMAT_BLOCK_SIZE,FORMAT_BLOCK_SIZE,
        FORMAT_JOURNAL_BLOCKS,filesystem_uuid,1u,&jbd2);
    if(jbd_status!=HIOS_JBD2_OK||
       format_write(write_fs_block,write_context,FORMAT_JOURNAL_START,super)!=0)
        return HIOS_EXT4_BLOCK_ERROR;

    if(flush(write_context)!=0)
        return HIOS_EXT4_BLOCK_ERROR;
    make_ext4_superblock(super,filesystem_uuid,
                         (uint32_t)filesystem_blocks,free_blocks);
    if(format_write(write_fs_block,write_context,1u,super)!=0||
       flush(write_context)!=0)
        return HIOS_EXT4_BLOCK_ERROR;

    *filesystem_block_count_out=filesystem_blocks;
    return HIOS_EXT4_OK;
}
