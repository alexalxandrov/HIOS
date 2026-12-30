/* Isolated read-only VFS service entry point. SPDX-License-Identifier: MIT. */
#ifndef HIOS_CHILD_VFS_SERVICE_H
#define HIOS_CHILD_VFS_SERVICE_H
#include <sel4/sel4.h>
__attribute__((noreturn, no_stack_protector))
void hios_vfs_service_loop(seL4_Word generation, seL4_Word flags);
#endif
