/* HIOS ext4/JBD2 writable transaction tests. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "hios_ext4_write.h"
#include "hios_vfs_recovery_replay.h"
#include "hios_vfs_ext4_backend.h"
#include "hios_vfs_rpc.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#define DEVICE_BLOCK_SIZE 512u
#define DEVICE_BLOCKS 65536u
#define PARTITION_START 8u
#define PARTITION_DEVICE_BLOCKS 32768u
#define FS_BLOCK_SIZE 1024u
#define FS_BLOCKS 16384u
#define VOLUME_ID UINT64_C(0x4558543457524954)

static uint8_t disk[DEVICE_BLOCK_SIZE*DEVICE_BLOCKS];
static uint8_t durable_disk[DEVICE_BLOCK_SIZE*DEVICE_BLOCKS];
static size_t active_image_bytes;
static unsigned checks;

typedef struct {
    uint32_t writes;
    uint32_t flushes;
    uint32_t fail_write_call;
    uint32_t fail_flush_call;
    uint32_t partial_write_call;
} test_io_t;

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
static int memory_write(void *context,uint32_t block,
                        const void *source,size_t bytes)
{
    test_io_t *io=context;
    if(io==NULL||source==NULL||block>=FS_BLOCKS||bytes!=FS_BLOCK_SIZE)
        return -1;
    ++io->writes;
    if(io->fail_write_call==io->writes)return -1;
    const size_t offset=(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+
        (size_t)block*FS_BLOCK_SIZE;
    if(io->partial_write_call==io->writes){
        memcpy(disk+offset,source,bytes/2u);
        return -1;
    }
    memcpy(disk+offset,source,bytes);
    return 0;
}
static int memory_flush(void *context)
{
    test_io_t *io=context;
    if(io==NULL)return -1;
    ++io->flushes;
    if(io->fail_flush_call==io->flushes)return -1;
    if(active_image_bytes==0u||active_image_bytes>sizeof(disk))return -1;
    memcpy(durable_disk,disk,active_image_bytes);
    return 0;
}
static void reset_test_image(void)
{
    memset(disk,0,sizeof(disk));
    memset(durable_disk,0,sizeof(durable_disk));
    active_image_bytes=(size_t)(PARTITION_START+PARTITION_DEVICE_BLOCKS)*
        DEVICE_BLOCK_SIZE;
}
static void simulate_power_loss(void)
{
    memcpy(disk,durable_disk,active_image_bytes);
}
static hios_block_device_t make_device(void)
{
    hios_block_device_t device;
    memset(&device,0,sizeof(device));
    device.context=disk;
    device.block_count=DEVICE_BLOCKS;
    device.block_size=DEVICE_BLOCK_SIZE;
    device.max_transfer_blocks=1u;
    device.read=memory_read;
    return device;
}
static uint32_t get_le32(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint32_t get_be32(const uint8_t *p)
{return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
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
        "hios-ext4-symlink-test.img",
        "hios-ext4-symlink-target.bin",
        "hios-ext4-directory-created.img",
        "hios-ext4-directory-removed.img",
        "hios-ext4-directory-rename.img",
        "hios-ext4-created-file.img",
        "hios-ext4-unlinked-file.img",
        "hios-ext4-recovery-needed.img"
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
            "hios-ext4-symlink-test.img")!=0||
       make_test_image_path(target,sizeof(target),
            "hios-ext4-symlink-target.bin")!=0)
        return -1;
    (void)unlink(candidate);
    (void)unlink(target);
    const int target_fd=open(target,
        O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(target_fd<0)return -1;
    static const char sentinel[]="HIOS_TEST_SYMLINK_SENTINEL";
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
        "hios-ext4-symlink-test.img",1u);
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
    puts("HIOS_EXT4_TEST_IMAGE_SYMLINK_PASS nofollow=1 target_unchanged=1");
    return 0;
}

static int format_image(hios_block_device_t *device,test_io_t *io)
{
    uint8_t workspace[FS_BLOCK_SIZE*5u];
    uint8_t uuid[16];
    uint64_t blocks=0u;
    for(size_t i=0u;i<sizeof(uuid);i++)uuid[i]=(uint8_t)(i+11u);
    return hios_ext4_format_blank(
        device,PARTITION_START,PARTITION_DEVICE_BLOCKS,uuid,
        memory_write,memory_flush,io,workspace,sizeof(workspace),&blocks)==
        HIOS_EXT4_OK&&blocks==FS_BLOCKS?0:-1;
}
static int open_clean(
    hios_block_device_t *device,
    uint8_t *workspace,
    uint8_t *journal_super,
    hios_ext4_journal_reader_t *reader,
    hios_ext4_volume_t *volume,
    hios_ext4_audit_result_t *audit)
{
    return hios_ext4_check_clean(
        device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
        workspace,FS_BLOCK_SIZE*4u,
        journal_super,HIOS_JBD2_SUPERBLOCK_BYTES,
        reader,volume,audit)==HIOS_EXT4_OK?0:-1;
}

static int test_multiblock_file_create_read_unlink(void)
{
    hios_block_device_t device=make_device();
    test_io_t io;
    uint8_t clean_workspace[FS_BLOCK_SIZE*4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    _Alignas(hios_ext4_write_result_t) uint8_t write_workspace[FS_BLOCK_SIZE*16u];
    hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    hios_ext4_write_result_t result;
    uint32_t inode=0u;
    uint8_t payload[FS_BLOCK_SIZE*3u];
    uint8_t readback[sizeof(payload)];
    for(size_t i=0u;i<sizeof(payload);i++)
        payload[i]=(uint8_t)((i*37u+11u)&0xffu);

    reset_test_image();
    memset(&io,0,sizeof(io));
    CHECK(format_image(&device,&io)==0);
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &reader,&volume,&audit)==0);
    const uint32_t free_blocks_before=volume.free_block_count;
    const uint32_t free_inodes_before=volume.free_inode_count;

    const hios_ext4_status_t multi_status=hios_ext4_create_file(
        &volume,&reader,"three-block.bin",15u,payload,sizeof(payload),
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&inode,&result);
    if(multi_status!=HIOS_EXT4_OK)
        fprintf(stderr,"MULTIBLOCK_STATUS=%d groups=%u blocks=%u free=%u inode_free=%u writes=%u flushes=%u\\n",
            (int)multi_status,volume.group_count,3u,
            volume.free_block_count,volume.free_inode_count,io.writes,io.flushes);
    CHECK(multi_status==HIOS_EXT4_OK);
    CHECK(result.ordered_blocks_written==3u);
    CHECK(result.metadata_blocks_journaled==6u);
    CHECK(volume.free_block_count==free_blocks_before-3u);
    CHECK(volume.free_inode_count==free_inodes_before-1u);

    hios_ext4_journal_reader_t remounted_reader;
    hios_ext4_volume_t remounted_volume;
    hios_ext4_audit_result_t remounted_audit;
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &remounted_reader,&remounted_volume,&remounted_audit)==0);
    uint32_t found=0u;
    CHECK(hios_ext4_lookup(&remounted_volume,2u,"three-block.bin",15u,
        &found,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(found==inode);
    size_t bytes_read=0u;
    CHECK(hios_ext4_read(&remounted_volume,found,0u,readback,sizeof(readback),
        &bytes_read,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(bytes_read==sizeof(payload));
    CHECK(memcmp(readback,payload,sizeof(payload))==0);
    hios_ext4_inode_t file_inode;
    CHECK(hios_ext4_inode_read(&remounted_volume,found,clean_workspace,
        sizeof(clean_workspace),&file_inode)==HIOS_EXT4_OK);
    CHECK(file_inode.blocks_512==6u);

    CHECK(hios_ext4_unlink_file(
        &remounted_volume,&remounted_reader,"three-block.bin",15u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_OK);
    CHECK(remounted_volume.free_block_count==free_blocks_before);
    CHECK(remounted_volume.free_inode_count==free_inodes_before);
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &reader,&volume,&audit)==0);
    CHECK(audit.free_blocks_count==free_blocks_before);
    CHECK(audit.free_inodes_count==free_inodes_before);
    CHECK(hios_ext4_lookup(&volume,2u,"three-block.bin",15u,&found,
        clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_NOT_FOUND);
    printf("HIOS_EXT4_MULTIBLOCK_FILE_PASS blocks=3 create_read_unlink=1\\n");
    return 0;
}

static int test_multigroup_create_and_unlink(void)
{
    static const uint8_t payload[]="second-group allocation and reclamation";
    hios_block_device_t device=make_device();
    test_io_t io;
    uint8_t clean_workspace[FS_BLOCK_SIZE*4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t write_workspace[FS_BLOCK_SIZE*16u];
    hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    hios_ext4_write_result_t result;
    uint32_t inode=0u;

    reset_test_image();
    memset(&io,0,sizeof(io));
    CHECK(format_image(&device,&io)==0);
    uint8_t *base=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE;
    /* Group zero is marked full; group-one counters remain unchanged. */
    memset(base+3u*FS_BLOCK_SIZE,0xff,FS_BLOCK_SIZE);
    const uint32_t remaining_free=8171u;
    base[2u*FS_BLOCK_SIZE+12u]=0u;
    base[2u*FS_BLOCK_SIZE+13u]=0u;
    base[1u*FS_BLOCK_SIZE+12u]=(uint8_t)remaining_free;
    base[1u*FS_BLOCK_SIZE+13u]=(uint8_t)(remaining_free>>8);
    base[1u*FS_BLOCK_SIZE+14u]=(uint8_t)(remaining_free>>16);
    base[1u*FS_BLOCK_SIZE+15u]=(uint8_t)(remaining_free>>24);
    base[8194u*FS_BLOCK_SIZE+12u]=0u;
    base[8194u*FS_BLOCK_SIZE+13u]=0u;
    base[8193u*FS_BLOCK_SIZE+12u]=(uint8_t)remaining_free;
    base[8193u*FS_BLOCK_SIZE+13u]=(uint8_t)(remaining_free>>8);
    base[8193u*FS_BLOCK_SIZE+14u]=(uint8_t)(remaining_free>>16);
    base[8193u*FS_BLOCK_SIZE+15u]=(uint8_t)(remaining_free>>24);
    CHECK(memory_flush(&io)==0);

    CHECK(open_clean(&device,clean_workspace,journal_super,
                     &reader,&volume,&audit)==0);
    CHECK(volume.group_count==2u);
    CHECK(audit.groups_audited==2u);
    CHECK(audit.free_blocks_count==remaining_free);
    CHECK(volume.free_inode_count==246u);

    CHECK(hios_ext4_create_file(
        &volume,&reader,"group-one.txt",13u,payload,sizeof(payload)-1u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&inode,&result)==HIOS_EXT4_OK);
    CHECK(inode==129u);
    CHECK(result.metadata_blocks_journaled==6u);
    CHECK(volume.free_block_count==remaining_free-1u);
    CHECK(volume.free_inode_count==245u);

    hios_ext4_journal_reader_t remounted_reader;
    hios_ext4_volume_t remounted_volume;
    hios_ext4_audit_result_t remounted_audit;
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &remounted_reader,&remounted_volume,&remounted_audit)==0);
    CHECK(remounted_audit.groups_audited==2u);
    CHECK(remounted_audit.free_blocks_count==remaining_free-1u);
    uint32_t found=0u;
    CHECK(hios_ext4_lookup(&remounted_volume,2u,"group-one.txt",13u,
        &found,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(found==129u);
    uint8_t readback[sizeof(payload)];
    size_t bytes_read=0u;
    CHECK(hios_ext4_read(&remounted_volume,found,0u,readback,
        sizeof(payload)-1u,&bytes_read,clean_workspace,
        sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(bytes_read==sizeof(payload)-1u);
    CHECK(memcmp(readback,payload,bytes_read)==0);

    uint32_t old_group_data_block=0u;
    int old_group_data_hole=1;
    CHECK(hios_ext4_inode_map_block(&remounted_volume,found,0u,
        clean_workspace,sizeof(clean_workspace),&old_group_data_block,
        &old_group_data_hole)==HIOS_EXT4_OK);
    CHECK(old_group_data_hole==0);
    uint8_t group_replacement[FS_BLOCK_SIZE*3u];
    for(size_t i=0u;i<sizeof(group_replacement);i++)
        group_replacement[i]=(uint8_t)((i*29u+7u)&0xffu);
    CHECK(hios_ext4_overwrite_file(
        &remounted_volume,&remounted_reader,"group-one.txt",13u,
        group_replacement,sizeof(group_replacement),memory_write,memory_flush,
        &io,write_workspace,sizeof(write_workspace),candidate,verified,&result)==
        HIOS_EXT4_OK);
    CHECK(result.metadata_blocks_journaled==4u);
    CHECK(result.ordered_blocks_written==3u);
    CHECK(remounted_volume.free_block_count==remaining_free-3u);
    CHECK(remounted_volume.free_inode_count==245u);
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &remounted_reader,&remounted_volume,&remounted_audit)==0);
    CHECK(hios_ext4_lookup(&remounted_volume,2u,"group-one.txt",13u,
        &found,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    uint32_t new_group_data_block=0u;
    int new_group_data_hole=1;
    CHECK(hios_ext4_inode_map_block(&remounted_volume,found,0u,
        clean_workspace,sizeof(clean_workspace),&new_group_data_block,
        &new_group_data_hole)==HIOS_EXT4_OK);
    CHECK(new_group_data_hole==0);
    CHECK(new_group_data_block!=old_group_data_block);
    uint8_t group_replacement_readback[sizeof(group_replacement)];
    bytes_read=0u;
    hios_ext4_inode_t replacement_inode;
    const hios_ext4_status_t inode_status=hios_ext4_inode_read(
        &remounted_volume,found,clean_workspace,sizeof(clean_workspace),
        &replacement_inode);
    uint32_t mapped0=0u,mapped1=0u,mapped2=0u;
    int hole0=1,hole1=1,hole2=1;
    const hios_ext4_status_t map0=hios_ext4_inode_map_block(
        &remounted_volume,found,0u,clean_workspace,sizeof(clean_workspace),
        &mapped0,&hole0);
    const hios_ext4_status_t map1=hios_ext4_inode_map_block(
        &remounted_volume,found,1u,clean_workspace,sizeof(clean_workspace),
        &mapped1,&hole1);
    const hios_ext4_status_t map2=hios_ext4_inode_map_block(
        &remounted_volume,found,2u,clean_workspace,sizeof(clean_workspace),
        &mapped2,&hole2);
    const hios_ext4_status_t multiread_status=hios_ext4_read(
        &remounted_volume,found,0u,group_replacement_readback,
        sizeof(group_replacement),&bytes_read,clean_workspace,
        sizeof(clean_workspace));
    if(multiread_status!=HIOS_EXT4_OK)
        fprintf(stderr,"MULTIBLOCK_COW_READ status=%d inode_status=%d size=%llu blocks512=%u extent_len=%u phys=%u maps=%d/%u/%d/%u/%d/%u bytes=%zu\\n",
            (int)multiread_status,(int)inode_status,
            (unsigned long long)replacement_inode.size,
            replacement_inode.blocks_512,
            (unsigned)(replacement_inode.extent_root[16]|
                ((uint16_t)replacement_inode.extent_root[17]<<8)),
            (unsigned)(replacement_inode.extent_root[20]|
                ((uint32_t)replacement_inode.extent_root[21]<<8)|
                ((uint32_t)replacement_inode.extent_root[22]<<16)|
                ((uint32_t)replacement_inode.extent_root[23]<<24)),
            (int)map0,mapped0,(int)map1,mapped1,(int)map2,mapped2,bytes_read);
    CHECK(multiread_status==HIOS_EXT4_OK);
    CHECK(bytes_read==sizeof(group_replacement));
    CHECK(memcmp(group_replacement_readback,group_replacement,bytes_read)==0);

    static const uint8_t appended[]="|append-tail-data";
    uint8_t replacement_buffer[FS_BLOCK_SIZE*4u];
    memcpy(replacement_buffer,group_replacement,sizeof(group_replacement));
    CHECK(hios_ext4_append_file(
        &remounted_volume,&remounted_reader,"group-one.txt",13u,
        appended,sizeof(appended)-1u,replacement_buffer,
        sizeof(replacement_buffer),memory_write,memory_flush,&io,
        write_workspace,sizeof(write_workspace),candidate,verified,&result)==
        HIOS_EXT4_OK);
    CHECK(remounted_volume.free_block_count==remaining_free-4u);
    CHECK(result.ordered_blocks_written==4u);

    CHECK(open_clean(&device,clean_workspace,journal_super,
        &remounted_reader,&remounted_volume,&remounted_audit)==0);
    bytes_read=0u;
    uint8_t appended_readback[FS_BLOCK_SIZE*4u];
    CHECK(hios_ext4_read(&remounted_volume,found,0u,appended_readback,
        sizeof(group_replacement)+sizeof(appended)-1u,&bytes_read,
        clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(bytes_read==sizeof(group_replacement)+sizeof(appended)-1u);
    CHECK(memcmp(appended_readback,group_replacement,
        sizeof(group_replacement))==0);
    CHECK(memcmp(appended_readback+sizeof(group_replacement),
        appended,sizeof(appended)-1u)==0);

    CHECK(hios_ext4_truncate_file(
        &remounted_volume,&remounted_reader,"group-one.txt",13u,1500u,
        replacement_buffer,sizeof(replacement_buffer),memory_write,
        memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_OK);
    CHECK(remounted_volume.free_block_count==remaining_free-2u);
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &remounted_reader,&remounted_volume,&remounted_audit)==0);
    bytes_read=0u;
    CHECK(hios_ext4_read(&remounted_volume,found,0u,appended_readback,1500u,
        &bytes_read,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(bytes_read==1500u);
    CHECK(memcmp(appended_readback,replacement_buffer,1500u)==0);

    CHECK(hios_ext4_truncate_file(
        &remounted_volume,&remounted_reader,"group-one.txt",13u,0u,
        replacement_buffer,sizeof(replacement_buffer),memory_write,
        memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_OK);
    CHECK(remounted_volume.free_block_count==remaining_free);
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &remounted_reader,&remounted_volume,&remounted_audit)==0);
    CHECK(hios_ext4_inode_read(&remounted_volume,found,clean_workspace,
        sizeof(clean_workspace),&replacement_inode)==HIOS_EXT4_OK);
    CHECK(replacement_inode.size==0u&&replacement_inode.blocks_512==0u);

    static const uint8_t empty_replacement[]="created again from empty";
    CHECK(hios_ext4_append_file(
        &remounted_volume,&remounted_reader,"group-one.txt",13u,
        empty_replacement,sizeof(empty_replacement)-1u,replacement_buffer,
        sizeof(replacement_buffer),memory_write,memory_flush,&io,
        write_workspace,sizeof(write_workspace),candidate,verified,&result)==
        HIOS_EXT4_OK);
    CHECK(remounted_volume.free_block_count==remaining_free-1u);
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &remounted_reader,&remounted_volume,&remounted_audit)==0);
    bytes_read=0u;
    CHECK(hios_ext4_read(&remounted_volume,found,0u,appended_readback,
        sizeof(empty_replacement)-1u,&bytes_read,clean_workspace,
        sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(bytes_read==sizeof(empty_replacement)-1u);
    CHECK(memcmp(appended_readback,empty_replacement,bytes_read)==0);

    CHECK(hios_ext4_unlink_file(
        &remounted_volume,&remounted_reader,"group-one.txt",13u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_OK);
    CHECK(remounted_volume.free_block_count==remaining_free);
    CHECK(remounted_volume.free_inode_count==246u);
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &reader,&volume,&audit)==0);
    CHECK(audit.groups_audited==2u);
    CHECK(audit.free_blocks_count==remaining_free);
    CHECK(hios_ext4_lookup(&volume,2u,"group-one.txt",13u,&found,
        clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_NOT_FOUND);
    printf("HIOS_EXT4_MULTIGROUP_WRITE_PASS groups=2 allocated_group=1 inode=129 create_multiblock_cow_unlink=1\\n");
    return 0;
}

static int test_root_directory_create_remove_and_file_rename(void)
{
    static const uint8_t payload[]="rename must preserve this file data";
    hios_block_device_t device=make_device();
    test_io_t io;
    uint8_t clean_workspace[FS_BLOCK_SIZE*4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t write_workspace[FS_BLOCK_SIZE*16u];
    hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    hios_ext4_write_result_t result;
    uint32_t directory_inode=0u,file_inode=0u,other_inode=0u;
    memset(&io,0,sizeof(io));
    reset_test_image();
    CHECK(format_image(&device,&io)==0);
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &reader,&volume,&audit)==0);
    const uint32_t free_blocks=volume.free_block_count;
    const uint32_t free_inodes=volume.free_inode_count;
    hios_ext4_group_info_t group;
    CHECK(hios_ext4_group_audit(&volume,0u,clean_workspace,
        sizeof(clean_workspace),&group)==HIOS_EXT4_OK);
    CHECK(group.used_dirs_count==1u);

    /* A result buffer may not alias the writer workspace: rejection occurs
     * before the API initializes outputs or touches caller-owned storage. */
    memset(write_workspace,0x6cu,sizeof(write_workspace));
    uint8_t workspace_prefix[sizeof(hios_ext4_write_result_t)];
    memcpy(workspace_prefix,write_workspace,sizeof(workspace_prefix));
    uint32_t alias_inode=UINT32_C(0xfeedbeef);
    const unsigned alias_writes_before=io.writes;
    CHECK(hios_ext4_create_file_at(
        &volume,&reader,2u,"alias-result.txt",16u,payload,
        sizeof(payload)-1u,memory_write,memory_flush,&io,
        write_workspace,sizeof(write_workspace),candidate,verified,
        &alias_inode,(hios_ext4_write_result_t *)(void *)write_workspace)==
        HIOS_EXT4_BAD_ARGUMENT);
    CHECK(memcmp(workspace_prefix,write_workspace,sizeof(workspace_prefix))==0);
    CHECK(alias_inode==UINT32_C(0xfeedbeef));
    CHECK(io.writes==alias_writes_before);

    /* Input data may not alias a journal plan that the writer mutates. */
    hios_ext4_write_result_t result_before_alias;
    memset(&result,0xa5,sizeof(result));
    result_before_alias=result;
    alias_inode=UINT32_C(0x13572468);
    CHECK(hios_ext4_create_file_at(
        &volume,&reader,2u,"alias-data.txt",14u,candidate,1u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&alias_inode,&result)==HIOS_EXT4_BAD_ARGUMENT);
    CHECK(alias_inode==UINT32_C(0x13572468));
    CHECK(memcmp(&result,&result_before_alias,sizeof(result))==0);
    CHECK(io.writes==alias_writes_before);

    memset(write_workspace,0,sizeof(write_workspace));
    CHECK(hios_ext4_create_directory(
        &volume,&reader,"documents",9u,memory_write,memory_flush,&io,
        write_workspace,sizeof(write_workspace),candidate,verified,
        &directory_inode,&result)==HIOS_EXT4_OK);
    CHECK(directory_inode>=11u);
    CHECK(volume.free_block_count==free_blocks-1u);
    CHECK(volume.free_inode_count==free_inodes-1u);
    uint32_t found=0u;
    const hios_ext4_status_t documents_lookup=hios_ext4_lookup(
        &volume,2u,"documents",9u,&found,
        clean_workspace,sizeof(clean_workspace));
    if(documents_lookup!=HIOS_EXT4_OK){
        fprintf(stderr,"MKDIR_LOOKUP status=%d inode=%u freeb=%u freei=%u\\n",
            (int)documents_lookup,directory_inode,
            volume.free_block_count,volume.free_inode_count);
        hios_ext4_inode_t debug_root,debug_child;
        const hios_ext4_status_t root_inode_status=hios_ext4_inode_read(
            &volume,2u,clean_workspace,sizeof(clean_workspace),&debug_root);
        const hios_ext4_status_t child_inode_status=hios_ext4_inode_read(
            &volume,directory_inode,clean_workspace,sizeof(clean_workspace),&debug_child);
        uint32_t root_physical=0u;int root_is_hole=1;
        const hios_ext4_status_t root_map_status=hios_ext4_inode_map_block(
            &volume,2u,0u,clean_workspace,sizeof(clean_workspace),
            &root_physical,&root_is_hole);
        fprintf(stderr,"MKDIR_INODES root=%d mode=%x size=%llu links=%u blocks=%u flags=%x extent=%x/%u/%u/%u phys=%u child=%d mode=%x size=%llu links=%u blocks=%u flags=%x rootmap=%d/%u/%d\\n",
            (int)root_inode_status,debug_root.mode,
            (unsigned long long)debug_root.size,debug_root.links_count,
            debug_root.blocks_512,debug_root.flags,
            (unsigned)(debug_root.extent_root[0]|
                ((uint16_t)debug_root.extent_root[1]<<8)),
            (unsigned)(debug_root.extent_root[2]|
                ((uint16_t)debug_root.extent_root[3]<<8)),
            (unsigned)(debug_root.extent_root[4]|
                ((uint16_t)debug_root.extent_root[5]<<8)),
            (unsigned)(debug_root.extent_root[6]|
                ((uint16_t)debug_root.extent_root[7]<<8)),
            (unsigned)(debug_root.extent_root[20]|
                ((uint32_t)debug_root.extent_root[21]<<8)|
                ((uint32_t)debug_root.extent_root[22]<<16)|
                ((uint32_t)debug_root.extent_root[23]<<24)),
            (int)child_inode_status,debug_child.mode,
            (unsigned long long)debug_child.size,debug_child.links_count,
            debug_child.blocks_512,debug_child.flags,
            (int)root_map_status,root_physical,root_is_hole);
        uint64_t debug_cursor=0u,debug_next=0u;
        hios_ext4_dirent_t debug_entry;
        for(unsigned debug_i=0u;debug_i<6u;debug_i++){
            const hios_ext4_status_t debug_status=hios_ext4_readdir(
                &volume,2u,debug_cursor,&debug_entry,&debug_next,
                clean_workspace,sizeof(clean_workspace));
            fprintf(stderr,"MKDIR_ROOT_DIRENT status=%d inode=%u len=%u name=%.*s cursor=%llu next=%llu\\n",
                (int)debug_status,debug_entry.inode,debug_entry.name_length,
                (int)debug_entry.name_length,debug_entry.name,
                (unsigned long long)debug_cursor,(unsigned long long)debug_next);
            if(debug_status!=HIOS_EXT4_OK)break;
            debug_cursor=debug_next;
        }
    }
    CHECK(documents_lookup==HIOS_EXT4_OK);
    CHECK(found==directory_inode);
    hios_ext4_inode_t directory;
    CHECK(hios_ext4_inode_read(&volume,directory_inode,clean_workspace,
        sizeof(clean_workspace),&directory)==HIOS_EXT4_OK);
    CHECK((directory.mode&UINT16_C(0xf000))==
          (UINT16_C(0x41ed)&UINT16_C(0xf000)));
    CHECK(directory.links_count==2u&&directory.size==FS_BLOCK_SIZE);
    hios_ext4_dirent_t dirent;
    uint64_t cursor=0u,next_cursor=0u;
    CHECK(hios_ext4_readdir(&volume,directory_inode,cursor,&dirent,
        &next_cursor,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(dirent.inode==directory_inode&&dirent.name_length==1u&&
          dirent.name[0]=='.');
    cursor=next_cursor;
    CHECK(hios_ext4_readdir(&volume,directory_inode,cursor,&dirent,
        &next_cursor,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(dirent.inode==2u&&dirent.name_length==2u&&
          memcmp(dirent.name,"..",2u)==0);
    CHECK(hios_ext4_readdir(&volume,directory_inode,next_cursor,&dirent,
        &cursor,clean_workspace,sizeof(clean_workspace))==
        HIOS_EXT4_END_OF_DIRECTORY);
    CHECK(hios_ext4_group_audit(&volume,0u,clean_workspace,
        sizeof(clean_workspace),&group)==HIOS_EXT4_OK);
    CHECK(group.used_dirs_count==2u);

    /* Extend the bounded directory profile beyond root-child operations. */
    uint32_t archive_inode=0u,deep_inode=0u,found_nested=0u;
    CHECK(hios_ext4_create_directory_at(
        &volume,&reader,directory_inode,"archive",7u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&archive_inode,&result)==HIOS_EXT4_OK);
    CHECK(hios_ext4_lookup(&volume,directory_inode,"archive",7u,
        &found_nested,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(found_nested==archive_inode);
    CHECK(hios_ext4_inode_read(&volume,directory_inode,clean_workspace,
        sizeof(clean_workspace),&directory)==HIOS_EXT4_OK);
    CHECK(directory.links_count==3u);

    const unsigned writes_before_bad_name=io.writes;
    CHECK(hios_ext4_create_file_at(
        &volume,&reader,archive_inode,"..",2u,"x",1u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&found_nested,&result)==HIOS_EXT4_BAD_ARGUMENT);
    CHECK(io.writes==writes_before_bad_name);

    CHECK(hios_ext4_create_directory_at(
        &volume,&reader,archive_inode,"deep",4u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&deep_inode,&result)==HIOS_EXT4_OK);
    CHECK(hios_ext4_lookup(&volume,archive_inode,"deep",4u,
        &found_nested,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(found_nested==deep_inode);
    cursor=0u;
    CHECK(hios_ext4_readdir(&volume,deep_inode,cursor,&dirent,
        &next_cursor,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(dirent.inode==deep_inode&&dirent.name_length==1u&&dirent.name[0]=='.');
    cursor=next_cursor;
    CHECK(hios_ext4_readdir(&volume,deep_inode,cursor,&dirent,
        &next_cursor,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(dirent.inode==archive_inode&&dirent.name_length==2u&&
          memcmp(dirent.name,"..",2u)==0);
    CHECK(hios_ext4_remove_directory_at(
        &volume,&reader,archive_inode,"deep",4u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_OK);
    CHECK(hios_ext4_lookup(&volume,archive_inode,"deep",4u,
        &found_nested,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_NOT_FOUND);
    CHECK(hios_ext4_remove_directory_at(
        &volume,&reader,directory_inode,"archive",7u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_OK);
    CHECK(hios_ext4_lookup(&volume,directory_inode,"archive",7u,
        &found_nested,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_NOT_FOUND);
    CHECK(hios_ext4_inode_read(&volume,directory_inode,clean_workspace,
        sizeof(clean_workspace),&directory)==HIOS_EXT4_OK);
    CHECK(directory.links_count==2u);
    CHECK(hios_ext4_group_audit(&volume,0u,clean_workspace,
        sizeof(clean_workspace),&group)==HIOS_EXT4_OK);
    CHECK(group.used_dirs_count==2u);
    CHECK(export_partition_image(
        "hios-ext4-directory-created.img",PARTITION_DEVICE_BLOCKS)==0);

    CHECK(hios_ext4_remove_directory(
        &volume,&reader,"documents",9u,memory_write,memory_flush,&io,
        write_workspace,sizeof(write_workspace),candidate,verified,&result)==
        HIOS_EXT4_OK);
    CHECK(volume.free_block_count==free_blocks);
    CHECK(volume.free_inode_count==free_inodes);
    CHECK(hios_ext4_lookup(&volume,2u,"documents",9u,&found,
        clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_NOT_FOUND);
    CHECK(hios_ext4_group_audit(&volume,0u,clean_workspace,
        sizeof(clean_workspace),&group)==HIOS_EXT4_OK);
    CHECK(group.used_dirs_count==1u);
    CHECK(export_partition_image(
        "hios-ext4-directory-removed.img",PARTITION_DEVICE_BLOCKS)==0);

    CHECK(hios_ext4_create_file(
        &volume,&reader,"rename.txt",10u,payload,sizeof(payload)-1u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&file_inode,&result)==HIOS_EXT4_OK);
    CHECK(hios_ext4_create_file(
        &volume,&reader,"occupied.txt",12u,payload,sizeof(payload)-1u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&other_inode,&result)==HIOS_EXT4_OK);
    CHECK(hios_ext4_rename_file(
        &volume,&reader,"rename.txt",10u,"occupied.txt",12u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_ALREADY_EXISTS);
    CHECK(hios_ext4_rename_file(
        &volume,&reader,"rename.txt",10u,"renamed-file.txt",16u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_OK);
    const hios_ext4_status_t old_lookup=hios_ext4_lookup(
        &volume,2u,"rename.txt",10u,&found,clean_workspace,
        sizeof(clean_workspace));
    if(old_lookup!=HIOS_EXT4_NOT_FOUND){
        fprintf(stderr,"RENAME_OLD_LOOKUP status=%d inode=%u\\n",
            (int)old_lookup,found);
        uint64_t c=0u,n=0u;
        hios_ext4_dirent_t e;
        for(unsigned k=0u;k<8u;k++){
            const hios_ext4_status_t st=hios_ext4_readdir(
                &volume,2u,c,&e,&n,clean_workspace,sizeof(clean_workspace));
            fprintf(stderr,"RENAME_ROOT status=%d inode=%u len=%u name=%.*s c=%llu n=%llu\\n",
                (int)st,e.inode,e.name_length,(int)e.name_length,e.name,
                (unsigned long long)c,(unsigned long long)n);
            if(st!=HIOS_EXT4_OK)break;
            c=n;
        }
    }
    CHECK(old_lookup==HIOS_EXT4_NOT_FOUND);
    CHECK(hios_ext4_lookup(&volume,2u,"renamed-file.txt",16u,&found,
        clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(found==file_inode);
    uint8_t readback[sizeof(payload)];
    uint8_t sync_workspace[FS_BLOCK_SIZE*2u];
    size_t bytes_read=0u;
    CHECK(hios_ext4_read(&volume,found,0u,readback,sizeof(payload)-1u,
        &bytes_read,clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
    CHECK(bytes_read==sizeof(payload)-1u);
    CHECK(memcmp(readback,payload,bytes_read)==0);

    const hios_ext4_status_t rename_sync=hios_ext4_sync(
        &volume,&reader,memory_flush,&io,
        sync_workspace,sizeof(sync_workspace));
    if(rename_sync!=HIOS_EXT4_OK){
        uint8_t debug_journal[FS_BLOCK_SIZE];
        hios_jbd2_superblock_info_t debug_jbd2;
        const int read_journal=hios_ext4_journal_reader_read_block(
            &reader,0u,debug_journal,sizeof(debug_journal));
        const hios_jbd2_status_t parse_journal=read_journal==0?
            hios_jbd2_parse_superblock(debug_journal,sizeof(debug_journal),
                FS_BLOCK_SIZE,reader.info.file_bytes,
                reader.info.filesystem_uuid,&debug_jbd2):
            HIOS_JBD2_IO_ERROR;
        fprintf(stderr,"RENAME_SYNC status=%d volume_recover=%u reader_recover=%u read=%d parse=%d start=%u seq=%u checksum=%u feature=%x\\n",
            (int)rename_sync,volume.recovery_required,
            reader.volume.recovery_required,read_journal,(int)parse_journal,
            debug_jbd2.start_block,debug_jbd2.sequence,
            debug_jbd2.checksum_verified,debug_jbd2.feature_incompat);
    }
    CHECK(rename_sync==HIOS_EXT4_OK);
    CHECK(export_partition_image(
        "hios-ext4-directory-rename.img",PARTITION_DEVICE_BLOCKS)==0);
    printf("HIOS_EXT4_DIRECTORY_RENAME_PASS mkdir=1 rmdir_empty=1 nested_depth=2 dotdot_parent=1 "
           "rename_preserves_inode=1 rename_collision_rejected=1\\n");
    return 0;
}

static int test_create_file_checkpoint_and_readback(void)
{
    hios_block_device_t device=make_device();
    test_io_t io;
    uint8_t clean_workspace[FS_BLOCK_SIZE*4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t write_workspace[FS_BLOCK_SIZE*16u];
    hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    hios_ext4_write_result_t result;
    uint32_t inode=0u;
    static const uint8_t payload[]="HIOS transactional file contents";
    reset_test_image();
    memset(&io,0,sizeof(io));
    CHECK(format_image(&device,&io)==0);
    CHECK(open_clean(&device,clean_workspace,journal_super,
                     &reader,&volume,&audit)==0);
    const hios_ext4_status_t create_status=hios_ext4_create_file(
        &volume,&reader,"hello.txt",9u,payload,sizeof(payload)-1u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&inode,&result);
    if(create_status!=HIOS_EXT4_OK){
        fprintf(stderr,"CREATE_STATUS=%d writes=%u flushes=%u recover=%u "
                "jbd_start=%u\\n",(int)create_status,io.writes,io.flushes,
                volume.recovery_required,
                get_be32(disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+
                         21u*FS_BLOCK_SIZE+0x1cu));
    }
    CHECK(create_status==HIOS_EXT4_OK);
    CHECK(inode==11u);
    CHECK(result.ordered_blocks_written==1u);
    CHECK(result.metadata_blocks_journaled==6u);
    CHECK(result.metadata_blocks_checkpointed==6u);
    CHECK(result.transaction_sequence==1u);
    CHECK(result.durable_flushes==7u);
    CHECK(volume.free_block_count==15317u);
    CHECK(volume.free_inode_count==245u);
    uint32_t committed_data_block=0u;
    int committed_data_hole=1;
    CHECK(hios_ext4_inode_map_block(
        &volume,inode,0u,clean_workspace,sizeof(clean_workspace),
        &committed_data_block,&committed_data_hole)==HIOS_EXT4_OK);
    CHECK(committed_data_hole==0);
    CHECK(hios_ext4_journal_reader_validate_data_target(
        &reader,committed_data_block)==0);

    hios_ext4_journal_reader_t remounted_reader;
    hios_ext4_volume_t remounted_volume;
    hios_ext4_audit_result_t remounted_audit;
    CHECK(open_clean(&device,clean_workspace,journal_super,
                     &remounted_reader,&remounted_volume,&remounted_audit)==0);
    CHECK(remounted_audit.free_blocks_count==15317u);
    CHECK(remounted_audit.free_inodes_count==245u);
    uint32_t found_inode=0u;
    CHECK(hios_ext4_lookup(&remounted_volume,2u,"hello.txt",9u,
        &found_inode,clean_workspace,FS_BLOCK_SIZE*4u)==HIOS_EXT4_OK);
    CHECK(found_inode==11u);
    uint8_t readback[sizeof(payload)];
    size_t bytes_read=0u;
    hios_ext4_inode_t debug_inode;
    const hios_ext4_status_t inode_status=hios_ext4_inode_read(
        &remounted_volume,found_inode,clean_workspace,
        FS_BLOCK_SIZE*4u,&debug_inode);
    uint32_t mapped_block=0u;
    int mapped_hole=1;
    const hios_ext4_status_t map_status=hios_ext4_inode_map_block(
        &remounted_volume,found_inode,0u,clean_workspace,
        FS_BLOCK_SIZE*4u,&mapped_block,&mapped_hole);
    const hios_ext4_status_t read_status=hios_ext4_read(
        &remounted_volume,found_inode,0u,readback,sizeof(payload)-1u,
        &bytes_read,clean_workspace,FS_BLOCK_SIZE*4u);
    if(inode_status!=HIOS_EXT4_OK||map_status!=HIOS_EXT4_OK||
       read_status!=HIOS_EXT4_OK||bytes_read!=sizeof(payload)-1u||
       memcmp(readback,payload,sizeof(payload)-1u)!=0){
        fprintf(stderr,"READ_DEBUG inode_status=%d map_status=%d read_status=%d "
            "inode=%u mode=%x size=%llu blocks=%u flags=%x mapped=%u hole=%d "
            "bytes=%u expected=%u data_prefix=%02x%02x%02x%02x\\n",
            (int)inode_status,(int)map_status,(int)read_status,found_inode,
            (unsigned)debug_inode.mode,(unsigned long long)debug_inode.size,
            debug_inode.blocks_512,(unsigned)debug_inode.flags,
            mapped_block,mapped_hole,(unsigned)bytes_read,
            (unsigned)(sizeof(payload)-1u),
            readback[0],readback[1],readback[2],readback[3]);
        const uint8_t *raw_inode=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+
            6u*FS_BLOCK_SIZE+256u;
        fprintf(stderr,"RAW_INODE mode=%04x flags=%08x size=%u links=%u "
            "extent_magic=%04x entries=%u max=%u depth=%u logical=%u "
            "length=%u physical=%u data=%02x%02x%02x%02x\\n",
            (unsigned)((uint16_t)raw_inode[0]|((uint16_t)raw_inode[1]<<8)),
            get_le32(raw_inode+32u),get_le32(raw_inode+4u),
            (unsigned)((uint16_t)raw_inode[26]|((uint16_t)raw_inode[27]<<8)),
            (unsigned)((uint16_t)raw_inode[40]|((uint16_t)raw_inode[41]<<8)),
            (unsigned)((uint16_t)raw_inode[42]|((uint16_t)raw_inode[43]<<8)),
            (unsigned)((uint16_t)raw_inode[44]|((uint16_t)raw_inode[45]<<8)),
            (unsigned)((uint16_t)raw_inode[46]|((uint16_t)raw_inode[47]<<8)),
            get_le32(raw_inode+52u),
            (unsigned)((uint16_t)raw_inode[56]|((uint16_t)raw_inode[57]<<8)),
            get_le32(raw_inode+60u),
            disk[(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+1046u*FS_BLOCK_SIZE],
            disk[(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+1046u*FS_BLOCK_SIZE+1u],
            disk[(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+1046u*FS_BLOCK_SIZE+2u],
            disk[(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+150u*FS_BLOCK_SIZE+3u]);
    }
    CHECK(inode_status==HIOS_EXT4_OK);
    CHECK(map_status==HIOS_EXT4_OK);
    CHECK(mapped_hole==0);
    CHECK(mapped_block==1046u);
    CHECK(read_status==HIOS_EXT4_OK);
    CHECK(bytes_read==sizeof(payload)-1u);
    CHECK(memcmp(readback,payload,bytes_read)==0);
    CHECK(export_partition_image(
        "hios-ext4-created-file.img",PARTITION_DEVICE_BLOCKS)==0);

    const uint32_t writes_before=io.writes;
    const uint32_t flushes_before=io.flushes;
    CHECK(hios_ext4_create_file(
        &remounted_volume,&remounted_reader,"hello.txt",9u,payload,
        sizeof(payload)-1u,memory_write,memory_flush,&io,
        write_workspace,sizeof(write_workspace),candidate,verified,
        &inode,&result)==HIOS_EXT4_ALREADY_EXISTS);
    CHECK(io.writes==writes_before&&io.flushes==flushes_before);

    /* Unlink is a journaled metadata transaction: release inode and data block. */
    CHECK(hios_ext4_unlink_file(
        &remounted_volume,&remounted_reader,"hello.txt",9u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&result)==HIOS_EXT4_OK);
    CHECK(result.ordered_blocks_written==0u);
    CHECK(result.metadata_blocks_journaled==6u);
    CHECK(result.metadata_blocks_checkpointed==6u);
    CHECK(remounted_volume.free_block_count==15318u);
    CHECK(remounted_volume.free_inode_count==246u);
    CHECK(hios_ext4_lookup(&remounted_volume,2u,"hello.txt",9u,
        &found_inode,clean_workspace,FS_BLOCK_SIZE*4u)==HIOS_EXT4_NOT_FOUND);
    CHECK(hios_ext4_audit(&remounted_volume,clean_workspace,
        FS_BLOCK_SIZE*4u,&remounted_audit)==HIOS_EXT4_OK);
    CHECK(remounted_audit.free_blocks_count==15318u);
    CHECK(remounted_audit.free_inodes_count==246u);
    CHECK(export_partition_image(
        "hios-ext4-unlinked-file.img",PARTITION_DEVICE_BLOCKS)==0);

    const uint32_t flushes_before_unmount=io.flushes;
    CHECK(hios_ext4_unmount(
        &remounted_volume,&remounted_reader,memory_flush,&io,
        write_workspace,FS_BLOCK_SIZE*2u)==HIOS_EXT4_OK);
    CHECK(io.flushes==flushes_before_unmount+1u);
    CHECK(remounted_volume.magic==0u);
    CHECK(remounted_reader.magic==0u);
    CHECK(hios_ext4_inode_read(
        &remounted_volume,11u,clean_workspace,FS_BLOCK_SIZE*4u,
        &debug_inode)==HIOS_EXT4_BAD_ARGUMENT);

    /* A fresh mount sees the freed inode/block and can reuse them. */
    CHECK(open_clean(&device,clean_workspace,journal_super,
        &remounted_reader,&remounted_volume,&remounted_audit)==0);
    CHECK(remounted_audit.free_blocks_count==15318u);
    CHECK(remounted_audit.free_inodes_count==246u);
    CHECK(hios_ext4_create_file(
        &remounted_volume,&remounted_reader,"hello.txt",9u,payload,
        sizeof(payload)-1u,memory_write,memory_flush,&io,
        write_workspace,sizeof(write_workspace),candidate,verified,
        &inode,&result)==HIOS_EXT4_OK);
    CHECK(inode==11u);
    uint32_t reused_block=0u;
    int reused_hole=1;
    CHECK(hios_ext4_inode_map_block(
        &remounted_volume,inode,0u,clean_workspace,FS_BLOCK_SIZE*4u,
        &reused_block,&reused_hole)==HIOS_EXT4_OK);
    CHECK(reused_hole==0&&reused_block==1046u);
    CHECK(hios_ext4_unmount(
        &remounted_volume,&remounted_reader,memory_flush,&io,
        write_workspace,FS_BLOCK_SIZE*2u)==HIOS_EXT4_OK);
    return 0;
}

static int test_committed_transaction_recovers_after_home_write_failure(void)
{
    hios_block_device_t device=make_device();
    test_io_t io;
    uint8_t clean_workspace[FS_BLOCK_SIZE*4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t write_workspace[FS_BLOCK_SIZE*16u];
    uint8_t recovery_scan_workspace[FS_BLOCK_SIZE*2u];
    uint8_t recovery_io_workspace[FS_BLOCK_SIZE];
    hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t replay_candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t replay_verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    hios_ext4_write_result_t result;
    hios_vfs_recovery_store_t store;
    memset(&store,0,sizeof(store));
    hios_vfs_recovery_binding_t binding;
    hios_ext4_recovery_snapshot_t summary;
    uint32_t inode=0u;
    static const uint8_t payload[]="durable-after-recovery";
    memset(disk,0,sizeof(disk));
    memset(&io,0,sizeof(io));
    CHECK(format_image(&device,&io)==0);
    CHECK(open_clean(&device,clean_workspace,journal_super,
                     &reader,&volume,&audit)==0);

    /* Calls 1..11 are multi-group format writes. In create: 12=RECOVER,
       13=data, 14=descriptor, 15..20=journal data, 21=commit,
       22=s_start, 23=first home metadata block. Fail at that checkpoint. */
    io.partial_write_call=23u;
    CHECK(hios_ext4_create_file(
        &volume,&reader,"recover.txt",11u,payload,sizeof(payload)-1u,
        memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
        candidate,verified,&inode,&result)==HIOS_EXT4_BLOCK_ERROR);
    CHECK(volume.recovery_required==1u);
    CHECK(get_be32(disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+
                   21u*FS_BLOCK_SIZE+0x1cu)==1u); /* see journal super via extent below */

    /* The ext4 RECOVER bit and non-empty JBD2 start survive the failed home write. */
    const uint8_t *sb=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+FS_BLOCK_SIZE;
    CHECK((get_le32(sb+0x60u)&UINT32_C(0x0004))!=0u);

    /* Discard the torn, unflushed home-block prefix exactly as a power loss would. */
    simulate_power_loss();
    CHECK(export_partition_image(
        "hios-ext4-recovery-needed.img",PARTITION_DEVICE_BLOCKS)==0);
    io.partial_write_call=0u;
    io.fail_write_call=0u;

    /* Open a fresh recovery-only reader for the persisted committed log. */
    hios_ext4_journal_reader_t recovery_reader;
    CHECK(hios_ext4_journal_reader_open(
        &device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
        journal_super,sizeof(journal_super),
        clean_workspace,FS_BLOCK_SIZE*2u,
        &recovery_reader)==HIOS_EXT4_OK);
    CHECK(recovery_reader.volume.recovery_required==1u);
    CHECK(hios_vfs_recovery_store_init(&store,sizeof(store))==
          HIOS_VFS_RECOVERY_STORE_OK);
    binding.volume_id=VOLUME_ID;
    binding.volume_generation=1u;
    binding.partition_start_lba=PARTITION_START;
    binding.partition_block_count=PARTITION_DEVICE_BLOCKS;
    binding.mount_generation=1u;
    binding.reserved=0u;
    CHECK(hios_vfs_recovery_capture_from_reader(
        &store,sizeof(store),&binding,&recovery_reader,1023u,
        recovery_scan_workspace,sizeof(recovery_scan_workspace),
        replay_candidate,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        replay_verified,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,&summary)==
        HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(summary.entry_count==6u&&summary.empty==0u);

    io.fail_write_call=0u;
    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&recovery_reader,1023u,
        recovery_scan_workspace,sizeof(recovery_scan_workspace),
        replay_candidate,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        replay_verified,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
        recovery_io_workspace,sizeof(recovery_io_workspace),
        memory_write,memory_flush,&io,
        &(hios_vfs_recovery_replay_result_t){0})==
        HIOS_VFS_RECOVERY_STORE_OK);

    hios_ext4_journal_reader_t remounted_reader;
    hios_ext4_volume_t remounted_volume;
    hios_ext4_audit_result_t remounted_audit;
    CHECK(open_clean(&device,clean_workspace,journal_super,
                     &remounted_reader,&remounted_volume,&remounted_audit)==0);
    CHECK(hios_ext4_lookup(&remounted_volume,2u,"recover.txt",11u,
        &inode,clean_workspace,FS_BLOCK_SIZE*4u)==HIOS_EXT4_OK);
    uint8_t readback[sizeof(payload)];
    size_t bytes_read=0u;
    CHECK(hios_ext4_read(&remounted_volume,inode,0u,readback,sizeof(payload)-1u,
        &bytes_read,clean_workspace,FS_BLOCK_SIZE*4u)==HIOS_EXT4_OK);
    CHECK(bytes_read==sizeof(payload)-1u);
    CHECK(memcmp(readback,payload,bytes_read)==0);
    CHECK(hios_vfs_recovery_store_validate(&store,sizeof(store))==
          HIOS_VFS_RECOVERY_STORE_RETIRED);
    return 0;
}

static int test_copy_on_write_recovery_boundaries(void)
{
    static const uint8_t original[]="original contents survive precommit failure";
    static const uint8_t replacement[]="replacement contents become visible after commit";
    const uint32_t offsets[2]={4u,10u};
    for(uint32_t scenario=0u;scenario<2u;scenario++){
        hios_block_device_t device=make_device();
        test_io_t io;
        uint8_t clean_workspace[FS_BLOCK_SIZE*4u];
        uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
        uint8_t write_workspace[FS_BLOCK_SIZE*16u];
        uint8_t recovery_scan_workspace[FS_BLOCK_SIZE*2u];
        uint8_t recovery_io_workspace[FS_BLOCK_SIZE];
        hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_ext4_journal_reader_t reader;
        hios_ext4_volume_t volume;
        hios_ext4_audit_result_t audit;
        hios_ext4_write_result_t result;
        uint32_t inode=0u;

        reset_test_image();
        memset(&io,0,sizeof(io));
        CHECK(format_image(&device,&io)==0);
        CHECK(open_clean(&device,clean_workspace,journal_super,
            &reader,&volume,&audit)==0);
        CHECK(hios_ext4_create_file(
            &volume,&reader,"cow.txt",7u,original,sizeof(original)-1u,
            memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
            candidate,verified,&inode,&result)==HIOS_EXT4_OK);
        CHECK(inode==11u);
        uint32_t old_block=0u;
        int old_hole=1;
        CHECK(hios_ext4_inode_map_block(&volume,inode,0u,clean_workspace,
            sizeof(clean_workspace),&old_block,&old_hole)==HIOS_EXT4_OK);
        CHECK(old_hole==0);

        io.fail_write_call=io.writes+offsets[scenario];
        CHECK(hios_ext4_overwrite_file(
            &volume,&reader,"cow.txt",7u,replacement,sizeof(replacement)-1u,
            memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
            candidate,verified,&result)==HIOS_EXT4_BLOCK_ERROR);
        CHECK(volume.recovery_required==1u);
        simulate_power_loss();
        io.fail_write_call=0u;
        io.partial_write_call=0u;
        io.fail_flush_call=0u;

        hios_ext4_journal_reader_t recovery_reader;
        CHECK(hios_ext4_journal_reader_open(
            &device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
            journal_super,sizeof(journal_super),clean_workspace,
            FS_BLOCK_SIZE*2u,&recovery_reader)==HIOS_EXT4_OK);
        CHECK(recovery_reader.volume.recovery_required==1u);
        hios_vfs_recovery_store_t store;
        memset(&store,0,sizeof(store));
        hios_vfs_recovery_binding_t binding;
        binding.volume_id=VOLUME_ID;
        binding.volume_generation=1u;
        binding.partition_start_lba=PARTITION_START;
        binding.partition_block_count=PARTITION_DEVICE_BLOCKS;
        binding.mount_generation=offsets[scenario];
        binding.reserved=0u;
        hios_ext4_recovery_snapshot_t summary;
        CHECK(hios_vfs_recovery_store_init(&store,sizeof(store))==
              HIOS_VFS_RECOVERY_STORE_OK);
        CHECK(hios_vfs_recovery_capture_from_reader(
            &store,sizeof(store),&binding,&recovery_reader,1023u,
            recovery_scan_workspace,sizeof(recovery_scan_workspace),
            replay_candidate,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
            replay_verified,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,&summary)==
            HIOS_VFS_RECOVERY_STORE_OK);
        if(scenario==0u){
            CHECK(summary.empty==1u);
            CHECK(summary.entry_count==0u);
        }else{
            CHECK(summary.empty==0u);
            CHECK(summary.entry_count==4u);
        }
        CHECK(hios_vfs_recovery_replay_from_store(
            &store,sizeof(store),&binding,&recovery_reader,1023u,
            recovery_scan_workspace,sizeof(recovery_scan_workspace),
            replay_candidate,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
            replay_verified,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
            recovery_io_workspace,sizeof(recovery_io_workspace),
            memory_write,memory_flush,&io,
            &(hios_vfs_recovery_replay_result_t){0})==
            HIOS_VFS_RECOVERY_STORE_OK);

        hios_ext4_journal_reader_t remounted_reader;
        hios_ext4_volume_t remounted_volume;
        hios_ext4_audit_result_t remounted_audit;
        CHECK(open_clean(&device,clean_workspace,journal_super,
            &remounted_reader,&remounted_volume,&remounted_audit)==0);
        uint32_t found=0u;
        CHECK(hios_ext4_lookup(&remounted_volume,2u,"cow.txt",7u,&found,
            clean_workspace,sizeof(clean_workspace))==HIOS_EXT4_OK);
        CHECK(found==11u);
        uint32_t new_block=0u;
        int new_hole=1;
        CHECK(hios_ext4_inode_map_block(&remounted_volume,found,0u,
            clean_workspace,sizeof(clean_workspace),&new_block,&new_hole)==
            HIOS_EXT4_OK);
        CHECK(new_hole==0);
        uint8_t readback[sizeof(replacement)];
        size_t bytes_read=0u;
        const uint8_t *expected=scenario==0u?original:replacement;
        const size_t expected_length=scenario==0u
            ? sizeof(original)-1u : sizeof(replacement)-1u;
        CHECK(hios_ext4_read(&remounted_volume,found,0u,readback,
            expected_length,&bytes_read,clean_workspace,
            sizeof(clean_workspace))==HIOS_EXT4_OK);
        CHECK(bytes_read==expected_length);
        CHECK(memcmp(readback,expected,expected_length)==0);
        if(scenario==0u)CHECK(new_block==old_block);
        else CHECK(new_block!=old_block);
        CHECK(hios_vfs_recovery_store_validate(&store,sizeof(store))==
              HIOS_VFS_RECOVERY_STORE_RETIRED);
    }
    printf("HIOS_EXT4_COW_RECOVERY_PASS boundaries=2 precommit_old=1 committed_new=1 copy_on_write=1\\n");
    return 0;
}

static int test_power_loss_at_every_transaction_flush_barrier(void)
{
    static const uint8_t payload[]="flush-barrier-atomicity";
    uint32_t completed_cases=0u;
    for(uint32_t barrier=1u;barrier<=7u;barrier++){
        hios_block_device_t device=make_device();
        test_io_t io;
        uint8_t clean_workspace[FS_BLOCK_SIZE*4u];
        uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
        uint8_t write_workspace[FS_BLOCK_SIZE*16u];
        uint8_t recovery_scan_workspace[FS_BLOCK_SIZE*2u];
        uint8_t recovery_io_workspace[FS_BLOCK_SIZE];
        hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_ext4_journal_reader_t reader;
        hios_ext4_volume_t volume;
        hios_ext4_audit_result_t audit;
        hios_ext4_write_result_t result;
        uint32_t inode=0u;

        reset_test_image();
        memset(&io,0,sizeof(io));
        CHECK(format_image(&device,&io)==0);
        CHECK(open_clean(&device,clean_workspace,journal_super,
                         &reader,&volume,&audit)==0);
        const uint32_t original_free_blocks=volume.free_block_count;
        const uint32_t original_free_inodes=volume.free_inode_count;
        io.fail_flush_call=io.flushes+barrier;

        CHECK(hios_ext4_create_file(
            &volume,&reader,"barrier.txt",11u,payload,sizeof(payload)-1u,
            memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
            candidate,verified,&inode,&result)==HIOS_EXT4_BLOCK_ERROR);
        CHECK(volume.recovery_required==1u);

        /* Drop every unflushed byte; retain only the last acknowledged FLUSH. */
        simulate_power_loss();
        io.fail_flush_call=0u;
        io.fail_write_call=0u;
        io.partial_write_call=0u;

        hios_ext4_journal_reader_t remounted_reader;
        hios_ext4_volume_t remounted_volume;
        hios_ext4_audit_result_t remounted_audit;
        if(barrier==1u){
            /* RECOVER publication itself was not durable; old clean image wins. */
            CHECK(open_clean(&device,clean_workspace,journal_super,
                &remounted_reader,&remounted_volume,&remounted_audit)==0);
        }else{
            /* All later barriers have durable RECOVER; recover a fresh service generation. */
            hios_ext4_journal_reader_t recovery_reader;
            CHECK(hios_ext4_journal_reader_open(
                &device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
                journal_super,sizeof(journal_super),
                clean_workspace,FS_BLOCK_SIZE*2u,&recovery_reader)==HIOS_EXT4_OK);
            CHECK(recovery_reader.volume.recovery_required==1u);
            hios_vfs_recovery_store_t store;
            memset(&store,0,sizeof(store));
            hios_vfs_recovery_binding_t binding;
            hios_ext4_recovery_snapshot_t summary;
            CHECK(hios_vfs_recovery_store_init(&store,sizeof(store))==
                  HIOS_VFS_RECOVERY_STORE_OK);
            binding.volume_id=VOLUME_ID;
            binding.volume_generation=1u;
            binding.partition_start_lba=PARTITION_START;
            binding.partition_block_count=PARTITION_DEVICE_BLOCKS;
            binding.mount_generation=barrier;
            binding.reserved=0u;
            CHECK(hios_vfs_recovery_capture_from_reader(
                &store,sizeof(store),&binding,&recovery_reader,1023u,
                recovery_scan_workspace,sizeof(recovery_scan_workspace),
                replay_candidate,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
                replay_verified,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,&summary)==
                HIOS_VFS_RECOVERY_STORE_OK);
            if(barrier<=4u||barrier==7u){
                CHECK(summary.empty==1u);
                CHECK(summary.entry_count==0u);
            }else{
                CHECK(summary.empty==0u);
                CHECK(summary.entry_count==6u);
            }
            CHECK(hios_vfs_recovery_replay_from_store(
                &store,sizeof(store),&binding,&recovery_reader,1023u,
                recovery_scan_workspace,sizeof(recovery_scan_workspace),
                replay_candidate,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
                replay_verified,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
                recovery_io_workspace,sizeof(recovery_io_workspace),
                memory_write,memory_flush,&io,
                &(hios_vfs_recovery_replay_result_t){0})==
                HIOS_VFS_RECOVERY_STORE_OK);
            CHECK(hios_vfs_recovery_store_validate(&store,sizeof(store))==
                  HIOS_VFS_RECOVERY_STORE_RETIRED);
            CHECK(open_clean(&device,clean_workspace,journal_super,
                &remounted_reader,&remounted_volume,&remounted_audit)==0);
        }

        const hios_ext4_status_t lookup=hios_ext4_lookup(
            &remounted_volume,2u,"barrier.txt",11u,&inode,
            clean_workspace,FS_BLOCK_SIZE*4u);
        if(barrier<=4u){
            CHECK(lookup==HIOS_EXT4_NOT_FOUND);
            CHECK(remounted_audit.free_blocks_count==original_free_blocks);
            CHECK(remounted_audit.free_inodes_count==original_free_inodes);
        }else{
            CHECK(lookup==HIOS_EXT4_OK);
            CHECK(inode==11u);
            CHECK(remounted_audit.free_blocks_count==original_free_blocks-1u);
            CHECK(remounted_audit.free_inodes_count==original_free_inodes-1u);
            uint8_t readback[sizeof(payload)];
            size_t bytes_read=0u;
            CHECK(hios_ext4_read(
                &remounted_volume,inode,0u,readback,sizeof(payload)-1u,
                &bytes_read,clean_workspace,FS_BLOCK_SIZE*4u)==HIOS_EXT4_OK);
            CHECK(bytes_read==sizeof(payload)-1u);
            CHECK(memcmp(readback,payload,bytes_read)==0);
        }
        ++completed_cases;
    }
    CHECK(completed_cases==7u);
    printf("HIOS_EXT4_FLUSH_FAULT_MATRIX_PASS barriers=7 "
           "precommit_rollback=4 committed_recovery=3 durable_image=1\\n");
    return 0;
}

static int test_power_loss_at_every_transaction_write(void)
{
    static const uint8_t payload[]="write-boundary-atomicity";
    uint32_t completed_cases=0u;
    for(uint32_t write_offset=1u;write_offset<=19u;write_offset++){
        hios_block_device_t device=make_device();
        test_io_t io;
        uint8_t clean_workspace[FS_BLOCK_SIZE*4u];
        uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
        uint8_t write_workspace[FS_BLOCK_SIZE*16u];
        uint8_t recovery_scan_workspace[FS_BLOCK_SIZE*2u];
        uint8_t recovery_io_workspace[FS_BLOCK_SIZE];
        hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_ext4_journal_reader_t reader;
        hios_ext4_volume_t volume;
        hios_ext4_audit_result_t audit;
        hios_ext4_write_result_t result;
        uint32_t inode=0u;

        reset_test_image();
        memset(&io,0,sizeof(io));
        CHECK(format_image(&device,&io)==0);
        CHECK(open_clean(&device,clean_workspace,journal_super,
                         &reader,&volume,&audit)==0);
        const uint32_t original_free_blocks=volume.free_block_count;
        const uint32_t original_free_inodes=volume.free_inode_count;
        io.fail_write_call=io.writes+write_offset;

        CHECK(hios_ext4_create_file(
            &volume,&reader,"write-cut.txt",13u,payload,sizeof(payload)-1u,
            memory_write,memory_flush,&io,write_workspace,sizeof(write_workspace),
            candidate,verified,&inode,&result)==HIOS_EXT4_BLOCK_ERROR);

        /* Simulate a process/power restart from only the last successful FLUSH. */
        simulate_power_loss();
        io.fail_write_call=0u;
        io.fail_flush_call=0u;
        io.partial_write_call=0u;

        hios_ext4_journal_reader_t remounted_reader;
        hios_ext4_volume_t remounted_volume;
        hios_ext4_audit_result_t remounted_audit;
        if(write_offset==1u){
            CHECK(open_clean(&device,clean_workspace,journal_super,
                &remounted_reader,&remounted_volume,&remounted_audit)==0);
        }else{
            hios_ext4_journal_reader_t recovery_reader;
            CHECK(hios_ext4_journal_reader_open(
                &device,PARTITION_START,PARTITION_DEVICE_BLOCKS,
                journal_super,sizeof(journal_super),
                clean_workspace,FS_BLOCK_SIZE*2u,&recovery_reader)==HIOS_EXT4_OK);
            CHECK(recovery_reader.volume.recovery_required==1u);

            hios_vfs_recovery_store_t store;
            memset(&store,0,sizeof(store));
            hios_vfs_recovery_binding_t binding;
            hios_ext4_recovery_snapshot_t summary;
            CHECK(hios_vfs_recovery_store_init(&store,sizeof(store))==
                  HIOS_VFS_RECOVERY_STORE_OK);
            binding.volume_id=VOLUME_ID;
            binding.volume_generation=1u;
            binding.partition_start_lba=PARTITION_START;
            binding.partition_block_count=PARTITION_DEVICE_BLOCKS;
            binding.mount_generation=write_offset;
            binding.reserved=0u;
            CHECK(hios_vfs_recovery_capture_from_reader(
                &store,sizeof(store),&binding,&recovery_reader,1023u,
                recovery_scan_workspace,sizeof(recovery_scan_workspace),
                replay_candidate,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
                replay_verified,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,&summary)==
                HIOS_VFS_RECOVERY_STORE_OK);

            const int transaction_published=
                write_offset>=12u&&write_offset<=18u;
            CHECK(summary.empty==(transaction_published?0u:1u));
            CHECK(summary.entry_count==(transaction_published?6u:0u));
            CHECK(hios_vfs_recovery_replay_from_store(
                &store,sizeof(store),&binding,&recovery_reader,1023u,
                recovery_scan_workspace,sizeof(recovery_scan_workspace),
                replay_candidate,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
                replay_verified,HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
                recovery_io_workspace,sizeof(recovery_io_workspace),
                memory_write,memory_flush,&io,
                &(hios_vfs_recovery_replay_result_t){0})==
                HIOS_VFS_RECOVERY_STORE_OK);
            CHECK(hios_vfs_recovery_store_validate(&store,sizeof(store))==
                  HIOS_VFS_RECOVERY_STORE_RETIRED);
            CHECK(open_clean(&device,clean_workspace,journal_super,
                &remounted_reader,&remounted_volume,&remounted_audit)==0);
        }

        const int should_exist=write_offset>=12u;
        const hios_ext4_status_t lookup=hios_ext4_lookup(
            &remounted_volume,2u,"write-cut.txt",13u,&inode,
            clean_workspace,FS_BLOCK_SIZE*4u);
        if(!should_exist){
            CHECK(lookup==HIOS_EXT4_NOT_FOUND);
            CHECK(remounted_audit.free_blocks_count==original_free_blocks);
            CHECK(remounted_audit.free_inodes_count==original_free_inodes);
        }else{
            CHECK(lookup==HIOS_EXT4_OK);
            CHECK(inode==11u);
            CHECK(remounted_audit.free_blocks_count==original_free_blocks-1u);
            CHECK(remounted_audit.free_inodes_count==original_free_inodes-1u);
            uint8_t readback[sizeof(payload)];
            size_t bytes_read=0u;
            CHECK(hios_ext4_read(
                &remounted_volume,inode,0u,readback,sizeof(payload)-1u,
                &bytes_read,clean_workspace,FS_BLOCK_SIZE*4u)==HIOS_EXT4_OK);
            CHECK(bytes_read==sizeof(payload)-1u);
            CHECK(memcmp(readback,payload,bytes_read)==0);
        }
        ++completed_cases;
    }
    CHECK(completed_cases==19u);
    printf("HIOS_EXT4_WRITE_FAULT_MATRIX_PASS write_boundaries=19 "
           "precommit_rollback=11 committed_recovery=8 durable_image=1\\n");
    return 0;
}


static void vfs_ext4_request_init(
    hios_vfs_rpc_request_t *request, hios_vfs_rpc_session_t session,
    uint64_t sequence, hios_vfs_rpc_opcode_t opcode)
{
    memset(request, 0, sizeof(*request));
    request->magic = HIOS_VFS_RPC_MAGIC;
    request->version = HIOS_VFS_RPC_VERSION;
    request->opcode = (uint32_t)opcode;
    request->sequence = sequence;
    request->session = session;
}

static void vfs_ext4_set_path(hios_vfs_rpc_request_t *request,
                              const char *path)
{
    request->path_length = (uint32_t)strlen(path);
    memcpy(request->path, path, request->path_length);
}

static void vfs_ext4_set_path2(hios_vfs_rpc_request_t *request,
                               const char *path)
{
    request->path2_length = (uint32_t)strlen(path);
    memcpy(request->path2, path, request->path2_length);
}

static int test_writable_vfs_rpc_over_ext4_backend(void)
{
    hios_block_device_t device = make_device();
    test_io_t io;
    uint8_t read_workspace[FS_BLOCK_SIZE * 4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t write_workspace[FS_BLOCK_SIZE * 16u];
    uint8_t replacement_buffer[FS_BLOCK_SIZE * HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS];
    hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    hios_vfs_ext4_backend_t backend;
    hios_vfs_namespace_t namespace_storage;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_request_t request;
    hios_vfs_rpc_response_t response;
    uint64_t file = 0u;

    reset_test_image();
    memset(&io, 0, sizeof(io));
    CHECK(format_image(&device, &io) == 0);
    CHECK(open_clean(&device, read_workspace, journal_super,
                     &reader, &volume, &audit) == 0);
    CHECK(hios_vfs_ext4_backend_init_rw(
        &backend, &volume, &reader,
        read_workspace, sizeof(read_workspace),
        memory_write, memory_flush, &io,
        write_workspace, sizeof(write_workspace),
        candidate, verified, replacement_buffer,
        sizeof(replacement_buffer)) == HIOS_VFS_OK);

    hios_vfs_namespace_init(&namespace_storage);
    CHECK(hios_vfs_namespace_mount(
        &namespace_storage, "/", 1u,
        hios_vfs_ext4_backend_rw(&backend), &backend,
        &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&server, &namespace_storage, &scope_store) ==
          HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_grant_client_scoped(
        &server, UINT64_C(0x777), HIOS_VFS_RPC_RIGHT_ALL,
        mount_id, &session) == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 1u, HIOS_VFS_RPC_OP_CREATE);
    vfs_ext4_set_path(&request, "/alpha");
    memcpy(request.data, "abc", 3u);
    request.data_length = 3u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 3u);

    vfs_ext4_request_init(&request, session, 2u, HIOS_VFS_RPC_OP_OPEN);
    vfs_ext4_set_path(&request, "/alpha");
    request.open_mode = HIOS_VFS_OPEN_READ | HIOS_VFS_OPEN_WRITE;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.file != 0u);
    file = response.file;

    vfs_ext4_request_init(&request, session, 3u, HIOS_VFS_RPC_OP_WRITE);
    request.file = file;
    memcpy(request.data, "hello", 5u);
    request.data_length = 5u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 5u);

    vfs_ext4_request_init(&request, session, 4u, HIOS_VFS_RPC_OP_APPEND);
    request.file = file;
    memcpy(request.data, "!", 1u);
    request.data_length = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 6u);

    vfs_ext4_request_init(&request, session, 5u, HIOS_VFS_RPC_OP_READ);
    request.file = file;
    request.data_length = 6u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.data_length == 6u);
    CHECK(memcmp(response.data, "hello!", 6u) == 0);

    vfs_ext4_request_init(&request, session, 6u, HIOS_VFS_RPC_OP_CLOSE);
    request.file = file;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 7u, HIOS_VFS_RPC_OP_TRUNCATE);
    vfs_ext4_set_path(&request, "/alpha");
    request.offset = 3u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 3u);

    vfs_ext4_request_init(&request, session, 8u, HIOS_VFS_RPC_OP_RENAME);
    vfs_ext4_set_path(&request, "/alpha");
    vfs_ext4_set_path2(&request, "/beta");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 9u, HIOS_VFS_RPC_OP_STAT);
    vfs_ext4_set_path(&request, "/beta");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 3u);

    vfs_ext4_request_init(&request, session, 10u, HIOS_VFS_RPC_OP_UNLINK);
    vfs_ext4_set_path(&request, "/beta");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 11u, HIOS_VFS_RPC_OP_MKDIR);
    vfs_ext4_set_path(&request, "/docs");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 12u, HIOS_VFS_RPC_OP_MKDIR);
    vfs_ext4_set_path(&request, "/docs/archive");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 13u, HIOS_VFS_RPC_OP_MKDIR);
    vfs_ext4_set_path(&request, "/docs/archive/deep");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    static const char nested_initial[] = "abc";
    static const char nested_replacement[] = "hello";
    static const char nested_suffix[] = "!";
    const char *nested_path = "/docs/archive/deep/note.txt";
    const char *nested_renamed = "/docs/archive/deep/renamed.txt";
    const char *nested_cross_target = "/docs/archive/target.txt";
    const char *nested_zero = "/docs/archive/deep/zero.txt";

    vfs_ext4_request_init(&request, session, 14u, HIOS_VFS_RPC_OP_CREATE);
    vfs_ext4_set_path(&request, nested_path);
    memcpy(request.data, nested_initial, sizeof(nested_initial) - 1u);
    request.data_length = (uint32_t)(sizeof(nested_initial) - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 3u);

    vfs_ext4_request_init(&request, session, 15u, HIOS_VFS_RPC_OP_OPEN);
    vfs_ext4_set_path(&request, nested_path);
    request.open_mode = HIOS_VFS_OPEN_READ | HIOS_VFS_OPEN_WRITE;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.file != 0u);
    file = response.file;

    vfs_ext4_request_init(&request, session, 16u, HIOS_VFS_RPC_OP_WRITE);
    request.file = file;
    memcpy(request.data, nested_replacement, sizeof(nested_replacement) - 1u);
    request.data_length = (uint32_t)(sizeof(nested_replacement) - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 5u);

    vfs_ext4_request_init(&request, session, 17u, HIOS_VFS_RPC_OP_APPEND);
    request.file = file;
    memcpy(request.data, nested_suffix, sizeof(nested_suffix) - 1u);
    request.data_length = (uint32_t)(sizeof(nested_suffix) - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 6u);

    vfs_ext4_request_init(&request, session, 18u, HIOS_VFS_RPC_OP_READ);
    request.file = file;
    request.data_length = 6u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.data_length == 6u);
    CHECK(memcmp(response.data, "hello!", 6u) == 0);

    vfs_ext4_request_init(&request, session, 19u, HIOS_VFS_RPC_OP_CLOSE);
    request.file = file;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 20u, HIOS_VFS_RPC_OP_TRUNCATE);
    vfs_ext4_set_path(&request, nested_path);
    request.offset = 3u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 3u);

    vfs_ext4_request_init(&request, session, 21u, HIOS_VFS_RPC_OP_CREATE);
    vfs_ext4_set_path(&request, nested_cross_target);
    memcpy(request.data, "z", 1u);
    request.data_length = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 1u);

    vfs_ext4_request_init(&request, session, 22u, HIOS_VFS_RPC_OP_CREATE);
    vfs_ext4_set_path(&request, nested_zero);
    memcpy(request.data, "q", 1u);
    request.data_length = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 1u);

    vfs_ext4_request_init(&request, session, 23u, HIOS_VFS_RPC_OP_TRUNCATE);
    vfs_ext4_set_path(&request, nested_zero);
    request.offset = 0u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 0u);

    vfs_ext4_request_init(&request, session, 24u, HIOS_VFS_RPC_OP_UNLINK);
    vfs_ext4_set_path(&request, nested_zero);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 25u, HIOS_VFS_RPC_OP_STAT);
    vfs_ext4_set_path(&request, nested_zero);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_NOT_FOUND);

    vfs_ext4_request_init(&request, session, 26u, HIOS_VFS_RPC_OP_RENAME);
    vfs_ext4_set_path(&request, nested_path);
    vfs_ext4_set_path2(&request, nested_cross_target);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_UNSUPPORTED);

    vfs_ext4_request_init(&request, session, 27u, HIOS_VFS_RPC_OP_STAT);
    vfs_ext4_set_path(&request, nested_path);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 3u);

    vfs_ext4_request_init(&request, session, 28u, HIOS_VFS_RPC_OP_STAT);
    vfs_ext4_set_path(&request, nested_cross_target);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 1u);

    vfs_ext4_request_init(&request, session, 29u, HIOS_VFS_RPC_OP_RENAME);
    vfs_ext4_set_path(&request, nested_path);
    vfs_ext4_set_path2(&request, nested_renamed);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 30u, HIOS_VFS_RPC_OP_STAT);
    vfs_ext4_set_path(&request, nested_renamed);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK &&
          response.node_type == HIOS_VFS_NODE_REGULAR && response.size == 3u);

    vfs_ext4_request_init(&request, session, 31u, HIOS_VFS_RPC_OP_UNLINK);
    vfs_ext4_set_path(&request, nested_renamed);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 32u, HIOS_VFS_RPC_OP_UNLINK);
    vfs_ext4_set_path(&request, nested_cross_target);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 33u, HIOS_VFS_RPC_OP_STAT);
    vfs_ext4_set_path(&request, nested_path);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_NOT_FOUND);

    vfs_ext4_request_init(&request, session, 34u, HIOS_VFS_RPC_OP_STAT);
    vfs_ext4_set_path(&request, "/docs/archive/deep");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK &&
          response.node_type == HIOS_VFS_NODE_DIRECTORY);

    vfs_ext4_request_init(&request, session, 35u, HIOS_VFS_RPC_OP_RMDIR);
    vfs_ext4_set_path(&request, "/docs/archive/deep");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 36u, HIOS_VFS_RPC_OP_RMDIR);
    vfs_ext4_set_path(&request, "/docs/archive");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 37u, HIOS_VFS_RPC_OP_RMDIR);
    vfs_ext4_set_path(&request, "/docs");
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    vfs_ext4_request_init(&request, session, 38u, HIOS_VFS_RPC_OP_SYNC);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0x777),
        &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&namespace_storage, mount_id) ==
          HIOS_VFS_OK);

    hios_ext4_journal_reader_t verify_reader;
    hios_ext4_volume_t verify_volume;
    hios_ext4_audit_result_t verify_audit;
    CHECK(open_clean(&device, read_workspace, journal_super,
        &verify_reader, &verify_volume, &verify_audit) == 0);
    uint32_t inode_number = 0u;
    CHECK(hios_ext4_lookup(&verify_volume, HIOS_EXT4_ROOT_INODE,
        "beta", 4u, &inode_number, read_workspace,
        sizeof(read_workspace)) == HIOS_EXT4_NOT_FOUND);
    CHECK(hios_ext4_lookup(&verify_volume, HIOS_EXT4_ROOT_INODE,
        "docs", 4u, &inode_number, read_workspace,
        sizeof(read_workspace)) == HIOS_EXT4_NOT_FOUND);
    printf("HIOS_VFS_EXT4_RW_RPC_PASS operations=38 nested_depth=2 nested_file_crud=1 zero_truncate_unlink=1 cross_directory_rename_denied=1 recovery=clean\\n");
    return 0;
}


static int recover_cow_fault_image(
    hios_block_device_t *device,
    test_io_t *io,
    uint8_t *clean_workspace,
    uint8_t *journal_super,
    uint8_t *scan_workspace,
    uint8_t *replay_io_workspace,
    uint32_t generation,
    hios_ext4_journal_reader_t *reader,
    hios_ext4_volume_t *volume,
    hios_ext4_audit_result_t *audit,
    hios_jbd2_plan_entry_t *replay_candidate,
    hios_jbd2_plan_entry_t *replay_verified)
{
    hios_ext4_journal_reader_t recovery_reader;
    if (hios_ext4_journal_reader_open(
            device, PARTITION_START, PARTITION_DEVICE_BLOCKS,
            journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
            clean_workspace, FS_BLOCK_SIZE * 2u,
            &recovery_reader) != HIOS_EXT4_OK)
        return -1;
    if (recovery_reader.volume.recovery_required == 0u)
        return open_clean(device, clean_workspace, journal_super,
                          reader, volume, audit);

    hios_vfs_recovery_store_t store;
    memset(&store, 0, sizeof(store));
    const hios_vfs_recovery_binding_t binding = {
        .volume_id = VOLUME_ID,
        .volume_generation = 1u,
        .partition_start_lba = PARTITION_START,
        .partition_block_count = PARTITION_DEVICE_BLOCKS,
        .mount_generation = generation,
        .reserved = 0u
    };
    hios_ext4_recovery_snapshot_t summary;
    if (hios_vfs_recovery_store_init(&store, sizeof(store)) !=
            HIOS_VFS_RECOVERY_STORE_OK ||
        hios_vfs_recovery_capture_from_reader(
            &store, sizeof(store), &binding, &recovery_reader, 1023u,
            scan_workspace, FS_BLOCK_SIZE * 2u,
            replay_candidate, HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
            replay_verified, HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
            &summary) != HIOS_VFS_RECOVERY_STORE_OK ||
        hios_vfs_recovery_replay_from_store(
            &store, sizeof(store), &binding, &recovery_reader, 1023u,
            scan_workspace, FS_BLOCK_SIZE * 2u,
            replay_candidate, HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
            replay_verified, HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES,
            replay_io_workspace, FS_BLOCK_SIZE,
            memory_write, memory_flush, io,
            &(hios_vfs_recovery_replay_result_t){0}) !=
            HIOS_VFS_RECOVERY_STORE_OK ||
        hios_vfs_recovery_store_validate(&store, sizeof(store)) !=
            HIOS_VFS_RECOVERY_STORE_RETIRED)
        return -1;
    return open_clean(device, clean_workspace, journal_super,
                      reader, volume, audit);
}

static int verify_cow_old_or_new(
    hios_ext4_volume_t *volume,
    uint32_t original_inode,
    uint32_t old_block,
    const uint8_t *original, size_t original_length,
    const uint8_t *replacement, size_t replacement_length,
    uint8_t *workspace, size_t workspace_bytes,
    uint32_t *old_cases, uint32_t *new_cases)
{
    uint32_t inode = 0u;
    const hios_ext4_status_t lookup_status = hios_ext4_lookup(
        volume, HIOS_EXT4_ROOT_INODE, "cow-matrix.txt", 14u,
        &inode, workspace, workspace_bytes);
    if (lookup_status != HIOS_EXT4_OK || inode != original_inode) {
        fprintf(stderr, "COW_MATRIX_LOOKUP_FAIL status=%d inode=%u expected=%u\\n",
                (int)lookup_status, inode, original_inode);
        return -1;
    }
    hios_ext4_inode_t inode_info;
    const hios_ext4_status_t inode_status = hios_ext4_inode_read(
        volume, inode, workspace, workspace_bytes, &inode_info);
    if (inode_status != HIOS_EXT4_OK ||
        inode_info.size > FS_BLOCK_SIZE * HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS) {
        fprintf(stderr, "COW_MATRIX_INODE_FAIL status=%d size=%llu\\n",
                (int)inode_status, (unsigned long long)inode_info.size);
        return -1;
    }
    uint8_t readback[FS_BLOCK_SIZE * HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS];
    size_t bytes_read = 0u;
    const size_t actual_size = (size_t)inode_info.size;
    const hios_ext4_status_t read_status = hios_ext4_read(
        volume, inode, 0u, readback, actual_size,
        &bytes_read, workspace, workspace_bytes);
    if (read_status != HIOS_EXT4_OK) {
        fprintf(stderr, "COW_MATRIX_READ_FAIL status=%d inode_size=%zu bytes=%zu\\n",
                (int)read_status, actual_size, bytes_read);
        return -1;
    }
    uint32_t current_block = 0u;
    int is_hole = 1;
    const hios_ext4_status_t map_status = hios_ext4_inode_map_block(
        volume, inode, 0u, workspace, workspace_bytes,
        &current_block, &is_hole);
    if (map_status != HIOS_EXT4_OK || is_hole != 0) {
        fprintf(stderr, "COW_MATRIX_MAP_FAIL status=%d block=%u hole=%d\\n",
                (int)map_status, current_block, is_hole);
        return -1;
    }

    if (bytes_read == original_length &&
        memcmp(readback, original, original_length) == 0) {
        if (current_block != old_block) {
            fprintf(stderr, "COW_MATRIX_OLD_EXTENT_MISMATCH block=%u old=%u\\n",
                    current_block, old_block);
            return -1;
        }
        ++*old_cases;
    } else if (bytes_read == replacement_length &&
               memcmp(readback, replacement, replacement_length) == 0) {
        if (current_block == old_block) {
            fprintf(stderr, "COW_MATRIX_NEW_EXTENT_REUSED old=%u size=%zu\\n",
                    old_block, bytes_read);
            return -1;
        }
        ++*new_cases;
    } else {
        fprintf(stderr,
                "COW_MATRIX_CONTENT_MISMATCH bytes=%zu old=%zu new=%zu "
                "block=%u old_block=%u prefix=%02x%02x%02x%02x\\n",
                bytes_read, original_length, replacement_length,
                current_block, old_block,
                readback[0], readback[1], readback[2], readback[3]);
        return -1;
    }
    return 0;
}

static int measure_cow_overwrite_io(
    uint32_t *write_count_out, uint32_t *flush_count_out)
{
    static const uint8_t original[] = "original complete contents";
    static const uint8_t replacement[] = "replacement complete contents is longer";
    hios_block_device_t device = make_device();
    test_io_t io;
    uint8_t clean_workspace[FS_BLOCK_SIZE * 4u];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t write_workspace[FS_BLOCK_SIZE * 16u];
    hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    hios_ext4_write_result_t result;
    uint32_t inode = 0u;
    memset(&io, 0, sizeof(io));
    reset_test_image();
    if (format_image(&device, &io) != 0 ||
        open_clean(&device, clean_workspace, journal_super,
                   &reader, &volume, &audit) != 0 ||
        hios_ext4_create_file(
            &volume, &reader, "cow-matrix.txt", 14u,
            original, sizeof(original) - 1u,
            memory_write, memory_flush, &io,
            write_workspace, sizeof(write_workspace),
            candidate, verified, &inode, &result) != HIOS_EXT4_OK)
        return -1;
    const uint32_t writes_before = io.writes;
    const uint32_t flushes_before = io.flushes;
    if (hios_ext4_overwrite_file(
            &volume, &reader, "cow-matrix.txt", 14u,
            replacement, sizeof(replacement) - 1u,
            memory_write, memory_flush, &io,
            write_workspace, sizeof(write_workspace),
            candidate, verified, &result) != HIOS_EXT4_OK)
        return -1;
    *write_count_out = io.writes - writes_before;
    *flush_count_out = io.flushes - flushes_before;
    return *write_count_out == 0u || *flush_count_out == 0u ? -1 : 0;
}

static int test_cow_overwrite_power_loss_at_every_write_and_flush(void)
{
    static const uint8_t original[] = "original complete contents";
    static const uint8_t replacement[] = "replacement complete contents is longer";
    uint32_t transaction_writes = 0u, transaction_flushes = 0u;
    CHECK(measure_cow_overwrite_io(
        &transaction_writes, &transaction_flushes) == 0);
    CHECK(transaction_writes <= 32u && transaction_flushes <= 16u);

    uint32_t old_write_cases = 0u, new_write_cases = 0u;
    for (uint32_t boundary = 1u; boundary <= transaction_writes; ++boundary) {
        hios_block_device_t device = make_device();
        test_io_t io;
        uint8_t clean_workspace[FS_BLOCK_SIZE * 4u];
        uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
        uint8_t write_workspace[FS_BLOCK_SIZE * 16u];
        uint8_t scan_workspace[FS_BLOCK_SIZE * 2u];
        uint8_t replay_io_workspace[FS_BLOCK_SIZE];
        hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_ext4_journal_reader_t reader, remounted_reader;
        hios_ext4_volume_t volume, remounted_volume;
        hios_ext4_audit_result_t audit, remounted_audit;
        hios_ext4_write_result_t result;
        uint32_t inode = 0u, old_block = 0u;
        int old_hole = 1;
        memset(&io, 0, sizeof(io));
        reset_test_image();
        CHECK(format_image(&device, &io) == 0);
        CHECK(open_clean(&device, clean_workspace, journal_super,
                         &reader, &volume, &audit) == 0);
        CHECK(hios_ext4_create_file(
            &volume, &reader, "cow-matrix.txt", 14u,
            original, sizeof(original) - 1u,
            memory_write, memory_flush, &io,
            write_workspace, sizeof(write_workspace),
            candidate, verified, &inode, &result) == HIOS_EXT4_OK);
        CHECK(hios_ext4_inode_map_block(
            &volume, inode, 0u, clean_workspace, sizeof(clean_workspace),
            &old_block, &old_hole) == HIOS_EXT4_OK && old_hole == 0);
        io.fail_write_call = io.writes + boundary;
        CHECK(hios_ext4_overwrite_file(
            &volume, &reader, "cow-matrix.txt", 14u,
            replacement, sizeof(replacement) - 1u,
            memory_write, memory_flush, &io,
            write_workspace, sizeof(write_workspace),
            candidate, verified, &result) == HIOS_EXT4_BLOCK_ERROR);
        simulate_power_loss();
        io.fail_write_call = 0u;
        io.fail_flush_call = 0u;
        io.partial_write_call = 0u;
        const uint32_t old_before = old_write_cases;
        const uint32_t new_before = new_write_cases;
        CHECK(recover_cow_fault_image(
            &device, &io, clean_workspace, journal_super,
            scan_workspace, replay_io_workspace, boundary,
            &remounted_reader, &remounted_volume, &remounted_audit,
            replay_candidate, replay_verified) == 0);
        CHECK(verify_cow_old_or_new(
            &remounted_volume, inode, old_block,
            original, sizeof(original) - 1u,
            replacement, sizeof(replacement) - 1u,
            clean_workspace, sizeof(clean_workspace),
            &old_write_cases, &new_write_cases) == 0);
        CHECK(old_write_cases + new_write_cases ==
              old_before + new_before + 1u);
    }

    uint32_t old_flush_cases = 0u, new_flush_cases = 0u;
    for (uint32_t boundary = 1u; boundary <= transaction_flushes; ++boundary) {
        hios_block_device_t device = make_device();
        test_io_t io;
        uint8_t clean_workspace[FS_BLOCK_SIZE * 4u];
        uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
        uint8_t write_workspace[FS_BLOCK_SIZE * 16u];
        uint8_t scan_workspace[FS_BLOCK_SIZE * 2u];
        uint8_t replay_io_workspace[FS_BLOCK_SIZE];
        hios_jbd2_plan_entry_t candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_candidate[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_jbd2_plan_entry_t replay_verified[HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES];
        hios_ext4_journal_reader_t reader, remounted_reader;
        hios_ext4_volume_t volume, remounted_volume;
        hios_ext4_audit_result_t audit, remounted_audit;
        hios_ext4_write_result_t result;
        uint32_t inode = 0u, old_block = 0u;
        int old_hole = 1;
        memset(&io, 0, sizeof(io));
        reset_test_image();
        CHECK(format_image(&device, &io) == 0);
        CHECK(open_clean(&device, clean_workspace, journal_super,
                         &reader, &volume, &audit) == 0);
        CHECK(hios_ext4_create_file(
            &volume, &reader, "cow-matrix.txt", 14u,
            original, sizeof(original) - 1u,
            memory_write, memory_flush, &io,
            write_workspace, sizeof(write_workspace),
            candidate, verified, &inode, &result) == HIOS_EXT4_OK);
        CHECK(hios_ext4_inode_map_block(
            &volume, inode, 0u, clean_workspace, sizeof(clean_workspace),
            &old_block, &old_hole) == HIOS_EXT4_OK && old_hole == 0);
        io.fail_flush_call = io.flushes + boundary;
        CHECK(hios_ext4_overwrite_file(
            &volume, &reader, "cow-matrix.txt", 14u,
            replacement, sizeof(replacement) - 1u,
            memory_write, memory_flush, &io,
            write_workspace, sizeof(write_workspace),
            candidate, verified, &result) == HIOS_EXT4_BLOCK_ERROR);
        simulate_power_loss();
        io.fail_write_call = 0u;
        io.fail_flush_call = 0u;
        io.partial_write_call = 0u;
        const uint32_t old_before = old_flush_cases;
        const uint32_t new_before = new_flush_cases;
        CHECK(recover_cow_fault_image(
            &device, &io, clean_workspace, journal_super,
            scan_workspace, replay_io_workspace,
            UINT32_C(0x10000) + boundary,
            &remounted_reader, &remounted_volume, &remounted_audit,
            replay_candidate, replay_verified) == 0);
        CHECK(verify_cow_old_or_new(
            &remounted_volume, inode, old_block,
            original, sizeof(original) - 1u,
            replacement, sizeof(replacement) - 1u,
            clean_workspace, sizeof(clean_workspace),
            &old_flush_cases, &new_flush_cases) == 0);
        CHECK(old_flush_cases + new_flush_cases ==
              old_before + new_before + 1u);
    }
    CHECK(old_write_cases != 0u && new_write_cases != 0u);
    CHECK(old_flush_cases != 0u && new_flush_cases != 0u);
    printf("HIOS_EXT4_COW_OVERWRITE_FAULT_MATRIX_PASS writes=%u old=%u new=%u flushes=%u old=%u new=%u\\n",
           transaction_writes, old_write_cases, new_write_cases,
           transaction_flushes, old_flush_cases, new_flush_cases);
    return 0;
}


int main(void)
{
    cleanup_previous_test_images();
    if(test_export_partition_image_rejects_symlink()!=0||
       test_writable_vfs_rpc_over_ext4_backend()!=0||
       test_multiblock_file_create_read_unlink()!=0||
       test_multigroup_create_and_unlink()!=0||
       test_root_directory_create_remove_and_file_rename()!=0||
       test_create_file_checkpoint_and_readback()!=0||
       test_committed_transaction_recovers_after_home_write_failure()!=0||
       test_copy_on_write_recovery_boundaries()!=0||
       test_cow_overwrite_power_loss_at_every_write_and_flush()!=0||
       test_power_loss_at_every_transaction_flush_barrier()!=0||
       test_power_loss_at_every_transaction_write()!=0)
        return 1;
    printf("HIOS_EXT4_WRITE_TEST_PASS checks=%u create=1 jbd2_commit=1 "
           "ordered_data=1 home_checkpoint=1 recovery_after_fault=1 "
           "flush_barriers=7 journal_blocks=1024 power_loss_matrix=7 write_matrix=19 physical_access=0\n",checks);
    return 0;
}
