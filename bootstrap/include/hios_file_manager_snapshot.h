/* Root-mediated File Manager UI snapshot and launch descriptor. SPDX-License-Identifier: MIT. */
#ifndef HIOS_FILE_MANAGER_SNAPSHOT_H
#define HIOS_FILE_MANAGER_SNAPSHOT_H

#include <stddef.h>
#include <stdint.h>

#define HIOS_FILE_MANAGER_SNAPSHOT_MAGIC UINT64_C(0x48494f53464d3031)
#define HIOS_FILE_MANAGER_SNAPSHOT_VERSION 1u
#define HIOS_FILE_MANAGER_SNAPSHOT_MAX_ENTRIES 12u
#define HIOS_FILE_MANAGER_SNAPSHOT_NAME_BYTES 256u
#define HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES 512u
#define HIOS_FILE_MANAGER_SHARED_PAGE_BYTES 4096u
#define HIOS_FILE_MANAGER_LAUNCH_OFFSET 3840u
#define HIOS_FILE_MANAGER_LAUNCH_MAGIC UINT64_C(0x48494f53464d4c31)
#define HIOS_FILE_MANAGER_NODE_REGULAR 1u
#define HIOS_FILE_MANAGER_NODE_DIRECTORY 2u

typedef struct {
    uint16_t name_length;
    uint16_t node_type;
    uint32_t flags;
    uint64_t size;
    char name[HIOS_FILE_MANAGER_SNAPSHOT_NAME_BYTES];
} hios_file_manager_snapshot_entry_t;

typedef struct {
    uint64_t magic;
    uint32_t version;
    uint32_t struct_size;
    uint32_t app_id;
    uint32_t entry_count;
    uint64_t instance_id;
    uint64_t generation;
    int32_t rpc_status;
    int32_t fs_status;
    uint32_t truncated;
    uint32_t path_length;
    char current_path[HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES + 1u];
    uint8_t reserved[3];
    hios_file_manager_snapshot_entry_t entries[
        HIOS_FILE_MANAGER_SNAPSHOT_MAX_ENTRIES];
} hios_file_manager_snapshot_t;

typedef struct {
    uint64_t magic;
    uint32_t version;
    uint32_t app_id;
    uint64_t instance_id;
    uint64_t generation;
} hios_file_manager_launch_t;

_Static_assert(sizeof(hios_file_manager_snapshot_t) <=
               HIOS_FILE_MANAGER_LAUNCH_OFFSET,
               "File Manager snapshot must not overlap its launch descriptor");
_Static_assert(HIOS_FILE_MANAGER_LAUNCH_OFFSET +
               sizeof(hios_file_manager_launch_t) <=
               HIOS_FILE_MANAGER_SHARED_PAGE_BYTES,
               "File Manager launch descriptor must fit the shared page");
_Static_assert(sizeof(hios_file_manager_snapshot_entry_t) == 272u,
               "File Manager snapshot entry wire size must remain fixed");

#endif
