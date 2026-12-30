/* VFS-side synchronous proxy to isolated FS service. SPDX-License-Identifier: MIT. */
#ifndef HIOS_FS_SERVICE_H
#define HIOS_FS_SERVICE_H
#include <sel4/sel4.h>
#include "hios_fs_service_rpc.h"
typedef struct { hios_fs_rpc_shared_page_t *shared; seL4_CPtr endpoint_slot; uint64_t next_sequence; } hios_fs_service_proxy_t;
int hios_fs_service_proxy_init(hios_fs_service_proxy_t *,seL4_CPtr,uintptr_t);
const hios_vfs_backend_ops_t *hios_fs_service_proxy_backend(void);
const hios_vfs_backend_ops_t *hios_fs_service_proxy_backend_core(void);
__attribute__((noreturn,no_stack_protector)) void hios_fs_service_loop(seL4_Word,seL4_Word);
#endif
