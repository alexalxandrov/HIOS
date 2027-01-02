/* HIOS read-only GPT-to-ext2 mount integration tests. SPDX-License-Identifier: MIT. */
#include "hios_storage.h"
#include <stdio.h>
#include <string.h>

#define DEV_BLOCK 512u
#define DEV_BLOCKS 256u
#define PART_START 40u
#define PART_BLOCKS 128u
#define FS_BLOCK 1024u
#define FS_BLOCKS 64u
#define ARRAY_LBA 2u
#define BACKUP_ARRAY_LBA 222u
#define ARRAY_BYTES (128u * 128u)

static uint8_t disk[DEV_BLOCK * DEV_BLOCKS];
static uint8_t workspace[HIOS_STORAGE_WORKSPACE_BYTES];
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static void put16(uint8_t *p, uint16_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
}
static void put32(uint8_t *p, uint32_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
static void put64(uint8_t *p, uint64_t v)
{
    put32(p,(uint32_t)v); put32(p+4,(uint32_t)(v>>32));
}
static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t crc=0xffffffffu;
    for(size_t i=0;i<n;i++) {
        crc^=p[i];
        for(unsigned bit=0;bit<8;bit++)
            crc=(crc>>1)^(0xedb88320u & (uint32_t)-(int32_t)(crc&1u));
    }
    return ~crc;
}
static uint32_t header_crc(const uint8_t *header)
{
    uint8_t copy[DEV_BLOCK];
    memcpy(copy,header,sizeof(copy));
    memset(copy+16,0,4);
    return crc32(copy,92);
}
static int memory_read(void *context,uint64_t lba,uint32_t count,void *dst,size_t bytes)
{
    uint8_t *source=(uint8_t *)context;
    if(lba>=DEV_BLOCKS||count>DEV_BLOCKS-lba||bytes!=(size_t)count*DEV_BLOCK)return -1;
    memcpy(dst,source+(size_t)lba*DEV_BLOCK,bytes);
    return 0;
}
static hios_block_device_t make_device(void)
{
    hios_block_device_t d={disk,DEV_BLOCKS,DEV_BLOCK,1u,memory_read};
    return d;
}
static uint8_t *fs_block(uint32_t index)
{
    return disk+(size_t)PART_START*DEV_BLOCK+(size_t)index*FS_BLOCK;
}
static void set_dir(uint8_t *p,uint32_t inode,uint16_t rec,uint8_t namelen,uint8_t type,const char *name)
{
    put32(p,inode);put16(p+4,rec);p[6]=namelen;p[7]=type;memcpy(p+8,name,namelen);
}
static void bitmap_set(uint8_t *bitmap,uint32_t bit)
{
    bitmap[bit/8u]|=(uint8_t)(1u<<(bit%8u));
}
static void build_ext2(void)
{
    uint8_t *sb=disk+(size_t)PART_START*DEV_BLOCK+1024u;
    put32(sb,16u);put32(sb+4,FS_BLOCKS);put32(sb+20,1u);put32(sb+24,0u);
    put32(sb+32,63u);put32(sb+40,16u);put16(sb+56,0xef53u);put16(sb+58,1u);
    put32(sb+76,1u);put32(sb+84,11u);put16(sb+88,128u);
    put32(sb+96,0x2u);put32(sb+100,0x2u);
    put32(fs_block(2u),3u);
    put32(fs_block(2u)+4u,4u);
    put32(fs_block(2u)+8u,5u);
    for(uint32_t block=1u;block<=8u;block++)
        bitmap_set(fs_block(3u),block-1u);
    for(uint32_t inode=1u;inode<=3u;inode++)
        bitmap_set(fs_block(4u),inode-1u);
    uint8_t *itable=fs_block(5u);
    uint8_t *root=itable+128u;put16(root,0x41edu);put32(root+4,FS_BLOCK);put32(root+40,7u);
    uint8_t *file=itable+256u;put16(file,0x81a4u);put32(file+4,12u);put32(file+40,8u);
    set_dir(fs_block(7u),2u,12u,1u,2u,".");
    set_dir(fs_block(7u)+12u,2u,12u,2u,2u,"..");
    set_dir(fs_block(7u)+24u,3u,1000u,9u,1u,"hello.txt");
    memcpy(fs_block(8u),"hello world!",12u);
}
static void write_gpt_header(uint64_t at,uint64_t backup,uint64_t entries)
{
    uint8_t *h=disk+(size_t)at*DEV_BLOCK;
    memset(h,0,DEV_BLOCK);memcpy(h,"EFI PART",8u);
    put32(h+8,0x00010000u);put32(h+12,92u);
    put64(h+24,at);put64(h+32,backup);
    put64(h+40,34u);put64(h+48,221u);
    memset(h+56,0x5a,16u);
    put64(h+72,entries);put32(h+80,128u);put32(h+84,128u);
    put32(h+88,crc32(disk+(size_t)entries*DEV_BLOCK,ARRAY_BYTES));
    put32(h+16,header_crc(h));
}
static void build_disk(void)
{
    memset(disk,0,sizeof(disk));
    uint8_t *mbr=disk;
    mbr[446u+4u]=0xeeu;put32(mbr+446u+8u,1u);put32(mbr+446u+12u,DEV_BLOCKS-1u);
    mbr[510]=0x55u;mbr[511]=0xaau;

    uint8_t *entries=disk+(size_t)ARRAY_LBA*DEV_BLOCK;
    memset(entries,0,ARRAY_BYTES);
    memset(entries,0x11,16u);memset(entries+16u,0x22,16u);
    put64(entries+32u,PART_START);put64(entries+40u,PART_START+PART_BLOCKS-1u);
    memcpy(disk+(size_t)BACKUP_ARRAY_LBA*DEV_BLOCK,entries,ARRAY_BYTES);
    write_gpt_header(1u,DEV_BLOCKS-1u,ARRAY_LBA);
    write_gpt_header(DEV_BLOCKS-1u,1u,BACKUP_ARRAY_LBA);
    build_ext2();
}

int main(void)
{
    hios_block_device_t device=make_device();
    hios_ext2_volume_t volume;
    char text[16]={0};
    build_disk();
    CHECK(hios_storage_mount_gpt_ext2(&device,0u,workspace,sizeof(workspace),&volume)==HIOS_STORAGE_OK);
    CHECK(volume.partition_start_lba==PART_START);
    CHECK(volume.partition_block_count==PART_BLOCKS);
    CHECK(hios_block_read(&device,0u,1u,&device,DEV_BLOCK)==HIOS_BLOCK_BAD_ARGUMENT);
    CHECK(hios_gpt_validate(&device,workspace,sizeof(workspace),
          (hios_gpt_info_t *)(void *)workspace)==HIOS_GPT_BAD_ARGUMENT);
    CHECK(hios_gpt_get_partition(&device,workspace,sizeof(workspace),0u,
          (hios_gpt_partition_t *)(void *)workspace)==HIOS_GPT_BAD_ARGUMENT);
    CHECK(hios_storage_mount_gpt_ext2(&device,0u,workspace,sizeof(workspace),
          (hios_ext2_volume_t *)(void *)workspace)==HIOS_STORAGE_BAD_ARGUMENT);
    CHECK(hios_storage_mount_gpt_ext2((const hios_block_device_t *)(const void *)&volume,
          0u,workspace,sizeof(workspace),&volume)==HIOS_STORAGE_BAD_ARGUMENT);
    CHECK(hios_ext2_read(&volume,3u,0u,text,12u,workspace,sizeof(workspace))==HIOS_EXT2_OK);
    CHECK(memcmp(text,"hello world!",12u)==0);
    CHECK(hios_storage_mount_gpt_ext2(&device,1u,workspace,sizeof(workspace),&volume)==HIOS_STORAGE_GPT_ERROR);
    CHECK(hios_storage_mount_gpt_ext2(&device,0u,workspace,16u,&volume)==HIOS_STORAGE_WORKSPACE_TOO_SMALL);

    build_disk();
    disk[DEV_BLOCK+16u]^=1u;
    CHECK(hios_storage_mount_gpt_ext2(&device,0u,workspace,sizeof(workspace),&volume)==HIOS_STORAGE_GPT_ERROR);

    build_disk();
    uint8_t *sb=disk+(size_t)PART_START*DEV_BLOCK+1024u;
    put16(sb+56u,0u);
    CHECK(hios_storage_mount_gpt_ext2(&device,0u,workspace,sizeof(workspace),&volume)==HIOS_STORAGE_EXT2_ERROR);

    puts("HIOS_STORAGE_MOUNT_TEST_PASS");
    printf("HIOS_STORAGE_MOUNT_TEST_CHECKS=%u\n",checks);
    return 0;
}
