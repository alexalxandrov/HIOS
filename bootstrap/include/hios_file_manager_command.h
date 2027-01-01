/* HIOS root-mediated File Manager command mailbox. SPDX-License-Identifier: MIT. */
#ifndef HIOS_FILE_MANAGER_COMMAND_H
#define HIOS_FILE_MANAGER_COMMAND_H

#include <stddef.h>
#include <stdint.h>

#include "hios_file_manager_snapshot.h"

/*
 * The launch descriptor is consumed and copied by the child before this
 * mailbox is initialized. The snapshot occupies [0, 3840); the mailbox uses
 * the final 256 bytes of the same private-to-this-client shared page.
 */
#define HIOS_FILE_MANAGER_COMMAND_OFFSET HIOS_FILE_MANAGER_LAUNCH_OFFSET
#define HIOS_FILE_MANAGER_COMMAND_BYTES 256u
#define HIOS_FILE_MANAGER_COMMAND_MAGIC UINT64_C(0x48494f53464d4331)
#define HIOS_FILE_MANAGER_COMMAND_VERSION 2u
#define HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES 128u

typedef enum {
    HIOS_FILE_MANAGER_COMMAND_NONE = 0,
    HIOS_FILE_MANAGER_COMMAND_REFRESH = 1,
    HIOS_FILE_MANAGER_COMMAND_ENTER = 2,
    HIOS_FILE_MANAGER_COMMAND_PARENT = 3,
    HIOS_FILE_MANAGER_COMMAND_READ = 4,
    HIOS_FILE_MANAGER_COMMAND_EXIT = 5,
    HIOS_FILE_MANAGER_COMMAND_CREATE = 6,
    HIOS_FILE_MANAGER_COMMAND_WRITE = 7,
    HIOS_FILE_MANAGER_COMMAND_RENAME = 8,
    HIOS_FILE_MANAGER_COMMAND_DELETE = 9,
    HIOS_FILE_MANAGER_COMMAND_MKDIR = 10
} hios_file_manager_command_opcode_t;

/*
 * Single-writer/single-reader mailbox. Bootstrap publishes request_sequence
 * last with release ordering; the app consumes it with acquire ordering and
 * publishes response_sequence last. Exactly one request may be outstanding.
 * Every request is bound to the immutable app/instance/generation tuple.
 */
typedef struct {
    uint64_t magic;
    uint32_t version;
    uint32_t struct_size;
    uint32_t app_id;
    uint32_t opcode;
    uint64_t instance_id;
    uint64_t generation;
    uint64_t request_sequence;
    uint64_t response_sequence;
    uint32_t selected_index;
    uint32_t payload_length;
    int32_t rpc_status;
    int32_t fs_status;
    uint32_t bytes_transferred;
    uint32_t reserved0;
    uint8_t payload[HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES];
    uint8_t reserved[16];
} hios_file_manager_command_t;

_Static_assert(sizeof(hios_file_manager_command_t) <=
               HIOS_FILE_MANAGER_COMMAND_BYTES,
               "File Manager command mailbox must fit the shared-page tail");
_Static_assert(HIOS_FILE_MANAGER_COMMAND_OFFSET +
               HIOS_FILE_MANAGER_COMMAND_BYTES <=
               HIOS_FILE_MANAGER_SHARED_PAGE_BYTES,
               "File Manager command mailbox must fit its private page");
_Static_assert((HIOS_FILE_MANAGER_COMMAND_OFFSET & 7u) == 0u,
               "File Manager command sequence counters must be aligned");

#endif
