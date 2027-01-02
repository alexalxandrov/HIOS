/* HIOS block/GPT regression tests. SPDX-License-Identifier: MIT. */
#include "hios_block.h"
#include "hios_gpt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_BLOCK_SIZE 512u
#define TEST_BLOCK_COUNT 10000u
#define TEST_ARRAY_LBA 2u
#define TEST_ARRAY_BACKUP_LBA 9967u
#define TEST_ARRAY_BYTES (128u * 128u)
#define TEST_ARRAY_SECTORS (TEST_ARRAY_BYTES / TEST_BLOCK_SIZE)

static uint8_t disk[TEST_BLOCK_COUNT * TEST_BLOCK_SIZE];
static uint8_t workspace[TEST_ARRAY_BYTES + TEST_BLOCK_SIZE];
static unsigned checks;
static int mutate_primary_after_backup_array_read;

#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; \
} } while (0)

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
    uint32_t c=0xffffffffu;
    for(size_t i=0;i<n;i++) { c^=p[i]; for(unsigned b=0;b<8;b++) c=(c>>1)^(0xedb88320u & (uint32_t)-(int32_t)(c&1u)); }
    return ~c;
}
static uint32_t header_crc(uint8_t *h)
{
    uint8_t copy[TEST_BLOCK_SIZE]; memcpy(copy,h,TEST_BLOCK_SIZE); memset(copy+16,0,4); return crc32(copy,92);
}
static int memory_read(void *context,uint64_t lba,uint32_t count,void *dst,size_t bytes)
{
    uint8_t *source=(uint8_t *)context;
    if (lba>=TEST_BLOCK_COUNT || count>TEST_BLOCK_COUNT-lba || bytes!=(size_t)count*TEST_BLOCK_SIZE) return -1;
    memcpy(dst,source+(size_t)lba*TEST_BLOCK_SIZE,bytes);
    if(mutate_primary_after_backup_array_read!=0&&count==1u&&
       lba==TEST_ARRAY_BACKUP_LBA+TEST_ARRAY_SECTORS-1u){
        uint8_t *primary=disk+(size_t)TEST_ARRAY_LBA*TEST_BLOCK_SIZE;
        put64(primary+32u,300u);
        put64(primary+40u,399u);
        mutate_primary_after_backup_array_read=0;
    }
    return 0;
}
static hios_block_device_t device(void)
{
    hios_block_device_t d={disk,TEST_BLOCK_COUNT,TEST_BLOCK_SIZE,128u,memory_read}; return d;
}
static void write_header(uint64_t at,uint64_t backup,uint64_t entries)
{
    uint8_t *h=disk+(size_t)at*TEST_BLOCK_SIZE;
    memset(h,0,TEST_BLOCK_SIZE); memcpy(h,"EFI PART",8); put32(h+8,0x00010000u); put32(h+12,92);
    put64(h+24,at); put64(h+32,backup); put64(h+40,34); put64(h+48,9966);
    memset(h+56,0x5a,16); put64(h+72,entries); put32(h+80,128); put32(h+84,128);
    put32(h+88,crc32(disk+(size_t)entries*TEST_BLOCK_SIZE,TEST_ARRAY_BYTES));
    put32(h+16,header_crc(h));
}
static void rebuild_headers(void)
{
    write_header(1,TEST_BLOCK_COUNT-1,TEST_ARRAY_LBA);
    write_header(TEST_BLOCK_COUNT-1,1,TEST_ARRAY_BACKUP_LBA);
}
static void build_disk(void)
{
    mutate_primary_after_backup_array_read=0;
    memset(disk,0,sizeof(disk));
    uint8_t *mbr=disk; mbr[446+4]=0xee; put32(mbr+446+8,1); put32(mbr+446+12,TEST_BLOCK_COUNT-1); mbr[510]=0x55; mbr[511]=0xaa;
    uint8_t *entry=disk+(size_t)TEST_ARRAY_LBA*TEST_BLOCK_SIZE;
    memset(entry,0,TEST_ARRAY_BYTES); memset(entry,0x11,16); memset(entry+16,0x22,16); put64(entry+32,100); put64(entry+40,199);
    memcpy(disk+(size_t)TEST_ARRAY_BACKUP_LBA*TEST_BLOCK_SIZE,entry,TEST_ARRAY_BYTES);
    rebuild_headers();
}

int main(void)
{
    hios_block_device_t d=device();
    uint8_t one[TEST_BLOCK_SIZE];
    CHECK(hios_block_device_validate(&d)==HIOS_BLOCK_OK);
    CHECK(hios_block_read(&d,0,1,one,sizeof(one))==HIOS_BLOCK_OK);
    CHECK(hios_block_read(&d,TEST_BLOCK_COUNT-1,2,one,sizeof(one))==HIOS_BLOCK_OUT_OF_RANGE);
    CHECK(hios_block_read(&d,0,129,one,sizeof(one))==HIOS_BLOCK_REQUEST_TOO_LARGE);
    CHECK(hios_block_read(&d,0,1,one,TEST_BLOCK_SIZE-1)==HIOS_BLOCK_BUFFER_TOO_SMALL);
    CHECK(hios_block_read(&d,0,0,one,sizeof(one))==HIOS_BLOCK_BAD_ARGUMENT);

    build_disk();
    hios_gpt_info_t info;
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==HIOS_GPT_OK);
    CHECK(info.partition_count==1 && info.entry_count==128 && info.block_size==512);
    CHECK(info.primary_entries_lba==2 && info.backup_entries_lba==TEST_ARRAY_BACKUP_LBA);
    hios_gpt_partition_t partition;
    CHECK(hios_gpt_get_partition(&d,workspace,sizeof(workspace),0,&partition)==HIOS_GPT_OK);
    CHECK(partition.first_lba==100 && partition.last_lba==199 && partition.type_guid[0]==0x11);
    CHECK(hios_gpt_get_partition(&d,workspace,sizeof(workspace),1,&partition)==HIOS_GPT_BAD_PARTITION);
    d.max_transfer_blocks=8u;
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==HIOS_GPT_OK);
    d.max_transfer_blocks=128u;

    /* Distinct primary/backup arrays with a deliberate CRC32 collision. */
    build_disk();
    uint8_t *primary_entries=disk+(size_t)TEST_ARRAY_LBA*TEST_BLOCK_SIZE;
    uint8_t *backup_entries=disk+(size_t)TEST_ARRAY_BACKUP_LBA*TEST_BLOCK_SIZE;
    backup_entries[56u]^=0x01u;
    backup_entries[124u]=0x22u;
    backup_entries[125u]=0x98u;
    backup_entries[126u]=0x3du;
    backup_entries[127u]=0x65u;
    CHECK(memcmp(primary_entries,backup_entries,TEST_ARRAY_BYTES)!=0);
    CHECK(crc32(primary_entries,TEST_ARRAY_BYTES)==
          crc32(backup_entries,TEST_ARRAY_BYTES));
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==
          HIOS_GPT_BACKUP_MISMATCH);

    /* Partition selection must use the validated snapshot, not reread media. */
    build_disk();
    mutate_primary_after_backup_array_read=1;
    CHECK(hios_gpt_get_partition(&d,workspace,sizeof(workspace),0,&partition)==
          HIOS_GPT_OK);
    CHECK(mutate_primary_after_backup_array_read==0);
    CHECK(partition.first_lba==100u&&partition.last_lba==199u);

    build_disk(); disk[512+16]^=0x80;
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==HIOS_GPT_BAD_HEADER_CRC);

    build_disk(); disk[(size_t)TEST_ARRAY_LBA*TEST_BLOCK_SIZE+64]^=0x01;
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==HIOS_GPT_BAD_ARRAY_CRC);

    build_disk();
    uint8_t *entries=disk+(size_t)TEST_ARRAY_LBA*TEST_BLOCK_SIZE;
    memset(entries+128,0,128); memset(entries+128,0x33,16); memset(entries+144,0x44,16);
    put64(entries+160,150); put64(entries+168,250);
    memcpy(disk+(size_t)TEST_ARRAY_BACKUP_LBA*TEST_BLOCK_SIZE,entries,TEST_ARRAY_BYTES);
    rebuild_headers();
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==HIOS_GPT_OVERLAP);

    build_disk();
    entries=disk+(size_t)TEST_ARRAY_LBA*TEST_BLOCK_SIZE;
    put64(entries+128+48,1u);
    memcpy(disk+(size_t)TEST_ARRAY_BACKUP_LBA*TEST_BLOCK_SIZE,entries,TEST_ARRAY_BYTES);
    rebuild_headers();
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==HIOS_GPT_BAD_PARTITION);

    build_disk(); disk[446+4]=0x07;
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==HIOS_GPT_UNSUPPORTED);

    build_disk();
    uint8_t *backup=disk+(size_t)(TEST_BLOCK_COUNT-1)*TEST_BLOCK_SIZE;
    backup[56]^=1; put32(backup+16,header_crc(backup));
    CHECK(hios_gpt_validate(&d,workspace,sizeof(workspace),&info)==HIOS_GPT_BACKUP_MISMATCH);

    build_disk();
    CHECK(hios_gpt_validate(&d,workspace,16,&info)==HIOS_GPT_WORKSPACE_TOO_SMALL);
    puts("HIOS_STORAGE_TEST_PASS");
    printf("HIOS_STORAGE_TEST_CHECKS=%u\n",checks);
    return 0;
}
