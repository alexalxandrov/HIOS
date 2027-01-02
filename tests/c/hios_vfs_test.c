/* HIOS bounded read-only VFS regression tests. SPDX-License-Identifier: MIT. */
#include "hios_vfs.h"
#include "hios_vfs_namespace.h"
#include "hios_vfs_backends.h"
#include <stdio.h>
#include <stddef.h>
#include <string.h>

#define DEV_BLOCK 512u
#define DEV_BLOCKS 256u
#define PART_START 8u
#define PART_BLOCKS 128u
#define FS_BLOCK 1024u
#define FS_BLOCKS 64u

static uint8_t disk[DEV_BLOCK * DEV_BLOCKS];
static uint8_t workspace[HIOS_EXT2_MAX_BLOCK_SIZE * 2u];
static unsigned checks;

typedef struct {
    const char *contents;
    size_t length;
} namespace_fixture_t;

static hios_vfs_status_t fixture_stat(void *context, const char *path,
                                      size_t path_length,
                                      hios_vfs_node_t *result)
{
    if (context == NULL || path == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length == 14u && memcmp(path, "/partial-error", 14u) == 0) {
        result->size = UINT64_C(0xdeadbeef);
        return HIOS_VFS_NOT_FOUND;
    }
    if (path_length == 1u && path[0] == '/') {
        result->type = HIOS_VFS_NODE_DIRECTORY;
        result->size = 0u;
        result->flags = 0u;
        return HIOS_VFS_OK;
    }
    if (path_length == 11u && memcmp(path, "/nested.txt", 11u) == 0) {
        const namespace_fixture_t *fixture = context;
        result->type = HIOS_VFS_NODE_REGULAR;
        result->size = fixture->length;
        result->flags = 0u;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NOT_FOUND;
}

static hios_vfs_status_t fixture_read(void *context, const char *path,
                                      size_t path_length, uint64_t offset,
                                      void *destination, size_t capacity,
                                      size_t *bytes_read)
{
    if (context == NULL || path == NULL || bytes_read == NULL ||
        (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    if (path_length != 11u || memcmp(path, "/nested.txt", 11u) != 0)
        return HIOS_VFS_NOT_FOUND;
    const namespace_fixture_t *fixture = context;
    if (offset >= fixture->length || capacity == 0u) return HIOS_VFS_OK;
    size_t count = capacity;
    if ((uint64_t)count > fixture->length - offset)
        count = fixture->length - (size_t)offset;
    memcpy(destination, fixture->contents + (size_t)offset, count);
    *bytes_read = count;
    return HIOS_VFS_OK;
}

typedef struct {
    uint64_t cursor;
    uint8_t open;
} fixture_dir_state_t;

static hios_vfs_status_t fixture_opendir(
    void *context, const char *path, size_t path_length,
    void *state, size_t state_bytes)
{
    if (context == NULL || path == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length != 1u || path[0] != '/')
        return HIOS_VFS_NOT_DIRECTORY;
    if (state_bytes < sizeof(fixture_dir_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    fixture_dir_state_t initial = { .cursor = 0u, .open = 1u };
    memset(state, 0, state_bytes);
    memcpy(state, &initial, sizeof(initial));
    return HIOS_VFS_OK;
}

static hios_vfs_status_t fixture_readdir(
    void *context, const char *path, size_t path_length,
    void *state, hios_vfs_dirent_t *result)
{
    if (context == NULL || path == NULL || state == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length != 1u || path[0] != '/')
        return HIOS_VFS_NOT_DIRECTORY;
    fixture_dir_state_t *directory = state;
    if (directory->open != 1u) return HIOS_VFS_STALE_HANDLE;
    if (directory->cursor == 0u) {
        const namespace_fixture_t *fixture = context;
        memset(result, 0, sizeof(*result));
        result->type = HIOS_VFS_NODE_REGULAR;
        result->size = fixture->length;
        result->name_length = 10u;
        memcpy(result->name, "nested.txt", 10u);
        result->name[10] = '\0';
        directory->cursor = 1u;
        return HIOS_VFS_OK;
    }
    if (directory->cursor == 1u) return HIOS_VFS_END_OF_DIRECTORY;
    return HIOS_VFS_CORRUPT;
}

static hios_vfs_status_t fixture_closedir(
    void *context, void *state, size_t state_bytes)
{
    if (context == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(fixture_dir_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    fixture_dir_state_t *directory = state;
    if (directory->open != 1u) return HIOS_VFS_STALE_HANDLE;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t fixture_ops = {
    .stat = fixture_stat,
    .read = fixture_read,
    .opendir = fixture_opendir,
    .readdir = fixture_readdir,
    .closedir = fixture_closedir
};
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static int memory_read(void *ctx,uint64_t lba,uint32_t count,void *dst,size_t bytes)
{
    uint8_t *storage=(uint8_t *)ctx;
    if(lba>=DEV_BLOCKS||count>DEV_BLOCKS-lba||bytes!=(size_t)count*DEV_BLOCK)return -1;
    memcpy(dst,storage+(size_t)lba*DEV_BLOCK,bytes);return 0;
}
static int failing_read(void *context, uint64_t lba, uint32_t count,
                        void *destination, size_t destination_bytes)
{
    (void)context;
    (void)lba;
    (void)count;
    (void)destination;
    (void)destination_bytes;
    return -1;
}

static hios_block_device_t make_device(void)
{
    hios_block_device_t d={disk,DEV_BLOCKS,DEV_BLOCK,1u,memory_read};return d;
}
static uint8_t *fs_block(uint32_t number)
{
    return disk+(size_t)PART_START*DEV_BLOCK+(size_t)number*FS_BLOCK;
}
static void set_dir(uint8_t *p,uint32_t inode,uint16_t rec,uint8_t length,uint8_t type,const char *name)
{
    put32(p,inode);put16(p+4,rec);p[6]=length;p[7]=type;memcpy(p+8,name,length);
}
static void build_ext2(void)
{
    memset(disk,0,sizeof(disk));
    uint8_t *sb=disk+(size_t)PART_START*DEV_BLOCK+1024u;
    put32(sb,16u);put32(sb+4,FS_BLOCKS);put32(sb+20,1u);put32(sb+24,0u);
    put32(sb+32,63u);put32(sb+40,16u);put16(sb+56,0xef53u);put16(sb+58,1u);
    put32(sb+76,1u);put32(sb+84,11u);put16(sb+88,128u);put32(sb+96,0x2u);put32(sb+100,0x2u);
    put32(fs_block(2u)+8u,5u);
    uint8_t *itable=fs_block(5u);
    uint8_t *root=itable+128u;put16(root,0x41edu);put32(root+4,FS_BLOCK);put32(root+40,7u);
    uint8_t *hello=itable+256u;put16(hello,0x81a4u);put32(hello+4,12u);put32(hello+40,8u);
    uint8_t *sub=itable+384u;put16(sub,0x41edu);put32(sub+4,FS_BLOCK);put32(sub+40,9u);
    uint8_t *nested=itable+512u;put16(nested,0x81a4u);put32(nested+4,4u);put32(nested+40,10u);

    set_dir(fs_block(7u),2u,12u,1u,2u,".");
    set_dir(fs_block(7u)+12u,2u,12u,2u,2u,"..");
    set_dir(fs_block(7u)+24u,4u,12u,3u,2u,"sub");
    set_dir(fs_block(7u)+36u,3u,20u,9u,1u,"hello.txt");
    const char raw_name[2] = { (char)0xff, 'x' };
    set_dir(fs_block(7u)+56u,6u,968u,2u,1u,raw_name);
    uint8_t *raw_file=itable+640u;
    put16(raw_file,0x81a4u);put32(raw_file+4,3u);put32(raw_file+40,11u);
    memcpy(fs_block(11u),"raw",3u);
    set_dir(fs_block(9u),4u,12u,1u,2u,".");
    set_dir(fs_block(9u)+12u,2u,12u,2u,2u,"..");
    set_dir(fs_block(9u)+24u,5u,1000u,10u,1u,"nested.txt");
    memcpy(fs_block(8u),"hello world!",12u);
    memcpy(fs_block(10u),"nest",4u);
}

int main(void)
{
    hios_block_device_t device=make_device();
    hios_ext2_volume_t volume;
    hios_vfs_t vfs;
    hios_vfs_stat_t stat;
    hios_ext2_dirent_t dirent;
    uint64_t directory_cursor = 0u, next_directory_cursor = 0u;
    char output[16]={0};
    char long_path[HIOS_VFS_MAX_PATH_BYTES+2u];
    build_ext2();

    CHECK(hios_ext2_mount(&device,PART_START,PART_BLOCKS,workspace,sizeof(workspace),&volume)==HIOS_EXT2_OK);
    CHECK(hios_vfs_init(&vfs,&volume,workspace,sizeof(workspace))==HIOS_VFS_OK);
    CHECK(hios_vfs_init(&vfs,&volume,workspace,2u*FS_BLOCK-1u)==HIOS_VFS_BUFFER_TOO_SMALL);

    /* VFS output objects must never overwrite the borrowed Block descriptor. */
    {
        hios_block_device_t device_before=device;
        CHECK(hios_vfs_init((hios_vfs_t *)(void *)&device,&volume,
              workspace,sizeof(workspace))==HIOS_VFS_BAD_ARGUMENT);
        CHECK(memcmp(&device,&device_before,sizeof(device))==0);
        CHECK(hios_vfs_lookup(&vfs,"/hello.txt",10u,
              (hios_vfs_stat_t *)(void *)&device)==HIOS_VFS_BAD_ARGUMENT);
        CHECK(memcmp(&device,&device_before,sizeof(device))==0);
        CHECK(hios_vfs_read(&vfs,"/hello.txt",10u,0u,&device,4u)==
              HIOS_VFS_BAD_ARGUMENT);
        CHECK(memcmp(&device,&device_before,sizeof(device))==0);
    }

    CHECK(hios_vfs_lookup(&vfs,"/",1u,&stat)==HIOS_VFS_OK);
    CHECK(stat.inode==2u && (stat.mode&0xf000u)==0x4000u);

    /* Bounded ext2 directory iteration uses byte cursors returned by the API. */
    CHECK(hios_ext2_readdir(&volume, HIOS_EXT2_ROOT_INODE, 0u,
          workspace, sizeof(workspace), &dirent,
          &next_directory_cursor) == HIOS_EXT2_OK);
    CHECK(dirent.inode == 2u && dirent.file_type == 2u);
    CHECK(dirent.name_length == 1u && strcmp(dirent.name, ".") == 0);
    directory_cursor = next_directory_cursor;
    CHECK(hios_ext2_readdir(&volume, HIOS_EXT2_ROOT_INODE, directory_cursor,
          workspace, sizeof(workspace), &dirent,
          &next_directory_cursor) == HIOS_EXT2_OK);
    CHECK(dirent.inode == 2u && strcmp(dirent.name, "..") == 0);
    directory_cursor = next_directory_cursor;
    CHECK(hios_ext2_readdir(&volume, HIOS_EXT2_ROOT_INODE, directory_cursor,
          workspace, sizeof(workspace), &dirent,
          &next_directory_cursor) == HIOS_EXT2_OK);
    CHECK(dirent.inode == 4u && dirent.file_type == 2u);
    CHECK(strcmp(dirent.name, "sub") == 0);
    directory_cursor = next_directory_cursor;
    CHECK(hios_ext2_readdir(&volume, HIOS_EXT2_ROOT_INODE, directory_cursor,
          workspace, sizeof(workspace), &dirent,
          &next_directory_cursor) == HIOS_EXT2_OK);
    CHECK(dirent.inode == 3u && dirent.file_type == 1u);
    CHECK(strcmp(dirent.name, "hello.txt") == 0);
    directory_cursor = next_directory_cursor;
    CHECK(directory_cursor == 56u);
    CHECK(hios_ext2_readdir(&volume, HIOS_EXT2_ROOT_INODE, directory_cursor,
          workspace, sizeof(workspace), &dirent,
          &next_directory_cursor) == HIOS_EXT2_OK);
    CHECK(dirent.inode == 6u && dirent.name_length == 2u &&
          (uint8_t)dirent.name[0] == 0xffu && dirent.name[1] == 'x');
    directory_cursor = next_directory_cursor;
    CHECK(directory_cursor == FS_BLOCK);
    CHECK(hios_ext2_readdir(&volume, HIOS_EXT2_ROOT_INODE, directory_cursor,
          workspace, sizeof(workspace), &dirent,
          &next_directory_cursor) == HIOS_EXT2_END_OF_DIRECTORY);
    CHECK(next_directory_cursor == FS_BLOCK);
    CHECK(hios_ext2_readdir(&volume, HIOS_EXT2_ROOT_INODE, FS_BLOCK + 1u,
          workspace, sizeof(workspace), &dirent,
          &next_directory_cursor) == HIOS_EXT2_OUT_OF_RANGE);
    CHECK(hios_ext2_readdir(&volume, 3u, 0u, workspace, sizeof(workspace),
          &dirent, &next_directory_cursor) == HIOS_EXT2_NOT_DIRECTORY);
    CHECK(hios_ext2_readdir(&volume, HIOS_EXT2_ROOT_INODE, 0u,
          workspace, (size_t)volume.block_size * 2u - 1u, &dirent,
          &next_directory_cursor) == HIOS_EXT2_BUFFER_TOO_SMALL);
    CHECK(hios_ext2_readdir(&volume, 4u, 24u, workspace, sizeof(workspace),
          &dirent, &next_directory_cursor) == HIOS_EXT2_OK);
    CHECK(dirent.inode == 5u && strcmp(dirent.name, "nested.txt") == 0);
    CHECK(hios_vfs_lookup(&vfs,"/hello.txt",10u,&stat)==HIOS_VFS_OK);
    CHECK(stat.inode==3u && stat.size==12u);
    CHECK(hios_vfs_lookup(&vfs, "/Hello.txt", 10u, &stat) == HIOS_VFS_NOT_FOUND);
    {
        uint8_t *hello_record = fs_block(7u) + 36u;
        const uint16_t saved_record_length =
            (uint16_t)(hello_record[4] | ((uint16_t)hello_record[5] << 8));
        put16(hello_record + 4u, 0u);
        CHECK(hios_vfs_lookup(&vfs, "/hello.txt", 10u, &stat) == HIOS_VFS_CORRUPT);
        put16(hello_record + 4u, saved_record_length);
    }
    device.read = failing_read;
    CHECK(hios_vfs_lookup(&vfs, "/hello.txt", 10u, &stat) == HIOS_VFS_IO_ERROR);
    device.read = memory_read;
    {
        const char raw_path[3] = { '/', (char)0xff, 'x' };
        CHECK(hios_vfs_lookup(&vfs, raw_path, sizeof(raw_path), &stat) == HIOS_VFS_OK);
        CHECK(stat.inode == 6u && stat.size == 3u);
    }
    {
        union {
            max_align_t alignment;
            unsigned char bytes[sizeof(hios_vfs_stat_t)];
        } alias_stat;
        union {
            max_align_t alignment;
            char bytes[16];
        } alias_read;
        memset(alias_stat.bytes, 0, sizeof(alias_stat.bytes));
        alias_stat.bytes[0] = '/';
        CHECK(hios_vfs_lookup(&vfs, (const char *)alias_stat.bytes, 1u,
              (hios_vfs_stat_t *)(void *)alias_stat.bytes) == HIOS_VFS_BAD_ARGUMENT);
        memset(alias_read.bytes, 0, sizeof(alias_read.bytes));
        memcpy(alias_read.bytes, "/hello.txt", 10u);
        CHECK(hios_vfs_read(&vfs, alias_read.bytes, 10u, 0u,
              alias_read.bytes, 12u) == HIOS_VFS_BAD_ARGUMENT);
    }
    CHECK(hios_vfs_lookup(&vfs,"//hello.txt",11u,&stat)==HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_lookup(&vfs,"/./hello.txt",12u,&stat)==HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_lookup(&vfs,"/../hello.txt",13u,&stat)==HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_lookup(&vfs,"/../../hello.txt",16u,&stat)==HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_lookup(&vfs,"/sub/nested.txt",15u,&stat)==HIOS_VFS_OK);
    CHECK(stat.inode==5u && stat.size==4u);
    CHECK(hios_vfs_lookup(&vfs,"/sub/./nested.txt",17u,&stat)==HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_lookup(&vfs,"/sub/../hello.txt",17u,&stat)==HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_lookup(&vfs,"/missing",8u,&stat)==HIOS_VFS_NOT_FOUND);
    CHECK(hios_vfs_lookup(&vfs,"/Hello.txt",10u,&stat)==HIOS_VFS_NOT_FOUND);
    {
        const char high_byte_path[] = {'/', (char)0xff};
        CHECK(hios_vfs_lookup(&vfs, high_byte_path,
              sizeof(high_byte_path), &stat) == HIOS_VFS_NOT_FOUND);
    }
    CHECK(hios_vfs_lookup(&vfs,"relative",8u,&stat)==HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_lookup(&vfs,"/hello.txt/",11u,&stat)==HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_lookup(&vfs,"/hello.txt/child",16u,&stat)==HIOS_VFS_NOT_DIRECTORY);
    {
        const char backslash_path[] = {'/', 'h', 'e', 'l', 'l', 'o', 0x5c, 'w', 'o', 'r', 'l', 'd'};
        CHECK(hios_vfs_lookup(&vfs, backslash_path, sizeof(backslash_path), &stat)==HIOS_VFS_INVALID_PATH);
    }
    CHECK(hios_vfs_lookup(&vfs,"/hello:world",12u,&stat)==HIOS_VFS_INVALID_PATH);
    {
        const char embedded_nul[] = {'/', 'h', 'i', 0, 'x'};
        const char c0_control[] = {'/', 'x', 0x1f, 'y'};
        const char del_control[] = {'/', 'x', 0x7f, 'y'};
        char long_component[257];
        char deep_path[HIOS_VFS_MAX_COMPONENTS * 2u + 4u];
        CHECK(hios_vfs_lookup(&vfs, embedded_nul, sizeof(embedded_nul), &stat)==HIOS_VFS_INVALID_PATH);
        CHECK(hios_vfs_lookup(&vfs, c0_control, sizeof(c0_control), &stat)==HIOS_VFS_INVALID_PATH);
        CHECK(hios_vfs_lookup(&vfs, del_control, sizeof(del_control), &stat)==HIOS_VFS_INVALID_PATH);
        memset(long_component, 'a', sizeof(long_component));
        long_component[0] = '/';
        CHECK(hios_vfs_lookup(&vfs, long_component, sizeof(long_component), &stat)==HIOS_VFS_INVALID_PATH);
        size_t deep_length = 0u;
        for (size_t component = 0u; component <= HIOS_VFS_MAX_COMPONENTS; ++component) {
            deep_path[deep_length++] = '/';
            deep_path[deep_length++] = 'a';
        }
        CHECK(hios_vfs_lookup(&vfs, deep_path, deep_length, &stat)==HIOS_VFS_PATH_TOO_DEEP);
    }
    CHECK(hios_vfs_lookup(&vfs,"/sub/missing",12u,&stat)==HIOS_VFS_NOT_FOUND);
    memset(long_path,'a',sizeof(long_path));long_path[0]='/';
    CHECK(hios_vfs_lookup(&vfs,long_path,sizeof(long_path),&stat)==HIOS_VFS_PATH_TOO_LONG);
    workspace[0]='/';
    CHECK(hios_vfs_lookup(&vfs,(const char *)workspace,1u,&stat)==HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_read(&vfs,"/hello.txt",10u,0u,workspace,4u)==HIOS_VFS_BAD_ARGUMENT);

    CHECK(hios_vfs_read(&vfs,"/hello.txt",10u,0u,output,12u)==HIOS_VFS_OK);
    CHECK(memcmp(output,"hello world!",12u)==0);
    memset(output,0,sizeof(output));
    CHECK(hios_vfs_read(&vfs,"/sub/nested.txt",15u,0u,output,4u)==HIOS_VFS_OK);
    CHECK(memcmp(output,"nest",4u)==0);
    CHECK(hios_vfs_read(&vfs,"/",1u,0u,output,1u)==HIOS_VFS_NOT_REGULAR);

    /* Generic mount namespace: ext2 adapter, longest-prefix mount, stale handles. */
    hios_vfs_namespace_t namespace;
    hios_vfs_mount_id_t root_mount, sub_mount;
    hios_vfs_file_t file, stale_file;
    hios_vfs_dir_t root_directory, sub_directory, stale_directory;
    hios_vfs_dirent_t directory_entry;
    hios_vfs_node_t node;
    size_t bytes_read = 0u;
    char ns_output[16] = {0};
    namespace_fixture_t fixture = { "nest", 4u };
    hios_vfs_namespace_init(&namespace);
    CHECK(hios_vfs_namespace_mount(&namespace, "/", 1u,
          hios_vfs_ext2_backend(), &vfs, &root_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_mount(&namespace, "/sub", 4u,
          &fixture_ops, &fixture, &sub_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_mount(&namespace, "/sub", 4u,
          &fixture_ops, &fixture, &sub_mount) == HIOS_VFS_ALREADY_MOUNTED);
    CHECK(hios_vfs_namespace_mount(&namespace, "/bad/..", 7u,
          hios_vfs_ext2_backend(), &vfs, &sub_mount) == HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_namespace_stat(&namespace, "/sub", 4u, &node) == HIOS_VFS_OK);
    CHECK(node.type == HIOS_VFS_NODE_DIRECTORY);
    CHECK(hios_vfs_namespace_stat(&namespace, "/sub/nested.txt", 15u, &node) == HIOS_VFS_OK);
    CHECK(node.type == HIOS_VFS_NODE_REGULAR && node.size == 4u);
    CHECK(hios_vfs_namespace_stat(&namespace, "//hello.txt", 11u, &node) == HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_namespace_stat(&namespace, "/./hello.txt", 12u, &node) == HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_namespace_stat(&namespace, "/../hello.txt", 13u, &node) == HIOS_VFS_INVALID_PATH);
    CHECK(hios_vfs_namespace_stat(&namespace, "/hello.txt/", 11u, &node) == HIOS_VFS_INVALID_PATH);
    {
        const char namespace_del[] = {'/', 'x', 0x7f, 'y'};
        CHECK(hios_vfs_namespace_stat(&namespace, namespace_del,
              sizeof(namespace_del), &node) == HIOS_VFS_INVALID_PATH);
    }

    /* Ext2-backed directory handle enumerates root entries and blocks unmount. */
    CHECK(hios_vfs_namespace_opendir(&namespace, "/", 1u,
          &root_directory) == HIOS_VFS_OK);
    hios_vfs_file_t cross_type_file;
    CHECK(hios_vfs_namespace_open(&namespace, "/hello.txt", 10u,
          &cross_type_file) == HIOS_VFS_OK);
    CHECK(cross_type_file != root_directory);
    CHECK(hios_vfs_namespace_readdir(&namespace, cross_type_file,
          &directory_entry) == HIOS_VFS_STALE_HANDLE);
    size_t cross_type_bytes = 0u;
    char cross_type_buffer[1];
    CHECK(hios_vfs_namespace_read(&namespace, root_directory, 0u,
          cross_type_buffer, sizeof(cross_type_buffer),
          &cross_type_bytes) == HIOS_VFS_STALE_HANDLE);
    CHECK(hios_vfs_namespace_close(&namespace, cross_type_file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&namespace, root_mount) == HIOS_VFS_BUSY);
    CHECK(hios_vfs_namespace_readdir(&namespace, root_directory,
          &directory_entry) == HIOS_VFS_OK);
    CHECK(strcmp(directory_entry.name, ".") == 0 &&
          directory_entry.type == HIOS_VFS_NODE_DIRECTORY);
    CHECK(hios_vfs_namespace_readdir(&namespace, root_directory,
          &directory_entry) == HIOS_VFS_OK);
    CHECK(strcmp(directory_entry.name, "..") == 0);
    CHECK(hios_vfs_namespace_readdir(&namespace, root_directory,
          &directory_entry) == HIOS_VFS_OK);
    CHECK(strcmp(directory_entry.name, "sub") == 0 &&
          directory_entry.type == HIOS_VFS_NODE_DIRECTORY);
    CHECK(hios_vfs_namespace_readdir(&namespace, root_directory,
          &directory_entry) == HIOS_VFS_OK);
    CHECK(strcmp(directory_entry.name, "hello.txt") == 0 &&
          directory_entry.size == 12u);
    CHECK(hios_vfs_namespace_readdir(&namespace, root_directory,
          &directory_entry) == HIOS_VFS_OK);
    CHECK(directory_entry.name_length == 2u &&
          (uint8_t)directory_entry.name[0] == 0xffu &&
          directory_entry.name[1] == 'x');
    CHECK(hios_vfs_namespace_readdir(&namespace, root_directory,
          &directory_entry) == HIOS_VFS_END_OF_DIRECTORY);
    stale_directory = root_directory;
    CHECK(hios_vfs_namespace_closedir(&namespace, root_directory) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_readdir(&namespace, stale_directory,
          &directory_entry) == HIOS_VFS_STALE_HANDLE);

    /* The nested fixture backend also exposes one bounded directory entry. */
    CHECK(hios_vfs_namespace_opendir(&namespace, "/sub", 4u,
          &sub_directory) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_readdir(&namespace, sub_directory,
          &directory_entry) == HIOS_VFS_OK);
    CHECK(strcmp(directory_entry.name, "nested.txt") == 0 &&
          directory_entry.size == 4u);
    CHECK(hios_vfs_namespace_readdir(&namespace, sub_directory,
          &directory_entry) == HIOS_VFS_END_OF_DIRECTORY);
    CHECK(hios_vfs_namespace_closedir(&namespace, sub_directory) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_stat(&namespace, "/submarine/nested.txt", 21u,
          &node) == HIOS_VFS_NOT_FOUND);
    CHECK(hios_vfs_namespace_open(&namespace, "/sub/nested.txt", 15u, &file) == HIOS_VFS_OK);
    memset(ns_output, 0, sizeof(ns_output));
    CHECK(hios_vfs_namespace_read(&namespace, file, 0u, ns_output,
          sizeof(ns_output), &bytes_read) == HIOS_VFS_OK);
    CHECK(bytes_read == 4u && memcmp(ns_output, "nest", 4u) == 0);
    CHECK(hios_vfs_namespace_close(&namespace, file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_open(&namespace, "/", 1u, &file) == HIOS_VFS_NOT_REGULAR);
    CHECK(hios_vfs_namespace_open(&namespace, "/hello.txt", 10u, &file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&namespace, root_mount) == HIOS_VFS_BUSY);
    CHECK(hios_vfs_namespace_read(&namespace, file, 6u, ns_output,
                                  sizeof(ns_output), &bytes_read) == HIOS_VFS_OK);
    CHECK(bytes_read == 6u && memcmp(ns_output, "world!", 6u) == 0);
    CHECK(hios_vfs_namespace_read(&namespace, file, 12u, ns_output,
                                  sizeof(ns_output), &bytes_read) == HIOS_VFS_OK);
    CHECK(bytes_read == 0u);
    stale_file = file;
    CHECK(hios_vfs_namespace_close(&namespace, file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_read(&namespace, stale_file, 0u, ns_output,
                                  sizeof(ns_output), &bytes_read) == HIOS_VFS_STALE_HANDLE);
    CHECK(hios_vfs_namespace_close(&namespace, stale_file) == HIOS_VFS_STALE_HANDLE);
    CHECK(hios_vfs_namespace_unmount(&namespace, sub_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&namespace, sub_mount) == HIOS_VFS_STALE_HANDLE);
    CHECK(hios_vfs_namespace_unmount(&namespace, root_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_stat(&namespace, "/hello.txt", 10u, &node) == HIOS_VFS_NO_MOUNT);

    /* Generation exhaustion retires mount, file and directory slots instead of wrapping. */
    {
        hios_vfs_namespace_t rollover_ns;
        hios_vfs_mount_id_t rollover_mount;
        hios_vfs_file_t rollover_file;
        hios_vfs_dir_t rollover_directory;
        hios_vfs_namespace_init(&rollover_ns);
        rollover_ns.mounts[0].generation = UINT32_C(0x7fffffff);
        CHECK(hios_vfs_namespace_mount(&rollover_ns, "/", 1u,
              &fixture_ops, &fixture, &rollover_mount) == HIOS_VFS_OK);
        CHECK((uint32_t)(rollover_mount >> 32) == UINT32_C(0x7fffffff));
        CHECK(hios_vfs_namespace_unmount(&rollover_ns, rollover_mount) == HIOS_VFS_OK);
        CHECK(rollover_ns.mounts[0].retired == 1u);
        CHECK(hios_vfs_namespace_mount(&rollover_ns, "/again", 6u,
              &fixture_ops, &fixture, &rollover_mount) == HIOS_VFS_OK);
        CHECK((uint32_t)rollover_mount == 2u);

        rollover_ns.handles[0].generation = UINT32_C(0x7fffffff);
        CHECK(hios_vfs_namespace_open(&rollover_ns, "/again/nested.txt", 17u,
              &rollover_file) == HIOS_VFS_OK);
        CHECK((uint32_t)(rollover_file >> 32) == UINT32_C(0x7fffffff));
        CHECK(hios_vfs_namespace_close(&rollover_ns, rollover_file) == HIOS_VFS_OK);
        CHECK(rollover_ns.handles[0].retired == 1u);
        CHECK(hios_vfs_namespace_open(&rollover_ns, "/again/nested.txt", 17u,
              &rollover_file) == HIOS_VFS_OK);
        CHECK((uint32_t)rollover_file == 2u);
        CHECK(hios_vfs_namespace_close(&rollover_ns, rollover_file) == HIOS_VFS_OK);

        rollover_ns.directories[0].generation = UINT32_C(0x7fffffff);
        CHECK(hios_vfs_namespace_opendir(&rollover_ns, "/again", 6u,
              &rollover_directory) == HIOS_VFS_OK);
        CHECK((rollover_directory & (UINT64_C(1) << 63)) != 0u);
        CHECK(((rollover_directory >> 32) & UINT64_C(0x7fffffff)) ==
              UINT64_C(0x7fffffff));
        CHECK(hios_vfs_namespace_closedir(&rollover_ns, rollover_directory) == HIOS_VFS_OK);
        CHECK(rollover_ns.directories[0].retired == 1u);
        CHECK(hios_vfs_namespace_opendir(&rollover_ns, "/again", 6u,
              &rollover_directory) == HIOS_VFS_OK);
        CHECK((uint32_t)rollover_directory == 2u);
        CHECK(hios_vfs_namespace_closedir(&rollover_ns, rollover_directory) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&rollover_ns, rollover_mount) == HIOS_VFS_OK);
    }

    /* Fixed-capacity mount, file and directory pools fail closed at capacity. */
    {
        static const char *const mount_paths[HIOS_VFS_NS_MAX_MOUNTS] = {
            "/m0", "/m1", "/m2", "/m3", "/m4", "/m5", "/m6", "/m7"
        };
        hios_vfs_namespace_t capacity_ns;
        hios_vfs_mount_id_t mounts[HIOS_VFS_NS_MAX_MOUNTS];
        hios_vfs_namespace_init(&capacity_ns);
        for (size_t i = 0u; i < HIOS_VFS_NS_MAX_MOUNTS; ++i) {
            CHECK(hios_vfs_namespace_mount(&capacity_ns, mount_paths[i],
                  strlen(mount_paths[i]), &fixture_ops, &fixture,
                  &mounts[i]) == HIOS_VFS_OK);
        }
        CHECK(hios_vfs_namespace_mount(&capacity_ns, "/overflow", 9u,
              &fixture_ops, &fixture, &mounts[0]) == HIOS_VFS_NO_CAPACITY);
        for (size_t i = 0u; i < HIOS_VFS_NS_MAX_MOUNTS; ++i)
            CHECK(hios_vfs_namespace_unmount(&capacity_ns, mounts[i]) == HIOS_VFS_OK);
    }
    {
        hios_vfs_namespace_t capacity_ns;
        hios_vfs_mount_id_t capacity_mount;
        hios_vfs_file_t files[HIOS_VFS_NS_MAX_HANDLES];
        hios_vfs_file_t overflow_file;
        hios_vfs_namespace_init(&capacity_ns);
        CHECK(hios_vfs_namespace_mount(&capacity_ns, "/", 1u, &fixture_ops,
              &fixture, &capacity_mount) == HIOS_VFS_OK);
        for (size_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i)
            CHECK(hios_vfs_namespace_open(&capacity_ns, "/nested.txt", 11u,
                  &files[i]) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_open(&capacity_ns, "/nested.txt", 11u,
              &overflow_file) == HIOS_VFS_NO_CAPACITY);
        CHECK(hios_vfs_namespace_unmount(&capacity_ns, capacity_mount) == HIOS_VFS_BUSY);
        for (size_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i)
            CHECK(hios_vfs_namespace_close(&capacity_ns, files[i]) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&capacity_ns, capacity_mount) == HIOS_VFS_OK);
    }
    {
        hios_vfs_namespace_t capacity_ns;
        hios_vfs_mount_id_t capacity_mount;
        hios_vfs_dir_t directories[HIOS_VFS_NS_MAX_HANDLES];
        hios_vfs_dir_t overflow_directory;
        hios_vfs_namespace_init(&capacity_ns);
        CHECK(hios_vfs_namespace_mount(&capacity_ns, "/", 1u, &fixture_ops,
              &fixture, &capacity_mount) == HIOS_VFS_OK);
        for (size_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i)
            CHECK(hios_vfs_namespace_opendir(&capacity_ns, "/", 1u,
                  &directories[i]) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_opendir(&capacity_ns, "/", 1u,
              &overflow_directory) == HIOS_VFS_NO_CAPACITY);
        CHECK(hios_vfs_namespace_unmount(&capacity_ns, capacity_mount) == HIOS_VFS_BUSY);
        for (size_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i)
            CHECK(hios_vfs_namespace_closedir(&capacity_ns, directories[i]) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&capacity_ns, capacity_mount) == HIOS_VFS_OK);
    }

    /* Namespace APIs reject overlapping input/output storage. */
    {
        hios_vfs_namespace_t alias_ns;
        hios_vfs_mount_id_t alias_mount = 0u;
        union {
            max_align_t alignment;
            unsigned char bytes[sizeof(hios_vfs_node_t)];
        } node_alias;
        union {
            max_align_t alignment;
            unsigned char bytes[sizeof(hios_vfs_file_t)];
        } file_alias;
        union {
            max_align_t alignment;
            unsigned char bytes[sizeof(hios_vfs_dir_t)];
        } directory_alias;
        union {
            max_align_t alignment;
            unsigned char bytes[sizeof(hios_vfs_mount_id_t)];
        } mount_alias;

        hios_vfs_namespace_init(&alias_ns);
        CHECK(hios_vfs_namespace_mount(&alias_ns, "/", 1u, &fixture_ops,
              &fixture, &alias_mount) == HIOS_VFS_OK);
        {
            hios_vfs_node_t unchanged = {
                HIOS_VFS_NODE_REGULAR, UINT64_C(0x12345678), 0x55u
            };
            CHECK(hios_vfs_namespace_stat(&alias_ns, "/partial-error", 14u,
                  &unchanged) == HIOS_VFS_NOT_FOUND);
            CHECK(unchanged.type == HIOS_VFS_NODE_REGULAR &&
                  unchanged.size == UINT64_C(0x12345678) &&
                  unchanged.flags == 0x55u);
        }

        memset(node_alias.bytes, 0, sizeof(node_alias.bytes));
        node_alias.bytes[0] = '/';
        CHECK(hios_vfs_namespace_stat(&alias_ns,
              (const char *)node_alias.bytes, 1u,
              (hios_vfs_node_t *)(void *)node_alias.bytes) ==
              HIOS_VFS_BAD_ARGUMENT);

        memset(file_alias.bytes, 0, sizeof(file_alias.bytes));
        file_alias.bytes[0] = '/';
        CHECK(hios_vfs_namespace_open(&alias_ns,
              (const char *)file_alias.bytes, 1u,
              (hios_vfs_file_t *)(void *)file_alias.bytes) ==
              HIOS_VFS_BAD_ARGUMENT);

        memset(directory_alias.bytes, 0, sizeof(directory_alias.bytes));
        directory_alias.bytes[0] = '/';
        CHECK(hios_vfs_namespace_opendir(&alias_ns,
              (const char *)directory_alias.bytes, 1u,
              (hios_vfs_dir_t *)(void *)directory_alias.bytes) ==
              HIOS_VFS_BAD_ARGUMENT);

        memset(mount_alias.bytes, 0, sizeof(mount_alias.bytes));
        mount_alias.bytes[0] = '/';
        CHECK(hios_vfs_namespace_mount(&alias_ns,
              (const char *)mount_alias.bytes, 1u, &fixture_ops, &fixture,
              (hios_vfs_mount_id_t *)(void *)mount_alias.bytes) ==
              HIOS_VFS_BAD_ARGUMENT);
        CHECK(hios_vfs_namespace_unmount(&alias_ns, alias_mount) == HIOS_VFS_OK);

        /* Backend operation tables are borrowed and cannot live inside ns. */
        {
            hios_vfs_namespace_t ops_alias_ns;
            hios_vfs_mount_id_t ops_alias_mount = 0u;
            hios_vfs_namespace_init(&ops_alias_ns);
            hios_vfs_backend_ops_t *ops_in_namespace =
                (hios_vfs_backend_ops_t *)(void *)
                    ops_alias_ns.directories[0].backend_state.bytes;
            memcpy(ops_in_namespace, &fixture_ops, sizeof(fixture_ops));
            CHECK(hios_vfs_namespace_mount(&ops_alias_ns, "/", 1u,
                  ops_in_namespace, &fixture, &ops_alias_mount) ==
                  HIOS_VFS_BAD_ARGUMENT);
            CHECK(ops_alias_mount == 0u);
            CHECK(ops_alias_ns.mounts[0].mounted == 0u);
        }
    }

    puts("HIOS_VFS_TEST_PASS");
    printf("HIOS_VFS_TEST_CHECKS=%u\n",checks);
    return 0;
}
