/* Private Display service bootstrap IPC page. SPDX-License-Identifier: MIT. */
#ifndef HIOS_DISPLAY_IPC_H
#define HIOS_DISPLAY_IPC_H

#include <stdint.h>

#define HIOS_DISPLAY_IPC_MAGIC UINT64_C(0x48494f5344495350)
#define HIOS_DISPLAY_IPC_VERSION 1u
#define HIOS_DISPLAY_IPC_OP_PING 1u
#define HIOS_DISPLAY_IPC_OP_STOP 2u
#define HIOS_DISPLAY_IPC_STATUS_OK 0u
#define HIOS_DISPLAY_IPC_STATUS_BAD_MESSAGE 1u
#define HIOS_DISPLAY_IPC_STATUS_BAD_OPERATION 2u
#define HIOS_DISPLAY_IPC_STATUS_STALE_GENERATION 3u
#define HIOS_DISPLAY_IPC_STATUS_BAD_SEQUENCE 4u
#define HIOS_DISPLAY_IPC_RESULT_XOR UINT64_C(0x9e3779b97f4a7c15)

typedef struct {
    uint64_t magic;
    uint64_t version;
    uint64_t generation;
    uint64_t ready_generation;
    uint64_t request_sequence;
    uint64_t request_generation;
    uint64_t request_opcode;
    uint64_t request_value;
    uint64_t response_sequence;
    uint64_t response_generation;
    uint64_t response_status;
    uint64_t response_value;
} hios_display_ipc_area_t;

_Static_assert(sizeof(hios_display_ipc_area_t) <= 4096u,
               "Display IPC area must fit in one 4 KiB page");

#endif
