/*
 * HIOS isolated-child payload — freestanding ELF build artifact.
 *
 * This image is built independently from the root task and loaded into a
 * separate X64 PML4/ASID by the bootstrap test. After its IPC message it
 * intentionally probes the root task's address space; that read must fault.
 *
 * SPDX-License-Identifier: MIT
 */
#include <sel4/sel4.h>
#include <string.h>
#include "hios_supervisor_protocol.h"
#include "hios_supervisor_state.h"
#include "hios_supervisor_ipc.h"
#include "hios_vfs_rpc_transport.h"
#include "hios_vfs_rpc_client.h"
#include "hios_vfs_rpc_sel4_transport.h"
#include "hios_file_manager_snapshot.h"
#include "hios_file_manager_command.h"
#include "hios_display_ipc.h"
#include "hios_vfs_service.h"
#include "hios_fs_service.h"
#include "hios_block_service_tcb.h"

#define HIOS_CHILD_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_CHILD_MESSAGE_LABEL ((seL4_Word)0x48494f53u)
#define HIOS_CHILD_SHARED_MAGIC 0x48494f5356535041ULL
#define HIOS_CHILD_PARENT_PROBE_VADDR ((seL4_Word)0x00400000u)
#define HIOS_CHILD_PARENT_READ_MARKER 0x504152454e545f52ULL

__attribute__((used, section(".rodata")))
const seL4_Word hios_child_rodata_cookie = 0x4348494c44524f31ULL;

__attribute__((used, section(".data")))
volatile seL4_Word hios_child_private_state = 0x5052495641544531ULL;



#define HIOS_SERVICE_CNODE_RADIX 4u
#define HIOS_SERVICE_ROLE_SERVER ((seL4_Word)1)
#define HIOS_SERVICE_ROLE_CLIENT ((seL4_Word)2)
#define HIOS_SERVICE_ROLE_DISPLAY ((seL4_Word)4)
#define HIOS_SERVICE_ROLE_VFS_SERVER ((seL4_Word)5)
#define HIOS_SERVICE_ROLE_BLOCK_SERVER ((seL4_Word)6)
#define HIOS_SERVICE_ROLE_FS_SERVER ((seL4_Word)7)
#define HIOS_SERVICE_REQUEST_LABEL ((seL4_Word)0x48495352u)
#define HIOS_SERVICE_REPLY_LABEL ((seL4_Word)0x48495350u)
#define HIOS_SERVICE_STATUS_LABEL ((seL4_Word)0x48495354u)
#define HIOS_SERVICE_PROTOCOL_VERSION ((seL4_Word)1)
#define HIOS_SERVICE_OP_PING ((seL4_Word)1)
#define HIOS_SERVICE_OP_INVALID ((seL4_Word)0xdead)
#define HIOS_SERVICE_STATUS_OK ((seL4_Word)0)
#define HIOS_SERVICE_STATUS_BAD_MESSAGE ((seL4_Word)1)
#define HIOS_SERVICE_STATUS_BAD_OPERATION ((seL4_Word)2)
#define HIOS_SERVICE_STATUS_STALE_GENERATION ((seL4_Word)3)
#define HIOS_SERVICE_STATUS_BAD_SHARED_DESCRIPTOR ((seL4_Word)4)
#define HIOS_SERVICE_SERVER_BADGE ((seL4_Word)0xa11)
#define HIOS_SERVICE_CLIENT_BADGE ((seL4_Word)0xb22)
#define HIOS_SERVICE_SHARED_MAGIC ((seL4_Word)0x48494f5353484d31ULL)
#define HIOS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_VFS_CLIENT_SHARED_VADDR ((seL4_Word)0x00730000u)
#define HIOS_VFS_CLIENT_PAGE_COOKIE_1 UINT64_C(0x564653434c493031)
#define HIOS_VFS_CLIENT_PAGE_COOKIE_2 UINT64_C(0x564653434c493032)

#define HIOS_SERVICE_PRIVATE_SERVER_VADDR ((seL4_Word)0x00648000u)
#define HIOS_SERVICE_PRIVATE_SERVER_MARKER ((seL4_Word)0x5352565052495631ULL)
#define HIOS_SERVICE_RESULT_XOR ((seL4_Word)0x9e3779b97f4a7c15ULL)
#define HIOS_SERVICE_MONITOR_SLOTS 5
#define HIOS_SERVICE_MODE_NO_PRIVATE_FAULT ((seL4_Word)1u)
#define HIOS_SERVICE_NOTIFICATION_TAG_SHIFT 8u
#define HIOS_SERVICE_NOTIFICATION_CLIENT_BADGE ((seL4_Word)0xc33u)
#define HIOS_SERVICE_STATUS_NOTIFICATION_RECEIVED ((seL4_Word)5u)
#define HIOS_SERVICE_STATUS_NOTIFICATION_BAD_BADGE ((seL4_Word)7u)
#define HIOS_SERVICE_STATUS_RECOVERY_ACCEPTED ((seL4_Word)8u)
#define HIOS_SERVICE_STATUS_FILE_MANAGER_READY ((seL4_Word)9u)
#define HIOS_SERVICE_MODE_RECOVERY_CLIENT ((seL4_Word)2u)
#define HIOS_SERVICE_MODE_VFS_CLIENT ((seL4_Word)4u)

/* Static File Manager objects keep the freestanding child stack bounded. */
static hios_vfs_rpc_client_t hios_file_manager_rpc_client;
static hios_vfs_rpc_sel4_transport_t hios_file_manager_transport;


static int hios_service_validate_cspace(seL4_Word notification_tag,
                                        int expect_vfs_endpoint)
{
    if (notification_tag == 0 || notification_tag == 4u) {
        return -1;
    }
    for (seL4_Word slot = 0; slot < (1u << HIOS_SERVICE_CNODE_RADIX); slot++) {
        const seL4_Uint32 actual = seL4_DebugCapIdentify((seL4_CPtr)slot);
        const seL4_Uint32 expected =
            (slot >= 1 && slot <= 4) ? 4u :
            (slot == 5) ? (seL4_Uint32)notification_tag :
            (slot == 6 && expect_vfs_endpoint != 0) ? 4u : 0u;
        if (actual != expected) {
            return -1;
        }
    }
    return 0;
}

static void hios_service_status_send(seL4_Word role, seL4_Word generation,
                                      seL4_Word status, seL4_Word processed)
{
    seL4_Word mr0 = role;
    seL4_Word mr1 = generation;
    seL4_Word mr2 = status;
    seL4_Word mr3 = processed;
    seL4_SendWithMRs(3, seL4_MessageInfo_new(HIOS_SERVICE_STATUS_LABEL, 0, 0, 4),
                     &mr0, &mr1, &mr2, &mr3);
}

__attribute__((noreturn, no_stack_protector))
static void hios_service_report(seL4_Word role, seL4_Word generation,
                                seL4_Word status, seL4_Word processed)
{
    hios_service_status_send(role, generation, status, processed);
    for (;;) {
        seL4_Yield();
    }
}

static int hios_service_vfs_rpc_client_test(uint64_t expected_page_cookie);
static int hios_service_vfs_rpc_client_done(void);
static void hios_vfs_rpc_debug_marker(const char *marker);
static int hios_file_manager_writer_profile_test(void);




static size_t hios_file_manager_bounded_length(const char *text, size_t capacity)
{
    size_t length = 0u;
    if (text == NULL) return capacity;
    while (length < capacity && text[length] != '\0') ++length;
    return length;
}

static int hios_file_manager_child_path(
    const char *parent, const char *name, size_t name_length,
    char *path_out, size_t path_capacity)
{
    if (parent == NULL || name == NULL || path_out == NULL ||
        path_capacity == 0u || parent[0] != '/' ||
        name_length == 0u || name_length > HIOS_VFS_MAX_NAME_BYTES ||
        (name_length == 1u && name[0] == '.') ||
        (name_length == 2u && name[0] == '.' && name[1] == '.'))
        return -1;
    for (size_t i = 0u; i < name_length; ++i)
        if (name[i] == '/' || name[i] == '\0') return -1;
    const size_t parent_length = hios_file_manager_bounded_length(
        parent, HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES + 1u);
    if (parent_length == 0u ||
        parent_length > HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES)
        return -1;
    const size_t separator = parent_length == 1u ? 0u : 1u;
    if (parent_length + separator + name_length >= path_capacity)
        return -1;
    memcpy(path_out, parent, parent_length);
    size_t cursor = parent_length;
    if (separator != 0u) path_out[cursor++] = '/';
    memcpy(path_out + cursor, name, name_length);
    path_out[cursor + name_length] = '\0';
    return 0;
}

static int hios_file_manager_parent_path(char *path)
{
    if (path == NULL || path[0] != '/') return -1;
    size_t length = hios_file_manager_bounded_length(
        path, HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES + 1u);
    if (length == 0u || length > HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES)
        return -1;
    if (length == 1u) return 0;
    size_t slash = length - 1u;
    while (slash > 0u && path[slash] != '/') --slash;
    if (slash == 0u) {
        path[1] = '\0';
    } else {
        path[slash] = '\0';
    }
    return 0;
}

static int hios_file_manager_snapshot_refresh(
    hios_vfs_rpc_client_t *client,
    hios_file_manager_snapshot_t *snapshot,
    uint32_t app_id, uint64_t instance_id, uint64_t generation,
    const char *current_path)
{
    if (client == NULL || snapshot == NULL || app_id == 0u ||
        instance_id == 0u || generation == 0u || current_path == NULL ||
        current_path[0] != '/')
        return -1;
    const size_t path_length = hios_file_manager_bounded_length(
        current_path, HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES + 1u);
    if (path_length == 0u ||
        path_length > HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES)
        return -1;
    char saved_path[HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES + 1u] = {0};
    memcpy(saved_path, current_path, path_length + 1u);
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->magic = HIOS_FILE_MANAGER_SNAPSHOT_MAGIC;
    snapshot->version = HIOS_FILE_MANAGER_SNAPSHOT_VERSION;
    snapshot->struct_size = (uint32_t)sizeof(*snapshot);
    snapshot->app_id = app_id;
    snapshot->instance_id = instance_id;
    snapshot->generation = generation;
    snapshot->path_length = (uint32_t)path_length;
    memcpy(snapshot->current_path, saved_path, path_length + 1u);

    hios_vfs_rpc_dir_t directory = 0u;
    hios_vfs_node_t directory_node = {0};
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    hios_vfs_rpc_status_t rpc_status = hios_vfs_rpc_client_opendir(
        client, current_path, path_length,
        &directory, &directory_node, &fs_status);
    if (rpc_status != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK ||
        directory_node.type != HIOS_VFS_NODE_DIRECTORY) {
        snapshot->rpc_status = (int32_t)rpc_status;
        snapshot->fs_status = (int32_t)fs_status;
        return -1;
    }

    int enumeration_ok = 1;
    for (;;) {
        hios_vfs_dirent_t entry = {0};
        fs_status = HIOS_VFS_IO_ERROR;
        rpc_status = hios_vfs_rpc_client_readdir(
            client, directory, &entry, &fs_status);
        if (rpc_status != HIOS_VFS_RPC_OK) {
            enumeration_ok = 0;
            break;
        }
        if (fs_status == HIOS_VFS_END_OF_DIRECTORY) break;
        if (fs_status != HIOS_VFS_OK) {
            enumeration_ok = 0;
            break;
        }
        if ((entry.name_length == 1u && entry.name[0] == '.') ||
            (entry.name_length == 2u && entry.name[0] == '.' &&
             entry.name[1] == '.'))
            continue;
        if (entry.name_length == 0u ||
            entry.name_length > HIOS_VFS_MAX_NAME_BYTES ||
            entry.name[entry.name_length] != '\0' ||
            memchr(entry.name, '/', entry.name_length) != NULL ||
            (entry.type != HIOS_VFS_NODE_REGULAR &&
             entry.type != HIOS_VFS_NODE_DIRECTORY)) {
            enumeration_ok = 0;
            break;
        }
        if (snapshot->entry_count == HIOS_FILE_MANAGER_SNAPSHOT_MAX_ENTRIES) {
            snapshot->truncated = 1u;
            break;
        }
        hios_file_manager_snapshot_entry_t *destination =
            &snapshot->entries[snapshot->entry_count];
        destination->name_length = entry.name_length;
        destination->node_type = (uint16_t)entry.type;
        destination->flags = entry.flags;
        destination->size = entry.size;
        memcpy(destination->name, entry.name,
               (size_t)entry.name_length + 1u);
        ++snapshot->entry_count;
    }

    hios_vfs_status_t close_status = HIOS_VFS_IO_ERROR;
    const hios_vfs_rpc_status_t close_rpc =
        hios_vfs_rpc_client_closedir(client, directory, &close_status);
    if (!enumeration_ok ||
        (fs_status != HIOS_VFS_END_OF_DIRECTORY &&
         snapshot->truncated == 0u) ||
        close_rpc != HIOS_VFS_RPC_OK || close_status != HIOS_VFS_OK) {
        snapshot->rpc_status = (int32_t)(
            rpc_status != HIOS_VFS_RPC_OK ? rpc_status : close_rpc);
        snapshot->fs_status = (int32_t)(
            fs_status != HIOS_VFS_END_OF_DIRECTORY &&
            fs_status != HIOS_VFS_OK ? fs_status : close_status);
        return -1;
    }
    snapshot->rpc_status = (int32_t)HIOS_VFS_RPC_OK;
    snapshot->fs_status = (int32_t)HIOS_VFS_OK;
    return 0;
}

static int hios_file_manager_handle_command(
    hios_vfs_rpc_client_t *client,
    volatile hios_file_manager_command_t *mailbox,
    hios_file_manager_snapshot_t *snapshot,
    uint32_t app_id, uint64_t instance_id, uint64_t generation,
    int *exit_requested)
{
    if (client == NULL || mailbox == NULL || snapshot == NULL ||
        exit_requested == NULL)
        return -1;
    *exit_requested = 0;
    const uint32_t opcode = mailbox->opcode;
    const uint32_t selected_index = mailbox->selected_index;
    const uint32_t payload_length = mailbox->payload_length;
    mailbox->bytes_transferred = 0u;
    mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_OK;
    mailbox->fs_status = (int32_t)HIOS_VFS_OK;
    if (mailbox->magic != HIOS_FILE_MANAGER_COMMAND_MAGIC ||
        mailbox->version != HIOS_FILE_MANAGER_COMMAND_VERSION ||
        mailbox->struct_size != sizeof(hios_file_manager_command_t) ||
        mailbox->app_id != app_id ||
        mailbox->instance_id != instance_id ||
        mailbox->generation != generation ||
        payload_length > HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES ||
        opcode < HIOS_FILE_MANAGER_COMMAND_REFRESH ||
        opcode > HIOS_FILE_MANAGER_COMMAND_EXIT) {
        mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_BAD_ENVELOPE;
        mailbox->fs_status = (int32_t)HIOS_VFS_BAD_ARGUMENT;
        return -1;
    }

    if (opcode == HIOS_FILE_MANAGER_COMMAND_EXIT) {
        *exit_requested = 1;
        return 0;
    }

    if (opcode == HIOS_FILE_MANAGER_COMMAND_REFRESH) {
        if (payload_length != 0u) {
            mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
            mailbox->fs_status = (int32_t)HIOS_VFS_BAD_ARGUMENT;
            return -1;
        }
        if (hios_file_manager_snapshot_refresh(
                client, snapshot, app_id, instance_id, generation,
                snapshot->current_path) != 0) {
            mailbox->rpc_status = snapshot->rpc_status;
            mailbox->fs_status = snapshot->fs_status;
            return -1;
        }
        return 0;
    }

    if (opcode == HIOS_FILE_MANAGER_COMMAND_PARENT) {
        if (payload_length != 0u) {
            mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
            mailbox->fs_status = (int32_t)HIOS_VFS_BAD_ARGUMENT;
            return -1;
        }
        char parent[HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES + 1u] = {0};
        memcpy(parent, snapshot->current_path,
               (size_t)snapshot->path_length + 1u);
        if (hios_file_manager_parent_path(parent) != 0) {
            mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
            mailbox->fs_status = (int32_t)HIOS_VFS_INVALID_PATH;
            return -1;
        }
        if (hios_file_manager_snapshot_refresh(
                client, snapshot, app_id, instance_id, generation, parent) != 0) {
            mailbox->rpc_status = snapshot->rpc_status;
            mailbox->fs_status = snapshot->fs_status;
            return -1;
        }
        return 0;
    }

    if (selected_index >= snapshot->entry_count || payload_length != 0u) {
        mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
        mailbox->fs_status = (int32_t)HIOS_VFS_NOT_FOUND;
        return -1;
    }
    const hios_file_manager_snapshot_entry_t *entry =
        &snapshot->entries[selected_index];
    char selected_path[HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES + 1u] = {0};
    if (hios_file_manager_child_path(
            snapshot->current_path, entry->name, entry->name_length,
            selected_path, sizeof(selected_path)) != 0) {
        mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
        mailbox->fs_status = (int32_t)HIOS_VFS_INVALID_PATH;
        return -1;
    }

    if (opcode == HIOS_FILE_MANAGER_COMMAND_ENTER) {
        if (entry->node_type != HIOS_FILE_MANAGER_NODE_DIRECTORY) {
            mailbox->fs_status = (int32_t)HIOS_VFS_NOT_DIRECTORY;
            return 0;
        }
        if (hios_file_manager_snapshot_refresh(
                client, snapshot, app_id, instance_id, generation,
                selected_path) != 0) {
            mailbox->rpc_status = snapshot->rpc_status;
            mailbox->fs_status = snapshot->fs_status;
            return -1;
        }
        return 0;
    }

    if (opcode == HIOS_FILE_MANAGER_COMMAND_READ) {
        if (entry->node_type != HIOS_FILE_MANAGER_NODE_REGULAR) {
            mailbox->fs_status = (int32_t)HIOS_VFS_NOT_REGULAR;
            return 0;
        }
        hios_vfs_rpc_file_t file = 0u;
        hios_vfs_node_t node = {0};
        hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
        hios_vfs_rpc_status_t rpc_status = hios_vfs_rpc_client_open(
            client, selected_path, strlen(selected_path),
            HIOS_VFS_OPEN_READ, &file, &node, &fs_status);
        if (rpc_status != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) {
            mailbox->rpc_status = (int32_t)rpc_status;
            mailbox->fs_status = (int32_t)fs_status;
            return -1;
        }
        uint8_t data[HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES] = {0};
        size_t bytes_read = 0u;
        rpc_status = hios_vfs_rpc_client_read(
            client, file, 0u, data, sizeof(data), &bytes_read, &fs_status);
        hios_vfs_status_t close_status = HIOS_VFS_IO_ERROR;
        const hios_vfs_rpc_status_t close_rpc =
            hios_vfs_rpc_client_close(client, file, &close_status);
        if (rpc_status != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK ||
            close_rpc != HIOS_VFS_RPC_OK || close_status != HIOS_VFS_OK) {
            mailbox->rpc_status = (int32_t)(
                rpc_status != HIOS_VFS_RPC_OK ? rpc_status : close_rpc);
            mailbox->fs_status = (int32_t)(
                fs_status != HIOS_VFS_OK ? fs_status : close_status);
            return -1;
        }
        memcpy((void *)mailbox->payload, data, bytes_read);
        mailbox->payload_length = (uint32_t)bytes_read;
        mailbox->bytes_transferred = (uint32_t)bytes_read;
        return 0;
    }

    mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
    mailbox->fs_status = (int32_t)HIOS_VFS_UNSUPPORTED;
    return -1;
}

/*
 * Real File Manager child entry over its own badge-bound VFS session.
 * The child owns the VFS RPC client/model; only a bounded directory snapshot
 * is copied to the root-mediated desktop page. No display/GOP capability is
 * passed to the application.
 */
static int hios_service_file_manager_app_test(
    uint64_t expected_page_cookie, seL4_Word service_generation)
{
    volatile hios_vfs_rpc_shared_page_t *vfs_page =
        (volatile hios_vfs_rpc_shared_page_t *)(uintptr_t)
            HIOS_VFS_CLIENT_SHARED_VADDR;
    seL4_Word ready = 0u;
    for (seL4_Word wait = 0u; wait < 1000000u; ++wait) {
        __asm__ volatile("mfence" ::: "memory");
        if (vfs_page->reserved == HIOS_VFS_RPC_SERVER_FAILED_MARKER)
            return vfs_page->transport_status != 0
                ? vfs_page->transport_status : -1201;
        if (vfs_page->session != 0u &&
            vfs_page->reserved == HIOS_VFS_RPC_SERVER_READY_MARKER) {
            ready = 1u;
            break;
        }
        seL4_Yield();
    }
    if (ready == 0u || vfs_page->page_cookie != expected_page_cookie ||
        vfs_page->peer_session == 0u ||
        vfs_page->peer_session == vfs_page->session)
        return -1202;

    seL4_SendWithMRs(6, seL4_MessageInfo_new(
        HIOS_VFS_RPC_ENDPOINT_CLIENT_READY_LABEL, 0u, 0u, 0u),
        seL4_Null, seL4_Null, seL4_Null, seL4_Null);
    seL4_Word active = 0u;
    for (seL4_Word wait = 0u; wait < 1000000u; ++wait) {
        __asm__ volatile("mfence" ::: "memory");
        if (vfs_page->reserved == HIOS_VFS_RPC_SERVER_ACTIVE_MARKER) {
            active = 1u;
            break;
        }
        if (vfs_page->reserved == HIOS_VFS_RPC_SERVER_FAILED_MARKER)
            return -1203;
        seL4_Yield();
    }
    if (active == 0u) return -1204;

    const hios_vfs_rpc_status_t bind_status =
        hios_vfs_rpc_sel4_client_init(
            &hios_file_manager_rpc_client,
            &hios_file_manager_transport, 6u, vfs_page);
    if (bind_status != HIOS_VFS_RPC_OK)
        return -1210 - (int)bind_status;

    volatile hios_file_manager_launch_t *launch =
        (volatile hios_file_manager_launch_t *)(uintptr_t)
            (HIOS_SERVICE_SHARED_VADDR + HIOS_FILE_MANAGER_LAUNCH_OFFSET);
    __asm__ volatile("mfence" ::: "memory");
    if (launch->magic != HIOS_FILE_MANAGER_LAUNCH_MAGIC ||
        launch->version != HIOS_FILE_MANAGER_SNAPSHOT_VERSION ||
        launch->app_id == 0u || launch->instance_id == 0u ||
        launch->generation == 0u || service_generation == 0u)
        return -1230;
    const uint32_t file_manager_app_id = launch->app_id;
    const uint64_t file_manager_instance_id = launch->instance_id;
    const uint64_t file_manager_generation = launch->generation;

    /*
     * The snapshot occupies the existing private-to-this-client shared page.
     * Directory entries are streamed directly from VFS into that page, so the
     * child does not need a second full directory cache in its one RW/NX page.
     */
    hios_file_manager_snapshot_t *snapshot =
        (hios_file_manager_snapshot_t *)(uintptr_t)HIOS_SERVICE_SHARED_VADDR;
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->magic = HIOS_FILE_MANAGER_SNAPSHOT_MAGIC;
    snapshot->version = HIOS_FILE_MANAGER_SNAPSHOT_VERSION;
    snapshot->struct_size = (uint32_t)sizeof(*snapshot);
    snapshot->app_id = file_manager_app_id;
    snapshot->instance_id = file_manager_instance_id;
    snapshot->generation = file_manager_generation;
    snapshot->current_path[0] = '/';
    snapshot->current_path[1] = '\0';
    snapshot->path_length = 1u;

    hios_vfs_rpc_dir_t directory = 0u;
    hios_vfs_node_t directory_node = {0};
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    hios_vfs_rpc_status_t rpc_status = hios_vfs_rpc_client_opendir(
        &hios_file_manager_rpc_client, "/", 1u,
        &directory, &directory_node, &fs_status);
    if (rpc_status != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK ||
        directory_node.type != HIOS_VFS_NODE_DIRECTORY)
        return -1220 - (int)fs_status;

    int enumeration_ok = 1;
    for (;;) {
        hios_vfs_dirent_t entry = {0};
        fs_status = HIOS_VFS_IO_ERROR;
        rpc_status = hios_vfs_rpc_client_readdir(
            &hios_file_manager_rpc_client, directory, &entry, &fs_status);
        if (rpc_status != HIOS_VFS_RPC_OK) {
            enumeration_ok = 0;
            break;
        }
        if (fs_status == HIOS_VFS_END_OF_DIRECTORY) break;
        if (fs_status != HIOS_VFS_OK) {
            enumeration_ok = 0;
            break;
        }
        if ((entry.name_length == 1u && entry.name[0] == '.') ||
            (entry.name_length == 2u && entry.name[0] == '.' &&
             entry.name[1] == '.'))
            continue;
        if (entry.name_length == 0u ||
            entry.name_length >= HIOS_FILE_MANAGER_SNAPSHOT_NAME_BYTES ||
            (entry.type != HIOS_VFS_NODE_REGULAR &&
             entry.type != HIOS_VFS_NODE_DIRECTORY)) {
            enumeration_ok = 0;
            break;
        }
        if (snapshot->entry_count == HIOS_FILE_MANAGER_SNAPSHOT_MAX_ENTRIES) {
            snapshot->truncated = 1u;
            break;
        }
        hios_file_manager_snapshot_entry_t *destination =
            &snapshot->entries[snapshot->entry_count];
        destination->name_length = entry.name_length;
        destination->node_type = (uint16_t)entry.type;
        destination->flags = entry.flags;
        destination->size = entry.size;
        memcpy(destination->name, entry.name,
               (size_t)entry.name_length + 1u);
        ++snapshot->entry_count;
    }

    hios_vfs_status_t close_status = HIOS_VFS_IO_ERROR;
    const hios_vfs_rpc_status_t close_rpc = hios_vfs_rpc_client_closedir(
        &hios_file_manager_rpc_client, directory, &close_status);
    if (!enumeration_ok || rpc_status != HIOS_VFS_RPC_OK ||
        (fs_status != HIOS_VFS_END_OF_DIRECTORY &&
         snapshot->truncated == 0u))
        return -1232;
    if (close_rpc != HIOS_VFS_RPC_OK || close_status != HIOS_VFS_OK)
        return -1233;

    snapshot->rpc_status = (int32_t)HIOS_VFS_RPC_OK;
    snapshot->fs_status = (int32_t)HIOS_VFS_OK;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    hios_vfs_rpc_debug_marker("HIOS_FILE_MANAGER_VFS_LIST_PASS entries=");
    hios_vfs_rpc_debug_marker("HIOS_FILE_MANAGER_APP_STARTED isolated_tcb=1 own_vfs_session=1");

    const int writer_profile_status = hios_file_manager_writer_profile_test();
    if (writer_profile_status != 0) return writer_profile_status;

    /* Refresh after the bounded FS-06 writer profile, then expose a
     * generation-bound command mailbox to the root-owned desktop. */
    if (hios_file_manager_snapshot_refresh(
            &hios_file_manager_rpc_client, snapshot,
            file_manager_app_id, file_manager_instance_id,
            file_manager_generation, snapshot->current_path) != 0)
        return -1234;
    volatile hios_file_manager_command_t *mailbox =
        (volatile hios_file_manager_command_t *)(uintptr_t)
            (HIOS_SERVICE_SHARED_VADDR + HIOS_FILE_MANAGER_COMMAND_OFFSET);
    memset((void *)(uintptr_t)mailbox, 0, sizeof(*mailbox));
    mailbox->magic = HIOS_FILE_MANAGER_COMMAND_MAGIC;
    mailbox->version = HIOS_FILE_MANAGER_COMMAND_VERSION;
    mailbox->struct_size = (uint32_t)sizeof(*mailbox);
    mailbox->app_id = file_manager_app_id;
    mailbox->instance_id = file_manager_instance_id;
    mailbox->generation = file_manager_generation;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    hios_vfs_rpc_debug_marker(
        "HIOS_FILE_MANAGER_COMMAND_CHANNEL_READY sequence=0 generation_bound=1");
    hios_service_status_send(
        HIOS_SERVICE_ROLE_SERVER, service_generation,
        HIOS_SERVICE_STATUS_FILE_MANAGER_READY, snapshot->entry_count);

    uint64_t last_completed_sequence = 0u;
    for (;;) {
        const uint64_t request_sequence = __atomic_load_n(
            (const uint64_t *)&mailbox->request_sequence, __ATOMIC_ACQUIRE);
        if (request_sequence == last_completed_sequence) {
            seL4_Yield();
            continue;
        }
        if (request_sequence == 0u ||
            request_sequence <= last_completed_sequence) {
            mailbox->rpc_status = (int32_t)HIOS_VFS_RPC_REPLAY;
            mailbox->fs_status = (int32_t)HIOS_VFS_BAD_ARGUMENT;
            __atomic_store_n((uint64_t *)&mailbox->response_sequence,
                             request_sequence, __ATOMIC_RELEASE);
            continue;
        }
        int exit_requested = 0;
        (void)hios_file_manager_handle_command(
            &hios_file_manager_rpc_client, mailbox, snapshot,
            file_manager_app_id, file_manager_instance_id,
            file_manager_generation, &exit_requested);
        __atomic_store_n((uint64_t *)&mailbox->response_sequence,
                         request_sequence, __ATOMIC_RELEASE);
        last_completed_sequence = request_sequence;
        if (exit_requested != 0) break;
    }

    if (hios_service_vfs_rpc_client_done() != 0)
        return -1240;
    for (seL4_Word wait = 0u; wait < 1000000u; ++wait) {
        __asm__ volatile("mfence" ::: "memory");
        if (vfs_page->reserved == HIOS_VFS_RPC_SERVER_FAILED_MARKER) {
            const int32_t server_status = vfs_page->transport_status;
            return server_status < 0 ? (int)server_status : -1241;
        }
        if (vfs_page->reserved == HIOS_VFS_RPC_SERVER_DONE_MARKER)
            break;
        seL4_Yield();
        if (wait + 1u == 1000000u) return -1242;
    }
    if (hios_vfs_rpc_client_retire(&hios_file_manager_rpc_client) !=
        HIOS_VFS_RPC_OK)
        return -1243;
    hios_vfs_rpc_sel4_client_retire(&hios_file_manager_transport);
    return 0;
}

__attribute__((noreturn, no_stack_protector, noinline))
static void hios_service_server(seL4_Word generation, seL4_Word flags)
{
    const seL4_Word notification_tag = flags >> HIOS_SERVICE_NOTIFICATION_TAG_SHIFT;
    if (hios_service_validate_cspace(
            notification_tag, (flags & HIOS_SERVICE_MODE_VFS_CLIENT) != 0u) != 0) {
        hios_service_report(HIOS_SERVICE_ROLE_SERVER, generation,
                            HIOS_SERVICE_STATUS_BAD_MESSAGE, 0);
    }

    volatile seL4_Word *shared =
        (volatile seL4_Word *)HIOS_SERVICE_SHARED_VADDR;
    if (*(volatile seL4_Word *)HIOS_SERVICE_PRIVATE_SERVER_VADDR !=
        HIOS_SERVICE_PRIVATE_SERVER_MARKER) {
        hios_service_report(HIOS_SERVICE_ROLE_SERVER, generation,
                            HIOS_SERVICE_STATUS_BAD_SHARED_DESCRIPTOR, 0);
    }

    for (seL4_Word processed = 0; processed < 4; processed++) {
        seL4_Word badge = 0;
        seL4_Word version = 0;
        seL4_Word opcode = 0;
        seL4_Word request_id = 0;
        seL4_Word request_generation = 0;
        const seL4_MessageInfo_t request = seL4_RecvWithMRs(
            1, &badge, &version, &opcode, &request_id, &request_generation);

        seL4_Word status = HIOS_SERVICE_STATUS_OK;
        if (seL4_MessageInfo_get_label(request) != HIOS_SERVICE_REQUEST_LABEL ||
            seL4_MessageInfo_get_length(request) != 4 ||
            seL4_MessageInfo_get_extraCaps(request) != 0 ||
            badge != HIOS_SERVICE_CLIENT_BADGE ||
            version != HIOS_SERVICE_PROTOCOL_VERSION) {
            status = HIOS_SERVICE_STATUS_BAD_MESSAGE;
        } else if (request_generation != generation) {
            status = HIOS_SERVICE_STATUS_STALE_GENERATION;
        } else if (opcode != HIOS_SERVICE_OP_PING) {
            status = HIOS_SERVICE_STATUS_BAD_OPERATION;
        } else if (shared[0] != HIOS_SERVICE_SHARED_MAGIC ||
                   shared[1] != request_generation ||
                   shared[2] != request_id) {
            status = HIOS_SERVICE_STATUS_BAD_SHARED_DESCRIPTOR;
        } else {
            shared[4] = shared[3] ^ HIOS_SERVICE_RESULT_XOR;
            shared[5] = request_id;
            shared[6] = generation;
        }

        seL4_Word mr0 = HIOS_SERVICE_PROTOCOL_VERSION;
        seL4_Word mr1 = request_id;
        seL4_Word mr2 = request_generation;
        seL4_Word mr3 = status;
        seL4_SendWithMRs(2, seL4_MessageInfo_new(HIOS_SERVICE_REPLY_LABEL, 0, 0, 4),
                         &mr0, &mr1, &mr2, &mr3);
    }

    const int vfs_client_result =
        hios_service_file_manager_app_test(
            HIOS_VFS_CLIENT_PAGE_COOKIE_2, generation);
    if (vfs_client_result != 0) {
        const seL4_Word diagnostic = vfs_client_result < 0
            ? (seL4_Word)(-vfs_client_result) : 0u;
        hios_service_report(HIOS_SERVICE_ROLE_SERVER, generation,
                            HIOS_SERVICE_STATUS_BAD_MESSAGE, diagnostic);
    }

    seL4_Word notification_badge = 0;
    seL4_Word notification_mr0 = 0, notification_mr1 = 0;
    seL4_Word notification_mr2 = 0, notification_mr3 = 0;
    const seL4_MessageInfo_t notification_info = seL4_RecvWithMRs(
        5, &notification_badge, &notification_mr0, &notification_mr1,
        &notification_mr2, &notification_mr3);
    (void)notification_info;
    (void)notification_mr0;
    (void)notification_mr1;
    (void)notification_mr2;
    (void)notification_mr3;
    if (notification_badge != HIOS_SERVICE_NOTIFICATION_CLIENT_BADGE) {
        hios_service_report(HIOS_SERVICE_ROLE_SERVER, generation,
                            HIOS_SERVICE_STATUS_NOTIFICATION_BAD_BADGE,
                            notification_badge);
    }
    hios_service_status_send(HIOS_SERVICE_ROLE_SERVER, generation,
                             HIOS_SERVICE_STATUS_NOTIFICATION_RECEIVED, 4);

    /* Keep generation-1 server alive. It accepts exactly one replacement-client
     * request before returning to its resident idle loop. */
    seL4_Word recovery_badge = 0;
    seL4_Word recovery_version = 0, recovery_opcode = 0;
    seL4_Word recovery_request_id = 0, recovery_generation = 0;
    const seL4_MessageInfo_t recovery_request = seL4_RecvWithMRs(
        1, &recovery_badge, &recovery_version, &recovery_opcode,
        &recovery_request_id, &recovery_generation);
    seL4_Word recovery_status = HIOS_SERVICE_STATUS_OK;
    if (seL4_MessageInfo_get_label(recovery_request) != HIOS_SERVICE_REQUEST_LABEL ||
        seL4_MessageInfo_get_length(recovery_request) != 4 ||
        seL4_MessageInfo_get_extraCaps(recovery_request) != 0 ||
        recovery_badge != HIOS_SERVICE_CLIENT_BADGE ||
        recovery_version != HIOS_SERVICE_PROTOCOL_VERSION) {
        recovery_status = HIOS_SERVICE_STATUS_BAD_MESSAGE;
    } else if (recovery_generation != generation) {
        recovery_status = HIOS_SERVICE_STATUS_STALE_GENERATION;
    } else if (recovery_opcode != HIOS_SERVICE_OP_PING ||
               recovery_request_id != 5) {
        recovery_status = HIOS_SERVICE_STATUS_BAD_OPERATION;
    } else if (shared[0] != HIOS_SERVICE_SHARED_MAGIC ||
               shared[1] != generation ||
               shared[2] != recovery_request_id) {
        recovery_status = HIOS_SERVICE_STATUS_BAD_SHARED_DESCRIPTOR;
    } else {
        shared[4] = shared[3] ^ HIOS_SERVICE_RESULT_XOR;
        shared[5] = recovery_request_id;
        shared[6] = generation;
    }

    seL4_Word reply_mr0 = HIOS_SERVICE_PROTOCOL_VERSION;
    seL4_Word reply_mr1 = recovery_request_id;
    seL4_Word reply_mr2 = recovery_generation;
    seL4_Word reply_mr3 = recovery_status;
    seL4_SendWithMRs(2, seL4_MessageInfo_new(HIOS_SERVICE_REPLY_LABEL, 0, 0, 4),
                     &reply_mr0, &reply_mr1, &reply_mr2, &reply_mr3);
    if (recovery_status != HIOS_SERVICE_STATUS_OK) {
        hios_service_report(HIOS_SERVICE_ROLE_SERVER, generation,
                            recovery_status, 4);
    }
    hios_service_status_send(HIOS_SERVICE_ROLE_SERVER, generation,
                             HIOS_SERVICE_STATUS_RECOVERY_ACCEPTED, 5);
    for (;;) {
        seL4_Yield();
    }
}

__attribute__((noinline)) static int hios_vfs_rpc_client_data_call(
    hios_vfs_rpc_shared_page_t *shared, uint64_t sequence,
    hios_vfs_rpc_opcode_t opcode, const char *path, size_t path_length,
    uint64_t file, uint32_t open_mode,
    const void *data, uint32_t data_length,
    hios_vfs_rpc_status_t expected_transport)
{
    if (shared == NULL || path_length > HIOS_VFS_MAX_PATH_BYTES ||
        data_length > HIOS_VFS_RPC_MAX_WRITE_BYTES ||
        (path == NULL && path_length != 0u) ||
        (data == NULL && data_length != 0u))
        return -320;
    hios_vfs_rpc_request_t *request = &shared->request;
    memset(request, 0, sizeof(*request));
    request->magic = HIOS_VFS_RPC_MAGIC;
    request->version = HIOS_VFS_RPC_VERSION;
    request->opcode = (uint32_t)opcode;
    request->sequence = sequence;
    request->session = shared->session;
    request->file = file;
    request->open_mode = open_mode;
    request->path_length = path_length;
    request->data_length = data_length;
    if (path_length != 0u)
        memcpy(request->path, path, path_length);
    if (data_length != 0u)
        memcpy(request->data, data, data_length);
    shared->transport_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
    __asm__ volatile("mfence" ::: "memory");
    shared->legacy[5] = UINT64_C(0x100000000) | sequence;
    __asm__ volatile("mfence" ::: "memory");
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        6, seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL, 0, 0, 0),
        seL4_Null, seL4_Null, seL4_Null, seL4_Null);
    shared->legacy[5] = UINT64_C(0x200000000) | sequence;
    __asm__ volatile("mfence" ::: "memory");
    if (seL4_MessageInfo_get_label(reply) != HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL ||
        seL4_MessageInfo_get_length(reply) != 0u ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u ||
        shared->transport_status != (int32_t)expected_transport ||
        shared->response.magic != HIOS_VFS_RPC_MAGIC ||
        shared->response.version != HIOS_VFS_RPC_VERSION ||
        shared->response.sequence != sequence)
        return -321;
    return 0;
}

static void hios_vfs_rpc_debug_marker(const char *text)
{
    if (text == NULL) return;
    while (*text != '\0') seL4_DebugPutChar(*text++);
    seL4_DebugPutChar('\n');
}

static int hios_file_manager_writer_profile_test(void)
{
    static const char created[] = "create-data";
    static const char written[] = "write-data";
    static const char appended[] = "!";
    static const char fs_path[] = "/fs06.txt";
    static const char renamed_path[] = "/fs06-renamed.txt";
    static const char directory_path[] = "/fs06-dir";
    hios_vfs_status_t status = HIOS_VFS_IO_ERROR;
    hios_vfs_node_t node = {0};
    hios_vfs_rpc_file_t file = 0u;
    uint64_t new_size = 0u;

    hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_create(
        &hios_file_manager_rpc_client, fs_path, sizeof(fs_path) - 1u,
        created, sizeof(created) - 1u, &status);
    if (rpc != HIOS_VFS_RPC_OK) return -1250 - (int)rpc;
    if (status == HIOS_VFS_PERMISSION_DENIED) {
        hios_vfs_rpc_debug_marker(
            "HIOS_VFS_READ_ONLY_CLIENT_CREATE_DENIED_PASS");
        return 0;
    }
    if (status != HIOS_VFS_OK) return -1251 - (int)status;

    rpc = hios_vfs_rpc_client_open(
        &hios_file_manager_rpc_client, fs_path, sizeof(fs_path) - 1u,
        HIOS_VFS_OPEN_WRITE, &file, &node, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK || file == 0u)
        return -1252 - (int)rpc;
    rpc = hios_vfs_rpc_client_write(
        &hios_file_manager_rpc_client, file,
        written, sizeof(written) - 1u, &new_size, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK ||
        new_size != sizeof(written) - 1u)
        return -1253 - (int)rpc;
    rpc = hios_vfs_rpc_client_append(
        &hios_file_manager_rpc_client, file,
        appended, sizeof(appended) - 1u, &new_size, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK ||
        new_size != sizeof(written))
        return -1254 - (int)rpc;
    rpc = hios_vfs_rpc_client_close(
        &hios_file_manager_rpc_client, file, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1255 - (int)rpc;

    rpc = hios_vfs_rpc_client_truncate(
        &hios_file_manager_rpc_client, fs_path, sizeof(fs_path) - 1u,
        sizeof(written) - 1u, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1256 - (int)rpc;
    rpc = hios_vfs_rpc_client_rename(
        &hios_file_manager_rpc_client,
        fs_path, sizeof(fs_path) - 1u,
        renamed_path, sizeof(renamed_path) - 1u, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1257 - (int)rpc;
    rpc = hios_vfs_rpc_client_sync(&hios_file_manager_rpc_client, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1258 - (int)rpc;

    rpc = hios_vfs_rpc_client_open(
        &hios_file_manager_rpc_client,
        renamed_path, sizeof(renamed_path) - 1u,
        HIOS_VFS_OPEN_READ, &file, &node, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK || file == 0u)
        return -1259 - (int)rpc;
    uint8_t readback[sizeof(written)] = {0};
    size_t bytes_read = 0u;
    rpc = hios_vfs_rpc_client_read(
        &hios_file_manager_rpc_client, file, 0u,
        readback, sizeof(readback), &bytes_read, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK ||
        bytes_read != sizeof(written) - 1u ||
        memcmp(readback, written, sizeof(written) - 1u) != 0)
        return -1260 - (int)rpc;
    rpc = hios_vfs_rpc_client_close(
        &hios_file_manager_rpc_client, file, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1261 - (int)rpc;

    hios_vfs_rpc_debug_marker(
        "HIOS_FS06_RUNTIME_CREATE_WRITE_READ_SYNC_REMOUNT_PASS");
    rpc = hios_vfs_rpc_client_unlink(
        &hios_file_manager_rpc_client,
        renamed_path, sizeof(renamed_path) - 1u, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1262 - (int)rpc;
    rpc = hios_vfs_rpc_client_mkdir(
        &hios_file_manager_rpc_client,
        directory_path, sizeof(directory_path) - 1u, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1263 - (int)rpc;
    rpc = hios_vfs_rpc_client_rmdir(
        &hios_file_manager_rpc_client,
        directory_path, sizeof(directory_path) - 1u, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1264 - (int)rpc;
    rpc = hios_vfs_rpc_client_sync(&hios_file_manager_rpc_client, &status);
    if (rpc != HIOS_VFS_RPC_OK || status != HIOS_VFS_OK)
        return -1265 - (int)rpc;
    hios_vfs_rpc_debug_marker(
        "HIOS_FS06_RUNTIME_MUTATION_MATRIX_PASS create=1 write=1 append=1 truncate=1 rename=1 unlink=1 mkdir=1 rmdir=1 sync=2");
    return 0;
}

__attribute__((noinline)) static int hios_vfs_rpc_client_call(
    hios_vfs_rpc_shared_page_t *shared, uint64_t sequence,
    hios_vfs_rpc_opcode_t opcode, const char *path, size_t path_length,
    uint64_t file, uint64_t offset, uint32_t data_length,
    hios_vfs_rpc_status_t expected_transport)
{
    hios_vfs_rpc_request_t *request = &shared->request;
    memset(request, 0, sizeof(*request));
    request->magic = HIOS_VFS_RPC_MAGIC;
    request->version = HIOS_VFS_RPC_VERSION;
    request->opcode = (uint32_t)opcode;
    request->sequence = sequence;
    request->session = shared->session;
    request->file = file;
    request->offset = offset;
    request->path_length = (uint32_t)path_length;
    request->data_length = data_length;
    request->reserved = 0u;
    if (opcode == HIOS_VFS_RPC_OP_OPEN)
        request->open_mode = HIOS_VFS_OPEN_READ;
    for (size_t i = 0; i < path_length; ++i)
        request->path[i] = (uint8_t)path[i];

    shared->transport_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
    __asm__ volatile("mfence" ::: "memory");
    /*
     * Call stores a one-shot reply capability in the root task. The server
     * replies through that kernel capability, avoiding a second blocking
     * endpoint send/receive pair.
     */
    shared->legacy[5] = UINT64_C(0x100000000) | sequence;
    __asm__ volatile("mfence" ::: "memory");
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        6, seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL, 0, 0, 0),
        seL4_Null, seL4_Null, seL4_Null, seL4_Null);
    shared->legacy[5] = UINT64_C(0x200000000) | sequence;
    __asm__ volatile("mfence" ::: "memory");
    if (seL4_MessageInfo_get_label(reply) != HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL)
        return -301;
    if (seL4_MessageInfo_get_length(reply) != 0 ||
        seL4_MessageInfo_get_extraCaps(reply) != 0)
        return -302;
    if (shared->transport_status != (int32_t)expected_transport)
        return -303;
    if (shared->response.magic != HIOS_VFS_RPC_MAGIC)
        return -304;
    if (shared->response.version != HIOS_VFS_RPC_VERSION)
        return -305;
    if (shared->response.sequence != sequence)
        return -306;
    return 0;
}

static int hios_vfs_rpc_client_rename_call(
    hios_vfs_rpc_shared_page_t *shared, uint64_t sequence,
    const char *old_path, const char *new_path,
    hios_vfs_rpc_status_t expected_transport)
{
    if (shared == NULL || old_path == NULL || new_path == NULL)
        return -307;
    const size_t old_length = strlen(old_path);
    const size_t new_length = strlen(new_path);
    if (old_length == 0u || new_length == 0u ||
        old_length > HIOS_VFS_MAX_PATH_BYTES ||
        new_length > HIOS_VFS_MAX_PATH_BYTES)
        return -308;

    hios_vfs_rpc_request_t *request = &shared->request;
    memset(request, 0, sizeof(*request));
    request->magic = HIOS_VFS_RPC_MAGIC;
    request->version = HIOS_VFS_RPC_VERSION;
    request->opcode = HIOS_VFS_RPC_OP_RENAME;
    request->sequence = sequence;
    request->session = shared->session;
    request->path_length = (uint32_t)old_length;
    request->path2_length = (uint32_t)new_length;
    memcpy(request->path, old_path, old_length);
    memcpy(request->path2, new_path, new_length);
    shared->transport_status = (int32_t)HIOS_VFS_RPC_BAD_ARGUMENT;
    __asm__ volatile("mfence" ::: "memory");
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        6, seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL, 0, 0, 0),
        seL4_Null, seL4_Null, seL4_Null, seL4_Null);
    __asm__ volatile("mfence" ::: "memory");
    if (seL4_MessageInfo_get_label(reply) != HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL ||
        seL4_MessageInfo_get_length(reply) != 0u ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u ||
        shared->transport_status != (int32_t)expected_transport ||
        shared->response.magic != HIOS_VFS_RPC_MAGIC ||
        shared->response.version != HIOS_VFS_RPC_VERSION ||
        shared->response.sequence != sequence)
        return -309;
    return 0;
}


static int hios_service_vfs_rpc_client_done(void)
{
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        6, seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_CLIENT_DONE_LABEL, 0u, 0u, 0u),
        seL4_Null, seL4_Null, seL4_Null, seL4_Null);
    if (seL4_MessageInfo_get_label(reply) !=
            HIOS_VFS_RPC_ENDPOINT_CLIENT_DONE_REPLY_LABEL ||
        seL4_MessageInfo_get_length(reply) != 0u ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u)
        return -1;
    return 0;
}

__attribute__((noinline)) static int hios_service_vfs_rpc_client_test(
    uint64_t expected_page_cookie)
{
    static const char expected[] = "hello world!";
    hios_vfs_rpc_shared_page_t *shared =
        (hios_vfs_rpc_shared_page_t *)(uintptr_t)HIOS_VFS_CLIENT_SHARED_VADDR;
    seL4_Word ready = 0;
    for (seL4_Word wait = 0; wait < 1000000u; ++wait) {
        __asm__ volatile("mfence" ::: "memory");
        if (shared->reserved == HIOS_VFS_RPC_SERVER_FAILED_MARKER)
            return shared->transport_status != 0
                ? shared->transport_status : -1101;
        if (shared->session != 0u &&
            shared->reserved == HIOS_VFS_RPC_SERVER_READY_MARKER) {
            ready = 1u;
            break;
        }
        seL4_Yield();
    }
    if (ready == 0u) return -1100;
    if (shared->page_cookie != expected_page_cookie ||
        shared->peer_session == 0u ||
        shared->peer_session == shared->session)
        return -1104;
    seL4_SendWithMRs(6, seL4_MessageInfo_new(
        HIOS_VFS_RPC_ENDPOINT_CLIENT_READY_LABEL, 0, 0, 0),
        seL4_Null, seL4_Null, seL4_Null, seL4_Null);
    uint32_t active_polls = 0u;
    for (; active_polls < 1000000u; ++active_polls) {
        if (shared->reserved == HIOS_VFS_RPC_SERVER_ACTIVE_MARKER)
            break;
        if (shared->reserved == HIOS_VFS_RPC_SERVER_FAILED_MARKER)
            return -1105;
        seL4_Yield();
    }
    if (shared->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER)
        return -1106;

    if (hios_vfs_rpc_client_call(shared, 1u, HIOS_VFS_RPC_OP_STAT,
            "/hello.txt", 10u, 0u, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
        shared->response.status != HIOS_VFS_OK ||
        shared->response.node_type != HIOS_VFS_NODE_REGULAR ||
        shared->response.size != sizeof(expected) - 1u)
        return -200;

    if (hios_vfs_rpc_client_call(shared, 2u, HIOS_VFS_RPC_OP_OPEN,
            "/hello.txt", 10u, 0u, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
        shared->response.status != HIOS_VFS_OK ||
        shared->response.file == 0u)
        return -201;
    const uint64_t file = shared->response.file;

    if (hios_vfs_rpc_client_call(shared, 3u, HIOS_VFS_RPC_OP_READ,
            NULL, 0u, file, 0u, (uint32_t)(sizeof(expected) - 1u),
            HIOS_VFS_RPC_OK) != 0 ||
        shared->response.status != HIOS_VFS_OK ||
        shared->response.data_length != sizeof(expected) - 1u)
        return -202;
    for (size_t i = 0; i < sizeof(expected) - 1u; ++i)
        if (shared->response.data[i] != (uint8_t)expected[i]) return -203;

    if (hios_vfs_rpc_client_call(shared, 4u, HIOS_VFS_RPC_OP_CLOSE,
            NULL, 0u, file, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
        shared->response.status != HIOS_VFS_OK)
        return -204;

    if (expected_page_cookie == HIOS_VFS_CLIENT_PAGE_COOKIE_2) {
        static const char created[] = "create-data";
        static const char written[] = "write-data";
        static const char appended[] = "!";
        static const char fs_path[] = "/fs06.txt";
        static const char renamed_path[] = "/fs06-renamed.txt";
        static const char directory_path[] = "/fs06-dir";

        /*
         * Do not infer authority from the diagnostic recovery marker. Probe
         * CREATE on this badge-bound session: an authorized client receives
         * HIOS_VFS_OK; a client attached to the read-only fixture receives
         * HIOS_VFS_PERMISSION_DENIED and must continue the read-only path.
         * This client routine is used in both the standalone VFS and full
         * Block/FS integration experiments.
         */
        const int create_transport = hios_vfs_rpc_client_data_call(
            shared, 5u, HIOS_VFS_RPC_OP_CREATE,
            fs_path, sizeof(fs_path) - 1u, 0u, 0u,
            created, sizeof(created) - 1u, HIOS_VFS_RPC_OK);
        if (create_transport != 0) return -220;

        if (shared->response.status == HIOS_VFS_PERMISSION_DENIED) {
            hios_vfs_rpc_debug_marker(
                "HIOS_VFS_READ_ONLY_CLIENT_CREATE_DENIED_PASS");
            for (uint64_t sequence = 6u; sequence <= 19u; ++sequence) {
                if (hios_vfs_rpc_client_call(
                        shared, sequence, HIOS_VFS_RPC_OP_STAT,
                        "/hello.txt", 10u, 0u, 0u, 0u,
                        HIOS_VFS_RPC_OK) != 0 ||
                    shared->response.status != HIOS_VFS_OK ||
                    shared->response.node_type != HIOS_VFS_NODE_REGULAR ||
                    shared->response.size != sizeof(expected) - 1u)
                    return -229;
            }
        } else if (shared->response.status == HIOS_VFS_OK) {
            if (shared->response.size != sizeof(created) - 1u)
                return -220;

        if (hios_vfs_rpc_client_data_call(
                shared, 6u, HIOS_VFS_RPC_OP_OPEN,
                fs_path, sizeof(fs_path) - 1u, 0u, HIOS_VFS_OPEN_WRITE,
                NULL, 0u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK ||
            shared->response.file == 0u)
            return -221;
        const uint64_t write_file = shared->response.file;

        if (hios_vfs_rpc_client_data_call(
                shared, 7u, HIOS_VFS_RPC_OP_WRITE,
                NULL, 0u, write_file, 0u,
                written, sizeof(written) - 1u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK ||
            shared->response.size != sizeof(written) - 1u)
            return -222;

        if (hios_vfs_rpc_client_data_call(
                shared, 8u, HIOS_VFS_RPC_OP_APPEND,
                NULL, 0u, write_file, 0u,
                appended, sizeof(appended) - 1u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK ||
            shared->response.size != sizeof(written))
            return -223;

        if (hios_vfs_rpc_client_call(shared, 9u, HIOS_VFS_RPC_OP_CLOSE,
                NULL, 0u, write_file, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK)
            return -224;

        if (hios_vfs_rpc_client_call(shared, 10u, HIOS_VFS_RPC_OP_TRUNCATE,
                fs_path, sizeof(fs_path) - 1u, 0u,
                sizeof(written) - 1u, 0u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK ||
            shared->response.size != sizeof(written) - 1u)
            return -225;

        if (hios_vfs_rpc_client_rename_call(
                shared, 11u, fs_path, renamed_path,
                HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK)
            return -226;

        if (hios_vfs_rpc_client_data_call(
                shared, 12u, HIOS_VFS_RPC_OP_SYNC,
                NULL, 0u, 0u, 0u, NULL, 0u,
                HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK)
            return -227;

        if (hios_vfs_rpc_client_call(shared, 13u, HIOS_VFS_RPC_OP_OPEN,
                renamed_path, sizeof(renamed_path) - 1u,
                0u, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK ||
            shared->response.file == 0u)
            return -228;
        const uint64_t read_file = shared->response.file;

        if (hios_vfs_rpc_client_call(shared, 14u, HIOS_VFS_RPC_OP_READ,
                NULL, 0u, read_file, 0u,
                (uint32_t)(sizeof(written) - 1u),
                HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK ||
            shared->response.data_length != sizeof(written) - 1u)
            return -229;
        for (size_t i = 0u; i < sizeof(written) - 1u; ++i)
            if (shared->response.data[i] != (uint8_t)written[i])
                return -230;

        if (hios_vfs_rpc_client_call(shared, 15u, HIOS_VFS_RPC_OP_CLOSE,
                NULL, 0u, read_file, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK)
            return -231;

        hios_vfs_rpc_debug_marker(
            "HIOS_FS06_RUNTIME_CREATE_WRITE_READ_SYNC_REMOUNT_PASS");

        if (hios_vfs_rpc_client_call(shared, 16u, HIOS_VFS_RPC_OP_UNLINK,
                renamed_path, sizeof(renamed_path) - 1u,
                0u, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK)
            return -232;

        if (hios_vfs_rpc_client_call(shared, 17u, HIOS_VFS_RPC_OP_MKDIR,
                directory_path, sizeof(directory_path) - 1u,
                0u, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK)
            return -233;

        if (hios_vfs_rpc_client_call(shared, 18u, HIOS_VFS_RPC_OP_RMDIR,
                directory_path, sizeof(directory_path) - 1u,
                0u, 0u, 0u, HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK)
            return -234;

        if (hios_vfs_rpc_client_data_call(
                shared, 19u, HIOS_VFS_RPC_OP_SYNC,
                NULL, 0u, 0u, 0u, NULL, 0u,
                HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_OK)
            return -235;

        hios_vfs_rpc_debug_marker(
            "HIOS_FS06_RUNTIME_MUTATION_MATRIX_PASS create=1 write=1 append=1 truncate=1 rename=1 unlink=1 mkdir=1 rmdir=1 sync=2");
        } else {
            const int32_t create_status = shared->response.status;
            const int32_t create_status_magnitude = create_status < 0
                ? -create_status : create_status;
            return -2400 - create_status_magnitude;
        }
    } else {
        static const char denied_data[] = "not allowed";
        if (hios_vfs_rpc_client_data_call(
                shared, 5u, HIOS_VFS_RPC_OP_CREATE,
                "/read-only-denied.txt", 21u, 0u, 0u,
                denied_data, sizeof(denied_data) - 1u,
                HIOS_VFS_RPC_OK) != 0 ||
            shared->response.status != HIOS_VFS_PERMISSION_DENIED)
            return -228;
        hios_vfs_rpc_debug_marker("HIOS_VFS_READ_ONLY_CLIENT_CREATE_DENIED_PASS");

        for (uint64_t sequence = 6u; sequence <= 19u; ++sequence) {
            if (hios_vfs_rpc_client_call(
                    shared, sequence, HIOS_VFS_RPC_OP_STAT,
                    "/hello.txt", 10u, 0u, 0u, 0u,
                    HIOS_VFS_RPC_OK) != 0 ||
                shared->response.status != HIOS_VFS_OK ||
                shared->response.node_type != HIOS_VFS_NODE_REGULAR ||
                shared->response.size != sizeof(expected) - 1u)
                return -229;
        }
    }

    /* The twentieth request must reject the duplicate sequence. */
    const int replay_transport = hios_vfs_rpc_client_call(
        shared, 19u, HIOS_VFS_RPC_OP_STAT, "/hello.txt", 10u,
        0u, 0u, 0u, HIOS_VFS_RPC_REPLAY);
    if (replay_transport != 0) return replay_transport;
    if (shared->response.status != HIOS_VFS_STALE_HANDLE)
        return -236;

    /* A valid peer session token must not authorize this caller's badge. */
    const uint64_t own_session = shared->session;
    shared->session = shared->peer_session;
    const int cross_client = hios_vfs_rpc_client_call(
        shared, 21u, HIOS_VFS_RPC_OP_STAT, "/hello.txt", 10u,
        0u, 0u, 0u, HIOS_VFS_RPC_UNAUTHORIZED);
    shared->session = own_session;
    if (cross_client != 0 ||
        shared->response.status != HIOS_VFS_PERMISSION_DENIED)
        return -212;

    if (hios_service_vfs_rpc_client_done() != 0)
        return -1107;

    /* The isolated server publishes DONE only after both VFS clients finish. */
    for (seL4_Word wait = 0; wait < 1000000u; ++wait) {
        __asm__ volatile("mfence" ::: "memory");
        if (shared->reserved == HIOS_VFS_RPC_SERVER_FAILED_MARKER) {
            const int64_t service_status = (int64_t)shared->legacy[HIOS_VFS_RPC_SERVICE_STATUS_LEGACY_SLOT];
            return service_status < 0 ? (int)service_status : -1102;
        }
        if (shared->reserved == HIOS_VFS_RPC_SERVER_DONE_MARKER)
            return 0;
        seL4_Yield();
    }
    return -1103;
    return 0;
}


__attribute__((noreturn, no_stack_protector, noinline))
static void hios_service_client(seL4_Word generation, seL4_Word flags)
{
    const seL4_Word notification_tag = flags >> HIOS_SERVICE_NOTIFICATION_TAG_SHIFT;
    const int expect_vfs_endpoint =
        (flags & HIOS_SERVICE_MODE_RECOVERY_CLIENT) == 0;
    if (hios_service_validate_cspace(notification_tag,
                                      expect_vfs_endpoint) != 0) {
        hios_service_report(HIOS_SERVICE_ROLE_CLIENT, generation,
                            HIOS_SERVICE_STATUS_BAD_MESSAGE, 0);
    }

    volatile seL4_Word *shared =
        (volatile seL4_Word *)HIOS_SERVICE_SHARED_VADDR;
    if ((flags & HIOS_SERVICE_MODE_RECOVERY_CLIENT) != 0) {
        if (generation < 2) {
            hios_service_report(HIOS_SERVICE_ROLE_CLIENT, generation,
                                HIOS_SERVICE_STATUS_STALE_GENERATION, 0);
        }
        const seL4_Word server_generation = generation - 1;
        const seL4_Word request_id = 5;
        const seL4_Word input = (seL4_Word)0x13570005u;
        shared[0] = HIOS_SERVICE_SHARED_MAGIC;
        shared[1] = server_generation;
        shared[2] = request_id;
        shared[3] = input;
        shared[4] = (seL4_Word)0xd00d0005u;

        seL4_Word request_mr0 = HIOS_SERVICE_PROTOCOL_VERSION;
        seL4_Word request_mr1 = HIOS_SERVICE_OP_PING;
        seL4_Word request_mr2 = request_id;
        seL4_Word request_mr3 = server_generation;
        seL4_SendWithMRs(1, seL4_MessageInfo_new(HIOS_SERVICE_REQUEST_LABEL, 0, 0, 4),
                         &request_mr0, &request_mr1, &request_mr2, &request_mr3);

        seL4_Word badge = 0, reply_version = 0, reply_id = 0;
        seL4_Word reply_generation = 0, reply_status = 0;
        const seL4_MessageInfo_t reply = seL4_RecvWithMRs(
            2, &badge, &reply_version, &reply_id, &reply_generation, &reply_status);
        const seL4_Word expected_result = input ^ HIOS_SERVICE_RESULT_XOR;
        if (seL4_MessageInfo_get_label(reply) != HIOS_SERVICE_REPLY_LABEL ||
            seL4_MessageInfo_get_length(reply) != 4 ||
            seL4_MessageInfo_get_extraCaps(reply) != 0 ||
            badge != HIOS_SERVICE_SERVER_BADGE ||
            reply_version != HIOS_SERVICE_PROTOCOL_VERSION ||
            reply_id != request_id || reply_generation != server_generation ||
            reply_status != HIOS_SERVICE_STATUS_OK ||
            shared[4] != expected_result ||
            shared[5] != request_id || shared[6] != server_generation) {
            hios_service_report(HIOS_SERVICE_ROLE_CLIENT, generation,
                                HIOS_SERVICE_STATUS_BAD_MESSAGE, 0);
        }
        hios_service_status_send(HIOS_SERVICE_ROLE_CLIENT, generation,
                                 HIOS_SERVICE_STATUS_OK, 1);
        for (;;) {
            seL4_Yield();
        }
    }

    for (seL4_Word request_id = 1; request_id <= 4; request_id++) {
        const seL4_Word request_generation =
            request_id == 4 ? generation - 1 : generation;
        const seL4_Word opcode =
            request_id == 3 ? HIOS_SERVICE_OP_INVALID : HIOS_SERVICE_OP_PING;
        const seL4_Word input = ((seL4_Word)0x13570000u) + request_id;
        const seL4_Word sentinel =
            ((seL4_Word)0xd00d0000u) + request_id;

        shared[0] = HIOS_SERVICE_SHARED_MAGIC;
        shared[1] = request_generation;
        shared[2] = request_id;
        shared[3] = input;
        shared[4] = sentinel;

        seL4_Word mr0 = HIOS_SERVICE_PROTOCOL_VERSION;
        seL4_Word mr1 = opcode;
        seL4_Word mr2 = request_id;
        seL4_Word mr3 = request_generation;
        seL4_SendWithMRs(1, seL4_MessageInfo_new(HIOS_SERVICE_REQUEST_LABEL, 0, 0, 4),
                         &mr0, &mr1, &mr2, &mr3);

        seL4_Word badge = 0;
        seL4_Word reply_version = 0;
        seL4_Word reply_id = 0;
        seL4_Word reply_generation = 0;
        seL4_Word reply_status = 0;
        const seL4_MessageInfo_t reply = seL4_RecvWithMRs(
            2, &badge, &reply_version, &reply_id, &reply_generation, &reply_status);

        const seL4_Word expected_status =
            request_id == 3 ? HIOS_SERVICE_STATUS_BAD_OPERATION :
            request_id == 4 ? HIOS_SERVICE_STATUS_STALE_GENERATION :
            HIOS_SERVICE_STATUS_OK;
        if (seL4_MessageInfo_get_label(reply) != HIOS_SERVICE_REPLY_LABEL ||
            seL4_MessageInfo_get_length(reply) != 4 ||
            seL4_MessageInfo_get_extraCaps(reply) != 0 ||
            badge != HIOS_SERVICE_SERVER_BADGE ||
            reply_version != HIOS_SERVICE_PROTOCOL_VERSION ||
            reply_id != request_id || reply_generation != request_generation ||
            reply_status != expected_status) {
            hios_service_report(HIOS_SERVICE_ROLE_CLIENT, generation,
                                HIOS_SERVICE_STATUS_BAD_MESSAGE, request_id - 1);
        }

        if (request_id <= 2) {
            const seL4_Word expected_result = input ^ HIOS_SERVICE_RESULT_XOR;
            if (shared[4] != expected_result ||
                shared[5] != request_id || shared[6] != generation) {
                hios_service_report(HIOS_SERVICE_ROLE_CLIENT, generation,
                                    HIOS_SERVICE_STATUS_BAD_SHARED_DESCRIPTOR, request_id - 1);
            }
        } else if (shared[4] != sentinel) {
            hios_service_report(HIOS_SERVICE_ROLE_CLIENT, generation,
                                HIOS_SERVICE_STATUS_BAD_SHARED_DESCRIPTOR, request_id - 1);
        }
    }

    const int vfs_test_result =
        hios_service_vfs_rpc_client_test(HIOS_VFS_CLIENT_PAGE_COOKIE_1);
    if (vfs_test_result != 0) {
        const seL4_Word diagnostic = vfs_test_result < 0
            ? (seL4_Word)(-vfs_test_result) : 4u;
        hios_service_report(HIOS_SERVICE_ROLE_CLIENT, generation,
                            HIOS_SERVICE_STATUS_BAD_MESSAGE, diagnostic);
    }
    hios_service_status_send(HIOS_SERVICE_ROLE_CLIENT, generation,
                             HIOS_SERVICE_STATUS_OK, 4);
    seL4_Word notification_mr0 = 0, notification_mr1 = 0;
    seL4_Word notification_mr2 = 0, notification_mr3 = 0;
    seL4_SendWithMRs(5, seL4_MessageInfo_new(0, 0, 0, 0),
                     &notification_mr0, &notification_mr1,
                     &notification_mr2, &notification_mr3);

    if ((flags & HIOS_SERVICE_MODE_NO_PRIVATE_FAULT) == 0) {
        /*
         * The isolated VFS TCB owns this address; neither client VSpace maps
         * it. The first client generation must fault on the read.
         */
        volatile seL4_Word vfs_private =
            *(volatile seL4_Word *)HIOS_VFS_SERVICE_PRIVATE_SNAPSHOT_VADDR;
        (void)vfs_private;
        hios_service_report(HIOS_SERVICE_ROLE_CLIENT, generation,
                            HIOS_SERVICE_STATUS_BAD_SHARED_DESCRIPTOR, 4);
    }
    for (;;) {
        seL4_Yield();
    }
}



/* Shared-page Supervisor polling avoids blocking IPC in this freestanding
 * two-page RX image. The root task bounds its side using invariant-TSC ticks and
 * a finite poll budget; Yield lets the child run without requiring TLS state.
 */
static hios_supervisor_ipc_u64_t hios_supervisor_child_read_tsc(void)
{
    unsigned int low = 0, high = 0;
    __asm__ volatile("lfence\n\trdtsc\n\tlfence"
                     : "=a"(low), "=d"(high) : : "memory");
    return ((hios_supervisor_ipc_u64_t)high << 32) | low;
}

static void hios_supervisor_memory_barrier(void)
{
    __asm__ volatile("mfence" ::: "memory");
}

__attribute__((noreturn, no_stack_protector, noinline))
static void hios_persistent_supervisor_loop(
    seL4_Word generation, seL4_Word notification_tag)
{
    if (notification_tag == 0) {
        for (;;) seL4_Yield();
    }

    for (seL4_Word slot = 0; slot < (1u << HIOS_SERVICE_CNODE_RADIX); ++slot) {
        const seL4_Uint32 actual =
            seL4_DebugCapIdentify((seL4_CPtr)slot);
        const seL4_Uint32 expected =
            slot == 2 ? (seL4_Uint32)notification_tag : 0u;
        if (actual != expected) {
            for (;;) seL4_Yield();
        }
    }

    volatile hios_supervisor_ipc_area_t *area =
        (volatile hios_supervisor_ipc_area_t *)HIOS_SERVICE_SHARED_VADDR;
    if (area->magic != HIOS_SUPERVISOR_IPC_MAGIC ||
        area->version != HIOS_SUPERVISOR_IPC_VERSION) {
        for (;;) seL4_Yield();
    }

    hios_supervisor_registry_t registry;
    hios_supervisor_registry_init(&registry);

    area->ready_generation = generation;
    area->ready_ticks = hios_supervisor_child_read_tsc();
    hios_supervisor_memory_barrier();
    area->ready_state = HIOS_SUPERVISOR_IPC_READY;
    hios_supervisor_memory_barrier();
    seL4_Signal(2);
#if HIOS_FAULT_INJECT_SUPERVISOR_HANG_AFTER_READY
    for (;;) seL4_Yield();
#endif

    hios_supervisor_ipc_u64_t last_sequence = 0;
    for (;;) {
        const hios_supervisor_ipc_u64_t sequence = area->request_sequence;
        if (sequence == 0 || sequence == last_sequence) {
            seL4_Yield();
            continue;
        }

        hios_supervisor_memory_barrier();
        if (area->magic != HIOS_SUPERVISOR_IPC_MAGIC ||
            area->version != HIOS_SUPERVISOR_IPC_VERSION ||
            area->request_sequence != sequence) {
            seL4_Yield();
            continue;
        }

        const hios_supervisor_request_t request = {
            HIOS_SUPERVISOR_WIRE_VERSION(area->request_wire),
            HIOS_SUPERVISOR_WIRE_OPCODE(area->request_wire),
            area->request_id,
            HIOS_SUPERVISOR_WIRE_SERVICE_ID(area->request_wire),
            area->request_generation,
            area->request_value
        };
        hios_supervisor_memory_barrier();
        if (area->request_sequence != sequence) {
            seL4_Yield();
            continue;
        }
        last_sequence = sequence;

        hios_supervisor_response_t response = {
            HIOS_SUPERVISOR_PROTOCOL_VERSION,
            request.opcode,
            request.request_id,
            HIOS_SUPERVISOR_STATUS_BAD_MESSAGE,
            request.service_id,
            request.generation,
            HIOS_SUPERVISOR_STATE_STOPPED,
            HIOS_SUPERVISOR_ACTION_NONE
        };
        if (hios_supervisor_registry_handle(
                &registry, generation, &request, &response) != 0) {
            response.status = HIOS_SUPERVISOR_STATUS_BAD_MESSAGE;
        }

        area->response_wire = HIOS_SUPERVISOR_WIRE_HEADER(
            response.version, response.opcode, response.service_id);
        area->response_id = response.request_id;
        area->response_status_state = HIOS_SUPERVISOR_WIRE_STATUS_STATE_ACTION(
            response.status, response.state, response.action);
        area->response_generation = response.generation;
        area->response_ticks = hios_supervisor_child_read_tsc();
        hios_supervisor_memory_barrier();
        area->response_sequence = sequence;
        hios_supervisor_memory_barrier();
        seL4_Signal(2);
    }
}
__attribute__((noreturn, no_stack_protector, noinline))
static void hios_display_service_loop(seL4_Word generation,
                                      seL4_Word notification_tag)
{
    if (generation == 0 || notification_tag == 0 || notification_tag == 4u) {
        for (;;) seL4_Yield();
    }

    for (seL4_Word slot = 0; slot < (1u << HIOS_SERVICE_CNODE_RADIX); ++slot) {
        const seL4_Uint32 actual =
            seL4_DebugCapIdentify((seL4_CPtr)slot);
        const seL4_Uint32 expected = slot == 2
            ? (seL4_Uint32)notification_tag : 0u;
        if (actual != expected) {
            for (;;) seL4_Yield();
        }
    }

    volatile hios_display_ipc_area_t *area =
        (volatile hios_display_ipc_area_t *)(uintptr_t)HIOS_SERVICE_SHARED_VADDR;
    if (area->magic != HIOS_DISPLAY_IPC_MAGIC ||
        area->version != HIOS_DISPLAY_IPC_VERSION ||
        area->generation != generation) {
        for (;;) seL4_Yield();
    }

    area->ready_generation = generation;
    __asm__ volatile("mfence" ::: "memory");
    seL4_Signal(2);

    /*
     * Requests use the versioned shared-page sequence protocol. Keep the
     * freestanding child independent of TLS-backed seL4_Wait/IPC-buffer state;
     * the parent bounds its wait for the one-way response Notification.
     */
    seL4_Word last_sequence = 0;
    for (;;) {
        __asm__ volatile("mfence" ::: "memory");
        const seL4_Word sequence = (seL4_Word)area->request_sequence;
        if (sequence == 0 || sequence <= last_sequence) {
            seL4_Yield();
            continue;
        }

        const seL4_Word request_generation =
            (seL4_Word)area->request_generation;
        const seL4_Word opcode = (seL4_Word)area->request_opcode;
        const seL4_Word value = (seL4_Word)area->request_value;

        seL4_Word status = HIOS_DISPLAY_IPC_STATUS_OK;
        seL4_Word response_value = 0;
        seL4_Word stop_after_reply = 0;
        if (area->magic != HIOS_DISPLAY_IPC_MAGIC ||
            area->version != HIOS_DISPLAY_IPC_VERSION ||
            area->generation != generation) {
            status = HIOS_DISPLAY_IPC_STATUS_BAD_MESSAGE;
        } else if (request_generation != generation) {
            status = HIOS_DISPLAY_IPC_STATUS_STALE_GENERATION;
        } else if (opcode == HIOS_DISPLAY_IPC_OP_PING) {
            response_value = value ^ HIOS_DISPLAY_IPC_RESULT_XOR;
        } else if (opcode == HIOS_DISPLAY_IPC_OP_STOP && value == 0) {
            stop_after_reply = 1;
        } else {
            status = HIOS_DISPLAY_IPC_STATUS_BAD_OPERATION;
        }

        last_sequence = sequence;
        area->response_generation = generation;
        area->response_status = status;
        area->response_value = response_value;
        __asm__ volatile("mfence" ::: "memory");
        area->response_sequence = sequence;
        __asm__ volatile("mfence" ::: "memory");
        seL4_Signal(2);

        if (stop_after_reply != 0 &&
            status == HIOS_DISPLAY_IPC_STATUS_OK) {
            for (;;) seL4_Yield();
        }
        seL4_Yield();
    }
}

__attribute__((noreturn, no_stack_protector, section(".text.entry")))
void hios_child_entry(seL4_Word role, seL4_Word generation, seL4_Word flags)
{
    if (role == HIOS_SERVICE_ROLE_DISPLAY) {
        hios_display_service_loop(generation, flags);
    }
    if (role == HIOS_SERVICE_ROLE_VFS_SERVER) {
        hios_vfs_service_loop(generation, flags);
    }
    if (role == HIOS_SERVICE_ROLE_FS_SERVER) {
        hios_fs_service_loop(generation, flags);
    }
    if (role == HIOS_SERVICE_ROLE_BLOCK_SERVER) {
        hios_block_service_tcb_loop(generation, flags);
    }
    if (role == HIOS_SERVICE_ROLE_SUPERVISOR) {
        hios_persistent_supervisor_loop(generation, flags);
    }
    if (role == HIOS_SERVICE_ROLE_SERVER) {
        hios_service_server(generation, flags);
    }
    if (role == HIOS_SERVICE_ROLE_CLIENT) {
        hios_service_client(generation, flags);
    }

    volatile seL4_Word *shared =
        (volatile seL4_Word *)HIOS_CHILD_SHARED_VADDR;

    hios_child_private_state += hios_child_rodata_cookie;
    *shared = HIOS_CHILD_SHARED_MAGIC ^ hios_child_private_state;

    seL4_Word message_word = (seL4_Word)*shared;
    seL4_SendWithMRs(1, seL4_MessageInfo_new(HIOS_CHILD_MESSAGE_LABEL, 0, 0, 1),
                     &message_word, 0, 0, 0);

    /* Explicitly verify that the child cannot read the root task's code page. */
    shared[1] = HIOS_CHILD_PARENT_READ_MARKER;
    volatile seL4_Word parent_probe =
        *(volatile seL4_Word *)HIOS_CHILD_PARENT_PROBE_VADDR;
    shared[2] = parent_probe;

    for (;;) {
        seL4_Yield();
    }
}


/*
 * Dedicated second entry point used by the parent after the parent-memory
 * probe fault. The page immediately below the child stack is intentionally
 * unmapped; this instruction must raise a data-write VMFault.
 */
__attribute__((naked, noreturn, used, section(".text.guard_probe")))
void hios_child_guard_probe(void)
{
    __asm__ volatile(
        "movabs $0x007ef000, %rax\n\t"
        "movabs $0x47415244, %rcx\n\t"
        "movq %rcx, (%rax)\n\t"
        "1: pause\n\t"
        "jmp 1b\n\t");
}
