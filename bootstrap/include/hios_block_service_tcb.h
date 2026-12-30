/* HIOS isolated Block Service TCB transport v1. SPDX-License-Identifier: MIT. */
#ifndef HIOS_BLOCK_SERVICE_TCB_H
#define HIOS_BLOCK_SERVICE_TCB_H

#include <stddef.h>
#include <stdint.h>

#include "hios_block_service.h"

#define HIOS_BLOCK_TCB_PAGE_MAGIC UINT64_C(0x48494f53424c4b50)
#define HIOS_BLOCK_TCB_PROTOCOL_VERSION 1u
#define HIOS_BLOCK_TCB_READY_MARKER UINT64_C(0x48424c4b52445931)
#define HIOS_BLOCK_TCB_STARTING_MARKER UINT64_C(0x48424c4b53544131)
#define HIOS_BLOCK_TCB_DONE_MARKER UINT64_C(0x48424c4b444f4e31)
#define HIOS_BLOCK_TCB_FAILED_MARKER UINT64_C(0x48424c4b46414931)
#define HIOS_BLOCK_TCB_REQUEST_LABEL ((uintptr_t)0x48424c51u)
#define HIOS_BLOCK_TCB_REPLY_LABEL ((uintptr_t)0x48424c52u)
#define HIOS_BLOCK_TCB_STOP_LABEL ((uintptr_t)0x48424c53u)
#define HIOS_BLOCK_TCB_RECOVERY_SEAL_LABEL ((uintptr_t)0x48424c54u)
#define HIOS_BLOCK_TCB_CLIENT_BADGE UINT64_C(0xb10)
#define HIOS_BLOCK_TCB_READ_CLIENT_BADGE UINT64_C(0xc10)
#define HIOS_BLOCK_TCB_VFS_READ_CLIENT_BADGE UINT64_C(0xd20)
#define HIOS_BLOCK_TCB_VFS_RECOVERY_CLIENT_BADGE UINT64_C(0xe30)
#define HIOS_BLOCK_TCB_VFS_WRITE_CLIENT_BADGE UINT64_C(0xf40)
#define HIOS_BLOCK_TCB_FULL_REQUEST_COUNT 7u
#define HIOS_BLOCK_TCB_READ_REQUEST_COUNT 1u
#define HIOS_BLOCK_TCB_VFS_READ_MAX_REQUESTS 16384u
#define HIOS_BLOCK_TCB_VFS_WRITE_MAX_REQUESTS 4096u
#define HIOS_BLOCK_TCB_VFS_RECOVERY_MAX_REQUESTS 2048u
#define HIOS_BLOCK_TCB_VOLUME_BLOCKS 192u
#define HIOS_BLOCK_TCB_TEST_BLOCK_SIZE 512u
#define HIOS_BLOCK_TCB_VOLUME_BYTES \
    (HIOS_BLOCK_TCB_VOLUME_BLOCKS * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE)
#define HIOS_BLOCK_TCB_VOLUME_FRAME_COUNT 24u
#define HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT \
    (2u * HIOS_BLOCK_TCB_VOLUME_FRAME_COUNT)
#define HIOS_BLOCK_TCB_VOLUME_VOLATILE_VADDR ((uintptr_t)0x00620000u)
#define HIOS_BLOCK_TCB_VOLUME_DURABLE_VADDR ((uintptr_t)0x00638000u)
_Static_assert(HIOS_BLOCK_TCB_VOLUME_FRAME_COUNT * 4096u ==
               HIOS_BLOCK_TCB_VOLUME_BYTES,
               "Block Service volume backing must cover the complete fixture");

typedef struct {
    uint64_t magic;
    uint32_t version;
    uint32_t transport_status;
    uint64_t marker;
    uint64_t session;
    uint64_t read_session;
    uint64_t vfs_read_session;
    uint64_t vfs_recovery_session;
    uint64_t vfs_write_session;
    uint64_t sequence;
    uint32_t data_bytes;
    uint32_t reserved;
    uint32_t vfs_recovery_sealed;
    uint32_t reserved2;
    hios_block_service_request_t request;
    hios_block_service_response_t response;
    uint8_t data[HIOS_BLOCK_TCB_TEST_BLOCK_SIZE];
} hios_block_tcb_shared_page_t;

_Static_assert(sizeof(hios_block_tcb_shared_page_t) <= 4096u,
               "Block Service transport must fit in one shared page");

#if defined(__cplusplus)
extern "C" {
#endif
__attribute__((noreturn)) void hios_block_service_tcb_loop(
    uintptr_t generation, uintptr_t flags);
#if defined(__cplusplus)
}
#endif

#endif
