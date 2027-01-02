/* HIOS bounded ext4 formatter and offline-check tests. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "hios_ext4.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#define DEVICE_BLOCK_SIZE 512u
#define DEVICE_BLOCKS 50000u
#define PARTITION_START 8u
#define PARTITION_DEVICE_BLOCKS 4096u
#define PARTITION_FS_BLOCKS 2048u
#define FORMAT_MAX_FS_BLOCKS 24577u
#define MULTI_GROUP_DEVICE_BLOCKS 49154u
#define MULTI_GROUP_FS_BLOCKS 24577u
#define FORMAT_BLOCK_SIZE 1024u

static uint8_t disk[DEVICE_BLOCK_SIZE*DEVICE_BLOCKS];
static unsigned checks;
typedef struct { uint32_t writes,flushes,fail_write_block,fail_flush; } format_io_t;

#define CHECK(x) do { ++checks; if (!(x)) { \
 fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); return 1; \
} } while (0)

static int memory_read(void *context,uint64_t lba,uint32_t count,
                       void *destination,size_t bytes)
{
    uint8_t *storage=context;
    if(storage==NULL||destination==NULL||count==0u||
       lba>=DEVICE_BLOCKS||(uint64_t)count>DEVICE_BLOCKS-lba||
       bytes!=(size_t)count*DEVICE_BLOCK_SIZE)return -1;
    memcpy(destination,storage+(size_t)lba*DEVICE_BLOCK_SIZE,bytes);
    return 0;
}
static int memory_write_fs_block(void *context,uint32_t block,
                                 const void *source,size_t bytes)
{
    format_io_t *io=context;
    if(io==NULL||source==NULL||block>=FORMAT_MAX_FS_BLOCKS||
       bytes!=FORMAT_BLOCK_SIZE)return -1;
    ++io->writes;
    if(io->fail_write_block!=0u&&block==io->fail_write_block)return -1;
    const size_t offset=(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+
        (size_t)block*FORMAT_BLOCK_SIZE;
    memcpy(disk+offset,source,bytes);
    return 0;
}
static int memory_flush(void *context)
{
    format_io_t *io=context;
    if(io==NULL)return -1;
    ++io->flushes;
    return io->fail_flush!=0u&&io->flushes==io->fail_flush?-1:0;
}
static hios_block_device_t make_device(void)
{
    hios_block_device_t d;
    memset(&d,0,sizeof(d));
    d.context=disk;d.block_count=DEVICE_BLOCKS;
    d.block_size=DEVICE_BLOCK_SIZE;d.max_transfer_blocks=1u;d.read=memory_read;
    return d;
}
static uint8_t *partition_bytes(void)
{return disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE;}
#ifndef HIOS_EXT4_TEST_IMAGE_DIR
#define HIOS_EXT4_TEST_IMAGE_DIR "."
#endif
#define HIOS_TEST_IMAGE_PATH_BYTES 4096u

static int make_test_image_path(char *output,size_t capacity,const char *name)
{
    if(output==NULL||capacity==0u||name==NULL||name[0]==0||
       strchr(name,'/')!=NULL||strcmp(name,".")==0||strcmp(name,"..")==0)
        return -1;
    const int written=snprintf(output,capacity,"%s/%s",
        HIOS_EXT4_TEST_IMAGE_DIR,name);
    return written<0||(size_t)written>=capacity?-1:0;
}

static void cleanup_test_image(const char *name)
{
    char path[HIOS_TEST_IMAGE_PATH_BYTES];
    if(make_test_image_path(path,sizeof(path),name)==0)
        (void)unlink(path);
}

static void cleanup_previous_test_images(void)
{
    static const char *const names[]={
        "hios-ext4-format-symlink-test.img",
        "hios-ext4-format-symlink-target.bin",
        "hios-ext4-one-group-format.img",
        "hios-ext4-small-ram-profile.img",
        "hios-ext4-multi-group-readonly.img"
    };
    for(size_t i=0u;i<sizeof(names)/sizeof(names[0]);i++)
        cleanup_test_image(names[i]);
}

static int export_partition_image(const char *name,uint32_t sector_count)
{
    char path[HIOS_TEST_IMAGE_PATH_BYTES];
    if(make_test_image_path(path,sizeof(path),name)!=0)return -1;
    const int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)return -1;
    FILE *image=fdopen(fd,"wb");
    if(image==NULL){(void)close(fd);return -1;}
    const size_t bytes=(size_t)sector_count*DEVICE_BLOCK_SIZE;
    const size_t written=fwrite(
        disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE,1u,bytes,image);
    const int close_status=fclose(image);
    return written==bytes&&close_status==0?0:-1;
}

static int test_export_partition_image_rejects_symlink(void)
{
    char candidate[HIOS_TEST_IMAGE_PATH_BYTES];
    char target[HIOS_TEST_IMAGE_PATH_BYTES];
    if(make_test_image_path(candidate,sizeof(candidate),
            "hios-ext4-format-symlink-test.img")!=0||
       make_test_image_path(target,sizeof(target),
            "hios-ext4-format-symlink-target.bin")!=0)
        return -1;
    (void)unlink(candidate);
    (void)unlink(target);
    const int target_fd=open(target,
        O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(target_fd<0)return -1;
    static const char sentinel[]="HIOS_FORMAT_TEST_SYMLINK_SENTINEL";
    const ssize_t target_written=write(target_fd,sentinel,sizeof(sentinel));
    const int target_close=close(target_fd);
    if(target_written!=(ssize_t)sizeof(sentinel)||target_close!=0){
        (void)unlink(target);
        return -1;
    }
    if(symlink(target,candidate)!=0){
        (void)unlink(target);
        return -1;
    }
    const int export_status=export_partition_image(
        "hios-ext4-format-symlink-test.img",1u);
    char observed[sizeof(sentinel)];
    memset(observed,0,sizeof(observed));
    const int read_fd=open(target,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    const ssize_t observed_bytes=read_fd<0?-1:read(read_fd,observed,sizeof(observed));
    const int read_close=read_fd<0?-1:close(read_fd);
    (void)unlink(candidate);
    (void)unlink(target);
    if(export_status==0||observed_bytes!=(ssize_t)sizeof(sentinel)||
       read_close!=0||memcmp(observed,sentinel,sizeof(sentinel))!=0)
        return -1;
    puts("HIOS_EXT4_FORMAT_TEST_IMAGE_SYMLINK_PASS nofollow=1 target_unchanged=1");
    return 0;
}

static int test_blank_format_offline_check_and_readonly_mount(void)
{
    hios_block_device_t device=make_device();
    format_io_t io;
    uint8_t format_workspace[FORMAT_BLOCK_SIZE*6u];
    uint8_t check_workspace[FORMAT_BLOCK_SIZE*4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t uuid[16];
    uint64_t block_count=0u;
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    memset(disk,0,sizeof(disk));memset(&io,0,sizeof(io));
    for(size_t i=0u;i<sizeof(uuid);++i)uuid[i]=(uint8_t)(i+1u);

    CHECK(hios_ext4_format_blank(
        &device,PARTITION_START,PARTITION_DEVICE_BLOCKS,uuid,
        memory_write_fs_block,memory_flush,&io,format_workspace,
        sizeof(format_workspace),&block_count)==HIOS_EXT4_OK);
    CHECK(block_count==PARTITION_FS_BLOCKS);
    CHECK(io.writes==7u&&io.flushes==2u);

    CHECK(hios_ext4_check_clean(
        &device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
        check_workspace,sizeof(check_workspace),
        journal_super,sizeof(journal_super),&reader,&volume,&audit)==HIOS_EXT4_OK);
    CHECK(volume.block_size==FORMAT_BLOCK_SIZE);
    CHECK(volume.filesystem_block_count==PARTITION_FS_BLOCKS);
    CHECK(volume.group_count==1u);
    CHECK(volume.feature_compat==UINT32_C(0x0004));
    CHECK(volume.recovery_required==0u);
    CHECK(audit.groups_audited==1u);
    CHECK(audit.free_blocks_count==1002u);
    CHECK(audit.free_inodes_count==118u);
    CHECK(export_partition_image(
        "hios-ext4-one-group-format.img",PARTITION_DEVICE_BLOCKS)==0);
    uint32_t inode=0u;
    CHECK(hios_ext4_lookup(&volume,2u,".",1u,&inode,
        check_workspace,sizeof(check_workspace))==HIOS_EXT4_OK&&inode==2u);
    CHECK(hios_ext4_lookup(&volume,2u,"..",2u,&inode,
        check_workspace,sizeof(check_workspace))==HIOS_EXT4_OK&&inode==2u);

    CHECK(hios_ext4_mount(&device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
        check_workspace,sizeof(check_workspace),&(hios_ext4_volume_t){0})==
        HIOS_EXT4_UNSUPPORTED);

    const unsigned writes_before=io.writes;
    CHECK(hios_ext4_format_blank(
        &device,PARTITION_START,PARTITION_DEVICE_BLOCKS,uuid,
        memory_write_fs_block,memory_flush,&io,format_workspace,
        sizeof(format_workspace),&block_count)==HIOS_EXT4_NOT_BLANK);
    CHECK(io.writes==writes_before);
    return 0;
}
static int test_small_ram_volume_journal_profile(void)
{
    hios_block_device_t device=make_device();
    format_io_t io;
    uint8_t format_workspace[FORMAT_BLOCK_SIZE*6u];
    uint8_t check_workspace[FORMAT_BLOCK_SIZE*4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t uuid[16];
    uint64_t block_count=0u;
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    memset(disk,0,sizeof(disk));
    memset(&io,0,sizeof(io));
    memset(uuid,0x6du,sizeof(uuid));

    CHECK(hios_ext4_format_blank_profile(
        &device,PARTITION_START,192u,uuid,16u,
        memory_write_fs_block,memory_flush,&io,format_workspace,
        sizeof(format_workspace),&block_count)==HIOS_EXT4_OK);
    CHECK(block_count==96u);
    CHECK(io.flushes==2u);
    CHECK(hios_ext4_check_clean(
        &device,PARTITION_START,192u,check_workspace,
        sizeof(check_workspace),journal_super,sizeof(journal_super),
        &reader,&volume,&audit)==HIOS_EXT4_OK);
    CHECK(reader.info.file_bytes==(UINT64_C(16)*FORMAT_BLOCK_SIZE));
    CHECK(volume.filesystem_block_count==96u);
    CHECK(volume.recovery_required==0u);
    CHECK(audit.groups_audited==1u);
    CHECK(export_partition_image(
        "hios-ext4-small-ram-profile.img",192u)==0);
    return 0;
}

static int test_formatter_fail_closed_on_injected_write_and_flush(void)
{
    hios_block_device_t device=make_device();format_io_t io;
    uint8_t workspace[FORMAT_BLOCK_SIZE*6u],uuid[16];uint64_t blocks=0u;
    memset(uuid,0x42,sizeof(uuid));memset(disk,0,sizeof(disk));memset(&io,0,sizeof(io));
    io.fail_write_block=1045u;
    CHECK(hios_ext4_format_blank(&device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
        uuid,memory_write_fs_block,memory_flush,&io,workspace,sizeof(workspace),
        &blocks)==HIOS_EXT4_BLOCK_ERROR);
    CHECK(io.flushes==0u);
    CHECK(memcmp(partition_bytes()+FORMAT_BLOCK_SIZE,
        (uint8_t[FORMAT_BLOCK_SIZE]){0},FORMAT_BLOCK_SIZE)==0);

    memset(disk,0,sizeof(disk));memset(&io,0,sizeof(io));io.fail_flush=1u;
    CHECK(hios_ext4_format_blank(&device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
        uuid,memory_write_fs_block,memory_flush,&io,workspace,sizeof(workspace),
        &blocks)==HIOS_EXT4_BLOCK_ERROR);
    CHECK(io.flushes==1u);
    CHECK(memcmp(partition_bytes()+FORMAT_BLOCK_SIZE,
        (uint8_t[FORMAT_BLOCK_SIZE]){0},FORMAT_BLOCK_SIZE)==0);
    return 0;
}
static int test_blank_check_refuses_nonzero_and_unsupported_geometry(void)
{
    hios_block_device_t device=make_device();format_io_t io;
    uint8_t workspace[FORMAT_BLOCK_SIZE*5u],uuid[16];uint64_t blocks=0u;
    memset(uuid,0x11,sizeof(uuid));memset(disk,0,sizeof(disk));
    partition_bytes()[500u]=1u;memset(&io,0,sizeof(io));
    CHECK(hios_ext4_format_blank(&device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
        uuid,memory_write_fs_block,memory_flush,&io,workspace,sizeof(workspace),
        &blocks)==HIOS_EXT4_NOT_BLANK);
    CHECK(io.writes==0u);
    CHECK(hios_ext4_format_blank(&device,PARTITION_START,100u,uuid,
        memory_write_fs_block,memory_flush,&io,workspace,sizeof(workspace),
        &blocks)==HIOS_EXT4_UNSUPPORTED);
    return 0;
}
static int test_multi_group_format_and_sparse_super_audit(void)
{
    hios_block_device_t device=make_device();
    format_io_t io;
    uint8_t format_workspace[FORMAT_BLOCK_SIZE*6u];
    uint8_t check_workspace[FORMAT_BLOCK_SIZE*4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t uuid[16];
    uint64_t blocks=0u;
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    hios_ext4_group_info_t group1,group2;
    memset(disk,0,sizeof(disk));
    memset(&io,0,sizeof(io));
    for(size_t i=0u;i<sizeof(uuid);++i)uuid[i]=(uint8_t)(0xa0u+i);

    CHECK(hios_ext4_format_blank(
        &device,PARTITION_START,MULTI_GROUP_DEVICE_BLOCKS,uuid,
        memory_write_fs_block,memory_flush,&io,format_workspace,
        sizeof(format_workspace),&blocks)==HIOS_EXT4_OK);
    CHECK(blocks==MULTI_GROUP_FS_BLOCKS);
    CHECK(io.flushes==2u);

    CHECK(hios_ext4_check_clean(
        &device,PARTITION_START,MULTI_GROUP_DEVICE_BLOCKS,
        check_workspace,sizeof(check_workspace),
        journal_super,sizeof(journal_super),&reader,&volume,&audit)==HIOS_EXT4_OK);
    CHECK(volume.filesystem_block_count==MULTI_GROUP_FS_BLOCKS);
    CHECK(volume.group_count==3u);
    CHECK(volume.inode_count==384u);
    CHECK(audit.groups_audited==3u);
    CHECK(audit.free_blocks_count==23493u);
    CHECK(audit.free_inodes_count==374u);

    CHECK(hios_ext4_group_audit(&volume,1u,check_workspace,
        sizeof(check_workspace),&group1)==HIOS_EXT4_OK);
    CHECK(group1.block_bitmap_block==8195u);
    CHECK(group1.free_blocks_count==8172u);
    CHECK(hios_ext4_group_audit(&volume,2u,check_workspace,
        sizeof(check_workspace),&group2)==HIOS_EXT4_OK);
    CHECK(group2.block_bitmap_block==16385u);
    CHECK(group2.free_blocks_count==8174u);

    /* Backup superblock/GDT for sparse group 1 are present and identify group 1. */
    const uint8_t *backup_super=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+
        (size_t)8193u*FORMAT_BLOCK_SIZE;
    CHECK((uint16_t)(backup_super[0x5au]|((uint16_t)backup_super[0x5bu]<<8))==1u);
    CHECK((uint16_t)(backup_super[0x38u]|((uint16_t)backup_super[0x39u]<<8))==
          UINT16_C(0xef53));
    const uint8_t *primary_gdt=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+
        (size_t)2u*FORMAT_BLOCK_SIZE;
    const uint8_t *backup_gdt=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+
        (size_t)8194u*FORMAT_BLOCK_SIZE;
    CHECK(memcmp(primary_gdt,backup_gdt,FORMAT_BLOCK_SIZE)==0);
    CHECK(export_partition_image(
        "hios-ext4-multi-group-readonly.img",
        MULTI_GROUP_DEVICE_BLOCKS)==0);

    const unsigned writes_before=io.writes;
    CHECK(hios_ext4_format_blank(
        &device,PARTITION_START,MULTI_GROUP_DEVICE_BLOCKS,uuid,
        memory_write_fs_block,memory_flush,&io,format_workspace,
        sizeof(format_workspace),&blocks)==HIOS_EXT4_NOT_BLANK);
    CHECK(io.writes==writes_before);
    return 0;
}


typedef struct { uint64_t block_count, reads; uint32_t writes, flushes; } sparse_format_io_t;
static int sparse_zero_read(void *context,uint64_t lba,uint32_t count,
                            void *destination,size_t bytes)
{
    sparse_format_io_t *io=context;
    if(io==NULL||destination==NULL||count==0u||
       lba>=io->block_count||(uint64_t)count>io->block_count-lba||
       bytes!=(size_t)count*DEVICE_BLOCK_SIZE)return -1;
    memset(destination,0,bytes);
    ++io->reads;
    return 0;
}
static int sparse_count_write(void *context,uint32_t block,
                              const void *source,size_t bytes)
{
    sparse_format_io_t *io=context;
    if(io==NULL||source==NULL||bytes!=FORMAT_BLOCK_SIZE||
       (uint64_t)block>=UINT32_MAX)return -1;
    ++io->writes;
    return 0;
}
static int sparse_count_flush(void *context)
{
    sparse_format_io_t *io=context;
    if(io==NULL)return -1;
    ++io->flushes;
    return 0;
}
static int test_formatter_accepts_geometry_above_512_mib(void)
{
    enum { GROUPS=65 };
    const uint64_t fs_blocks=UINT64_C(1)+(uint64_t)GROUPS*8192u;
    sparse_format_io_t io;
    hios_block_device_t device;
    uint8_t workspace[FORMAT_BLOCK_SIZE*8u];
    uint8_t uuid[16];
    uint64_t formatted_blocks=0u;
    memset(&io,0,sizeof(io));
    memset(&device,0,sizeof(device));
    memset(uuid,0x65,sizeof(uuid));
    io.block_count=fs_blocks*2u;
    device.context=&io;
    device.block_count=io.block_count;
    device.block_size=DEVICE_BLOCK_SIZE;
    device.max_transfer_blocks=2u;
    device.read=sparse_zero_read;
    CHECK(hios_ext4_format_blank(
        &device,0u,io.block_count,uuid,
        sparse_count_write,sparse_count_flush,&io,
        workspace,sizeof(workspace),&formatted_blocks)==HIOS_EXT4_OK);
    CHECK(formatted_blocks==fs_blocks);
    CHECK(io.reads==fs_blocks);
    CHECK(io.writes>GROUPS*2u);
    CHECK(io.flushes==2u);
    printf("HIOS_EXT4_FORMAT_LARGE_GEOMETRY_PASS groups=%u blocks=%llu bytes=%llu gdt_blocks=3\n",
        GROUPS,(unsigned long long)formatted_blocks,
        (unsigned long long)(formatted_blocks*FORMAT_BLOCK_SIZE));
    return 0;
}

int main(void)
{
    cleanup_previous_test_images();
    if(test_export_partition_image_rejects_symlink()!=0||
       test_blank_format_offline_check_and_readonly_mount()!=0||
       test_small_ram_volume_journal_profile()!=0||
       test_formatter_fail_closed_on_injected_write_and_flush()!=0||
       test_blank_check_refuses_nonzero_and_unsupported_geometry()!=0||
       test_multi_group_format_and_sparse_super_audit()!=0||
       test_formatter_accepts_geometry_above_512_mib()!=0)return 1;
    printf("HIOS_EXT4_FORMAT_TEST_PASS checks=%u geometry=1k-multi-group-sparse-super-jbd2-v2 journal_blocks=1024 "
           "blank_preflight=1 durable_barriers=2 offline_check=1 physical_access=0\n",checks);
    return 0;
}
