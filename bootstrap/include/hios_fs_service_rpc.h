/* HIOS internal VFS-to-filesystem TCB RPC. SPDX-License-Identifier: MIT. */
#ifndef HIOS_FS_SERVICE_RPC_H
#define HIOS_FS_SERVICE_RPC_H
#include <stdint.h>
#include "hios_vfs_namespace.h"
#define HIOS_FS_RPC_MAGIC UINT32_C(0x48465352)
#define HIOS_FS_RPC_VERSION 1u
#define HIOS_FS_RPC_MAX_PATH_BYTES 512u
#define HIOS_FS_RPC_MAX_DATA_BYTES 1024u
#define HIOS_FS_RPC_STATE_BYTES HIOS_VFS_BACKEND_DIR_STATE_BYTES
#define HIOS_FS_RPC_STARTING_MARKER UINT64_C(0x4846535354415254)
#define HIOS_FS_RPC_READY_MARKER UINT64_C(0x4846535245414459)
#define HIOS_FS_RPC_FAILED_MARKER UINT64_C(0x4846534641494c45)
#define HIOS_FS_RPC_STOPPED_MARKER UINT64_C(0x48465353544f5050)
#define HIOS_FS_RPC_REQUEST_LABEL UINT64_C(0x48465351)
#define HIOS_FS_RPC_REPLY_LABEL UINT64_C(0x48465352)
#define HIOS_FS_RPC_STOP_LABEL UINT64_C(0x48465353)
#define HIOS_FS_RPC_VFS_BADGE UINT64_C(0xf51)
#define HIOS_FS_RPC_OP_STAT 1u
#define HIOS_FS_RPC_OP_READ 2u
#define HIOS_FS_RPC_OP_OPENDIR 3u
#define HIOS_FS_RPC_OP_READDIR 4u
#define HIOS_FS_RPC_OP_CLOSEDIR 5u
#define HIOS_FS_RPC_OP_CREATE 6u
#define HIOS_FS_RPC_OP_MKDIR 7u
#define HIOS_FS_RPC_OP_WRITE 8u
#define HIOS_FS_RPC_OP_APPEND 9u
#define HIOS_FS_RPC_OP_TRUNCATE 10u
#define HIOS_FS_RPC_OP_RENAME 11u
#define HIOS_FS_RPC_OP_UNLINK 12u
#define HIOS_FS_RPC_OP_RMDIR 13u
#define HIOS_FS_RPC_OP_SYNC 14u
typedef struct {
 uint32_t magic,version,opcode,path_length,path2_length,data_length,capacity,state_bytes;
 uint64_t sequence,offset,size;
 int32_t status;uint32_t bytes_read;uint64_t ready_marker;
 hios_vfs_node_t node;hios_vfs_dirent_t dirent;
 char path[HIOS_FS_RPC_MAX_PATH_BYTES+1u];
 char path2[HIOS_FS_RPC_MAX_PATH_BYTES+1u];
 uint8_t data[HIOS_FS_RPC_MAX_DATA_BYTES];
 uint8_t state[HIOS_FS_RPC_STATE_BYTES];
} hios_fs_rpc_shared_page_t;
_Static_assert(sizeof(hios_fs_rpc_shared_page_t)<=4096u,"internal FS RPC page too large");
#endif
