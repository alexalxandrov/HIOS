/* HIOS isolated single-client VFS service prototype. SPDX-License-Identifier: MIT. */
#include <sel4/sel4.h>

#include <string.h>

#include "hios_vfs_rpc_transport.h"
#include "hios_vfs_service.h"
#include "hios_fs_service.h"
#include "hios_vfs_recovery_store.h"
#include "hios_vfs_service_sessions.h"

#define HIOS_VFS_SERVICE_CNODE_RADIX 4u
#define HIOS_VFS_SERVICE_ENDPOINT_SLOT 1u
#define HIOS_VFS_SERVICE_FS_ENDPOINT_SLOT 7u
#define HIOS_VFS_SERVICE_FS_SHARED_VADDR ((uintptr_t)0x00723000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR_2 ((seL4_Word)0x00721000u)
#define HIOS_VFS_SERVICE_PRIVATE_WORKSPACE_VADDR ((uintptr_t)0x00641000u)
#define HIOS_VFS_SERVICE_PRIVATE_IO_VADDR ((uintptr_t)0x00642000u)
/* This child uses a fixed private IPC mapping; its freestanding image has no TLS. */
#define HIOS_VFS_SERVICE_IPC_VADDR ((uintptr_t)0x007e0000u)
#define HIOS_VFS_SERVICE_CLIENT_BADGE UINT64_C(0xb22)
#define HIOS_VFS_SERVICE_CLIENT_2_BADGE UINT64_C(0xc44)
#define HIOS_VFS_SERVICE_CLIENTS 2u
#define HIOS_VFS_SERVICE_CAP_TAG_ENDPOINT 4u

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
_Static_assert(sizeof(hios_vfs_rpc_scope_store_t) <= 4096u,
               "VFS RPC path-scope store must fit in private workspace page");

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
        const seL4_Uint32 expected =
            (slot == HIOS_VFS_SERVICE_ENDPOINT_SLOT ||
             (fs_session != 0u && slot == HIOS_VFS_SERVICE_FS_ENDPOINT_SLOT))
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

static size_t hios_vfs_sessions_table_offset(void)
{
    const size_t alignment = _Alignof(hios_vfs_service_session_table_t);
    return (sizeof(hios_vfs_rpc_scope_store_t) + alignment - 1u) &
           ~(alignment - 1u);
}

_Static_assert(sizeof(hios_vfs_rpc_scope_store_t) +
               _Alignof(hios_vfs_service_session_table_t) +
               sizeof(hios_vfs_service_session_table_t) <= 4096u,
               "VFS RPC scope and session control tables must fit private workspace");

static int hios_vfs_service_initialize(
    hios_vfs_rpc_shared_page_t *const shared[HIOS_VFS_SERVICE_CLIENTS],
    hios_vfs_service_session_table_t **sessions_out,
    hios_vfs_mount_id_t *mount_out,
    uint64_t fs_session,
    uint64_t mount_generation)
{
    if (mount_generation == 0u || mount_generation > UINT32_MAX)
        return -43; /* session token has a 32-bit incarnation field */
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

    uintptr_t workspace = HIOS_VFS_SERVICE_PRIVATE_WORKSPACE_VADDR;
    hios_vfs_rpc_scope_store_t *scope_store =
        (hios_vfs_rpc_scope_store_t *)workspace;
    hios_vfs_service_session_table_t *sessions =
        (hios_vfs_service_session_table_t *)(workspace +
            hios_vfs_sessions_table_offset());
    if (hios_vfs_rpc_server_init_incarnation(
            &hios_vfs_service_rpc,
            &hios_vfs_service_namespace,
            scope_store, (uint32_t)mount_generation) != HIOS_VFS_RPC_OK)
        return -41;

    hios_vfs_rpc_shared_page_t *page_slots[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS] = {0};
    page_slots[0] = shared[0];
    page_slots[1] = shared[1];
    if (hios_vfs_service_sessions_init(
            sessions, &hios_vfs_service_rpc, page_slots) !=
            HIOS_VFS_SERVICE_SESSION_OK)
        return -42;
    *sessions_out = sessions;
    return 0;
}

static void hios_vfs_service_reply_control(
    seL4_Word status, seL4_Word session, seL4_Word mount_id,
    seL4_Word rights)
{
    seL4_ReplyWithMRs(seL4_MessageInfo_new(
        HIOS_VFS_RPC_ENDPOINT_CONTROL_REPLY_LABEL, 0u, 0u, 4u),
        &status, &session, &mount_id, &rights);
}

static void hios_vfs_service_reply_join(
    const hios_vfs_service_join_result_t *joined)
{
    if (joined == NULL || joined->scope_path_length == 0u ||
        joined->scope_path_length > HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES ||
        joined->session == 0u || joined->mount_id == 0u ||
        joined->rights == 0u) {
        hios_vfs_service_reply_control(
            HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT, 0u, 0u, 0u);
        return;
    }

    seL4_IPCBuffer *ipc =
        (seL4_IPCBuffer *)(uintptr_t)HIOS_VFS_SERVICE_IPC_VADDR;
    const size_t scope_length = joined->scope_path_length;
    const size_t scope_words =
        (scope_length + sizeof(seL4_Word) - 1u) / sizeof(seL4_Word);
    memset(&ipc->msg[4], 0, (1u + scope_words) * sizeof(seL4_Word));
    ipc->msg[4] = (seL4_Word)scope_length;
    memcpy(&ipc->msg[5], joined->scope_path, scope_length);

    seL4_Word status = HIOS_VFS_SERVICE_SESSION_OK;
    seL4_Word session = (seL4_Word)joined->session;
    seL4_Word mount_id = (seL4_Word)joined->mount_id;
    seL4_Word rights = (seL4_Word)joined->rights;
    seL4_ReplyWithMRs(seL4_MessageInfo_new(
        HIOS_VFS_RPC_ENDPOINT_CONTROL_REPLY_LABEL, 0u, 0u,
        (seL4_Word)(5u + scope_words)),
        &status, &session, &mount_id, &rights);
}

static int hios_vfs_service_join_clients(
    hios_vfs_service_session_table_t *sessions,
    const uint64_t expected_badges[HIOS_VFS_SERVICE_CLIENTS],
    const uint32_t expected_rights[HIOS_VFS_SERVICE_CLIENTS])
{
    uint32_t joined_mask = 0u;
    while (joined_mask != ((1u << HIOS_VFS_SERVICE_CLIENTS) - 1u)) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t info = seL4_RecvWithMRs(
            HIOS_VFS_SERVICE_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);
        if (badge != HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE ||
            seL4_MessageInfo_get_label(info) !=
                HIOS_VFS_RPC_ENDPOINT_ROOT_JOIN_LABEL ||
            seL4_MessageInfo_get_extraCaps(info) != 0u ||
            seL4_MessageInfo_get_length(info) < 6u) {
            hios_vfs_service_reply_control(
                HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED, 0u, 0u, 0u);
            return -1;
        }

        const uint64_t client_badge = mr0;
        const uint32_t page_slot = (uint32_t)mr1;
        const uint32_t rights = (uint32_t)mr2;
        const uint64_t mount_id = (uint64_t)mr3;
        seL4_IPCBuffer *ipc =
            (seL4_IPCBuffer *)(uintptr_t)HIOS_VFS_SERVICE_IPC_VADDR;
        const size_t scope_length = (size_t)ipc->msg[4];
        if (scope_length == 0u ||
            scope_length > HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES ||
            seL4_MessageInfo_get_length(info) !=
                5u + (scope_length + sizeof(seL4_Word) - 1u) /
                     sizeof(seL4_Word)) {
            hios_vfs_service_reply_control(
                HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT, 0u, 0u, 0u);
            return -2;
        }
        char scope_path[HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES];
        memset(scope_path, 0, sizeof(scope_path));
        memcpy(scope_path, &ipc->msg[5], scope_length);

        uint32_t client_index = HIOS_VFS_SERVICE_CLIENTS;
        for (uint32_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
            if (client_badge == expected_badges[i]) {
                client_index = i;
                break;
            }
        }
        if (client_index >= HIOS_VFS_SERVICE_CLIENTS ||
            (joined_mask & (1u << client_index)) != 0u ||
            page_slot != client_index || rights != expected_rights[client_index]) {
            hios_vfs_service_reply_control(
                HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED, 0u, 0u, 0u);
            return -3;
        }

        hios_vfs_service_join_result_t joined = {0};
        const hios_vfs_service_session_status_t status =
            hios_vfs_service_sessions_join(
                sessions, badge, client_badge, page_slot, rights,
                mount_id, scope_path, scope_length, &joined);
        if (status == HIOS_VFS_SERVICE_SESSION_OK) {
            hios_vfs_service_reply_join(&joined);
        } else {
            hios_vfs_service_reply_control(
                (seL4_Word)status, 0u, 0u, 0u);
            return -4;
        }
        joined_mask |= 1u << client_index;
        __asm__ volatile("mfence" ::: "memory");
    }
    return 0;
}

static int hios_vfs_service_revoke_and_stop(
    hios_vfs_service_session_table_t *sessions,
    hios_vfs_mount_id_t mount_id,
    const uint64_t expected_badges[HIOS_VFS_SERVICE_CLIENTS],
    const uint64_t expected_sessions[HIOS_VFS_SERVICE_CLIENTS])
{
    uint32_t revoked_mask = 0u;
    for (;;) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t info = seL4_RecvWithMRs(
            HIOS_VFS_SERVICE_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);
        if (badge != HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE ||
            seL4_MessageInfo_get_extraCaps(info) != 0u) {
            hios_vfs_service_reply_control(
                HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED, 0u, 0u, 0u);
            return -1;
        }
        const seL4_Word label = seL4_MessageInfo_get_label(info);
        if (label == HIOS_VFS_RPC_ENDPOINT_ROOT_REVOKE_LABEL &&
            seL4_MessageInfo_get_length(info) == 3u) {
            const uint64_t client_badge = (uint64_t)mr0;
            const uint64_t session = (uint64_t)mr1;
            uint32_t client_index = HIOS_VFS_SERVICE_CLIENTS;
            for (uint32_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
                if (expected_badges[i] == client_badge &&
                    expected_sessions[i] == session) {
                    client_index = i;
                    break;
                }
            }
            if (client_index >= HIOS_VFS_SERVICE_CLIENTS ||
                (revoked_mask & (1u << client_index)) != 0u) {
                hios_vfs_service_reply_control(
                    HIOS_VFS_SERVICE_SESSION_STALE, 0u, 0u, 0u);
                return -2;
            }
            const hios_vfs_service_session_status_t status =
                hios_vfs_service_sessions_revoke(
                    sessions, badge, client_badge, session,
                    mr2 == 1u ? 1 : 0);
            hios_vfs_service_reply_control((seL4_Word)status, 0u, 0u, 0u);
            if (status != HIOS_VFS_SERVICE_SESSION_OK)
                return -3;
            revoked_mask |= 1u << client_index;
            __asm__ volatile("mfence" ::: "memory");
            continue;
        }
        if (label == HIOS_VFS_RPC_ENDPOINT_ROOT_STOP_LABEL &&
            seL4_MessageInfo_get_length(info) == 0u &&
            revoked_mask == ((1u << HIOS_VFS_SERVICE_CLIENTS) - 1u)) {
            const hios_vfs_status_t status =
                hios_vfs_namespace_unmount(
                    &hios_vfs_service_namespace, mount_id);
            hios_vfs_service_reply_control(
                status == HIOS_VFS_OK
                    ? HIOS_VFS_SERVICE_SESSION_OK
                    : HIOS_VFS_SERVICE_SESSION_RPC_ERROR,
                0u, 0u, 0u);
            return status == HIOS_VFS_OK ? 0 : -4;
        }
        hios_vfs_service_reply_control(
            HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT, 0u, 0u, 0u);
        return -5;
    }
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
    shared[0]->page_cookie = UINT64_C(0x564653434c493031);
    shared[1]->page_cookie = UINT64_C(0x564653434c493032);
    for (size_t i = 0; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->transport_status = 0;
        __asm__ volatile("mfence" ::: "memory");
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_STARTING_MARKER;
        __asm__ volatile("mfence" ::: "memory");
    }

    if (generation == 0u) hios_vfs_service_fail(shared[0], -1001);
    if (!hios_vfs_service_cspace_valid(flags))
        hios_vfs_service_fail(shared[0], -1002);

    hios_vfs_service_session_table_t *sessions = NULL;
    hios_vfs_mount_id_t mount_id = 0u;
    const int init_status = hios_vfs_service_initialize(
        shared, &sessions, &mount_id, (uint64_t)flags, (uint64_t)generation);
    if (init_status != 0)
        hios_vfs_service_fail(shared[0], init_status);

    if (flags != 0u) {
        for (size_t client = 0u; client < HIOS_VFS_SERVICE_CLIENTS; ++client) {
            shared[client]->block_service_marker =
                HIOS_VFS_RPC_EXT4_RECOVERY_REPLAY_PASS_MARKER;
            shared[client]->legacy[5] =
                HIOS_VFS_RPC_EXT4_RUNTIME_MOUNT_READ_PASS_MARKER;
        }
        __asm__ volatile("mfence" ::: "memory");
    }

    for (size_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->legacy[7] = HIOS_VFS_RPC_PRIVATE_STORE_PROBE_MARKER;
        shared[i]->session = UINT64_MAX; /* startup sentinel, replaced by root JOIN */
        shared[i]->peer_session = UINT64_MAX; /* never disclose another client's token */
        shared[i]->page_cookie = i == 0u
            ? UINT64_C(0x564653434c493031)
            : UINT64_C(0x564653434c493032);
        shared[i]->transport_status = (int32_t)HIOS_VFS_RPC_OK;
        __atomic_thread_fence(__ATOMIC_RELEASE);
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_READY_MARKER;
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);

    const uint64_t expected_badges[HIOS_VFS_SERVICE_CLIENTS] = {
        HIOS_VFS_SERVICE_CLIENT_BADGE,
        HIOS_VFS_SERVICE_CLIENT_2_BADGE
    };
    const uint32_t read_only_rights =
        HIOS_VFS_RPC_RIGHT_STAT | HIOS_VFS_RPC_RIGHT_OPEN |
        HIOS_VFS_RPC_RIGHT_READ | HIOS_VFS_RPC_RIGHT_CLOSE |
        HIOS_VFS_RPC_RIGHT_OPENDIR | HIOS_VFS_RPC_RIGHT_READDIR |
        HIOS_VFS_RPC_RIGHT_CLOSEDIR;
    const uint32_t expected_rights[HIOS_VFS_SERVICE_CLIENTS] = {
        read_only_rights,
        ((uint64_t)flags != 0u) ? HIOS_VFS_RPC_RIGHT_ALL : read_only_rights
    };
    if (hios_vfs_service_join_clients(
            sessions, expected_badges, expected_rights) != 0)
        hios_vfs_service_fail(shared[0], -1003);

    for (size_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->legacy[6] = UINT64_C(0x100);
        __asm__ volatile("mfence" ::: "memory");
    }

    uint32_t ready_mask = 0u;
    for (size_t ready_index = 0u;
         ready_index < HIOS_VFS_SERVICE_CLIENTS; ++ready_index) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t ready = seL4_RecvWithMRs(
            HIOS_VFS_SERVICE_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);
        const uint32_t client_index =
            badge == expected_badges[0] ? 0u :
            badge == expected_badges[1] ? 1u : HIOS_VFS_SERVICE_CLIENTS;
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
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->legacy[6] = UINT64_C(0x200);
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
    }
    __asm__ volatile("mfence" ::: "memory");

    uint32_t request_counts[HIOS_VFS_SERVICE_CLIENTS] = {0u, 0u};
    uint32_t done_mask = 0u;
    const uint32_t all_clients_mask =
        (UINT32_C(1) << HIOS_VFS_SERVICE_CLIENTS) - 1u;
    while (done_mask != all_clients_mask) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t request = seL4_RecvWithMRs(
            HIOS_VFS_SERVICE_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);
        const uint32_t client_index =
            badge == expected_badges[0] ? 0u :
            badge == expected_badges[1] ? 1u : HIOS_VFS_SERVICE_CLIENTS;
        if (client_index >= HIOS_VFS_SERVICE_CLIENTS)
            hios_vfs_service_fail(shared[0], -1006);

        hios_vfs_service_session_record_t record;
        if (hios_vfs_service_sessions_query(
                sessions, (uint64_t)badge, &record) !=
                HIOS_VFS_SERVICE_SESSION_OK)
            hios_vfs_service_fail(shared[0], -1008);
        hios_vfs_rpc_shared_page_t *page = record.shared_page;
        /*
         * The private session table and kernel-delivered badge are trusted.
         * page->session/page_cookie live in a client-writable shared frame,
         * so they are not an authentication source and must not be used to
         * authorize a request or crash the service. The RPC policy core checks
         * the request token against the trusted badge-bound session record.
         */
        if (page == NULL)
            hios_vfs_service_fail(shared[0], -1009);

        const seL4_Word label = seL4_MessageInfo_get_label(request);
        if (label == HIOS_VFS_RPC_ENDPOINT_CLIENT_DONE_LABEL) {
            if (seL4_MessageInfo_get_length(request) != 0u ||
                seL4_MessageInfo_get_extraCaps(request) != 0u ||
                (done_mask & (UINT32_C(1) << client_index)) != 0u)
                hios_vfs_service_fail(shared[0], -1012);
            seL4_ReplyWithMRs(seL4_MessageInfo_new(
                HIOS_VFS_RPC_ENDPOINT_CLIENT_DONE_REPLY_LABEL, 0u, 0u, 0u),
                seL4_Null, seL4_Null, seL4_Null, seL4_Null);
            done_mask |= UINT32_C(1) << client_index;
            shared[0]->legacy[6] = UINT64_C(0x500000000) | done_mask;
            shared[1]->legacy[6] = shared[0]->legacy[6];
            __asm__ volatile("mfence" ::: "memory");
            continue;
        }

        if (label != HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL ||
            seL4_MessageInfo_get_length(request) != 0u ||
            seL4_MessageInfo_get_extraCaps(request) != 0u ||
            (done_mask & (UINT32_C(1) << client_index)) != 0u ||
            request_counts[client_index] >=
                HIOS_VFS_RPC_SERVICE_MAX_REQUESTS_PER_CLIENT)
            hios_vfs_service_fail(shared[0], -1013);

        shared[0]->legacy[6] = UINT64_C(0x300000000) |
            ((uint64_t)request_counts[0] << 16) | (uint64_t)request_counts[1];
        shared[1]->legacy[6] = shared[0]->legacy[6];
        __asm__ volatile("mfence" ::: "memory");

        if (hios_vfs_service_sessions_dispatch(
                sessions, (uint64_t)badge) !=
                HIOS_VFS_SERVICE_SESSION_OK)
            hios_vfs_service_fail(shared[0], -1014);
        const hios_vfs_rpc_status_t rpc_status =
            (hios_vfs_rpc_status_t)page->transport_status;
        if (rpc_status > HIOS_VFS_RPC_OK ||
            rpc_status < HIOS_VFS_RPC_STALE_DIRECTORY)
            hios_vfs_service_fail(shared[0], -1015);

        shared[0]->legacy[6] = UINT64_C(0x400000000) |
            ((uint64_t)(request_counts[0] + (client_index == 0u)) << 16) |
            (uint64_t)(request_counts[1] + (client_index == 1u));
        shared[1]->legacy[6] = shared[0]->legacy[6];
        __asm__ volatile("mfence" ::: "memory");
        seL4_ReplyWithMRs(seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL, 0u, 0u, 0u),
            seL4_Null, seL4_Null, seL4_Null, seL4_Null);
        ++request_counts[client_index];
    }

    for (size_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->legacy[HIOS_VFS_RPC_SERVICE_STATUS_LEGACY_SLOT] =
            (uint64_t)(int64_t)HIOS_VFS_RPC_OK;
        __atomic_thread_fence(__ATOMIC_RELEASE);
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_DONE_MARKER;
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);

    uint64_t expected_sessions[HIOS_VFS_SERVICE_CLIENTS] = {0u, 0u};
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        hios_vfs_service_session_record_t record;
        if (hios_vfs_service_sessions_query(
                sessions, expected_badges[i], &record) !=
                HIOS_VFS_SERVICE_SESSION_OK)
            hios_vfs_service_fail(shared[0], -1011);
        expected_sessions[i] = record.session;
    }
    if (hios_vfs_service_revoke_and_stop(
            sessions, mount_id, expected_badges, expected_sessions) != 0)
        hios_vfs_service_fail(shared[0], -1010);
    for (;;) seL4_Yield();
}
