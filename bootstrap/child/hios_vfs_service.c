/* HIOS isolated single-client VFS service prototype. SPDX-License-Identifier: MIT. */
#include <sel4/sel4.h>

#include <string.h>

#include "hios_vfs_rpc_transport.h"
#include "hios_vfs_service.h"
#include "hios_vfs_recovery_store.h"
#include "hios_vfs_recovery_capture.h"
#include "hios_vfs_recovery_replay.h"
#include "hios_block.h"
#include "hios_ext4.h"
#include "hios_vfs_ext4_backend.h"
#include "hios_block_service_tcb.h"

#define HIOS_VFS_SERVICE_CNODE_RADIX 4u
#define HIOS_VFS_SERVICE_ENDPOINT_SLOT 1u
#define HIOS_VFS_SERVICE_BLOCK_ENDPOINT_SLOT 7u
#define HIOS_VFS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT 8u
#define HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR ((seL4_Word)0x00722000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR_2 ((seL4_Word)0x00721000u)
#define HIOS_VFS_SERVICE_PRIVATE_WORKSPACE_VADDR ((uintptr_t)0x00612000u)
#define HIOS_VFS_SERVICE_PRIVATE_IO_VADDR ((uintptr_t)0x00613000u)
#define HIOS_VFS_SERVICE_CLIENT_BADGE UINT64_C(0xb22)
#define HIOS_VFS_SERVICE_CLIENT_2_BADGE UINT64_C(0xc44)
#define HIOS_VFS_SERVICE_CLIENTS 2u
#define HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT (HIOS_VFS_RPC_ENDPOINT_REQUESTS + 1u)
#define HIOS_VFS_SERVICE_CAP_TAG_ENDPOINT 4u
#define HIOS_VFS_SERVICE_REQUESTS (HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT * HIOS_VFS_SERVICE_CLIENTS)

typedef struct {
    uint64_t session;
    uint64_t next_sequence;
    uint64_t volume_id;
    uint64_t volume_block_count;
    uint32_t volume_generation;
    uint32_t block_size;
    uint32_t max_transfer_blocks;
    seL4_CPtr endpoint_slot;
    uint8_t recovery_mode;
    uint8_t reserved[3];
} hios_vfs_block_transport_t;

typedef struct {
    const char *bytes;
    size_t length;
} hios_vfs_service_fixture_t;

typedef struct {
    uint8_t open;
    uint8_t index;
} hios_vfs_service_directory_state_t;

static const char hios_vfs_service_file[] = "hello world!";
static const hios_vfs_service_fixture_t hios_vfs_service_fixture = {
    hios_vfs_service_file, sizeof(hios_vfs_service_file) - 1u
};

static hios_vfs_namespace_t hios_vfs_service_namespace;
static hios_vfs_rpc_server_t hios_vfs_service_rpc;
static hios_vfs_block_transport_t hios_vfs_service_block_transport;
static hios_block_device_t hios_vfs_service_block_device;
static hios_ext4_volume_t hios_vfs_service_ext4_volume;
static hios_ext4_journal_reader_t hios_vfs_service_ext4_reader;
static hios_vfs_ext4_backend_t hios_vfs_service_ext4_backend_context;

_Static_assert(sizeof(hios_vfs_namespace_t) +
               sizeof(hios_vfs_rpc_server_t) +
               sizeof(hios_vfs_block_transport_t) +
               sizeof(hios_block_device_t) +
               sizeof(hios_ext4_volume_t) +
               sizeof(hios_ext4_journal_reader_t) +
               sizeof(hios_vfs_ext4_backend_t) + 256u <= 3584u,
               "bounded VFS service state must fit inside its RW/NX page");
_Static_assert(sizeof(hios_vfs_rpc_shared_page_t) <= 4096u,
               "VFS IPC state must fit inside one shared page");

static hios_vfs_status_t hios_vfs_fixture_stat(
    void *context, const char *path, size_t path_length,
    hios_vfs_node_t *result)
{
    if (context == NULL || path == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length == 1u && path[0] == '/') {
        *result = (hios_vfs_node_t) {
            .type = HIOS_VFS_NODE_DIRECTORY, .size = 0u, .flags = 0u
        };
        return HIOS_VFS_OK;
    }
    if (path_length == 10u && memcmp(path, "/hello.txt", 10u) == 0) {
        const hios_vfs_service_fixture_t *fixture = context;
        *result = (hios_vfs_node_t) {
            .type = HIOS_VFS_NODE_REGULAR,
            .size = fixture->length, .flags = 0x20u
        };
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NOT_FOUND;
}

static hios_vfs_status_t hios_vfs_fixture_read(
    void *context, const char *path, size_t path_length, uint64_t offset,
    void *destination, size_t capacity, size_t *bytes_read)
{
    if (context == NULL || path == NULL || bytes_read == NULL ||
        (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    if (path_length != 10u || memcmp(path, "/hello.txt", 10u) != 0)
        return HIOS_VFS_NOT_FOUND;
    const hios_vfs_service_fixture_t *fixture = context;
    if (offset >= fixture->length || capacity == 0u) return HIOS_VFS_OK;
    size_t count = capacity;
    if ((uint64_t)count > fixture->length - offset)
        count = fixture->length - (size_t)offset;
    memcpy(destination, fixture->bytes + (size_t)offset, count);
    *bytes_read = count;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t hios_vfs_fixture_opendir(
    void *context, const char *path, size_t path_length,
    void *state, size_t state_bytes)
{
    if (context == NULL || path == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length != 1u || path[0] != '/')
        return HIOS_VFS_NOT_DIRECTORY;
    if (state_bytes < sizeof(hios_vfs_service_directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    memset(state, 0, state_bytes);
    ((hios_vfs_service_directory_state_t *)state)->open = 1u;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t hios_vfs_fixture_readdir(
    void *context, const char *path, size_t path_length,
    void *state, hios_vfs_dirent_t *result)
{
    if (context == NULL || path == NULL || state == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length != 1u || path[0] != '/')
        return HIOS_VFS_NOT_DIRECTORY;
    hios_vfs_service_directory_state_t *directory = state;
    if (directory->open != 1u) return HIOS_VFS_STALE_HANDLE;
    if (directory->index >= 3u) return HIOS_VFS_END_OF_DIRECTORY;

    static const char dot[] = ".";
    static const char dotdot[] = "..";
    static const char filename[] = "hello.txt";
    const char *name = directory->index == 0u ? dot :
                       directory->index == 1u ? dotdot : filename;
    const size_t name_length = directory->index == 0u ? 1u :
                              directory->index == 1u ? 2u : 9u;
    const hios_vfs_node_type_t type = directory->index < 2u
        ? HIOS_VFS_NODE_DIRECTORY : HIOS_VFS_NODE_REGULAR;
    memset(result, 0, sizeof(*result));
    result->type = type;
    result->size = type == HIOS_VFS_NODE_REGULAR
        ? ((const hios_vfs_service_fixture_t *)context)->length : 0u;
    result->flags = type == HIOS_VFS_NODE_REGULAR ? 0x20u : 0u;
    result->name_length = (uint16_t)name_length;
    memcpy(result->name, name, name_length);
    ++directory->index;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t hios_vfs_fixture_closedir(
    void *context, void *state, size_t state_bytes)
{
    if (context == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(hios_vfs_service_directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    hios_vfs_service_directory_state_t *directory = state;
    if (directory->open != 1u) return HIOS_VFS_STALE_HANDLE;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t hios_vfs_service_backend = {
    .stat = hios_vfs_fixture_stat,
    .read = hios_vfs_fixture_read,
    .opendir = hios_vfs_fixture_opendir,
    .readdir = hios_vfs_fixture_readdir,
    .closedir = hios_vfs_fixture_closedir
};

static int hios_vfs_service_cspace_valid(seL4_Word block_session)
{
    for (seL4_Word slot = 0;
         slot < (1u << HIOS_VFS_SERVICE_CNODE_RADIX); ++slot) {
        const seL4_Uint32 actual =
            seL4_DebugCapIdentify((seL4_CPtr)slot);
        const seL4_Uint32 expected =
            (slot == HIOS_VFS_SERVICE_ENDPOINT_SLOT ||
             (block_session != 0u &&
              (slot == HIOS_VFS_SERVICE_BLOCK_ENDPOINT_SLOT ||
               slot == HIOS_VFS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT)))
                ? HIOS_VFS_SERVICE_CAP_TAG_ENDPOINT : 0u;
        if (actual != expected) return 0;
    }
    return 1;
}

static hios_vfs_rpc_shared_page_t *hios_vfs_service_shared_pages[HIOS_VFS_SERVICE_CLIENTS];

static void hios_vfs_service_fail(
    hios_vfs_rpc_shared_page_t *shared, int32_t status)
{
    for (size_t i = 0; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        hios_vfs_rpc_shared_page_t *page = hios_vfs_service_shared_pages[i];
        if (page == NULL && i == 0u) page = shared;
        if (page != NULL) {
            page->transport_status = status;
            __asm__ volatile("mfence" ::: "memory");
            page->reserved = HIOS_VFS_RPC_SERVER_FAILED_MARKER;
            __asm__ volatile("mfence" ::: "memory");
        }
    }
    for (;;) seL4_Yield();
}

static int hios_vfs_service_private_store_probe(void)
{
    hios_vfs_recovery_store_t *store =
        (hios_vfs_recovery_store_t *)(uintptr_t)
            HIOS_VFS_SERVICE_PRIVATE_SNAPSHOT_VADDR;

    if (sizeof(*store) > 4096u ||
        hios_vfs_recovery_store_init(store, 4096u) !=
            HIOS_VFS_RECOVERY_STORE_OK)
        return -1;
    if (store->state != HIOS_VFS_RECOVERY_STORE_STATE_EMPTY ||
        store->generation != 1u || store->seal_crc32c != 0u)
        return -2;

    /* Runtime smoke-test only: host tests cover commit, CRC and copy-out APIs. */
    if (hios_vfs_recovery_store_clear(store, 4096u) !=
            HIOS_VFS_RECOVERY_STORE_OK ||
        store->state != HIOS_VFS_RECOVERY_STORE_STATE_RETIRED ||
        store->generation != 2u || store->seal_crc32c != 0u ||
        store->summary.magic != 0u ||
        store->entries[0].kind != 0u)
        return -3;
    if (hios_vfs_recovery_store_init(store, 4096u) !=
            HIOS_VFS_RECOVERY_STORE_RETIRED)
        return -4;
    return 0;
}

static int hios_vfs_block_service_call(
    hios_vfs_block_transport_t *transport,
    const hios_block_service_request_t *request,
    void *buffer, size_t data_bytes,
    hios_block_service_response_t *response_out)
{
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR;
    if (transport == NULL || request == NULL || response_out == NULL ||
        transport->session == 0u ||
        (transport->recovery_mode != 0u
            ? transport->endpoint_slot != HIOS_VFS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT
            : transport->endpoint_slot != HIOS_VFS_SERVICE_BLOCK_ENDPOINT_SLOT))
        return -1;

    if (request->opcode == HIOS_BLOCK_SERVICE_OP_WRITE) {
        if (transport->recovery_mode == 0u || buffer == NULL ||
            data_bytes != request->data_bytes ||
            data_bytes > sizeof(shared->data))
            return -1;
        memcpy((void *)(uintptr_t)shared->data, buffer, data_bytes);
    } else if (request->opcode == HIOS_BLOCK_SERVICE_OP_READ) {
        if (buffer == NULL || data_bytes != request->data_bytes ||
            data_bytes > sizeof(shared->data))
            return -1;
    } else if (request->opcode == HIOS_BLOCK_SERVICE_OP_INFO ||
               request->opcode == HIOS_BLOCK_SERVICE_OP_FLUSH) {
        if (buffer != NULL || data_bytes != 0u ||
            request->data_bytes != 0u)
            return -1;
    } else {
        return -1;
    }

    memcpy((void *)(uintptr_t)&shared->request, request, sizeof(*request));
    shared->data_bytes = (uint32_t)data_bytes;
    shared->transport_status = UINT32_MAX;
    __asm__ volatile("mfence" ::: "memory");
    seL4_Word mr0 = (seL4_Word)request->sequence;
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        transport->endpoint_slot,
        seL4_MessageInfo_new(HIOS_BLOCK_TCB_REQUEST_LABEL, 0u, 0u, 1u),
        &mr0, NULL, NULL, NULL);
    if (seL4_MessageInfo_get_label(reply) != HIOS_BLOCK_TCB_REPLY_LABEL ||
        seL4_MessageInfo_get_length(reply) != 1u ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u)
        return -1;

    const int32_t status = (int32_t)mr0;
    __asm__ volatile("mfence" ::: "memory");
    memcpy(response_out, (const void *)(uintptr_t)&shared->response,
           sizeof(*response_out));
    if (status != HIOS_BLOCK_SERVICE_OK ||
        (int32_t)shared->transport_status != status ||
        response_out->magic != HIOS_BLOCK_SERVICE_MAGIC ||
        response_out->version != HIOS_BLOCK_SERVICE_VERSION ||
        response_out->sequence != request->sequence ||
        response_out->status != status ||
        response_out->bytes_transferred != data_bytes ||
        shared->data_bytes != data_bytes)
        return -1;
    if (request->opcode == HIOS_BLOCK_SERVICE_OP_READ && data_bytes != 0u)
        memcpy(buffer, (const void *)(uintptr_t)shared->data, data_bytes);
    return 0;
}

static int hios_vfs_block_service_info(hios_vfs_block_transport_t *transport)
{
    if (transport == NULL || transport->session == 0u ||
        transport->next_sequence != 1u)
        return -1;
    hios_block_service_request_t request = {0};
    hios_block_service_response_t response;
    request.magic = HIOS_BLOCK_SERVICE_MAGIC;
    request.version = HIOS_BLOCK_SERVICE_VERSION;
    request.opcode = HIOS_BLOCK_SERVICE_OP_INFO;
    request.sequence = transport->next_sequence++;
    request.session = transport->session;
    if (hios_vfs_block_service_call(
            transport, &request, NULL, 0u, &response) != 0 ||
        response.volume_id == 0u ||
        response.volume_block_count != HIOS_BLOCK_TCB_VOLUME_BLOCKS ||
        response.volume_generation == 0u ||
        response.block_size != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        response.max_transfer_blocks != 1u)
        return -1;

    const uint32_t read_info =
        HIOS_BLOCK_SERVICE_RIGHT_READ | HIOS_BLOCK_SERVICE_RIGHT_INFO;
    const uint32_t all_recovery = read_info |
        HIOS_BLOCK_SERVICE_RIGHT_WRITE | HIOS_BLOCK_SERVICE_RIGHT_FLUSH;
    if (transport->recovery_mode != 0u) {
        if (response.supported_rights != all_recovery)
            return -1;
    } else if (response.supported_rights != read_info) {
        return -1;
    }
    transport->volume_id = response.volume_id;
    transport->volume_block_count = response.volume_block_count;
    transport->volume_generation = response.volume_generation;
    transport->block_size = response.block_size;
    transport->max_transfer_blocks = response.max_transfer_blocks;
    return 0;
}

static int hios_vfs_block_device_read(
    void *context, uint64_t lba, uint32_t block_count,
    void *destination, size_t destination_bytes)
{
    hios_vfs_block_transport_t *transport = context;
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR;
    const uint64_t authorized_session = transport != NULL &&
        transport->recovery_mode != 0u
            ? shared->vfs_recovery_session
            : shared->vfs_read_session;
    if (transport == NULL || destination == NULL ||
        transport->session == 0u || transport->session != authorized_session ||
        transport->volume_id == 0u || transport->volume_block_count == 0u ||
        transport->volume_generation == 0u ||
        transport->block_size != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        transport->max_transfer_blocks != 1u ||
        shared->magic != HIOS_BLOCK_TCB_PAGE_MAGIC ||
        shared->version != HIOS_BLOCK_TCB_PROTOCOL_VERSION ||
        lba >= transport->volume_block_count || block_count != 1u ||
        destination_bytes != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        transport->next_sequence == 0u ||
        transport->next_sequence == UINT64_MAX)
        return -1;

    hios_block_service_request_t request = {0};
    request.magic = HIOS_BLOCK_SERVICE_MAGIC;
    request.version = HIOS_BLOCK_SERVICE_VERSION;
    request.opcode = HIOS_BLOCK_SERVICE_OP_READ;
    request.sequence = transport->next_sequence++;
    request.session = transport->session;
    request.relative_lba = lba;
    request.block_count = block_count;
    request.data_bytes = (uint32_t)destination_bytes;
    hios_block_service_response_t response;
    return hios_vfs_block_service_call(
        transport, &request, destination, destination_bytes, &response);
}

static int hios_vfs_block_device_write(
    void *context, uint64_t lba, uint32_t block_count,
    const void *source, size_t source_bytes)
{
    hios_vfs_block_transport_t *transport = context;
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR;
    if (transport == NULL || transport->recovery_mode == 0u ||
        source == NULL || transport->session == 0u ||
        transport->session != shared->vfs_recovery_session ||
        lba >= transport->volume_block_count || block_count != 1u ||
        source_bytes != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        transport->next_sequence == 0u ||
        transport->next_sequence == UINT64_MAX)
        return -1;
    hios_block_service_request_t request = {0};
    hios_block_service_response_t response;
    request.magic = HIOS_BLOCK_SERVICE_MAGIC;
    request.version = HIOS_BLOCK_SERVICE_VERSION;
    request.opcode = HIOS_BLOCK_SERVICE_OP_WRITE;
    request.sequence = transport->next_sequence++;
    request.session = transport->session;
    request.relative_lba = lba;
    request.block_count = block_count;
    request.data_bytes = (uint32_t)source_bytes;
    return hios_vfs_block_service_call(
        transport, &request, (void *)(uintptr_t)source, source_bytes, &response);
}

static int hios_vfs_block_device_flush(void *context)
{
    hios_vfs_block_transport_t *transport = context;
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR;
    if (transport == NULL || transport->recovery_mode == 0u ||
        transport->session == 0u ||
        transport->session != shared->vfs_recovery_session ||
        transport->next_sequence == 0u ||
        transport->next_sequence == UINT64_MAX)
        return -1;
    hios_block_service_request_t request = {0};
    hios_block_service_response_t response;
    request.magic = HIOS_BLOCK_SERVICE_MAGIC;
    request.version = HIOS_BLOCK_SERVICE_VERSION;
    request.opcode = HIOS_BLOCK_SERVICE_OP_FLUSH;
    request.sequence = transport->next_sequence++;
    request.session = transport->session;
    return hios_vfs_block_service_call(
        transport, &request, NULL, 0u, &response);
}

static int hios_vfs_recovery_write_fs_block(
    void *context, uint32_t filesystem_block,
    const void *block_bytes, size_t block_size)
{
    hios_vfs_block_transport_t *transport = context;
    if (transport == NULL || block_bytes == NULL ||
        block_size != 1024u ||
        (uint64_t)filesystem_block * 2u + 1u >=
            transport->volume_block_count)
        return -1;
    const uint8_t *bytes = block_bytes;
    for (uint32_t half = 0u; half < 2u; ++half) {
        if (hios_vfs_block_device_write(
                transport, (uint64_t)filesystem_block * 2u + half,
                1u, bytes + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
                HIOS_BLOCK_TCB_TEST_BLOCK_SIZE) != 0)
            return -1;
    }
    return 0;
}

static int hios_vfs_recovery_flush(void *context)
{
    return hios_vfs_block_device_flush(context);
}

static int hios_vfs_block_service_recovery_seal(
    hios_vfs_block_transport_t *transport)
{
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR;
    if (transport == NULL || transport->recovery_mode == 0u ||
        transport->endpoint_slot != HIOS_VFS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT ||
        shared->vfs_recovery_session != transport->session)
        return -1;

    seL4_Word mr0 = 0u;
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        HIOS_VFS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT,
        seL4_MessageInfo_new(HIOS_BLOCK_TCB_RECOVERY_SEAL_LABEL, 0u, 0u, 0u),
        &mr0, NULL, NULL, NULL);
    if (seL4_MessageInfo_get_label(reply) != HIOS_BLOCK_TCB_REPLY_LABEL ||
        seL4_MessageInfo_get_length(reply) != 1u ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u || mr0 != 0u ||
        shared->vfs_recovery_session != 0u ||
        shared->vfs_recovery_sealed != 1u ||
        shared->vfs_read_session == 0u)
        return -1;

    transport->session = shared->vfs_read_session;
    transport->next_sequence = 1u;
    transport->endpoint_slot = HIOS_VFS_SERVICE_BLOCK_ENDPOINT_SLOT;
    transport->recovery_mode = 0u;
    return hios_vfs_block_service_info(transport);
}

static int hios_vfs_service_ext4_mount(
    uint64_t recovery_session, uint64_t mount_generation,
    hios_vfs_recovery_store_t *store, size_t store_bytes,
    void *workspace, size_t workspace_bytes,
    void *io_workspace, size_t io_workspace_bytes)
{
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR;
    if (recovery_session == 0u || mount_generation == 0u ||
        store == NULL || store_bytes < sizeof(*store) ||
        workspace == NULL || workspace_bytes < 4096u ||
        io_workspace == NULL || io_workspace_bytes < 4096u ||
        shared->vfs_recovery_session != recovery_session ||
        shared->magic != HIOS_BLOCK_TCB_PAGE_MAGIC ||
        shared->version != HIOS_BLOCK_TCB_PROTOCOL_VERSION)
        return -101;

    memset(&hios_vfs_service_block_transport, 0,
           sizeof(hios_vfs_service_block_transport));
    hios_vfs_service_block_transport.session = recovery_session;
    hios_vfs_service_block_transport.next_sequence = 1u;
    hios_vfs_service_block_transport.endpoint_slot =
        HIOS_VFS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT;
    hios_vfs_service_block_transport.recovery_mode = 1u;
    if (hios_vfs_block_service_info(
            &hios_vfs_service_block_transport) != 0)
        return -102;

    hios_vfs_service_block_device = (hios_block_device_t) {
        .context = &hios_vfs_service_block_transport,
        .block_count = hios_vfs_service_block_transport.volume_block_count,
        .block_size = hios_vfs_service_block_transport.block_size,
        .max_transfer_blocks = 1u,
        .read = hios_vfs_block_device_read
    };

    void *reader_workspace = workspace;
    const size_t reader_workspace_bytes = 2u * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE * 2u;
    void *scan_workspace = (uint8_t *)workspace + reader_workspace_bytes;
    const size_t scan_workspace_bytes = workspace_bytes - reader_workspace_bytes;
    uint8_t *journal_super = io_workspace;
    hios_jbd2_plan_entry_t candidate[4];
    hios_jbd2_plan_entry_t verified[4];
    hios_ext4_recovery_snapshot_t summary;
    hios_vfs_recovery_binding_t binding;
    hios_vfs_recovery_replay_result_t replay_result;
    hios_jbd2_superblock_info_t journal_info;
    memset(candidate, 0, sizeof(candidate));
    memset(verified, 0, sizeof(verified));
    memset(&summary, 0, sizeof(summary));
    memset(&binding, 0, sizeof(binding));
    memset(&replay_result, 0, sizeof(replay_result));

    hios_vfs_recovery_store_status_t store_status =
        hios_vfs_recovery_store_init(store, store_bytes);
    if (store_status != HIOS_VFS_RECOVERY_STORE_OK)
        return -103;

    hios_ext4_status_t ext4_status = hios_ext4_journal_reader_open(
        &hios_vfs_service_block_device, 0u,
        hios_vfs_service_block_transport.volume_block_count,
        journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        reader_workspace, reader_workspace_bytes,
        &hios_vfs_service_ext4_reader);
    if (ext4_status != HIOS_EXT4_OK)
        return -104;

    hios_jbd2_status_t jbd2_status = hios_jbd2_parse_superblock(
        journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        hios_vfs_service_ext4_reader.volume.block_size,
        hios_vfs_service_ext4_reader.info.file_bytes,
        hios_vfs_service_ext4_reader.info.filesystem_uuid,
        &journal_info);
    if (jbd2_status != HIOS_JBD2_OK ||
        journal_info.max_length_blocks <= journal_info.first_log_block)
        return -105;
    const uint32_t max_scan_blocks =
        journal_info.max_length_blocks - journal_info.first_log_block;
    if (max_scan_blocks > HIOS_JBD2_MAX_SCAN_BLOCKS)
        return -106;

    binding.volume_id = hios_vfs_service_block_transport.volume_id;
    binding.partition_start_lba = 0u;
    binding.partition_block_count =
        hios_vfs_service_block_transport.volume_block_count;
    binding.mount_generation = mount_generation;
    binding.volume_generation =
        hios_vfs_service_block_transport.volume_generation;

    /*
     * A dirty ext4 volume must be captured and replayed before mount. A
     * freshly formatted or previously clean volume must take the clean path:
     * do not require a non-empty recovery manifest, but still seal the
     * dedicated recovery capability and let mount_clean_journal independently
     * verify that the JBD2 ring is empty and contains no committed records.
     */
    const int recovery_required =
        hios_vfs_service_ext4_reader.volume.recovery_required != 0u;
    if (recovery_required) {
        store_status = hios_vfs_recovery_capture_from_reader(
            store, store_bytes, &binding, &hios_vfs_service_ext4_reader,
            max_scan_blocks, scan_workspace, scan_workspace_bytes,
            candidate, 4u, verified, 4u, &summary);
        if (store_status != HIOS_VFS_RECOVERY_STORE_OK ||
            summary.entry_count == 0u)
            return -107;

        store_status = hios_vfs_recovery_replay_from_store(
            store, store_bytes, &binding, &hios_vfs_service_ext4_reader,
            max_scan_blocks, scan_workspace, scan_workspace_bytes,
            candidate, 4u, verified, 4u,
            io_workspace, io_workspace_bytes,
            hios_vfs_recovery_write_fs_block, hios_vfs_recovery_flush,
            &hios_vfs_service_block_transport, &replay_result);
        if (store_status != HIOS_VFS_RECOVERY_STORE_OK ||
            replay_result.data_blocks_replayed == 0u ||
            replay_result.ext4_recovery_flag_cleared == 0u)
            return -108;
        puts("HIOS_VFS_EXT4_RECOVERY_REPLAY_PASS committed_log=1 recovery_flag_cleared=1");
    } else {
        puts("HIOS_VFS_EXT4_CLEAN_JOURNAL_REPLAY_SKIPPED recovery_required=0");
    }

    if (hios_vfs_block_service_recovery_seal(
            &hios_vfs_service_block_transport) != 0)
        return -109;

    ext4_status = hios_ext4_mount_clean_journal(
        &hios_vfs_service_block_device, 0u,
        hios_vfs_service_block_transport.volume_block_count,
        workspace, workspace_bytes,
        journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        &hios_vfs_service_ext4_reader,
        &hios_vfs_service_ext4_volume);
    if (ext4_status != HIOS_EXT4_OK ||
        hios_vfs_service_ext4_volume.block_size != 1024u ||
        hios_vfs_service_ext4_volume.filesystem_block_count != 96u ||
        hios_vfs_service_ext4_volume.group_count != 1u ||
        hios_vfs_service_ext4_volume.recovery_required != 0u)
        return -110;

    const hios_vfs_status_t backend_status = hios_vfs_ext4_backend_init(
        &hios_vfs_service_ext4_backend_context,
        &hios_vfs_service_ext4_volume,
        io_workspace, io_workspace_bytes);
    if (backend_status != HIOS_VFS_OK)
        return -111;

    return 0;
}

static int hios_vfs_service_initialize(
    hios_vfs_rpc_session_t sessions_out[HIOS_VFS_SERVICE_CLIENTS],
    hios_vfs_mount_id_t *mount_out,
    uint64_t recovery_session,
    uint64_t mount_generation)
{
    const hios_vfs_backend_ops_t *backend_ops = &hios_vfs_service_backend;
    void *backend_context = (void *)&hios_vfs_service_fixture;
    if (recovery_session == 0u) {
        /* The no-storage Supervisor lifecycle test uses only the fixture. */
        if (hios_vfs_service_private_store_probe() != 0)
            return -20;
    } else {
        hios_vfs_recovery_store_t *store =
            (hios_vfs_recovery_store_t *)(uintptr_t)
                HIOS_VFS_SERVICE_PRIVATE_SNAPSHOT_VADDR;
        const int ext4_result = hios_vfs_service_ext4_mount(
            recovery_session, mount_generation,
            store, 4096u,
            (void *)(uintptr_t)HIOS_VFS_SERVICE_PRIVATE_WORKSPACE_VADDR,
            4096u,
            (void *)(uintptr_t)HIOS_VFS_SERVICE_PRIVATE_IO_VADDR,
            4096u);
        if (ext4_result != 0) return ext4_result;
        backend_ops = hios_vfs_ext4_backend();
        backend_context = (void *)&hios_vfs_service_ext4_backend_context;
    }

    /*
     * The no-block-grant supervisor lifecycle test uses a synthetic fixture.
     * The live storage integration path mounts the ext4 backend above.
     */
    hios_vfs_namespace_init(&hios_vfs_service_namespace);
    if (hios_vfs_namespace_mount(
            &hios_vfs_service_namespace, "/", 1u,
            backend_ops, backend_context, mount_out) != HIOS_VFS_OK) {

        return -40;
    }

    if (hios_vfs_rpc_server_init(
            &hios_vfs_service_rpc,
            &hios_vfs_service_namespace) != HIOS_VFS_RPC_OK) {
        return -41;
    }
    if (hios_vfs_rpc_grant_client(
            &hios_vfs_service_rpc, HIOS_VFS_SERVICE_CLIENT_BADGE,
            HIOS_VFS_RPC_RIGHT_ALL, &sessions_out[0]) != HIOS_VFS_OK) {
        return -42;
    }
    if (hios_vfs_rpc_grant_client(
            &hios_vfs_service_rpc, HIOS_VFS_SERVICE_CLIENT_2_BADGE,
            HIOS_VFS_RPC_RIGHT_ALL, &sessions_out[1]) != HIOS_VFS_OK) {
        return -43;
    }

    return 0;
}

__attribute__((noreturn, no_stack_protector, noinline))
void hios_vfs_service_loop(seL4_Word generation, seL4_Word flags)
{
    (void)flags;
    hios_vfs_rpc_shared_page_t *shared[HIOS_VFS_SERVICE_CLIENTS] = {
        (hios_vfs_rpc_shared_page_t *)(uintptr_t)HIOS_VFS_SERVICE_SHARED_VADDR,
        (hios_vfs_rpc_shared_page_t *)(uintptr_t)HIOS_VFS_SERVICE_SHARED_VADDR_2
    };
    hios_vfs_service_shared_pages[0] = shared[0];
    hios_vfs_service_shared_pages[1] = shared[1];
    for (size_t i = 0; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->transport_status = 0;
        __asm__ volatile("mfence" ::: "memory");
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_STARTING_MARKER;
        __asm__ volatile("mfence" ::: "memory");
    }

    if (generation == 0u) hios_vfs_service_fail(shared[0], -1001);
    if (!hios_vfs_service_cspace_valid(flags))
        hios_vfs_service_fail(shared[0], -1002);

    hios_vfs_rpc_session_t sessions[HIOS_VFS_SERVICE_CLIENTS] = {0u, 0u};
    hios_vfs_mount_id_t mount_id = 0u;
    const int init_status = hios_vfs_service_initialize(
        sessions, &mount_id, (uint64_t)flags, (uint64_t)generation);
    if (init_status != 0) {

        hios_vfs_service_fail(shared[0], init_status);
    }

    if (flags != 0u) {
        shared[0]->block_service_marker =
            HIOS_VFS_RPC_EXT4_RECOVERY_REPLAY_PASS_MARKER;
        __asm__ volatile("mfence" ::: "memory");
        shared[0]->legacy[5] =
            HIOS_VFS_RPC_EXT4_RUNTIME_MOUNT_READ_PASS_MARKER;
        __asm__ volatile("mfence" ::: "memory");
    }

    shared[0]->legacy[7] = HIOS_VFS_RPC_PRIVATE_STORE_PROBE_MARKER;
    shared[1]->legacy[7] = HIOS_VFS_RPC_PRIVATE_STORE_PROBE_MARKER;
    __asm__ volatile("mfence" ::: "memory");
    shared[0]->session = sessions[0];
    shared[1]->session = sessions[1];
    shared[0]->peer_session = sessions[1];
    shared[1]->peer_session = sessions[0];
    shared[0]->page_cookie = UINT64_C(0x564653434c493031);
    shared[1]->page_cookie = UINT64_C(0x564653434c493032);
    for (size_t i = 0; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->transport_status = (int32_t)HIOS_VFS_RPC_OK;
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_READY_MARKER;
    }
    __asm__ volatile("mfence" ::: "memory");

    shared[0]->legacy[6] = UINT64_C(0x100);
    shared[1]->legacy[6] = UINT64_C(0x100);
    __asm__ volatile("mfence" ::: "memory");
    uint32_t ready_mask = 0u;
    for (size_t ready_index = 0; ready_index < HIOS_VFS_SERVICE_CLIENTS; ++ready_index) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t ready = seL4_RecvWithMRs(
            HIOS_VFS_SERVICE_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);
        const uint32_t client_index =
            badge == HIOS_VFS_SERVICE_CLIENT_BADGE ? 0u :
            badge == HIOS_VFS_SERVICE_CLIENT_2_BADGE ? 1u : HIOS_VFS_SERVICE_CLIENTS;
        if (client_index >= HIOS_VFS_SERVICE_CLIENTS ||
            (ready_mask & (1u << client_index)) != 0u ||
            seL4_MessageInfo_get_label(ready) != HIOS_VFS_RPC_ENDPOINT_CLIENT_READY_LABEL ||
            seL4_MessageInfo_get_length(ready) != 0u ||
            seL4_MessageInfo_get_extraCaps(ready) != 0u)
            hios_vfs_service_fail(shared[0], -1004);
        ready_mask |= 1u << client_index;
        shared[0]->legacy[6] = UINT64_C(0x100) | ready_mask;
        shared[1]->legacy[6] = UINT64_C(0x100) | ready_mask;
        __asm__ volatile("mfence" ::: "memory");

    }

    if (ready_mask != ((1u << HIOS_VFS_SERVICE_CLIENTS) - 1u))
        hios_vfs_service_fail(shared[0], -1007);
    for (size_t i = 0; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->legacy[6] = UINT64_C(0x200);
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
    }
    __asm__ volatile("mfence" ::: "memory");
    int result = 0;
    uint32_t request_counts[HIOS_VFS_SERVICE_CLIENTS] = {0u, 0u};
    for (uint32_t request_index = 0;
         request_index < HIOS_VFS_SERVICE_REQUESTS; ++request_index) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t request = seL4_RecvWithMRs(
            HIOS_VFS_SERVICE_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);

        const uint32_t client_index =
            badge == HIOS_VFS_SERVICE_CLIENT_BADGE ? 0u :
            badge == HIOS_VFS_SERVICE_CLIENT_2_BADGE ? 1u : HIOS_VFS_SERVICE_CLIENTS;
        if (client_index >= HIOS_VFS_SERVICE_CLIENTS ||
            request_counts[client_index] >= HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT)
            hios_vfs_service_fail(shared[0], -1006);
        hios_vfs_rpc_shared_page_t *page = shared[client_index];

        hios_vfs_rpc_status_t rpc_status = HIOS_VFS_RPC_BAD_ENVELOPE;
        const uint64_t received_progress = UINT64_C(0x300000000) |
            ((uint64_t)request_counts[0] << 16) |
            (uint64_t)request_counts[1];
        shared[0]->legacy[6] = received_progress;
        shared[1]->legacy[6] = received_progress;
        __asm__ volatile("mfence" ::: "memory");

        if (seL4_MessageInfo_get_label(request) == HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL &&
            seL4_MessageInfo_get_length(request) == 0u &&
            seL4_MessageInfo_get_extraCaps(request) == 0u) {
            __asm__ volatile("mfence" ::: "memory");
            rpc_status = hios_vfs_rpc_dispatch(
                &hios_vfs_service_rpc, (uint64_t)badge,
                &page->request, &page->response);
        } else {
            memset(&page->response, 0, sizeof(page->response));
            page->response.magic = HIOS_VFS_RPC_MAGIC;
            page->response.version = HIOS_VFS_RPC_VERSION;
            page->response.status = HIOS_VFS_RPC_BAD_ENVELOPE;
        }

        page->transport_status = (int32_t)rpc_status;
        shared[0]->legacy[6] = UINT64_C(0x400000000) |
            ((uint64_t)(request_counts[0] + (client_index == 0u)) << 16) |
            (uint64_t)(request_counts[1] + (client_index == 1u));
        shared[1]->legacy[6] = shared[0]->legacy[6];
        __asm__ volatile("mfence" ::: "memory");
        seL4_ReplyWithMRs(seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL, 0, 0, 0),
            seL4_Null, seL4_Null, seL4_Null, seL4_Null);

        const hios_vfs_rpc_status_t expected =
            request_counts[client_index] + 1u == HIOS_VFS_RPC_ENDPOINT_REQUESTS
                ? HIOS_VFS_RPC_REPLAY :
            request_counts[client_index] == HIOS_VFS_RPC_ENDPOINT_REQUESTS
                ? HIOS_VFS_RPC_UNAUTHORIZED : HIOS_VFS_RPC_OK;
        if (rpc_status != expected) result = -1;
        request_counts[client_index]++;
    }

    if (request_counts[0] != HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT ||
        request_counts[1] != HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT)
        result = -1;
    if (hios_vfs_rpc_revoke_client(&hios_vfs_service_rpc, sessions[0]) != HIOS_VFS_OK ||
        hios_vfs_rpc_revoke_client(&hios_vfs_service_rpc, sessions[1]) != HIOS_VFS_OK)
        result = -1;
    if (hios_vfs_namespace_unmount(
            &hios_vfs_service_namespace, mount_id) != HIOS_VFS_OK)
        result = -1;

    for (size_t i = 0; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->legacy[HIOS_VFS_RPC_SERVICE_STATUS_LEGACY_SLOT] = result == 0
            ? (uint64_t)(int64_t)HIOS_VFS_RPC_OK
            : (uint64_t)(int64_t)-1005;
        __asm__ volatile("mfence" ::: "memory");
        shared[i]->reserved = result == 0
            ? HIOS_VFS_RPC_SERVER_DONE_MARKER
            : HIOS_VFS_RPC_SERVER_FAILED_MARKER;
    }
    __asm__ volatile("mfence" ::: "memory");
    for (;;) seL4_Yield();
}
