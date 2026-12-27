/* HIOS isolated single-client VFS service prototype. SPDX-License-Identifier: MIT. */
#include <sel4/sel4.h>

#include <string.h>

#include "hios_vfs_rpc_transport.h"
#include "hios_vfs_service.h"

#define HIOS_VFS_SERVICE_CNODE_RADIX 4u
#define HIOS_VFS_SERVICE_ENDPOINT_SLOT 1u
#define HIOS_VFS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR_2 ((seL4_Word)0x00721000u)
#define HIOS_VFS_SERVICE_CLIENT_BADGE UINT64_C(0xb22)
#define HIOS_VFS_SERVICE_CLIENT_2_BADGE UINT64_C(0xc44)
#define HIOS_VFS_SERVICE_CLIENTS 2u
#define HIOS_VFS_SERVICE_CAP_TAG_ENDPOINT 4u
#define HIOS_VFS_SERVICE_REQUESTS (HIOS_VFS_RPC_ENDPOINT_REQUESTS * HIOS_VFS_SERVICE_CLIENTS)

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

static int hios_vfs_service_cspace_valid(void)
{
    for (seL4_Word slot = 0;
         slot < (1u << HIOS_VFS_SERVICE_CNODE_RADIX); ++slot) {
        const seL4_Uint32 actual =
            seL4_DebugCapIdentify((seL4_CPtr)slot);
        const seL4_Uint32 expected =
            slot == HIOS_VFS_SERVICE_ENDPOINT_SLOT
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

static int hios_vfs_service_initialize(
    hios_vfs_rpc_session_t sessions_out[HIOS_VFS_SERVICE_CLIENTS],
    hios_vfs_mount_id_t *mount_out)
{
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
    hios_vfs_rpc_shared_page_t *shared =
        (hios_vfs_rpc_shared_page_t *)(uintptr_t)
            HIOS_VFS_SERVICE_SHARED_VADDR;
    shared->transport_status = 0;
    __asm__ volatile("mfence" ::: "memory");
    shared->reserved = HIOS_VFS_RPC_SERVER_STARTING_MARKER;
    __asm__ volatile("mfence" ::: "memory");

    if (generation == 0u) {
        hios_vfs_service_fail(shared, -1001);
    }
    if (!hios_vfs_service_cspace_valid()) {
        hios_vfs_service_fail(shared, -1002);
    }
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_mount_id_t mount_id = 0u;
    if (hios_vfs_service_initialize(&session, &mount_id) != 0) {
        hios_vfs_service_fail(shared, -1003);
    }

    shared->session = session;
    shared->transport_status = (int32_t)HIOS_VFS_RPC_OK;
    shared->reserved = HIOS_VFS_RPC_SERVER_READY_MARKER;
    __asm__ volatile("mfence" ::: "memory");

    seL4_Word ready_badge = 0u;
    seL4_Word ready_mr0 = 0u, ready_mr1 = 0u, ready_mr2 = 0u, ready_mr3 = 0u;
    const seL4_MessageInfo_t ready = seL4_RecvWithMRs(
        HIOS_VFS_SERVICE_ENDPOINT_SLOT, &ready_badge,
        &ready_mr0, &ready_mr1, &ready_mr2, &ready_mr3);
    if (seL4_MessageInfo_get_label(ready) !=
            HIOS_VFS_RPC_ENDPOINT_CLIENT_READY_LABEL ||
        seL4_MessageInfo_get_length(ready) != 0u ||
        seL4_MessageInfo_get_extraCaps(ready) != 0u ||
        ready_badge != HIOS_VFS_SERVICE_CLIENT_BADGE) {
        hios_vfs_service_fail(shared, -1004);
    }

    int result = 0;
    for (uint32_t request_index = 0;
         request_index < HIOS_VFS_SERVICE_REQUESTS; ++request_index) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t request = seL4_RecvWithMRs(
            HIOS_VFS_SERVICE_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);

        hios_vfs_rpc_status_t rpc_status = HIOS_VFS_RPC_BAD_ENVELOPE;
        if (badge == HIOS_VFS_SERVICE_CLIENT_BADGE &&
            seL4_MessageInfo_get_label(request) ==
                HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL &&
            seL4_MessageInfo_get_length(request) == 0u &&
            seL4_MessageInfo_get_extraCaps(request) == 0u) {
            __asm__ volatile("mfence" ::: "memory");
            rpc_status = hios_vfs_rpc_dispatch(
                &hios_vfs_service_rpc, (uint64_t)badge,
                &shared->request, &shared->response);
        } else {
            memset(&shared->response, 0, sizeof(shared->response));
            shared->response.magic = HIOS_VFS_RPC_MAGIC;
            shared->response.version = HIOS_VFS_RPC_VERSION;
            shared->response.status = HIOS_VFS_RPC_BAD_ENVELOPE;
        }
        shared->legacy[0] = (uint64_t)(uint32_t)request_index;
        shared->legacy[1] = (uint64_t)(int64_t)rpc_status;
        shared->legacy[2] = hios_vfs_service_rpc.clients[0].last_sequence;
        shared->legacy[3] = shared->request.sequence;
        shared->legacy[4] = (uint64_t)(int64_t)shared->response.status;
        shared->legacy[5] = (uint64_t)badge;
        shared->transport_status = (int32_t)rpc_status;
        __asm__ volatile("mfence" ::: "memory");
        /*
         * The freestanding child ELF has no TLS-backed libsel4 IPC buffer.
         * Use the explicit-register reply wrapper with an empty message.
         */
        seL4_ReplyWithMRs(seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL, 0, 0, 0),
            seL4_Null, seL4_Null, seL4_Null, seL4_Null);

        const hios_vfs_rpc_status_t expected =
            request_index == HIOS_VFS_SERVICE_REQUESTS - 1u
                ? HIOS_VFS_RPC_REPLAY : HIOS_VFS_RPC_OK;
        if (rpc_status != expected ||
            badge != HIOS_VFS_SERVICE_CLIENT_BADGE)
            result = -1;
    }

    if (hios_vfs_rpc_revoke_client(
            &hios_vfs_service_rpc, session) != HIOS_VFS_OK)
        result = -1;
    if (hios_vfs_namespace_unmount(
            &hios_vfs_service_namespace, mount_id) != HIOS_VFS_OK)
        result = -1;

    /*
     * Keep transport_status bound to the final RPC reply until the client
     * has consumed it. Service teardown status uses an independent word.
     */
    shared->legacy[6] = result == 0
        ? (uint64_t)(int64_t)HIOS_VFS_RPC_OK
        : (uint64_t)(int64_t)-1005;
    __asm__ volatile("mfence" ::: "memory");
    shared->reserved = result == 0
        ? HIOS_VFS_RPC_SERVER_DONE_MARKER
        : HIOS_VFS_RPC_SERVER_FAILED_MARKER;
    __asm__ volatile("mfence" ::: "memory");
    for (;;) seL4_Yield();
}
