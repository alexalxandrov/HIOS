/* HIOS isolated single-client VFS service prototype. SPDX-License-Identifier: MIT. */
#include <sel4/sel4.h>

#include <string.h>

#include "hios_vfs_rpc_transport.h"
#include "hios_vfs_service.h"
#include "hios_fs_service.h"
#include "hios_vfs_recovery_store.h"

#define HIOS_VFS_SERVICE_CNODE_RADIX 4u
#define HIOS_VFS_SERVICE_ENDPOINT_SLOT 1u
#define HIOS_VFS_SERVICE_FS_ENDPOINT_SLOT 7u
#define HIOS_VFS_SERVICE_REQUEST_NOTIFICATION_SLOT 8u
#define HIOS_VFS_SERVICE_REPLY_NOTIFICATION_1_SLOT 9u
#define HIOS_VFS_SERVICE_REPLY_NOTIFICATION_2_SLOT 10u
#define HIOS_VFS_SERVICE_FS_SHARED_VADDR ((uintptr_t)0x00723000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR_2 ((seL4_Word)0x00721000u)
#define HIOS_VFS_SERVICE_PRIVATE_WORKSPACE_VADDR ((uintptr_t)0x00641000u)
#define HIOS_VFS_SERVICE_PRIVATE_IO_VADDR ((uintptr_t)0x00642000u)
#define HIOS_VFS_SERVICE_CLIENT_BADGE UINT64_C(0xb22)
#define HIOS_VFS_SERVICE_CLIENT_2_BADGE UINT64_C(0xc44)
#define HIOS_VFS_SERVICE_CLIENTS 2u
#define HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT (HIOS_VFS_RPC_ENDPOINT_REQUESTS + 1u)
#define HIOS_VFS_SERVICE_CAP_TAG_ENDPOINT 4u
#define HIOS_VFS_SERVICE_REQUEST_BADGE_1 UINT64_C(1)
#define HIOS_VFS_SERVICE_REQUEST_BADGE_2 UINT64_C(2)
#define HIOS_VFS_SERVICE_REQUEST_BADGE_MASK UINT64_C(3)
#define HIOS_VFS_SERVICE_REQUESTS (HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT * HIOS_VFS_SERVICE_CLIENTS)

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

_Static_assert(sizeof(hios_vfs_namespace_t) +
               sizeof(hios_vfs_rpc_server_t) +
               sizeof(hios_fs_service_proxy_t) + 256u <= 3584u,
               "bounded VFS service state must fit inside its RW/NX page");
_Static_assert(sizeof(hios_vfs_rpc_shared_page_t) <= 4096u,
               "VFS IPC state must fit inside one shared page");

static hios_vfs_namespace_t hios_vfs_service_namespace;
static hios_vfs_rpc_server_t hios_vfs_service_rpc;
static hios_fs_service_proxy_t hios_vfs_service_fs_proxy;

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

static int hios_vfs_service_cspace_valid(seL4_Word fs_session)
{
    for (seL4_Word slot = 0;
         slot < (1u << HIOS_VFS_SERVICE_CNODE_RADIX); ++slot) {
        const seL4_Uint32 actual =
            seL4_DebugCapIdentify((seL4_CPtr)slot);
        if (slot == HIOS_VFS_SERVICE_ENDPOINT_SLOT ||
            (fs_session != 0u && slot == HIOS_VFS_SERVICE_FS_ENDPOINT_SLOT)) {
            if (actual != HIOS_VFS_SERVICE_CAP_TAG_ENDPOINT) return 0;
        } else if (slot >= HIOS_VFS_SERVICE_REQUEST_NOTIFICATION_SLOT &&
                   slot <= HIOS_VFS_SERVICE_REPLY_NOTIFICATION_2_SLOT) {
            /* Notification caps are distinct objects: one request waiter and
             * one reply signaler for each client. */
            if (actual == 0u || actual == HIOS_VFS_SERVICE_CAP_TAG_ENDPOINT)
                return 0;
        } else if (actual != 0u) {
            return 0;
        }
    }
    return 1;
}

static hios_vfs_rpc_shared_page_t *hios_vfs_service_shared_pages[HIOS_VFS_SERVICE_CLIENTS];

static uint64_t hios_vfs_service_read_tsc(void)
{
    unsigned int low = 0u, high = 0u;
    __asm__ volatile("lfence\\n\\trdtsc\\n\\tlfence"
                     : "=a"(low), "=d"(high) : : "memory");
    return ((uint64_t)high << 32) | low;
}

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

static int hios_vfs_service_initialize(
    hios_vfs_rpc_session_t sessions_out[HIOS_VFS_SERVICE_CLIENTS],
    hios_vfs_mount_id_t *mount_out,
    uint64_t fs_session,
    uint64_t mount_generation)
{
    (void)mount_generation;
    const hios_vfs_backend_ops_t *backend_ops = &hios_vfs_service_backend;
    void *backend_context = (void *)&hios_vfs_service_fixture;
    if (fs_session == 0u) {
        /* The no-storage Supervisor lifecycle test uses only the fixture. */
        if (hios_vfs_service_private_store_probe() != 0)
            return -20;
    } else {
        if (hios_fs_service_proxy_init(
                &hios_vfs_service_fs_proxy,
                HIOS_VFS_SERVICE_FS_ENDPOINT_SLOT,
                HIOS_VFS_SERVICE_FS_SHARED_VADDR) != 0)
            return -21;
        backend_ops = hios_fs_service_proxy_backend();
        backend_context = (void *)&hios_vfs_service_fs_proxy;
    }

    hios_vfs_namespace_init(&hios_vfs_service_namespace);
    if (hios_vfs_namespace_mount(
            &hios_vfs_service_namespace, "/", 1u,
            backend_ops, backend_context, mount_out) != HIOS_VFS_OK)
        return -40;
    if (hios_vfs_rpc_server_init(
            &hios_vfs_service_rpc,
            &hios_vfs_service_namespace) != HIOS_VFS_RPC_OK)
        return -41;
    const uint32_t read_only_rights =
        HIOS_VFS_RPC_RIGHT_STAT | HIOS_VFS_RPC_RIGHT_OPEN |
        HIOS_VFS_RPC_RIGHT_READ | HIOS_VFS_RPC_RIGHT_CLOSE;
    if (hios_vfs_rpc_grant_client(
            &hios_vfs_service_rpc, HIOS_VFS_SERVICE_CLIENT_BADGE,
            read_only_rights, &sessions_out[0]) != HIOS_VFS_OK)
        return -42;
    /* The no-Block fixture lifecycle is read-only for both clients.
     * Mutation authority is issued only when a real Block-backed FS service
     * has supplied its independent RW+FLUSH session. */
    const uint32_t client_2_rights = fs_session == 0u
        ? read_only_rights : HIOS_VFS_RPC_RIGHT_ALL;
    if (hios_vfs_rpc_grant_client(
            &hios_vfs_service_rpc, HIOS_VFS_SERVICE_CLIENT_2_BADGE,
            client_2_rights, &sessions_out[1]) != HIOS_VFS_OK)
        return -43;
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
        shared[i]->service_generation = (uint64_t)generation;
        shared[i]->request_sequence = 0u;
        shared[i]->request_generation = 0u;
        shared[i]->request_deadline_ticks = 0u;
        shared[i]->response_sequence = 0u;
        shared[i]->response_generation = 0u;
        shared[i]->response_ticks = 0u;
        shared[i]->request_state = HIOS_VFS_RPC_REQUEST_IDLE;
        shared[i]->quarantined = 0u;
        shared[i]->quarantine_reason = 0u;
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
        for (size_t client = 0u; client < HIOS_VFS_SERVICE_CLIENTS; ++client) {
            shared[client]->block_service_marker =
                HIOS_VFS_RPC_EXT4_RECOVERY_REPLAY_PASS_MARKER;
            shared[client]->legacy[5] =
                HIOS_VFS_RPC_EXT4_RUNTIME_MOUNT_READ_PASS_MARKER;
        }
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
    uint64_t last_transport_sequence[HIOS_VFS_SERVICE_CLIENTS] = {0u, 0u};
    uint32_t requests_processed = 0u;
    while (requests_processed < HIOS_VFS_SERVICE_REQUESTS) {
        seL4_Word request_badges = 0u;
        (void)seL4_Wait(
            HIOS_VFS_SERVICE_REQUEST_NOTIFICATION_SLOT, &request_badges);
        if (request_badges == 0u ||
            ((uint64_t)request_badges & ~HIOS_VFS_SERVICE_REQUEST_BADGE_MASK) != 0u)
            hios_vfs_service_fail(shared[0], -1008);

        for (uint32_t client_index = 0u;
             client_index < HIOS_VFS_SERVICE_CLIENTS; ++client_index) {
            const seL4_Word expected_badge = client_index == 0u
                ? (seL4_Word)HIOS_VFS_SERVICE_REQUEST_BADGE_1
                : (seL4_Word)HIOS_VFS_SERVICE_REQUEST_BADGE_2;
            if (((uint64_t)request_badges & (uint64_t)expected_badge) == 0u)
                continue;

            if (request_counts[client_index] >=
                HIOS_VFS_SERVICE_REQUESTS_PER_CLIENT)
                hios_vfs_service_fail(shared[client_index], -1006);
            hios_vfs_rpc_shared_page_t *page = shared[client_index];
            const uint64_t transport_sequence = page->request_sequence;
            const uint64_t now_ticks = hios_vfs_service_read_tsc();

            if (page->request_generation != (uint64_t)generation ||
                transport_sequence == 0u ||
                transport_sequence <= last_transport_sequence[client_index] ||
                page->quarantined != 0u ||
                (page->request_state != HIOS_VFS_RPC_REQUEST_PUBLISHED &&
                 page->request_state != HIOS_VFS_RPC_REQUEST_TIMED_OUT)) {
                hios_vfs_service_fail(page, -1009);
            }
            last_transport_sequence[client_index] = transport_sequence;

            hios_vfs_rpc_status_t rpc_status = HIOS_VFS_RPC_BAD_ENVELOPE;
            if (page->request_state == HIOS_VFS_RPC_REQUEST_TIMED_OUT ||
                (int64_t)(now_ticks - page->request_deadline_ticks) >= 0) {
                rpc_status = HIOS_VFS_RPC_TIMEOUT;
            } else {
                __asm__ volatile("mfence" ::: "memory");
                rpc_status = hios_vfs_rpc_dispatch(
                    &hios_vfs_service_rpc,
                    client_index == 0u
                        ? HIOS_VFS_SERVICE_CLIENT_BADGE
                        : HIOS_VFS_SERVICE_CLIENT_2_BADGE,
                    &page->request, &page->response);
                /* A dispatch may finish after the caller's deadline. It has
                 * consumed authority and is not safe to retry: quarantine. */
                if ((int64_t)(hios_vfs_service_read_tsc() -
                              page->request_deadline_ticks) >= 0)
                    rpc_status = HIOS_VFS_RPC_TIMEOUT;
            }

            page->transport_status = (int32_t)rpc_status;
            page->response_generation = (uint64_t)generation;
            page->response_sequence = transport_sequence;
            page->response_ticks = hios_vfs_service_read_tsc();
            shared[0]->legacy[6] = UINT64_C(0x400000000) |
                ((uint64_t)(request_counts[0] + (client_index == 0u)) << 16) |
                (uint64_t)(request_counts[1] + (client_index == 1u));
            shared[1]->legacy[6] = shared[0]->legacy[6];
            __asm__ volatile("mfence" ::: "memory");
            seL4_Signal(client_index == 0u
                ? HIOS_VFS_SERVICE_REPLY_NOTIFICATION_1_SLOT
                : HIOS_VFS_SERVICE_REPLY_NOTIFICATION_2_SLOT);

            const hios_vfs_rpc_status_t expected =
                request_counts[client_index] + 1u ==
                    HIOS_VFS_RPC_ENDPOINT_REQUESTS
                    ? HIOS_VFS_RPC_REPLAY :
                request_counts[client_index] ==
                    HIOS_VFS_RPC_ENDPOINT_REQUESTS
                    ? HIOS_VFS_RPC_UNAUTHORIZED : HIOS_VFS_RPC_OK;
            if (rpc_status != expected) result = -1;
            request_counts[client_index]++;
            requests_processed++;
        }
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
