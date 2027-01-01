/* HIOS isolated badge-driven multi-client VFS service. SPDX-License-Identifier: MIT. */
#include <sel4/sel4.h>

#include <string.h>

#include "hios_vfs_rpc_transport.h"
#include "hios_vfs_service.h"
#include "hios_fs_service.h"
#include "hios_vfs_recovery_store.h"
#include "hios_vfs_service_sessions.h"

#ifndef HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED
#define HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED 0
#endif

#define HIOS_VFS_SERVICE_CNODE_RADIX 4u
#define HIOS_VFS_SERVICE_ENDPOINT_SLOT 1u
#define HIOS_VFS_SERVICE_FAULT_ENDPOINT_SLOT HIOS_VFS_RPC_ENDPOINT_FAULT_SLOT
#define HIOS_VFS_SERVICE_FS_ENDPOINT_SLOT 7u
#define HIOS_VFS_SERVICE_FS_SHARED_VADDR ((uintptr_t)0x00723000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_VFS_SERVICE_DYNAMIC_SHARED_VADDR_BASE ((uintptr_t)0x00724000u)
#define HIOS_VFS_SERVICE_CLIENTS HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS
#define HIOS_VFS_SERVICE_PAGE_BYTES 4096u
#define HIOS_VFS_SERVICE_PRIVATE_WORKSPACE_VADDR ((uintptr_t)0x00641000u)
#define HIOS_VFS_SERVICE_PRIVATE_IO_VADDR ((uintptr_t)0x00642000u)
/* This child uses a fixed private IPC mapping; its freestanding image has no TLS. */
#define HIOS_VFS_SERVICE_IPC_VADDR ((uintptr_t)0x007e0000u)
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
    const seL4_Word endpoint_slots =
        ((seL4_Word)1u << HIOS_VFS_SERVICE_ENDPOINT_SLOT) |
        ((seL4_Word)1u << HIOS_VFS_SERVICE_FAULT_ENDPOINT_SLOT) |
        (fs_session != 0u
             ? ((seL4_Word)1u << HIOS_VFS_SERVICE_FS_ENDPOINT_SLOT) : 0u);
    for (seL4_Word slot = 0;
         slot < (1u << HIOS_VFS_SERVICE_CNODE_RADIX); ++slot) {
        const seL4_Uint32 actual =
            seL4_DebugCapIdentify((seL4_CPtr)slot);
        const seL4_Uint32 expected =
            (endpoint_slots & ((seL4_Word)1u << slot)) != 0u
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
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i)
        page_slots[i] = shared[i];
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

static int hios_vfs_service_handle_join(
    hios_vfs_service_session_table_t *sessions,
    seL4_Word caller_badge,
    seL4_MessageInfo_t info,
    seL4_Word mr0, seL4_Word mr1, seL4_Word mr2, seL4_Word mr3,
    uint32_t *page_slot_out)
{
    if (caller_badge != HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE ||
        seL4_MessageInfo_get_label(info) != HIOS_VFS_RPC_ENDPOINT_ROOT_JOIN_LABEL ||
        seL4_MessageInfo_get_extraCaps(info) != 0u ||
        page_slot_out == NULL ||
        seL4_MessageInfo_get_length(info) < 6u) {
        hios_vfs_service_reply_control(
            HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED, 0u, 0u, 0u);
        return -1;
    }

    const uint64_t client_badge = (uint64_t)mr0;
    const uint32_t page_slot = (uint32_t)mr1;
    const uint32_t rights = (uint32_t)mr2;
    const uint64_t mount_id = (uint64_t)mr3;
    seL4_IPCBuffer *ipc =
        (seL4_IPCBuffer *)(uintptr_t)HIOS_VFS_SERVICE_IPC_VADDR;
    const size_t scope_length = (size_t)ipc->msg[4];
    const size_t scope_words =
        (scope_length + sizeof(seL4_Word) - 1u) / sizeof(seL4_Word);
    if (client_badge == 0u ||
        page_slot >= HIOS_VFS_SERVICE_CLIENTS ||
        rights == 0u || (rights & ~HIOS_VFS_RPC_RIGHT_ALL) != 0u ||
        scope_length == 0u ||
        scope_length > HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES ||
        seL4_MessageInfo_get_length(info) !=
            (seL4_Word)(5u + scope_words)) {
        hios_vfs_service_reply_control(
            HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT, 0u, 0u, 0u);
        return -2;
    }

    char scope_path[HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES];
    memset(scope_path, 0, sizeof(scope_path));
    memcpy(scope_path, &ipc->msg[5], scope_length);
    if (scope_path[0] != '/' ||
        memchr(scope_path, '\0', scope_length) != NULL) {
        hios_vfs_service_reply_control(
            HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT, 0u, 0u, 0u);
        return -3;
    }

    hios_vfs_service_join_result_t joined = {0};
    const hios_vfs_service_session_status_t status =
        hios_vfs_service_sessions_join(
            sessions, caller_badge, client_badge, page_slot, rights,
            mount_id, scope_path, scope_length, &joined);
    if (status != HIOS_VFS_SERVICE_SESSION_OK) {
        hios_vfs_service_reply_control((seL4_Word)status, 0u, 0u, 0u);
        return -4;
    }
    *page_slot_out = page_slot;
    hios_vfs_service_reply_join(&joined);
    __asm__ volatile("mfence" ::: "memory");
    return 0;
}

static int hios_vfs_service_handle_revoke(
    hios_vfs_service_session_table_t *sessions,
    seL4_Word caller_badge,
    seL4_MessageInfo_t info,
    seL4_Word mr0, seL4_Word mr1, seL4_Word mr2,
    uint32_t *active_mask, uint32_t *ready_mask, uint32_t *done_mask)
{
    if (active_mask == NULL || ready_mask == NULL || done_mask == NULL ||
        caller_badge != HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE ||
        seL4_MessageInfo_get_label(info) != HIOS_VFS_RPC_ENDPOINT_ROOT_REVOKE_LABEL ||
        seL4_MessageInfo_get_length(info) != 3u ||
        seL4_MessageInfo_get_extraCaps(info) != 0u) {
        hios_vfs_service_reply_control(
            HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED, 0u, 0u, 0u);
        return -1;
    }

    const uint64_t client_badge = (uint64_t)mr0;
    const uint64_t session = (uint64_t)mr1;
    hios_vfs_service_session_record_t record = {0};
    hios_vfs_service_session_status_t status =
        hios_vfs_service_sessions_query(sessions, client_badge, &record);
    if (status != HIOS_VFS_SERVICE_SESSION_OK || record.session != session ||
        record.page_slot >= HIOS_VFS_SERVICE_CLIENTS) {
        hios_vfs_service_reply_control(
            HIOS_VFS_SERVICE_SESSION_STALE, 0u, 0u, 0u);
        return -2;
    }
    const uint32_t bit = UINT32_C(1) << record.page_slot;
    if (mr2 != 1u || (*active_mask & bit) == 0u) {
        hios_vfs_service_reply_control(
            HIOS_VFS_SERVICE_SESSION_NOT_QUIESCED, 0u, 0u, 0u);
        return -3;
    }

    status = hios_vfs_service_sessions_revoke(
        sessions, caller_badge, client_badge, session, 1);
    hios_vfs_service_reply_control((seL4_Word)status, 0u, 0u, 0u);
    if (status != HIOS_VFS_SERVICE_SESSION_OK) return -4;

    *active_mask &= ~bit;
    *ready_mask &= ~bit;
    *done_mask &= ~bit;
    __asm__ volatile("mfence" ::: "memory");
    return 0;
}

__attribute__((noreturn, no_stack_protector, noinline))
void hios_vfs_service_loop(seL4_Word generation, seL4_Word flags)
{
    hios_vfs_rpc_shared_page_t *shared[HIOS_VFS_SERVICE_CLIENTS] = {0};
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        const uintptr_t address = i < 2u
            ? (uintptr_t)HIOS_VFS_SERVICE_SHARED_VADDR +
                i * HIOS_VFS_SERVICE_PAGE_BYTES
            : HIOS_VFS_SERVICE_DYNAMIC_SHARED_VADDR_BASE +
                (i - 2u) * HIOS_VFS_SERVICE_PAGE_BYTES;
        shared[i] = (hios_vfs_rpc_shared_page_t *)address;
        hios_vfs_service_shared_pages[i] = shared[i];
        shared[i]->page_cookie = UINT64_C(0x564653434c493031) + i;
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

    for (size_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->legacy[7] = HIOS_VFS_RPC_PRIVATE_STORE_PROBE_MARKER;
        shared[i]->session = UINT64_MAX;
        shared[i]->peer_session = UINT64_MAX;
        shared[i]->transport_status = (int32_t)HIOS_VFS_RPC_OK;
        if (flags != 0u) {
            shared[i]->block_service_marker =
                HIOS_VFS_RPC_EXT4_RECOVERY_REPLAY_PASS_MARKER;
            shared[i]->legacy[5] =
                HIOS_VFS_RPC_EXT4_RUNTIME_MOUNT_READ_PASS_MARKER;
        }
        __atomic_thread_fence(__ATOMIC_RELEASE);
        shared[i]->reserved = HIOS_VFS_RPC_SERVER_READY_MARKER;
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);

    uint32_t active_mask = 0u;
    uint32_t ready_mask = 0u;
    uint32_t done_mask = 0u;
    uint32_t request_counts[HIOS_VFS_SERVICE_CLIENTS] = {0u};

    /*
     * Persistent, serialized VFS control/data loop. Only the unbadged root
     * endpoint may JOIN, REVOKE or STOP. Client identity is always the badge
     * returned by seL4_RecvWithMRs; no caller-supplied session token grants
     * authority. A revoked page slot can be joined again after root confirms
     * that the previous TCB is quiesced.
     */
    for (;;) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t request = seL4_RecvWithMRs(
            HIOS_VFS_SERVICE_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);
        const seL4_Word label = seL4_MessageInfo_get_label(request);
        const seL4_Word length = seL4_MessageInfo_get_length(request);
        const seL4_Word extra_caps = seL4_MessageInfo_get_extraCaps(request);

        if (badge == HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE) {
            if (label == HIOS_VFS_RPC_ENDPOINT_ROOT_CRASH_LABEL &&
                length == 0u && extra_caps == 0u) {
#if HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED
                *(volatile uint64_t *)(uintptr_t)0x00500000u =
                    UINT64_C(0x5646534352415348);
#endif
                continue;
            }
            if (label == HIOS_VFS_RPC_ENDPOINT_ROOT_JOIN_LABEL) {
                uint32_t page_slot = HIOS_VFS_SERVICE_CLIENTS;
                if (hios_vfs_service_handle_join(
                        sessions, badge, request, mr0, mr1, mr2, mr3,
                        &page_slot) != 0)
                    continue;
                const uint32_t bit = UINT32_C(1) << page_slot;
                if ((active_mask & bit) != 0u)
                    hios_vfs_service_fail(shared[0], -1016);
                active_mask |= bit;
                ready_mask &= ~bit;
                done_mask &= ~bit;
                request_counts[page_slot] = 0u;
                shared[page_slot]->legacy[6] = 0u;
                __asm__ volatile("mfence" ::: "memory");
                continue;
            }
            if (label == HIOS_VFS_RPC_ENDPOINT_ROOT_REVOKE_LABEL) {
                (void)hios_vfs_service_handle_revoke(
                    sessions, badge, request, mr0, mr1, mr2,
                    &active_mask, &ready_mask, &done_mask);
                continue;
            }
            if (label == HIOS_VFS_RPC_ENDPOINT_ROOT_STOP_LABEL &&
                length == 0u && extra_caps == 0u) {
                if (active_mask != 0u) {
                    hios_vfs_service_reply_control(
                        HIOS_VFS_SERVICE_SESSION_CONFLICT, 0u, 0u, 0u);
                    continue;
                }
                const hios_vfs_status_t unmounted =
                    hios_vfs_namespace_unmount(
                        &hios_vfs_service_namespace, mount_id);
                hios_vfs_service_reply_control(
                    unmounted == HIOS_VFS_OK
                        ? HIOS_VFS_SERVICE_SESSION_OK
                        : HIOS_VFS_SERVICE_SESSION_RPC_ERROR,
                    0u, 0u, 0u);
                if (unmounted != HIOS_VFS_OK)
                    hios_vfs_service_fail(shared[0], -1017);
                break;
            }
            hios_vfs_service_reply_control(
                HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT, 0u, 0u, 0u);
            continue;
        }

        hios_vfs_service_session_record_t record = {0};
        if (hios_vfs_service_sessions_query(
                sessions, (uint64_t)badge, &record) !=
                HIOS_VFS_SERVICE_SESSION_OK ||
            record.page_slot >= HIOS_VFS_SERVICE_CLIENTS)
            hios_vfs_service_fail(shared[0], -1008);
        const uint32_t page_slot = record.page_slot;
        const uint32_t bit = UINT32_C(1) << page_slot;
        hios_vfs_rpc_shared_page_t *page = record.shared_page;
        if (page == NULL || (active_mask & bit) == 0u)
            hios_vfs_service_fail(shared[0], -1009);

        if (label == HIOS_VFS_RPC_ENDPOINT_CLIENT_READY_LABEL) {
            if (length != 0u || extra_caps != 0u ||
                (ready_mask & bit) != 0u || (done_mask & bit) != 0u)
                hios_vfs_service_fail(shared[0], -1018);
            ready_mask |= bit;
            page->legacy[6] = UINT64_C(0x200);
            page->reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
            __asm__ volatile("mfence" ::: "memory");
            continue;
        }

        if ((ready_mask & bit) == 0u)
            hios_vfs_service_fail(shared[0], -1019);

        if (label == HIOS_VFS_RPC_ENDPOINT_CLIENT_DONE_LABEL) {
            if (length != 0u || extra_caps != 0u ||
                (done_mask & bit) != 0u)
                hios_vfs_service_fail(shared[0], -1012);
            done_mask |= bit;
            page->transport_status = (int32_t)HIOS_VFS_RPC_OK;
            __atomic_thread_fence(__ATOMIC_RELEASE);
            page->reserved = HIOS_VFS_RPC_SERVER_DONE_MARKER;
            seL4_ReplyWithMRs(seL4_MessageInfo_new(
                HIOS_VFS_RPC_ENDPOINT_CLIENT_DONE_REPLY_LABEL, 0u, 0u, 0u),
                seL4_Null, seL4_Null, seL4_Null, seL4_Null);
            continue;
        }

        if (label != HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL ||
            length != 0u || extra_caps != 0u ||
            (done_mask & bit) != 0u ||
            request_counts[page_slot] >=
                HIOS_VFS_RPC_SERVICE_MAX_REQUESTS_PER_CLIENT)
            hios_vfs_service_fail(shared[0], -1013);

        page->legacy[6] = UINT64_C(0x300000000) |
            (uint64_t)request_counts[page_slot];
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

        page->legacy[6] = UINT64_C(0x400000000) |
            (uint64_t)(request_counts[page_slot] + 1u);
        __asm__ volatile("mfence" ::: "memory");
        seL4_ReplyWithMRs(seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL, 0u, 0u, 0u),
            seL4_Null, seL4_Null, seL4_Null, seL4_Null);
        ++request_counts[page_slot];
    }

    for (size_t i = 0u; i < HIOS_VFS_SERVICE_CLIENTS; ++i) {
        shared[i]->legacy[HIOS_VFS_RPC_SERVICE_STATUS_LEGACY_SLOT] =
            (uint64_t)(int64_t)HIOS_VFS_RPC_OK;
        __atomic_thread_fence(__ATOMIC_RELEASE);
        if (shared[i]->reserved != HIOS_VFS_RPC_SERVER_FAILED_MARKER)
            shared[i]->reserved = HIOS_VFS_RPC_SERVER_DONE_MARKER;
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    for (;;) seL4_Yield();
}
