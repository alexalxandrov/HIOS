/* HIOS isolated single-client VFS service prototype. SPDX-License-Identifier: MIT. */
#include <sel4/sel4.h>

#include <string.h>

#include "hios_vfs_rpc_transport.h"
#include "hios_vfs_service.h"
#include "hios_vfs_recovery_store.h"
#include "hios_block.h"
#include "hios_ext4.h"
#include "hios_block_service_tcb.h"

#define HIOS_VFS_SERVICE_CNODE_RADIX 4u
#define HIOS_VFS_SERVICE_ENDPOINT_SLOT 1u
#define HIOS_VFS_SERVICE_BLOCK_ENDPOINT_SLOT 7u
#define HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR ((seL4_Word)0x00722000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR_2 ((seL4_Word)0x00721000u)
#define HIOS_VFS_SERVICE_CLIENT_BADGE UINT64_C(0xb22)
#define HIOS_VFS_SERVICE_CLIENT_2_BADGE UINT64_C(0xc44)
#define HIOS_VFS_SERVICE_CLIENTS 2u
#define HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT (HIOS_VFS_RPC_ENDPOINT_REQUESTS + 1u)
#define HIOS_VFS_SERVICE_CAP_TAG_ENDPOINT 4u
#define HIOS_VFS_SERVICE_REQUESTS (HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT * HIOS_VFS_SERVICE_CLIENTS)

typedef struct {
    const char *bytes;
    size_t length;
} hios_vfs_service_fixture_t;

typedef struct {
    uint8_t open;
    uint8_t read_once;
} hios_vfs_service_directory_state_t;

static const char hios_vfs_service_file[] = "HIOS VFS RPC endpoint OK";
static const hios_vfs_service_fixture_t hios_vfs_service_fixture = {
    hios_vfs_service_file, sizeof(hios_vfs_service_file) - 1u
};
static hios_vfs_namespace_t hios_vfs_service_namespace;
static hios_vfs_rpc_server_t hios_vfs_service_rpc;

/* Keep the initial proof deliberately small and deterministic. */
_Static_assert(sizeof(hios_vfs_namespace_t) +
               sizeof(hios_vfs_rpc_server_t) + 256u <= 3072u,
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
        result->type = HIOS_VFS_NODE_DIRECTORY;
        result->size = 0u;
        result->flags = 0u;
        return HIOS_VFS_OK;
    }
    if (path_length == 10u && memcmp(path, "/hello.txt", 10u) == 0) {
        const hios_vfs_service_fixture_t *fixture = context;
        result->type = HIOS_VFS_NODE_REGULAR;
        result->size = fixture->length;
        result->flags = 0x20u;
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
    if (directory->read_once != 0u) return HIOS_VFS_END_OF_DIRECTORY;
    const hios_vfs_service_fixture_t *fixture = context;
    memset(result, 0, sizeof(*result));
    result->type = HIOS_VFS_NODE_REGULAR;
    result->size = fixture->length;
    result->flags = 0x20u;
    result->name_length = 9u;
    memcpy(result->name, "hello.txt", 9u);
    directory->read_once = 1u;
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
              slot == HIOS_VFS_SERVICE_BLOCK_ENDPOINT_SLOT))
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
    hios_ext4_recovery_snapshot_t summary = {0};
    hios_jbd2_plan_entry_t entry = {0};

    if (sizeof(*store) > 4096u ||
        hios_vfs_recovery_store_init(store, 4096u) !=
            HIOS_VFS_RECOVERY_STORE_OK)
        return -1;

    summary.magic = HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC;
    summary.version = HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION;
    summary.entry_count = 1u;
    summary.transactions_committed = 1u;
    summary.journal_blocks_scanned = 5u;
    summary.last_committed_sequence = 1u;
    summary.filesystem_uuid[0] = 0x41u;
    summary.journal_uuid[15] = 0x42u;

    entry.sequence = 1u;
    entry.target_block = 7u;
    entry.journal_block = 3u;
    entry.kind = HIOS_JBD2_PLAN_DATA;
    entry.disposition = HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
    if (hios_vfs_recovery_store_commit(
            store, 4096u, &summary, &entry, 1u) !=
            HIOS_VFS_RECOVERY_STORE_OK)
        return -2;

    /* Prove copy-in isolation by mutating the caller-owned source objects. */
    entry.target_block = 99u;
    summary.filesystem_uuid[0] = 0xffu;
    if (store->summary.filesystem_uuid[0] != 0x41u ||
        store->summary.journal_uuid[15] != 0x42u ||
        store->summary.entry_count != 1u ||
        store->entries[0].target_block != 7u ||
        store->entries[0].kind != HIOS_JBD2_PLAN_DATA)
        return -3;

    if (hios_vfs_recovery_store_clear(store, 4096u) !=
            HIOS_VFS_RECOVERY_STORE_OK ||
        store->state != HIOS_VFS_RECOVERY_STORE_STATE_EMPTY ||
        store->summary.magic != 0u ||
        store->entries[0].kind != 0u)
        return -4;

    return 0;
}

typedef struct {
    uint64_t session;
    uint64_t next_sequence;
} hios_vfs_block_transport_t;

static int hios_vfs_block_device_read(
    void *context, uint64_t lba, uint32_t block_count,
    void *destination, size_t destination_bytes)
{
    hios_vfs_block_transport_t *transport = context;
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR;
    if (transport == NULL || destination == NULL ||
        transport->session == 0u ||
        shared->vfs_read_session != transport->session ||
        shared->magic != HIOS_BLOCK_TCB_PAGE_MAGIC ||
        shared->version != HIOS_BLOCK_TCB_PROTOCOL_VERSION ||
        lba >= HIOS_BLOCK_TCB_VOLUME_BLOCKS || block_count != 1u ||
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
    memcpy((void *)(uintptr_t)&shared->request, &request, sizeof(request));
    shared->data_bytes = request.data_bytes;
    shared->transport_status = UINT32_MAX;
    __asm__ volatile("mfence" ::: "memory");

    seL4_Word mr0 = (seL4_Word)request.sequence;
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        HIOS_VFS_SERVICE_BLOCK_ENDPOINT_SLOT,
        seL4_MessageInfo_new(HIOS_BLOCK_TCB_REQUEST_LABEL, 0u, 0u, 1u),
        &mr0, NULL, NULL, NULL);
    if (seL4_MessageInfo_get_label(reply) != HIOS_BLOCK_TCB_REPLY_LABEL ||
        seL4_MessageInfo_get_length(reply) != 1u ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u)
        return -1;

    const int32_t status = (int32_t)mr0;
    __asm__ volatile("mfence" ::: "memory");
    hios_block_service_response_t response;
    memcpy(&response, (const void *)(uintptr_t)&shared->response,
           sizeof(response));
    if (status != HIOS_BLOCK_SERVICE_OK ||
        (int32_t)shared->transport_status != status ||
        response.magic != HIOS_BLOCK_SERVICE_MAGIC ||
        response.version != HIOS_BLOCK_SERVICE_VERSION ||
        response.sequence != request.sequence ||
        response.status != status ||
        response.bytes_transferred != destination_bytes ||
        shared->data_bytes != destination_bytes)
        return -1;

    memcpy(destination, (const void *)(uintptr_t)shared->data,
           destination_bytes);
    return 0;
}

static int hios_vfs_service_ext4_mount_read_probe(
    uint64_t session, void *workspace, size_t workspace_bytes)
{
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_BLOCK_SHARED_VADDR;
    hios_vfs_block_transport_t transport = {
        .session = session, .next_sequence = 1u
    };
    hios_block_device_t device = {
        .context = &transport,
        .block_count = HIOS_BLOCK_TCB_VOLUME_BLOCKS,
        .block_size = HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
        .max_transfer_blocks = 1u,
        .read = hios_vfs_block_device_read
    };
    hios_ext4_volume_t volume;
    uint32_t file_inode = 0u;
    size_t bytes_read = 0u;
    uint8_t file_data[12];
    static const char file_name[] = "hello.txt";
    static const char expected[] = "hello world!";

    if (session == 0u || shared->vfs_read_session != session ||
        hios_ext4_mount(
            &device, 0u, HIOS_BLOCK_TCB_VOLUME_BLOCKS,
            workspace, workspace_bytes, &volume) != HIOS_EXT4_OK ||
        volume.block_size != 1024u ||
        volume.filesystem_block_count != 96u ||
        volume.group_count != 1u ||
        hios_ext4_lookup(
            &volume, HIOS_EXT4_ROOT_INODE,
            file_name, sizeof(file_name) - 1u,
            &file_inode, workspace, workspace_bytes) != HIOS_EXT4_OK ||
        file_inode != 3u ||
        hios_ext4_read(
            &volume, file_inode, 0u, file_data, sizeof(file_data),
            &bytes_read, workspace, workspace_bytes) != HIOS_EXT4_OK ||
        bytes_read != sizeof(expected) - 1u ||
        memcmp(file_data, expected, sizeof(expected) - 1u) != 0 ||
        transport.next_sequence <= 3u ||
        transport.next_sequence > HIOS_BLOCK_TCB_VFS_READ_MAX_REQUESTS + 1u)
        return -1;
    return 0;
}

static int hios_vfs_service_initialize(
    hios_vfs_rpc_session_t sessions_out[HIOS_VFS_SERVICE_CLIENTS],
    hios_vfs_mount_id_t *mount_out,
    uint64_t block_session)
{
    if (block_session != 0u &&
        hios_vfs_service_ext4_mount_read_probe(
            block_session,
            (void *)(uintptr_t)HIOS_VFS_SERVICE_PRIVATE_SNAPSHOT_VADDR,
            4096u) != 0)
        return -2;
    if (hios_vfs_service_private_store_probe() != 0)
        return -1;
    hios_vfs_namespace_init(&hios_vfs_service_namespace);
    if (hios_vfs_namespace_mount(
            &hios_vfs_service_namespace, "/", 1u,
            &hios_vfs_service_backend,
            (void *)&hios_vfs_service_fixture, mount_out) != HIOS_VFS_OK)
        return -1;
    if (hios_vfs_rpc_server_init(
            &hios_vfs_service_rpc,
            &hios_vfs_service_namespace) != HIOS_VFS_RPC_OK)
        return -1;
    if (hios_vfs_rpc_grant_client(
            &hios_vfs_service_rpc, HIOS_VFS_SERVICE_CLIENT_BADGE,
            HIOS_VFS_RPC_RIGHT_ALL, &sessions_out[0]) != HIOS_VFS_OK ||
        hios_vfs_rpc_grant_client(
            &hios_vfs_service_rpc, HIOS_VFS_SERVICE_CLIENT_2_BADGE,
            HIOS_VFS_RPC_RIGHT_ALL, &sessions_out[1]) != HIOS_VFS_OK)
        return -1;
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
    if (hios_vfs_service_initialize(
            sessions, &mount_id, (uint64_t)flags) != 0)
        hios_vfs_service_fail(shared[0], -1003);
    if (flags != 0u) {
        shared[0]->block_service_marker =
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
    }

    if (ready_mask != ((1u << HIOS_VFS_SERVICE_CLIENTS) - 1u))
        hios_vfs_service_fail(shared[0], -1007);
    for (size_t i = 0; i < HIOS_VFS_SERVICE_CLIENTS; ++i)
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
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
