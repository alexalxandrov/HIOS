/* HIOS isolated single-client VFS service prototype. SPDX-License-Identifier: MIT. */
#include <sel4/sel4.h>

#include <string.h>

#include "hios_vfs_rpc_transport.h"
#include "hios_fs_service.h"
#include "hios_fs_service_rpc.h"
#include "hios_vfs_recovery_store.h"
#include "hios_vfs_recovery_capture.h"
#include "hios_vfs_recovery_replay.h"
#include "hios_block.h"
#include "hios_ext4.h"
#include "hios_ext4_write.h"
#include "hios_vfs_ext4_backend.h"
#include "hios_block_service_tcb.h"

#define HIOS_FS_SERVICE_CNODE_RADIX 4u
#define HIOS_FS_SERVICE_ENDPOINT_SLOT 1u
#define HIOS_FS_SERVICE_BLOCK_ENDPOINT_SLOT 7u
#define HIOS_FS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT 8u
#define HIOS_FS_SERVICE_BLOCK_WRITE_ENDPOINT_SLOT 9u
#define HIOS_FS_SERVICE_BLOCK_SHARED_VADDR ((seL4_Word)0x00722000u)
#define HIOS_FS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_FS_SERVICE_SHARED_VADDR_2 ((seL4_Word)0x00721000u)
#define HIOS_FS_SERVICE_PRIVATE_WORKSPACE_VADDR ((uintptr_t)0x00641000u)
#define HIOS_FS_SERVICE_PRIVATE_IO_VADDR ((uintptr_t)0x00642000u)
#define HIOS_FS_SERVICE_WRITER_WORKSPACE_VADDR ((uintptr_t)0x00643000u)
#define HIOS_FS_SERVICE_WRITER_WORKSPACE_BYTES (16u * 1024u)
#define HIOS_FS_SERVICE_WRITER_REPLACEMENT_VADDR ((uintptr_t)0x00647000u)
#define HIOS_FS_SERVICE_WRITER_REPLACEMENT_BYTES 4096u
#define HIOS_FS_SERVICE_CLIENT_BADGE UINT64_C(0xb22)
#define HIOS_FS_SERVICE_CLIENT_2_BADGE UINT64_C(0xc44)
#define HIOS_FS_SERVICE_CLIENTS 2u
#define HIOS_FS_SERVICE_REQUESTS_PER_CLIENT (HIOS_VFS_RPC_ENDPOINT_REQUESTS + 1u)
#define HIOS_FS_SERVICE_CAP_TAG_ENDPOINT 4u
#define HIOS_FS_SERVICE_REQUESTS (HIOS_FS_SERVICE_REQUESTS_PER_CLIENT * HIOS_FS_SERVICE_CLIENTS)

typedef struct {
    uint64_t session;
    uint64_t next_sequence;
    uint64_t volume_id;
    uint64_t volume_block_count;
    uint32_t volume_generation;
    uint32_t block_size;
    uint32_t max_transfer_blocks;
    seL4_CPtr endpoint_slot;
    uint8_t rw_mode; /* 0=read-only, 1=recovery, 2=resident writer */
    uint8_t reserved[3];
} hios_vfs_block_transport_t;
static hios_vfs_block_transport_t hios_fs_service_block_transport;
static hios_vfs_block_transport_t hios_fs_service_writer_transport;
static hios_block_device_t hios_fs_service_block_device;
static hios_ext4_volume_t hios_fs_service_ext4_volume;
static hios_ext4_journal_reader_t hios_fs_service_ext4_reader;
static hios_vfs_ext4_backend_t hios_fs_service_ext4_backend_context;
static void *hios_fs_service_mount_workspace;
static size_t hios_fs_service_mount_workspace_bytes;
static void *hios_fs_service_reader_workspace;
static size_t hios_fs_service_reader_workspace_bytes;
static uint8_t *hios_fs_service_journal_super;
static hios_jbd2_plan_entry_t *hios_fs_service_writer_candidate;
static hios_jbd2_plan_entry_t *hios_fs_service_writer_verified;
static uint8_t hios_fs_service_writer_ready;

static void hios_fs_debug_marker(const char *text)
{
    if (text == NULL) return;
    while (*text != '\0') seL4_DebugPutChar(*text++);
    seL4_DebugPutChar('\n');
}

typedef struct {
    uint64_t lba;
    uint8_t valid;
    uint8_t *storage;
} hios_fs_cache_line_t;
static hios_fs_cache_line_t hios_fs_service_cache_line;
static hios_block_device_t hios_fs_service_cached_block_device;
static uint8_t hios_fs_service_block_cache_active;
static void *hios_fs_service_scan_workspace;
static size_t hios_fs_service_scan_workspace_bytes;
static int hios_fs_service_cached_block_read(
    void *context, uint64_t lba, uint32_t count,
    void *destination, size_t destination_bytes);

static void hios_fs_service_cache_shutdown(void)
{
    hios_fs_service_block_cache_active = 0u;
    hios_fs_service_cache_line.valid = 0u;
    if (hios_fs_service_cache_line.storage != NULL)
        memset(hios_fs_service_cache_line.storage, 0,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
}

static int hios_fs_service_cache_enable(void)
{
    if (hios_fs_service_scan_workspace == NULL ||
        hios_fs_service_scan_workspace_bytes <
            HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        hios_fs_service_block_transport.volume_generation == 0u)
        return -1;

    hios_fs_service_cache_line.storage = hios_fs_service_scan_workspace;
    hios_fs_service_cache_line.valid = 0u;
    hios_fs_service_cached_block_device.context =
        &hios_fs_service_cache_line;
    hios_fs_service_cached_block_device.block_count =
        hios_fs_service_block_device.block_count;
    hios_fs_service_cached_block_device.block_size =
        hios_fs_service_block_device.block_size;
    hios_fs_service_cached_block_device.max_transfer_blocks = 1u;
    hios_fs_service_cached_block_device.read =
        hios_fs_service_cached_block_read;
    hios_fs_service_ext4_volume.device =
        &hios_fs_service_cached_block_device;
    hios_fs_service_ext4_reader.volume.device =
        &hios_fs_service_cached_block_device;
    hios_fs_service_block_cache_active = 1u;
    hios_fs_debug_marker(
        "HIOS_FS_BLOCK_CACHE_READY entries=1 block_size=512 service_private=1 read_through=1 serialized=1");
    return 0;
}

static void hios_fs_service_cache_invalidate_lba(uint64_t lba)
{
    if (hios_fs_service_block_cache_active == 1u &&
        hios_fs_service_cache_line.valid == 1u &&
        hios_fs_service_cache_line.lba == lba) {
        hios_fs_service_cache_line.valid = 0u;
        memset(hios_fs_service_cache_line.storage, 0,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    }
}

static void hios_fs_service_cache_invalidate_all(void)
{
    if (hios_fs_service_block_cache_active == 1u) {
        hios_fs_service_cache_line.valid = 0u;
        memset(hios_fs_service_cache_line.storage, 0,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    }
}

static int hios_fs_service_cspace_valid(seL4_Word block_session)
{
    for (seL4_Word slot = 0;
         slot < (1u << HIOS_FS_SERVICE_CNODE_RADIX); ++slot) {
        const seL4_Uint32 actual =
            seL4_DebugCapIdentify((seL4_CPtr)slot);
        const seL4_Uint32 expected =
            (slot == HIOS_FS_SERVICE_ENDPOINT_SLOT ||
             (block_session != 0u &&
              (slot == HIOS_FS_SERVICE_BLOCK_ENDPOINT_SLOT ||
               slot == HIOS_FS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT ||
               slot == HIOS_FS_SERVICE_BLOCK_WRITE_ENDPOINT_SLOT)))
                ? HIOS_FS_SERVICE_CAP_TAG_ENDPOINT : 0u;
        if (actual != expected) return 0;
    }
    return 1;
}
static int hios_vfs_block_service_call(
    hios_vfs_block_transport_t *transport,
    const hios_block_service_request_t *request,
    void *buffer, size_t data_bytes,
    hios_block_service_response_t *response_out)
{
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_FS_SERVICE_BLOCK_SHARED_VADDR;
    if (transport == NULL || request == NULL || response_out == NULL ||
        transport->session == 0u ||
        (transport->rw_mode == 1u
            ? transport->endpoint_slot != HIOS_FS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT
            : transport->rw_mode == 2u
                ? transport->endpoint_slot != HIOS_FS_SERVICE_BLOCK_WRITE_ENDPOINT_SLOT
                : transport->endpoint_slot != HIOS_FS_SERVICE_BLOCK_ENDPOINT_SLOT))
        return -1;

    if (request->opcode == HIOS_BLOCK_SERVICE_OP_WRITE) {
        if (transport->rw_mode == 0u || buffer == NULL ||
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
    if (transport->rw_mode != 0u) {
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
            HIOS_FS_SERVICE_BLOCK_SHARED_VADDR;
    const uint64_t authorized_session = transport == NULL ? 0u :
        transport->rw_mode == 1u ? shared->vfs_recovery_session :
        transport->rw_mode == 2u ? shared->vfs_write_session :
                                   shared->vfs_read_session;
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

static int hios_fs_service_cached_block_read(
    void *context, uint64_t lba, uint32_t block_count,
    void *destination, size_t destination_bytes)
{
    hios_fs_cache_line_t *line = context;
    const size_t block_size = HIOS_BLOCK_TCB_TEST_BLOCK_SIZE;
    if (line == NULL || line != &hios_fs_service_cache_line ||
        hios_fs_service_block_cache_active != 1u ||
        line->storage == NULL || destination == NULL || block_count == 0u ||
        destination_bytes != (size_t)block_count * block_size ||
        lba >= hios_fs_service_block_transport.volume_block_count ||
        (uint64_t)block_count >
            hios_fs_service_block_transport.volume_block_count - lba)
        return -1;

    uint8_t *out = destination;
    for (uint32_t i = 0u; i < block_count; ++i) {
        const uint64_t key = lba + i;
        if (line->valid != 1u || line->lba != key) {
            line->valid = 0u;
            if (hios_vfs_block_device_read(
                    &hios_fs_service_block_transport, key, 1u,
                    line->storage, block_size) != 0) {
                memset(line->storage, 0, block_size);
                return -1;
            }
            line->lba = key;
            line->valid = 1u;
        }
        memcpy(out + (size_t)i * block_size, line->storage, block_size);
    }
    return 0;
}

static int hios_vfs_block_device_write(
    void *context, uint64_t lba, uint32_t block_count,
    const void *source, size_t source_bytes)
{
    hios_vfs_block_transport_t *transport = context;
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_FS_SERVICE_BLOCK_SHARED_VADDR;
    const uint64_t authorized_session = transport == NULL ? 0u :
        transport->rw_mode == 1u ? shared->vfs_recovery_session :
        transport->rw_mode == 2u ? shared->vfs_write_session : 0u;
    if (transport == NULL || transport->rw_mode == 0u ||
        source == NULL || transport->session == 0u ||
        transport->session != authorized_session ||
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
            HIOS_FS_SERVICE_BLOCK_SHARED_VADDR;
    const uint64_t authorized_session = transport == NULL ? 0u :
        transport->rw_mode == 1u ? shared->vfs_recovery_session :
        transport->rw_mode == 2u ? shared->vfs_write_session : 0u;
    if (transport == NULL || transport->rw_mode == 0u ||
        transport->session == 0u ||
        transport->session != authorized_session ||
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
        const uint64_t target_lba =
            (uint64_t)filesystem_block * 2u + half;
        if (hios_vfs_block_device_write(
                transport, target_lba, 1u,
                bytes + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
                HIOS_BLOCK_TCB_TEST_BLOCK_SIZE) != 0) {
            hios_fs_service_cache_shutdown();
            return -1;
        }
        if (hios_fs_service_block_cache_active == 1u &&
            hios_block_cache_invalidate(
                &hios_fs_service_block_cache, target_lba, 1u) !=
                HIOS_BLOCK_OK) {
            hios_fs_service_cache_shutdown();
            return -1;
        }
    }
    return 0;
}

static int hios_vfs_recovery_flush(void *context)
{
    const int status = hios_vfs_block_device_flush(context);
    if (status != 0) {
        hios_fs_service_cache_shutdown();
        return status;
    }
    return hios_fs_service_cache_invalidate_all();
}

static int hios_vfs_block_service_recovery_seal(
    hios_vfs_block_transport_t *transport)
{
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_FS_SERVICE_BLOCK_SHARED_VADDR;
    if (transport == NULL || transport->rw_mode != 1u ||
        transport->endpoint_slot != HIOS_FS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT ||
        shared->vfs_recovery_session != transport->session)
        return -1;

    seL4_Word mr0 = 0u;
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        HIOS_FS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT,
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
    transport->endpoint_slot = HIOS_FS_SERVICE_BLOCK_ENDPOINT_SLOT;
    transport->rw_mode = 0u;
    return hios_vfs_block_service_info(transport);
}

static int hios_fs_service_ext4_mount(
    uint64_t recovery_session, uint64_t mount_generation,
    hios_vfs_recovery_store_t *store, size_t store_bytes,
    void *workspace, size_t workspace_bytes,
    void *io_workspace, size_t io_workspace_bytes)
{
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_FS_SERVICE_BLOCK_SHARED_VADDR;
    if (recovery_session == 0u || mount_generation == 0u ||
        store == NULL || store_bytes < sizeof(*store) ||
        workspace == NULL || workspace_bytes < 4096u ||
        io_workspace == NULL || io_workspace_bytes < 4096u ||
        shared->vfs_recovery_session != recovery_session ||
        shared->magic != HIOS_BLOCK_TCB_PAGE_MAGIC ||
        shared->version != HIOS_BLOCK_TCB_PROTOCOL_VERSION)
        return -101;

    memset(&hios_fs_service_block_transport, 0,
           sizeof(hios_fs_service_block_transport));
    hios_fs_service_block_transport.session = recovery_session;
    hios_fs_service_block_transport.next_sequence = 1u;
    hios_fs_service_block_transport.endpoint_slot =
        HIOS_FS_SERVICE_BLOCK_RECOVERY_ENDPOINT_SLOT;
    hios_fs_service_block_transport.rw_mode = 1u;
    if (hios_vfs_block_service_info(
            &hios_fs_service_block_transport) != 0)
        return -102;

    hios_fs_service_block_device = (hios_block_device_t) {
        .context = &hios_fs_service_block_transport,
        .block_count = hios_fs_service_block_transport.volume_block_count,
        .block_size = hios_fs_service_block_transport.block_size,
        .max_transfer_blocks = 1u,
        .read = hios_vfs_block_device_read
    };

    void *reader_workspace = workspace;
    const size_t reader_workspace_bytes = 2u * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE * 2u;
    void *scan_workspace = (uint8_t *)workspace + reader_workspace_bytes;
    const size_t scan_workspace_bytes = workspace_bytes - reader_workspace_bytes;
    uint8_t *journal_super = io_workspace;
    hios_fs_service_mount_workspace = workspace;
    hios_fs_service_mount_workspace_bytes = workspace_bytes;
    hios_fs_service_reader_workspace = reader_workspace;
    hios_fs_service_reader_workspace_bytes = reader_workspace_bytes;
    hios_fs_service_journal_super = journal_super;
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
        &hios_fs_service_block_device, 0u,
        hios_fs_service_block_transport.volume_block_count,
        journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        reader_workspace, reader_workspace_bytes,
        &hios_fs_service_ext4_reader);
    if (ext4_status != HIOS_EXT4_OK)
        return -10400 + (int)ext4_status;

    hios_jbd2_status_t jbd2_status = hios_jbd2_parse_superblock(
        journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        hios_fs_service_ext4_reader.volume.block_size,
        hios_fs_service_ext4_reader.info.file_bytes,
        hios_fs_service_ext4_reader.info.filesystem_uuid,
        &journal_info);
    if (jbd2_status != HIOS_JBD2_OK ||
        journal_info.max_length_blocks <= journal_info.first_log_block)
        return -105;
    const uint32_t max_scan_blocks =
        journal_info.max_length_blocks - journal_info.first_log_block;
    if (max_scan_blocks > HIOS_JBD2_MAX_SCAN_BLOCKS)
        return -106;

    binding.volume_id = hios_fs_service_block_transport.volume_id;
    binding.partition_start_lba = 0u;
    binding.partition_block_count =
        hios_fs_service_block_transport.volume_block_count;
    binding.mount_generation = mount_generation;
    binding.volume_generation =
        hios_fs_service_block_transport.volume_generation;

    /*
     * A dirty ext4 volume must be captured and replayed before mount. A
     * freshly formatted or previously clean volume must take the clean path:
     * do not require a non-empty recovery manifest, but still seal the
     * dedicated recovery capability and let mount_clean_journal independently
     * verify that the JBD2 ring is empty and contains no committed records.
     */
    const int recovery_required =
        hios_fs_service_ext4_reader.volume.recovery_required != 0u;
    if (recovery_required) {
        store_status = hios_vfs_recovery_capture_from_reader(
            store, store_bytes, &binding, &hios_fs_service_ext4_reader,
            max_scan_blocks, scan_workspace, scan_workspace_bytes,
            candidate, 4u, verified, 4u, &summary);
        if (store_status != HIOS_VFS_RECOVERY_STORE_OK ||
            summary.entry_count == 0u)
            return -107;

        store_status = hios_vfs_recovery_replay_from_store(
            store, store_bytes, &binding, &hios_fs_service_ext4_reader,
            max_scan_blocks, scan_workspace, scan_workspace_bytes,
            candidate, 4u, verified, 4u,
            io_workspace, io_workspace_bytes,
            hios_vfs_recovery_write_fs_block, hios_vfs_recovery_flush,
            &hios_fs_service_block_transport, &replay_result);
        if (store_status != HIOS_VFS_RECOVERY_STORE_OK ||
            replay_result.data_blocks_replayed == 0u ||
            replay_result.ext4_recovery_flag_cleared == 0u)
            return -108;
    }

    if (hios_vfs_block_service_recovery_seal(
            &hios_fs_service_block_transport) != 0)
        return -109;

    ext4_status = hios_ext4_mount_clean_journal(
        &hios_fs_service_block_device, 0u,
        hios_fs_service_block_transport.volume_block_count,
        workspace, workspace_bytes,
        journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        &hios_fs_service_ext4_reader,
        &hios_fs_service_ext4_volume);
    if (ext4_status != HIOS_EXT4_OK ||
        hios_fs_service_ext4_volume.block_size != 1024u ||
        hios_fs_service_ext4_volume.filesystem_block_count != 96u ||
        hios_fs_service_ext4_volume.group_count != 1u ||
        hios_fs_service_ext4_volume.recovery_required != 0u)
        return -110;

    /*
     * The first journal reader was opened before recovery replay and carries
     * the old on-disk recovery_required bit in its borrowed volume snapshot.
     * Reopen it only after the clean mount so writer validation uses the
     * post-recovery superblock and journal state.
     */
    ext4_status = hios_ext4_journal_reader_open(
        &hios_fs_service_block_device, 0u,
        hios_fs_service_block_transport.volume_block_count,
        journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        reader_workspace, reader_workspace_bytes,
        &hios_fs_service_ext4_reader);
    if (ext4_status != HIOS_EXT4_OK ||
        hios_fs_service_ext4_reader.volume.recovery_required != 0u ||
        hios_fs_service_ext4_reader.volume.filesystem_block_count !=
            hios_fs_service_ext4_volume.filesystem_block_count ||
        memcmp(hios_fs_service_ext4_reader.volume.uuid,
               hios_fs_service_ext4_volume.uuid,
               sizeof(hios_fs_service_ext4_volume.uuid)) != 0)
        return -113;

    hios_fs_service_scan_workspace =
        (uint8_t *)workspace + reader_workspace_bytes;
    hios_fs_service_scan_workspace_bytes = scan_workspace_bytes;
    if (hios_fs_service_cache_enable() != 0)
        return -114;

    /* Establish a separate, long-lived RW+FLUSH session only after recovery
     * has been sealed. It never inherits the recovery endpoint or its badge. */
    memset(&hios_fs_service_writer_transport, 0,
           sizeof(hios_fs_service_writer_transport));
    hios_fs_service_writer_transport.session = shared->vfs_write_session;
    hios_fs_service_writer_transport.next_sequence = 1u;
    hios_fs_service_writer_transport.endpoint_slot =
        HIOS_FS_SERVICE_BLOCK_WRITE_ENDPOINT_SLOT;
    hios_fs_service_writer_transport.rw_mode = 2u;
    if (hios_fs_service_writer_transport.session == 0u ||
        hios_vfs_block_service_info(&hios_fs_service_writer_transport) != 0)
        return -111;
    hios_fs_debug_marker("HIOS_FS_BLOCK_WRITER_SESSION_READY rights=READ+WRITE+FLUSH badge=0xf40");

    hios_jbd2_plan_entry_t *writer_candidate =
        (hios_jbd2_plan_entry_t *)((uint8_t *)io_workspace +
                                   HIOS_JBD2_SUPERBLOCK_BYTES);
    hios_jbd2_plan_entry_t *writer_verified =
        writer_candidate + HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES;
    hios_fs_service_writer_candidate = writer_candidate;
    hios_fs_service_writer_verified = writer_verified;
    memset(writer_candidate, 0,
           sizeof(*writer_candidate) * HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES);
    memset(writer_verified, 0,
           sizeof(*writer_verified) * HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES);

    const hios_vfs_status_t backend_status = hios_vfs_ext4_backend_init_rw(
        &hios_fs_service_ext4_backend_context,
        &hios_fs_service_ext4_volume,
        &hios_fs_service_ext4_reader,
        reader_workspace, reader_workspace_bytes,
        hios_vfs_recovery_write_fs_block, hios_vfs_recovery_flush,
        &hios_fs_service_writer_transport,
        (void *)(uintptr_t)HIOS_FS_SERVICE_WRITER_WORKSPACE_VADDR,
        HIOS_FS_SERVICE_WRITER_WORKSPACE_BYTES,
        writer_candidate, writer_verified,
        (void *)(uintptr_t)HIOS_FS_SERVICE_WRITER_REPLACEMENT_VADDR,
        HIOS_FS_SERVICE_WRITER_REPLACEMENT_BYTES);
    if (backend_status != HIOS_VFS_OK)
        return -112;
    hios_fs_service_writer_ready = 1u;
    hios_fs_debug_marker("HIOS_FS_WRITABLE_EXT4_BACKEND_READY private_workspace=1 manifests=2 replacement_buffer=1");

    return 0;
}

static hios_vfs_status_t hios_fs_service_remount_clean(void)
{
    if (hios_fs_service_writer_ready != 1u ||
        hios_fs_service_mount_workspace == NULL ||
        hios_fs_service_reader_workspace == NULL ||
        hios_fs_service_journal_super == NULL ||
        hios_fs_service_writer_candidate == NULL ||
        hios_fs_service_writer_verified == NULL)
        return HIOS_VFS_BUSY;

    hios_ext4_status_t ext4_status = hios_ext4_unmount(
        &hios_fs_service_ext4_volume,
        &hios_fs_service_ext4_reader,
        hios_vfs_block_device_flush,
        &hios_fs_service_writer_transport,
        (void *)(uintptr_t)HIOS_FS_SERVICE_WRITER_WORKSPACE_VADDR,
        HIOS_FS_SERVICE_WRITER_WORKSPACE_BYTES);
    if (ext4_status != HIOS_EXT4_OK)
        return HIOS_VFS_IO_ERROR;

    hios_fs_service_cache_shutdown();

    ext4_status = hios_ext4_journal_reader_open(
        &hios_fs_service_block_device, 0u,
        hios_fs_service_block_transport.volume_block_count,
        hios_fs_service_journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        hios_fs_service_reader_workspace,
        hios_fs_service_reader_workspace_bytes,
        &hios_fs_service_ext4_reader);
    if (ext4_status != HIOS_EXT4_OK)
        return HIOS_VFS_CORRUPT;

    ext4_status = hios_ext4_mount_clean_journal(
        &hios_fs_service_block_device, 0u,
        hios_fs_service_block_transport.volume_block_count,
        hios_fs_service_mount_workspace,
        hios_fs_service_mount_workspace_bytes,
        hios_fs_service_journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        &hios_fs_service_ext4_reader,
        &hios_fs_service_ext4_volume);
    if (ext4_status != HIOS_EXT4_OK ||
        hios_fs_service_ext4_volume.recovery_required != 0u)
        return HIOS_VFS_CORRUPT;

    /* Refresh the borrowed journal-reader snapshot after clean remount. */
    ext4_status = hios_ext4_journal_reader_open(
        &hios_fs_service_block_device, 0u,
        hios_fs_service_block_transport.volume_block_count,
        hios_fs_service_journal_super, HIOS_JBD2_SUPERBLOCK_BYTES,
        hios_fs_service_reader_workspace,
        hios_fs_service_reader_workspace_bytes,
        &hios_fs_service_ext4_reader);
    if (ext4_status != HIOS_EXT4_OK ||
        hios_fs_service_ext4_reader.volume.recovery_required != 0u ||
        hios_fs_service_ext4_reader.volume.filesystem_block_count !=
            hios_fs_service_ext4_volume.filesystem_block_count ||
        memcmp(hios_fs_service_ext4_reader.volume.uuid,
               hios_fs_service_ext4_volume.uuid,
               sizeof(hios_fs_service_ext4_volume.uuid)) != 0)
        return HIOS_VFS_CORRUPT;

    hios_fs_service_scan_workspace =
        (uint8_t *)hios_fs_service_mount_workspace + 2048u;
    hios_fs_service_scan_workspace_bytes =
        hios_fs_service_mount_workspace_bytes - 2048u;
    if (hios_fs_service_cache_enable() != 0)
        return HIOS_VFS_IO_ERROR;

    const hios_vfs_status_t backend_status = hios_vfs_ext4_backend_init_rw(
        &hios_fs_service_ext4_backend_context,
        &hios_fs_service_ext4_volume,
        &hios_fs_service_ext4_reader,
        hios_fs_service_reader_workspace,
        hios_fs_service_reader_workspace_bytes,
        hios_vfs_recovery_write_fs_block, hios_vfs_recovery_flush,
        &hios_fs_service_writer_transport,
        (void *)(uintptr_t)HIOS_FS_SERVICE_WRITER_WORKSPACE_VADDR,
        HIOS_FS_SERVICE_WRITER_WORKSPACE_BYTES,
        hios_fs_service_writer_candidate, hios_fs_service_writer_verified,
        (void *)(uintptr_t)HIOS_FS_SERVICE_WRITER_REPLACEMENT_VADDR,
        HIOS_FS_SERVICE_WRITER_REPLACEMENT_BYTES);
    if (backend_status != HIOS_VFS_OK)
        return backend_status;

    hios_fs_debug_marker("HIOS_FS_RUNTIME_REMOUNT_PASS clean=1 writer_session_retained=1");
    return HIOS_VFS_OK;
}
#define HIOS_FS_RPC_SHARED_VADDR ((uintptr_t)0x00720000u)
#define HIOS_FS_RPC_ENDPOINT_SLOT 1u
#define HIOS_FS_RPC_VFS_BADGE UINT64_C(0xf51)
static const hios_vfs_backend_ops_t *hios_fs_active_ops;
static void *hios_fs_active_context;

static void hios_fs_rpc_fail(hios_fs_rpc_shared_page_t *page,int32_t status)
{
 if(page){page->status=status;page->ready_marker=HIOS_FS_RPC_FAILED_MARKER;
 __asm__ volatile("mfence" ::: "memory");}
 for(;;)seL4_Yield();
}
static hios_vfs_status_t hios_fs_rpc_dispatch(hios_fs_rpc_shared_page_t *p)
{
 char path[HIOS_FS_RPC_MAX_PATH_BYTES+1u];
 char path2[HIOS_FS_RPC_MAX_PATH_BYTES+1u];
 if(p->magic!=HIOS_FS_RPC_MAGIC||p->version!=HIOS_FS_RPC_VERSION||
    p->sequence==0u||
    (p->opcode!=HIOS_FS_RPC_OP_SYNC&&p->path_length==0u)||
    p->path_length>HIOS_FS_RPC_MAX_PATH_BYTES||
    p->path2_length>HIOS_FS_RPC_MAX_PATH_BYTES||
    p->data_length>HIOS_FS_RPC_MAX_DATA_BYTES||
    p->capacity>HIOS_FS_RPC_MAX_DATA_BYTES||
    p->state_bytes>HIOS_FS_RPC_STATE_BYTES||
    p->path[p->path_length]!='\0'||
    (p->path2_length!=0u&&p->path2[p->path2_length]!='\0')||
    hios_fs_active_ops==NULL||hios_fs_active_context==NULL)
    return HIOS_VFS_BAD_ARGUMENT;
 memcpy(path,p->path,p->path_length);path[p->path_length]='\0';
 if(p->path2_length){memcpy(path2,p->path2,p->path2_length);path2[p->path2_length]='\0';}
 else path2[0]='\0';
 const hios_vfs_backend_ops_t *o=hios_fs_active_ops;
 void *c=hios_fs_active_context;
 hios_vfs_node_t node={0};hios_vfs_dirent_t dirent={0};size_t read=0u;
 hios_vfs_status_t s=HIOS_VFS_UNSUPPORTED;
 switch(p->opcode){
 case HIOS_FS_RPC_OP_STAT:
  s=o->stat?o->stat(c,path,p->path_length,&node):HIOS_VFS_UNSUPPORTED;
  if(s==HIOS_VFS_OK) p->node=node;
  break;
 case HIOS_FS_RPC_OP_READ:
  s=o->read?o->read(c,path,p->path_length,p->offset,p->data,p->capacity,&read):HIOS_VFS_UNSUPPORTED;
  if(s==HIOS_VFS_OK) p->bytes_read=(uint32_t)read;
  break;
 case HIOS_FS_RPC_OP_OPENDIR:
  s=o->opendir&&p->state_bytes==HIOS_FS_RPC_STATE_BYTES?
    o->opendir(c,path,p->path_length,p->state,p->state_bytes):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_READDIR:
  s=o->readdir&&p->state_bytes==HIOS_FS_RPC_STATE_BYTES?
    o->readdir(c,path,p->path_length,p->state,&dirent):HIOS_VFS_UNSUPPORTED;
  if(s==HIOS_VFS_OK) p->dirent=dirent;
  break;
 case HIOS_FS_RPC_OP_CLOSEDIR:
  s=o->closedir&&p->state_bytes==HIOS_FS_RPC_STATE_BYTES?
    o->closedir(c,p->state,p->state_bytes):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_CREATE:
  hios_fs_debug_marker("HIOS_FS_RPC_CREATE_BEGIN");
  s=o->create?o->create(c,path,p->path_length,p->data,p->data_length):HIOS_VFS_UNSUPPORTED;
  hios_fs_debug_marker("HIOS_FS_RPC_CREATE_END");break;
 case HIOS_FS_RPC_OP_MKDIR:
  s=o->mkdir?o->mkdir(c,path,p->path_length):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_WRITE:
  s=o->write?o->write(c,path,p->path_length,p->data,p->data_length):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_APPEND:
  s=o->append?o->append(c,path,p->path_length,p->data,p->data_length):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_TRUNCATE:
  s=o->truncate?o->truncate(c,path,p->path_length,p->size):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_RENAME:
  s=o->rename&&p->path2_length?o->rename(c,path,p->path_length,path2,p->path2_length):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_UNLINK:
  s=o->unlink?o->unlink(c,path,p->path_length):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_RMDIR:
  s=o->rmdir?o->rmdir(c,path,p->path_length):HIOS_VFS_UNSUPPORTED;break;
 case HIOS_FS_RPC_OP_SYNC:
  s=o->sync?o->sync(c):HIOS_VFS_UNSUPPORTED;
  if(s==HIOS_VFS_OK)s=hios_fs_service_remount_clean();
  break;
 default:s=HIOS_VFS_UNSUPPORTED;break;
 }
 return s;
}

__attribute__((noreturn,no_stack_protector,noinline))
void hios_fs_service_loop(seL4_Word generation,seL4_Word flags)
{
 hios_fs_rpc_shared_page_t *page=(hios_fs_rpc_shared_page_t *)HIOS_FS_RPC_SHARED_VADDR;
 memset(page,0,sizeof(*page));page->magic=HIOS_FS_RPC_MAGIC;
 page->version=HIOS_FS_RPC_VERSION;page->ready_marker=HIOS_FS_RPC_STARTING_MARKER;
 __asm__ volatile("mfence" ::: "memory");
 if(generation==0u||flags==0u||!hios_fs_service_cspace_valid(flags))
  hios_fs_rpc_fail(page,-2001);
 hios_vfs_recovery_store_t *store=(hios_vfs_recovery_store_t *)(uintptr_t)HIOS_VFS_SERVICE_PRIVATE_SNAPSHOT_VADDR;
 const int mounted=hios_fs_service_ext4_mount((uint64_t)flags,(uint64_t)generation,
  store,4096u,(void *)(uintptr_t)HIOS_FS_SERVICE_PRIVATE_WORKSPACE_VADDR,4096u,
  (void *)(uintptr_t)HIOS_FS_SERVICE_PRIVATE_IO_VADDR,4096u);
 if(mounted!=0)hios_fs_rpc_fail(page,mounted);
 hios_fs_active_ops=hios_vfs_ext4_backend_rw(&hios_fs_service_ext4_backend_context);
 hios_fs_active_context=&hios_fs_service_ext4_backend_context;
 /* Expose the complete bounded writable profile only behind the isolated
  * filesystem TCB. VFS still enforces per-session rights and mount scope. */
 if(!hios_fs_active_ops||!hios_fs_active_ops->stat||!hios_fs_active_ops->read||
    !hios_fs_active_ops->opendir||!hios_fs_active_ops->readdir||
    !hios_fs_active_ops->closedir||!hios_fs_active_ops->create||
    !hios_fs_active_ops->mkdir||!hios_fs_active_ops->write||
    !hios_fs_active_ops->append||!hios_fs_active_ops->truncate||
    !hios_fs_active_ops->rename||!hios_fs_active_ops->unlink||
    !hios_fs_active_ops->rmdir||!hios_fs_active_ops->sync)
  hios_fs_rpc_fail(page,-2002);
 page->status=HIOS_VFS_OK;page->ready_marker=HIOS_FS_RPC_READY_MARKER;
 __asm__ volatile("mfence" ::: "memory");
 uint64_t expected=1u;
 for(;;){
  seL4_Word badge=0u,mr0=0u;
  seL4_MessageInfo_t msg=seL4_RecvWithMRs(HIOS_FS_RPC_ENDPOINT_SLOT,&badge,&mr0,NULL,NULL,NULL);
  const seL4_Word label=seL4_MessageInfo_get_label(msg);
  if(label==HIOS_FS_RPC_STOP_LABEL&&badge==0u&&
     seL4_MessageInfo_get_length(msg)==0u&&seL4_MessageInfo_get_extraCaps(msg)==0u){
   page->ready_marker=HIOS_FS_RPC_STOPPED_MARKER;__asm__ volatile("mfence" ::: "memory");
   seL4_Reply(seL4_MessageInfo_new(HIOS_FS_RPC_REPLY_LABEL,0u,0u,0u));
   for(;;)seL4_Yield();
  }
  if(label!=HIOS_FS_RPC_REQUEST_LABEL||seL4_MessageInfo_get_length(msg)!=1u||
     seL4_MessageInfo_get_extraCaps(msg)!=0u||badge!=HIOS_FS_RPC_VFS_BADGE||
     mr0!=expected||page->sequence!=expected||expected==UINT64_MAX)
    hios_fs_rpc_fail(page,-2003);
  __asm__ volatile("mfence" ::: "memory");
  const hios_vfs_status_t status=hios_fs_rpc_dispatch(page);
  page->status=(int32_t)status;__asm__ volatile("mfence" ::: "memory");
  seL4_Word result=(seL4_Word)(intptr_t)status;
  seL4_ReplyWithMRs(seL4_MessageInfo_new(HIOS_FS_RPC_REPLY_LABEL,0u,0u,1u),
                    &result,NULL,NULL,NULL);
  seL4_DebugPutChar('Z');
  ++expected;
 }
}
