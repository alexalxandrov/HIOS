/*
 * HIOS bootstrap — isolated service and supervisor lifecycle prototype.
 *
 * Disposable single-core QEMU only. The root task constructs isolated test
 * services, supervises their bounded lifecycle, detects a controlled fault,
 * revokes old authority, and starts a fresh service generation.
 *
 * This is not a permanent ABI, general allocator, production service manager,
 * or a physical-boot implementation.
 *
 * SPDX-License-Identifier: MIT
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <sel4/config.h>
#include <sel4/sel4.h>
#include "hios_supervisor_protocol.h"
#include "hios_elf.h"
#include "hios_framebuffer.h"
#include "hios_desktop_boot.h"
#include "hios_input.h"
#include "hios_input_i8042.h"
#include "hios_guardian_policy.h"
#include "hios_resource_accounting.h"
#include "hios_tsc_frequency.h"
#include "hios_rollback.h"
#include "hios_supervisor_ipc.h"
#include "hios_fault_injection.h"
#include "hios_vfs_rpc_transport.h"
#include "hios_display_ipc.h"
#include "hios_block_service_tcb.h"
#include "hios_block_service_client.h"
#include "hios_fs_service_rpc.h"
#include "hios_process_manager.h"
#include "hios_pm_vfs_binding.h"
#include "hios_child_payload_identity.h"
#include "hios_file_manager_snapshot.h"
#include "hios_file_manager_command.h"
#include <sel4runtime.h>

#ifndef HIOS_FILE_MANAGER_AUTOMATED_TEST
#define HIOS_FILE_MANAGER_AUTOMATED_TEST 0
#endif

_Static_assert(HIOS_PM_VFS_RIGHT_MASK == HIOS_VFS_RPC_RIGHT_ALL,
               "PM manifest rights must exactly match VFS RPC rights");
_Static_assert(HIOS_PM_VFS_RIGHT_CLOSEDIR == HIOS_VFS_RPC_RIGHT_CLOSEDIR &&
               HIOS_PM_VFS_RIGHT_CREATE == HIOS_VFS_RPC_RIGHT_CREATE &&
               HIOS_PM_VFS_RIGHT_MKDIR == HIOS_VFS_RPC_RIGHT_MKDIR &&
               HIOS_PM_VFS_RIGHT_WRITE == HIOS_VFS_RPC_RIGHT_WRITE &&
               HIOS_PM_VFS_RIGHT_RMDIR == HIOS_VFS_RPC_RIGHT_RMDIR,
               "PM and VFS right bit positions must stay aligned");

_Static_assert(sizeof(seL4_Word) == sizeof(uint64_t),
               "HIOS TSC BootInfo parser requires 64-bit seL4_Word");

/* The experiment uses DebugCapIdentify to observe cap tags in the debug
 * kernel. In the pinned seL4 17.0.0 X64 tagged union at
 * include/arch/x86/arch/64/mode/object/structures.bf:
 * null_cap=0, untyped_cap=2, endpoint_cap=4.
 */
#if !defined(CONFIG_DEBUG_BUILD)
#error "HIOS retype experiment requires the debug-only cap identification syscall"
#endif

#define HIOS_EXPECTED_MAX_UNTYPED_CAPS 230u
#define HIOS_CAP_TAG_NULL 0u
#define HIOS_CAP_TAG_UNTYPED 2u
#define HIOS_CAP_TAG_ENDPOINT 4u
#define HIOS_CHILD_CNODE_RADIX 4u
#define HIOS_CHILD_CNODE_GUARD_BITS (seL4_WordBits - HIOS_CHILD_CNODE_RADIX)
#define HIOS_CHILD_MAX_RX_PAGES 27u
#define HIOS_CHILD_VSPACE_SLOT_COUNT (5u + HIOS_CHILD_MAX_RX_PAGES + 6u)
#define HIOS_PM_PROBE_APP_ID UINT32_C(0x48504d32)
#define HIOS_PM_PROBE_COMPONENT_ID UINT32_C(0x48504d32)
#define HIOS_PM_FAILURE_PARENT_ACCESS_PROBE (-1001)
#define HIOS_CHILD_IMAGE_BASE UINT64_C(0x00600000)
#define HIOS_CHILD_PARENT_PT_ALIAS_BASE UINT64_C(0x00800000)
#define HIOS_CHILD_RODATA_BASE UINT64_C(0x0061b000)
#define HIOS_CHILD_DATA_BASE UINT64_C(0x0061c000)
#define HIOS_CHILD_IMAGE_END UINT64_C(0x0061d000)
#define HIOS_CHILD_MESSAGE_LABEL 0x48494f53u
#define HIOS_CHILD_PRIORITY 100u
#define HIOS_CHILD_TLS_BASE UINT64_C(0x0061d000)
#define HIOS_DISPLAY_SHARED_ROOT_VADDR ((seL4_Word)0x00705000u)
#define HIOS_DISPLAY_NOTIFICATION_BADGE ((seL4_Word)0xd15u)
#define HIOS_SERVICE_DISPLAY_ROLE ((seL4_Word)4u)
#define HIOS_SERVICE_VFS_ROLE ((seL4_Word)5u)
#define HIOS_SERVICE_BLOCK_ROLE ((seL4_Word)6u)
#define HIOS_SERVICE_FS_ROLE ((seL4_Word)7u)
#define HIOS_VFS_CLIENT_SHARED_VADDR ((seL4_Word)0x00730000u)
#define HIOS_VFS_SERVICE_SHARED_VADDR_2 ((seL4_Word)0x00721000u)
#define HIOS_VFS_SERVICE_DYNAMIC_SHARED_VADDR_BASE ((seL4_Word)0x00724000u)
#define HIOS_SUPERVISOR_SHARED_ROOT_VADDR ((seL4_Word)0x00700000u)
#define HIOS_SERVICE_STAGING_VADDR ((seL4_Word)0x00701000u)
#define HIOS_BLOCK_TCB_PARENT_SHARED_VADDR ((seL4_Word)0x00706000u)
#define HIOS_EXEC_TEST_VADDR 0x00702000u
#define HIOS_EXEC_ALIAS_VADDR 0x00703000u
#define HIOS_EXEC_CHILD_IPC_VADDR 0x00704000u
#define HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS UINT64_C(250000000)
#define HIOS_SUPERVISOR_IPC_MAX_POLLS UINT64_C(1000000)
#define HIOS_SERVICE_REQUEST_LABEL ((seL4_Word)0x48495352u)
#define HIOS_SERVICE_REPLY_LABEL ((seL4_Word)0x48495350u)
#define HIOS_SERVICE_STATUS_LABEL ((seL4_Word)0x48495354u)
#define HIOS_SERVICE_SERVER_BADGE ((seL4_Word)0xa11u)
#define HIOS_VFS_SERVICE_FAULT_BADGE ((seL4_Word)0x5f5u)
#define HIOS_SERVICE_CLIENT_BADGE ((seL4_Word)0xb22u)
#define HIOS_SERVICE_SERVER_ROLE ((seL4_Word)1u)
#define HIOS_SERVICE_CLIENT_ROLE ((seL4_Word)2u)
#define HIOS_SERVICE_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_SERVICE_PRIVATE_SERVER_VADDR ((seL4_Word)0x00648000u)
#define HIOS_SERVICE_PRIVATE_SERVER_MARKER ((seL4_Word)0x5352565052495631ULL)
#define HIOS_SERVICE_SLOT_BLOCK 198u
#define HIOS_SERVICE_VSPACE_SLOT_COUNT HIOS_CHILD_VSPACE_SLOT_COUNT
#define HIOS_VFS_BLOCK_SHARED_VADDR ((seL4_Word)0x00722000u)
#define HIOS_VFS_FS_RPC_SHARED_VADDR ((seL4_Word)0x00723000u)

/*
 * These addresses are temporary mappings in the root task's VSpace.  Keep
 * them outside the complete root ELF image: mapping a shared frame over an
 * ELF/BSS page silently aliases and destroys unrelated root globals.
 */
extern char _end[];

static int validate_root_mapping_layout(void)
{
    const seL4_Word page_size = (seL4_Word)1u << seL4_PageBits;
    const seL4_Word page_mask = page_size - 1u;
    const seL4_Word root_mappings[] = {
        HIOS_SUPERVISOR_SHARED_ROOT_VADDR,
        HIOS_SERVICE_STAGING_VADDR,
        HIOS_EXEC_TEST_VADDR,
        HIOS_EXEC_ALIAS_VADDR,
        HIOS_EXEC_CHILD_IPC_VADDR,
        HIOS_DISPLAY_SHARED_ROOT_VADDR,
        HIOS_BLOCK_TCB_PARENT_SHARED_VADDR
    };
    const uintptr_t image_end = (uintptr_t)_end;
    if (image_end > UINTPTR_MAX - (uintptr_t)page_mask) {
        puts("HIOS_ROOT_VSPACE_LAYOUT_ERROR image_end_overflow");
        return -1;
    }
    const uintptr_t first_free =
        (image_end + (uintptr_t)page_mask) & ~(uintptr_t)page_mask;

    for (size_t i = 0u; i < sizeof(root_mappings) / sizeof(root_mappings[0]); ++i) {
        const uintptr_t address = (uintptr_t)root_mappings[i];
        if ((root_mappings[i] & page_mask) != 0u ||
            address < first_free ||
            address > UINTPTR_MAX - (uintptr_t)page_size) {
            printf("HIOS_ROOT_VSPACE_LAYOUT_ERROR mapping=0x%" PRIxPTR
                   " first_free=0x%" PRIxPTR "\\n",
                   address, first_free);
            return -1;
        }
        for (size_t j = 0u; j < i; ++j) {
            if (root_mappings[j] == root_mappings[i]) {
                printf("HIOS_ROOT_VSPACE_LAYOUT_ERROR duplicate=0x%" PRIxPTR
                       "\\n", address);
                return -1;
            }
        }
    }

    printf("HIOS_ROOT_VSPACE_LAYOUT_PASS image_end=0x%" PRIxPTR
           " first_free=0x%" PRIxPTR " reserved_pages=%zu\\n",
           image_end, first_free,
           sizeof(root_mappings) / sizeof(root_mappings[0]));
    return 0;
}

#ifdef CONFIG_KERNEL_MCS
#error "Prototype 2 is qualified only for classic non-MCS seL4"
#endif

static uint8_t child_stack[8192] __attribute__((aligned(16)));
static volatile seL4_Word child_result;
static volatile seL4_Uint32 child_slot0_tag;
static volatile seL4_Uint32 child_slot1_tag;
static volatile seL4_Uint32 child_slot2_tag;
static volatile seL4_Uint32 child_nonempty_slots;
static seL4_CPtr hios_used_untyped_caps[24];
static seL4_Word hios_used_untyped_count;
static hios_resource_ledger_t hios_resource_ledger;
static seL4_CPtr hios_supervisor_request_endpoint = (seL4_CPtr)-1;
static seL4_CPtr hios_supervisor_reply_endpoint = (seL4_CPtr)-1;
static hios_supervisor_ipc_area_t *hios_supervisor_ipc_area;
static seL4_Uint32 hios_supervisor_notification_tag;
static bool hios_fault_injection_supervisor_scope;
static bool hios_fault_injection_pm_vfs_scope;
#ifndef HIOS_FAULT_INJECT_OPERATION
#define HIOS_FAULT_INJECT_OPERATION 0u
#endif
#ifndef HIOS_FAULT_INJECT_OCCURRENCE
#define HIOS_FAULT_INJECT_OCCURRENCE 1u
#endif
#ifndef HIOS_FAULT_INJECT_STARTUP_ABORT
#define HIOS_FAULT_INJECT_STARTUP_ABORT 0
#endif
#ifndef HIOS_FAULT_INJECT_DISPLAY_AFTER_READY
#define HIOS_FAULT_INJECT_DISPLAY_AFTER_READY 0
#endif
#ifndef HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT
#define HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT 0
#endif
#ifndef HIOS_ALLOW_NONINVARIANT_TSC_TEST_ONLY
#define HIOS_ALLOW_NONINVARIANT_TSC_TEST_ONLY 0
#endif
static hios_fault_injector_t hios_fault_injector = {
    .operation = HIOS_FAULT_INJECT_OPERATION,
    .fail_on_occurrence = HIOS_FAULT_INJECT_OCCURRENCE,
    .matching_calls = 0,
    .triggered = 0
};
static seL4_CPtr hios_supervisor_source_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_supervisor_cnode_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_supervisor_tcb_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_supervisor_shared_owner_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_supervisor_vspace_slots[HIOS_SERVICE_VSPACE_SLOT_COUNT];
static seL4_Word hios_supervisor_rpc_id = 1000;
static seL4_Word hios_guardian_event_sequence = 1000;
static seL4_CPtr hios_framebuffer_page_table_source_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_framebuffer_page_table_slot = (seL4_CPtr)-1;
static uint64_t hios_framebuffer_page_table_vaddr;
static bool hios_framebuffer_page_table_mapped;
static seL4_CPtr hios_display_response_notification_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_display_tcb_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_display_cnode_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_display_shared_owner_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_display_source_slot = (seL4_CPtr)-1;
static seL4_CPtr hios_display_vspace_slots[HIOS_SERVICE_VSPACE_SLOT_COUNT];
static volatile hios_display_ipc_area_t *hios_display_ipc_area;
static seL4_Word hios_display_generation;
static seL4_Word hios_display_next_sequence;
static bool hios_display_service_resident;
static uint16_t hios_child_rx_page_count;

/* The first physical input experiment grants only passive access to i8042
 * status/data ports in the root bootstrap. No IRQ, DMA, or device delegation. */
typedef struct {
    seL4_CPtr data_port_cap;
    seL4_CPtr status_port_cap;
} hios_i8042_port_context_t;
static hios_i8042_port_context_t hios_i8042_ports;
static hios_input_broker_t hios_input_broker;
static hios_input_i8042_t hios_input_i8042;
static uint64_t hios_input_tsc_base;
static uint64_t hios_input_last_timestamp_ns;
static bool hios_input_i8042_ready;
static bool hios_input_mouse_available;
static bool hios_input_i8042_setup_attempted;
static bool hios_desktop_interactive_ready;
static bool hios_input_user_activity_seen;


typedef enum {
    HIOS_TSC_DIAG_STATUS_UNRECORDED = 0,
    HIOS_TSC_DIAG_STATUS_READY,
    HIOS_TSC_DIAG_STATUS_UNAVAILABLE,
    HIOS_TSC_DIAG_STATUS_INVALID
} hios_tsc_diag_status_t;

static hios_tsc_diag_status_t hios_tsc_diag_status =
    HIOS_TSC_DIAG_STATUS_UNRECORDED;
static uint32_t hios_tsc_diag_frequency_mhz;

#if CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS != HIOS_EXPECTED_MAX_UNTYPED_CAPS
#error "HIOS bootstrap profile and generated seL4 BootInfo capacity differ"
#endif

typedef struct {
    seL4_CPtr cap;
    seL4_Word descriptor_index;
    seL4_UntypedDesc descriptor;
    bool found;
} untyped_candidate_t;

extern const uint8_t hios_child_payload_elf_start[];
extern const uint8_t hios_child_payload_elf_end[];

typedef struct __attribute__((packed)) {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint64_t entry;
    uint64_t phoff;
    uint64_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;
    uint16_t phnum;
    uint16_t shentsize;
    uint16_t shnum;
    uint16_t shstrndx;
} hios_elf64_ehdr_t;

static int require_cap_tag(seL4_CPtr slot, seL4_Uint32 expected, const char *label);
static bool find_empty_root_slot_range(const seL4_BootInfo *bootinfo,
                                       seL4_Word count,
                                       seL4_CPtr *first_out);
static bool untyped_ranges_disjoint(const seL4_UntypedDesc *a,
                                    const seL4_UntypedDesc *b);
static bool hios_fault_point(hios_fault_operation_t operation);
static hios_supervisor_ipc_u64_t hios_supervisor_read_tsc(void *opaque);

static bool disjoint_from_framebuffer_page_table_source(
    const seL4_BootInfo *bootinfo, const seL4_UntypedDesc *candidate)
{
    if (hios_framebuffer_page_table_source_slot == (seL4_CPtr)-1) {
        return true;
    }
    if (candidate == NULL ||
        hios_framebuffer_page_table_source_slot < bootinfo->untyped.start ||
        hios_framebuffer_page_table_source_slot >= bootinfo->untyped.end) {
        return false;
    }
    const seL4_UntypedDesc *reserved =
        &bootinfo->untypedList[hios_framebuffer_page_table_source_slot -
                               bootinfo->untyped.start];
    return untyped_ranges_disjoint(candidate, reserved);
}

static int remember_untyped_source(seL4_CPtr slot)
{
    for (seL4_Word i = 0; i < hios_used_untyped_count; ++i) {
        if (hios_used_untyped_caps[i] == slot) {
            return 0;
        }
    }
    if (hios_used_untyped_count >=
        sizeof(hios_used_untyped_caps) / sizeof(hios_used_untyped_caps[0])) {
        puts("HIOS_SUPERVISOR_ERROR untyped_source_inventory_full");
        return -1;
    }
    hios_used_untyped_caps[hios_used_untyped_count++] = slot;
    return 0;
}

typedef struct __attribute__((packed)) {
    uint32_t type;
    uint32_t flags;
    uint64_t offset;
    uint64_t vaddr;
    uint64_t paddr;
    uint64_t filesz;
    uint64_t memsz;
    uint64_t align;
} hios_elf64_phdr_t;

#define HIOS_ELF_PT_LOAD 1u
#define HIOS_ELF_PT_DYNAMIC 2u
#define HIOS_ELF_PT_INTERP 3u
#define HIOS_ELF_PT_TLS 7u
#define HIOS_ELF_PT_GNU_STACK 0x6474e551u
#define HIOS_ELF_PF_X 1u
#define HIOS_ELF_PF_W 2u
#define HIOS_ELF_PF_R 4u

static bool child_elf_instruction_pointer_is_rx(
    const uint8_t *image_bytes, size_t image_size,
    seL4_Word instruction_pointer)
{
    if (image_bytes == NULL || image_size < sizeof(hios_elf64_ehdr_t))
        return false;
    const hios_elf64_ehdr_t *header =
        (const hios_elf64_ehdr_t *)image_bytes;
    if (header->phoff > image_size ||
        header->phnum > (image_size - (size_t)header->phoff) /
                        sizeof(hios_elf64_phdr_t))
        return false;
    const hios_elf64_phdr_t *program_headers =
        (const hios_elf64_phdr_t *)(image_bytes + (size_t)header->phoff);
    for (seL4_Word i = 0; i < header->phnum; ++i) {
        const hios_elf64_phdr_t *ph = &program_headers[i];
        if (ph->type == HIOS_ELF_PT_LOAD &&
            ph->flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_X) &&
            instruction_pointer >= ph->vaddr &&
            (uint64_t)instruction_pointer - ph->vaddr < ph->memsz)
            return true;
    }
    return false;
}

static int validate_embedded_child_elf(void)
{
    const size_t blob_size =
        (size_t)(hios_child_payload_elf_end - hios_child_payload_elf_start);
    hios_elf_validation_result_t validation = {0};
    const hios_elf_status_t status = hios_elf_validate_child(
        hios_child_payload_elf_start, blob_size,
        (size_t)1 << seL4_PageBits, &validation);
    if (status != HIOS_ELF_OK) {
        printf("HIOS_CHILD_ELF_ERROR status=%s\n",
               hios_elf_status_string(status));
        return -1;
    }

    if (validation.executable_pages == 0u ||
        validation.executable_pages > HIOS_CHILD_MAX_RX_PAGES) {
        puts("HIOS_CHILD_ELF_ERROR invalid_rx_page_count");
        return -1;
    }
    hios_child_rx_page_count = validation.executable_pages;
    printf("HIOS_CHILD_ELF_EMBEDDED size=%" PRIuPTR
           " entry=0x%" PRIx64 " load_segments=%u rx_pages=%u\n",
           (uintptr_t)blob_size, validation.entry,
           (unsigned)validation.load_segments,
           (unsigned)validation.executable_pages);
    return 0;
}

#define HIOS_CHILD_STACK_VADDR ((seL4_Word)0x007f0000u)
#define HIOS_SERVICE_STACK_EXTRA_VADDR ((seL4_Word)0x007ef000u)
#define HIOS_SERVICE_STACK_GUARD_VADDR ((seL4_Word)0x007ee000u)
#define HIOS_CHILD_IPC_VADDR ((seL4_Word)0x007e0000u)
#define HIOS_CHILD_PARENT_PROBE_VADDR ((seL4_Word)0x00400000u)
#define HIOS_CHILD_PARENT_READ_MARKER ((seL4_Word)0x504152454e545f52ULL)

typedef struct {
    seL4_CPtr frame_source;
    seL4_CPtr tcb_slot;
    seL4_CPtr pml4_slot;
    seL4_CPtr pdpt_slot;
    seL4_CPtr pd_slot;
    seL4_CPtr child_pt_slot;
    seL4_CPtr parent_pt_slot;
    seL4_CPtr text_frame_slots[HIOS_CHILD_MAX_RX_PAGES];
    size_t text_page_count;
    uint32_t text_unmap_pending_mask;
    uint16_t text_unmap_token;
    seL4_CPtr rodata_frame_slot;
    seL4_CPtr data_frame_slot;
    seL4_CPtr shared_parent_frame_slot;
    seL4_CPtr shared_child_frame_slot;
    seL4_CPtr stack_frame_slot;
    seL4_CPtr ipc_frame_slot;
    hios_rollback_journal_t journal;
    uint16_t staging_frame_unmap_token;
    uint64_t frame_unmap_actions;
    uint64_t table_unmap_actions;
    uint64_t delete_actions;
    /* Four page-table objects, 24 RX frames, RO/RW/shared/stack/IPC,
     * plus the shared-frame copy and optional parent page table. */
    uint16_t delete_tokens[HIOS_CHILD_MAX_RX_PAGES + 16u];
    size_t delete_count;
    seL4_CPtr table_slots[4];
    uint8_t table_kinds[4];
    uint16_t table_tokens[4];
    size_t table_count;
    uint16_t suspend_token;
    uint16_t tcb_delete_token;
    uint16_t revoke_token;
    bool tcb_running;
    bool parent_pt_reused;
    seL4_Word parent_pt_vaddr;
    seL4_Word parent_shared_vaddr;
} hios_child_vspace_context_t;

typedef struct {
    hios_pm_manager_t *manager;
    const hios_pm_app_manifest_t *app;
    uint64_t instance_id;
    uint64_t generation;
} hios_pm_launch_context_t;

static int hios_pm_launch_transition(
    const hios_pm_launch_context_t *launch,
    hios_pm_process_state_t next_state,
    int32_t failure_reason)
{
    if (launch == NULL || launch->manager == NULL ||
        launch->instance_id == 0u || launch->generation == 0u)
        return -1;
    const hios_pm_status_t status = hios_pm_manager_transition(
        launch->manager, launch->instance_id, launch->generation,
        next_state, failure_reason);
    printf("HIOS_PM_TRANSITION app_id=%" PRIu32
           " instance=%" PRIu64 " generation=%" PRIu64
           " state=%u status=%s\n",
           launch->app != NULL ? launch->app->app_id : 0u,
           launch->instance_id, launch->generation,
           (unsigned)next_state, hios_pm_status_string(status));
    return status == HIOS_PM_OK ? 0 : -1;
}

static int hios_pm_reclaim_accounted_resources(
    const hios_pm_launch_context_t *launch)
{
    hios_pm_process_record_t record;
    if (launch == NULL || launch->manager == NULL ||
        hios_pm_manager_query(launch->manager, launch->instance_id,
                              launch->generation, &record) != HIOS_PM_OK ||
        record.state != HIOS_PM_PROCESS_REVOKED)
        return -1;
    for (size_t kind = 0u; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        if (record.resource_used[kind] == 0u) continue;
        const hios_pm_status_t released = hios_pm_manager_release_resource(
            launch->manager, launch->instance_id, launch->generation,
            kind, record.resource_used[kind]);
        if (released != HIOS_PM_OK) {
            printf("HIOS_PM_RECLAIM_ERROR kind=%zu status=%s\n",
                   kind, hios_pm_status_string(released));
            return -1;
        }
    }
    return hios_pm_launch_transition(launch, HIOS_PM_PROCESS_RECLAIMED, 0);
}

static int hios_pm_retype_accounted(
    const hios_pm_launch_context_t *launch,
    seL4_CPtr untyped, seL4_Word object_type, seL4_Word size_bits,
    seL4_CPtr destination, const char *name,
    size_t resource_kind, hios_resource_word_t amount)
{
    if (launch == NULL || launch->manager == NULL ||
        launch->instance_id == 0u || launch->generation == 0u ||
        name == NULL || resource_kind >= HIOS_RESOURCE_KIND_COUNT ||
        amount == 0u ||
        seL4_DebugCapIdentify(destination) != HIOS_CAP_TAG_NULL)
        return -1;

    const hios_pm_status_t reserved = hios_pm_manager_reserve_resource(
        launch->manager, launch->instance_id, launch->generation,
        resource_kind, amount);
    if (reserved != HIOS_PM_OK) {
        printf("HIOS_PM_ALLOCATION_DENIED instance=%" PRIu64
               " generation=%" PRIu64 " kind=%zu amount=%" PRIu64
               " object=%s status=%s\n",
               launch->instance_id, launch->generation, resource_kind,
               (uint64_t)amount, name, hios_pm_status_string(reserved));
        return -1;
    }

    const seL4_Error result = seL4_Untyped_Retype(
        untyped, object_type, size_bits,
        seL4_CapInitThreadCNode, 0, 0, destination, 1);
    const seL4_Uint32 tag = seL4_DebugCapIdentify(destination);
    if (result != seL4_NoError || tag == HIOS_CAP_TAG_NULL) {
        if (result != seL4_NoError && tag == HIOS_CAP_TAG_NULL) {
            const hios_pm_status_t released = hios_pm_manager_release_resource(
                launch->manager, launch->instance_id, launch->generation,
                resource_kind, amount);
            if (released != HIOS_PM_OK) {
                printf("HIOS_PM_ALLOCATION_ROLLBACK_ERROR instance=%" PRIu64
                       " generation=%" PRIu64 " kind=%zu status=%s\n",
                       launch->instance_id, launch->generation, resource_kind,
                       hios_pm_status_string(released));
            }
        } else {
            puts("HIOS_PM_ALLOCATION_UNCERTAIN reservation_retained=1");
        }
        printf("HIOS_PM_ALLOCATION_RETYPE_FAILED object=%s result=%u cap_tag=%u\n",
               name, (unsigned)result, (unsigned)tag);
        return -1;
    }

    printf("HIOS_PM_ALLOCATION_COMMITTED instance=%" PRIu64
           " generation=%" PRIu64 " kind=%zu amount=%" PRIu64
           " object=%s cap_tag=%u\n",
           launch->instance_id, launch->generation, resource_kind,
           (uint64_t)amount, name, (unsigned)tag);
    return 0;
}

static int retype_child_object(
    const hios_pm_launch_context_t *launch,
    seL4_CPtr untyped, seL4_Word object_type, seL4_Word size_bits,
    seL4_CPtr destination, const char *name,
    size_t resource_kind, hios_resource_word_t amount)
{
    return hios_pm_retype_accounted(
        launch, untyped, object_type, size_bits, destination,
        name, resource_kind, amount);
}

static int map_child_frame(seL4_CPtr frame, seL4_CPtr vspace, seL4_Word vaddr,
                           seL4_CapRights_t rights, const char *name)
{
    const seL4_Error result = hios_fault_point(HIOS_FAULT_OP_FRAME_MAP)
        ? seL4_InvalidArgument
        : seL4_X86_Page_Map(
            frame, vspace, vaddr, rights, seL4_X86_Default_VMAttributes);
    if (result != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR page_map_failed name=%s vaddr=0x%" PRIxPTR " result=%u\n",
               name, (uintptr_t)vaddr, (unsigned)result);
        return -1;
    }
    return 0;
}

static int unmap_child_frame(seL4_CPtr frame, const char *name)
{
    const seL4_Error result = hios_fault_point(HIOS_FAULT_OP_FRAME_UNMAP)
        ? seL4_InvalidArgument : seL4_X86_Page_Unmap(frame);
    if (result != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR page_unmap_failed name=%s result=%u\n",
               name, (unsigned)result);
        return -1;
    }
    return 0;
}


enum {
    HIOS_CHILD_TABLE_PDPT = 1,
    HIOS_CHILD_TABLE_PD = 2,
    HIOS_CHILD_TABLE_PT = 3,
    HIOS_CHILD_TABLE_PARENT_PT = 4
};

static int child_rollback_suspend(void *opaque, uintptr_t resource)
{
    (void)resource;
    hios_child_vspace_context_t *ctx = opaque;
    if (ctx == NULL) {
        return -1;
    }
    if (!ctx->tcb_running) {
        return 0;
    }
    const seL4_Error error = seL4_TCB_Suspend(ctx->tcb_slot);
    if (error != seL4_NoError) {
        printf("HIOS_VSPACE_ROLLBACK suspend_tcb_failed result=%u\n",
               (unsigned)error);
        return -1;
    }
    ctx->tcb_running = false;
    return 0;
}

static int child_rollback_unmap_frame(void *opaque, uintptr_t resource)
{
    (void)opaque;
    return seL4_X86_Page_Unmap((seL4_CPtr)resource) == seL4_NoError ? 0 : -1;
}

/*
 * The child ELF RX segment can span twenty-four pages. One rollback action owns
 * the whole RX page set, while a bitmask records exactly which frames were
 * mapped. Successful unmaps clear their bits immediately so a retry never
 * repeats completed work.
 */
static int child_rollback_unmap_text_pages(void *opaque, uintptr_t resource)
{
    (void)resource;
    hios_child_vspace_context_t *ctx = opaque;
    if (ctx == NULL) return -1;
    for (size_t page = ctx->text_page_count; page > 0u; --page) {
        const size_t index = page - 1u;
        const uint32_t bit = UINT32_C(1) << index;
        if ((ctx->text_unmap_pending_mask & bit) == 0u) continue;
        if (child_rollback_unmap_frame(
                ctx, (uintptr_t)ctx->text_frame_slots[index]) != 0)
            return -1;
        ctx->text_unmap_pending_mask &= ~bit;
    }
    return ctx->text_unmap_pending_mask == 0u ? 0 : -1;
}

static int child_rollback_unmap_table(void *opaque, uintptr_t resource)
{
    hios_child_vspace_context_t *ctx = opaque;
    const size_t index = (size_t)resource;
    if (ctx == NULL || index >= ctx->table_count) {
        return -1;
    }
    seL4_Error error = seL4_InvalidArgument;
    switch (ctx->table_kinds[index]) {
    case HIOS_CHILD_TABLE_PDPT:
        error = seL4_X86_PDPT_Unmap(ctx->table_slots[index]);
        break;
    case HIOS_CHILD_TABLE_PD:
        error = seL4_X86_PageDirectory_Unmap(ctx->table_slots[index]);
        break;
    case HIOS_CHILD_TABLE_PT:
    case HIOS_CHILD_TABLE_PARENT_PT:
        error = seL4_X86_PageTable_Unmap(ctx->table_slots[index]);
        break;
    default:
        return -1;
    }
    if (error != seL4_NoError) {
        printf("HIOS_VSPACE_ROLLBACK unmap_table_failed kind=%u slot=%" PRIuPTR
               " result=%u\n", (unsigned)ctx->table_kinds[index],
               (uintptr_t)ctx->table_slots[index], (unsigned)error);
        return -1;
    }
    return 0;
}

static int child_rollback_delete_cap(void *opaque, uintptr_t resource)
{
    (void)opaque;
    const seL4_CPtr slot = (seL4_CPtr)resource;
    if (seL4_DebugCapIdentify(slot) == HIOS_CAP_TAG_NULL) {
        return 0;
    }
    return seL4_CNode_Delete(seL4_CapInitThreadCNode,
                             slot, seL4_WordBits) == seL4_NoError ? 0 : -1;
}

static int child_rollback_revoke_source(void *opaque, uintptr_t resource)
{
    (void)opaque;
    return seL4_CNode_Revoke(seL4_CapInitThreadCNode,
                             (seL4_CPtr)resource, seL4_WordBits) == seL4_NoError
        ? 0 : -1;
}

static int child_reserve_action(hios_child_vspace_context_t *ctx,
                                hios_rollback_fn callback,
                                uintptr_t resource,
                                uint16_t *token_out)
{
    if (ctx == NULL || token_out == NULL ||
        hios_rollback_push(&ctx->journal, callback, ctx, resource,
                           HIOS_ROLLBACK_NO_DEPENDENCIES, token_out) !=
            HIOS_ROLLBACK_OK) {
        puts("HIOS_VSPACE_ERROR rollback_journal_reservation_failed");
        return -1;
    }
    return 0;
}

static int child_add_delete_action(hios_child_vspace_context_t *ctx,
                                   seL4_CPtr slot)
{
    if (ctx->delete_count >= sizeof(ctx->delete_tokens) /
                             sizeof(ctx->delete_tokens[0])) {
        return -1;
    }
    uint16_t token = 0;
    if (child_reserve_action(ctx, child_rollback_delete_cap,
                             (uintptr_t)slot, &token) != 0) {
        return -1;
    }
    ctx->delete_tokens[ctx->delete_count++] = token;
    ctx->delete_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    return 0;
}

static int child_retype_object(
    hios_child_vspace_context_t *ctx,
    const hios_pm_launch_context_t *launch,
    seL4_CPtr untyped, seL4_Word object_type, seL4_CPtr destination,
    const char *name, size_t resource_kind, hios_resource_word_t amount)
{
    if (ctx == NULL || child_add_delete_action(ctx, destination) != 0)
        return -1;
    if (retype_child_object(launch, untyped, object_type, 0u,
            destination, name, resource_kind, amount) == 0) {
        printf("HIOS_VSPACE_RETYPE name=%s slot=%" PRIuPTR " result=0\n",
               name, (uintptr_t)destination);
        return 0;
    }
    if (seL4_DebugCapIdentify(destination) == HIOS_CAP_TAG_NULL) {
        const uint16_t token = ctx->delete_tokens[ctx->delete_count - 1u];
        (void)hios_rollback_mark_complete(&ctx->journal, token);
    }
    return -1;
}

static int child_copy_cap(hios_child_vspace_context_t *ctx,
                          seL4_CPtr source, seL4_CPtr destination,
                          const char *name)
{
    if (child_add_delete_action(ctx, destination) != 0) {
        return -1;
    }
    const seL4_Error error = seL4_CNode_Copy(
        seL4_CapInitThreadCNode, destination, seL4_WordBits,
        seL4_CapInitThreadCNode, source, seL4_WordBits, seL4_ReadWrite);
    if (error == seL4_NoError &&
        seL4_DebugCapIdentify(destination) != HIOS_CAP_TAG_NULL) {
        return 0;
    }
    printf("HIOS_VSPACE_ERROR %s_copy_failed result=%u\n",
           name, (unsigned)error);
    if (seL4_DebugCapIdentify(destination) == HIOS_CAP_TAG_NULL) {
        const uint16_t token = ctx->delete_tokens[ctx->delete_count - 1u];
        (void)hios_rollback_mark_complete(&ctx->journal, token);
    }
    return -1;
}

static int child_track_frame_map(hios_child_vspace_context_t *ctx,
                                 seL4_CPtr frame, seL4_CPtr vspace,
                                 seL4_Word vaddr, seL4_CapRights_t rights,
                                 const char *name, uint16_t *token_out)
{
    uint16_t token = 0;
    size_t text_page = HIOS_CHILD_MAX_RX_PAGES;
    const bool text_rx = name != NULL && strcmp(name, "text_rx") == 0;
    if (text_rx) {
        for (size_t page = 0u; page < ctx->text_page_count; ++page) {
            if (ctx->text_frame_slots[page] == frame) {
                text_page = page;
                break;
            }
        }
        if (text_page >= ctx->text_page_count)
            return -1;
        token = ctx->text_unmap_token;
        if (token == 0u) {
            if (child_reserve_action(ctx, child_rollback_unmap_text_pages,
                                     0u, &token) != 0)
                return -1;
            ctx->text_unmap_token = token;
            ctx->frame_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
        }
    } else {
        if (child_reserve_action(ctx, child_rollback_unmap_frame,
                                 (uintptr_t)frame, &token) != 0)
            return -1;
        ctx->frame_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    }

    if (map_child_frame(frame, vspace, vaddr, rights, name) != 0) {
        if (!text_rx)
            (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    if (text_rx)
        ctx->text_unmap_pending_mask |= UINT32_C(1) << text_page;
    if (token_out != NULL) *token_out = token;
    return 0;
}

static int child_unmap_frame_now(hios_child_vspace_context_t *ctx,
                                 seL4_CPtr frame, uint16_t token,
                                 const char *name)
{
    if (unmap_child_frame(frame, name) != 0) {
        return -1;
    }
    return hios_rollback_mark_complete(&ctx->journal, token) ==
        HIOS_ROLLBACK_OK ? 0 : -1;
}

/*
 * Parent staging is a synchronous map/fill/unmap operation. Reuse one
 * rollback token across sequential frames instead of consuming one permanent
 * journal entry per ELF page. The inverse remains armed for exactly the frame
 * currently mapped; a failed unmap therefore remains retryable.
 */
static int child_track_staging_frame_map(hios_child_vspace_context_t *ctx,
                                         seL4_CPtr frame, seL4_Word vaddr,
                                         uint16_t *token_out)
{
    if (ctx == NULL || token_out == NULL) {
        return -1;
    }
    uint16_t token = ctx->staging_frame_unmap_token;
    if (token == 0u) {
        if (child_reserve_action(ctx, child_rollback_unmap_frame,
                                 (uintptr_t)frame, &token) != 0) {
            return -1;
        }
        ctx->staging_frame_unmap_token = token;
        ctx->frame_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    } else if (hios_rollback_rearm(&ctx->journal, token,
                                   (uintptr_t)frame) != HIOS_ROLLBACK_OK) {
        puts("HIOS_VSPACE_ERROR staging_unmap_action_rearm_failed");
        return -1;
    }
    if (map_child_frame(frame, seL4_CapInitThreadVSpace, vaddr,
                        seL4_ReadWrite, "parent_staging") != 0) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    *token_out = token;
    return 0;
}

static int child_track_table_map(hios_child_vspace_context_t *ctx,
                                 uint8_t kind, seL4_CPtr slot,
                                 seL4_CPtr vspace, seL4_Word vaddr)
{
    if (ctx->table_count >= 4u) {
        return -1;
    }
    const size_t index = ctx->table_count;
    ctx->table_slots[index] = slot;
    ctx->table_kinds[index] = kind;
    uint16_t token = 0;
    if (child_reserve_action(ctx, child_rollback_unmap_table,
                             (uintptr_t)index, &token) != 0) {
        return -1;
    }
    ctx->table_tokens[index] = token;
    ctx->table_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    ctx->table_count++;

    seL4_Error error = seL4_InvalidArgument;
    switch (kind) {
    case HIOS_CHILD_TABLE_PDPT:
        error = seL4_X86_PDPT_Map(slot, vspace, vaddr,
                                  seL4_X86_Default_VMAttributes);
        break;
    case HIOS_CHILD_TABLE_PD:
        error = seL4_X86_PageDirectory_Map(slot, vspace, vaddr,
                                           seL4_X86_Default_VMAttributes);
        break;
    case HIOS_CHILD_TABLE_PT:
    case HIOS_CHILD_TABLE_PARENT_PT:
        error = seL4_X86_PageTable_Map(slot, vspace, vaddr,
                                       seL4_X86_Default_VMAttributes);
        break;
    default:
        break;
    }
    if (error != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR table_map_failed kind=%u result=%u\n",
               (unsigned)kind, (unsigned)error);
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    return 0;
}

static int child_set_dependencies(hios_child_vspace_context_t *ctx)
{
    const uint64_t suspend_dependency = ctx->suspend_token == 0 ? 0 :
        HIOS_ROLLBACK_DEPENDENCY(ctx->suspend_token);
    const uint64_t tcb_delete_dependency = ctx->tcb_delete_token == 0 ? 0 :
        HIOS_ROLLBACK_DEPENDENCY(ctx->tcb_delete_token);
    for (uint16_t token = 1; token <= ctx->journal.count; ++token) {
        hios_rollback_action_t *action = &ctx->journal.actions[token - 1u];
        if (action->token != token || action->pending == 0) {
            continue;
        }
        uint64_t dependencies = action->dependencies;
        if (token == ctx->tcb_delete_token) {
            dependencies = suspend_dependency;
        } else if ((ctx->frame_unmap_actions & HIOS_ROLLBACK_DEPENDENCY(token)) != 0) {
            dependencies = suspend_dependency | tcb_delete_dependency;
        } else if ((ctx->table_unmap_actions &
                    HIOS_ROLLBACK_DEPENDENCY(token)) != 0) {
            dependencies = ctx->frame_unmap_actions | suspend_dependency |
                           tcb_delete_dependency;
            for (size_t i = 0; i < ctx->table_count; ++i) {
                if (ctx->table_tokens[i] != token) {
                    continue;
                }
                if (ctx->table_kinds[i] == HIOS_CHILD_TABLE_PD) {
                    for (size_t j = 0; j < ctx->table_count; ++j) {
                        if (ctx->table_kinds[j] == HIOS_CHILD_TABLE_PT) {
                            dependencies |= HIOS_ROLLBACK_DEPENDENCY(ctx->table_tokens[j]);
                        }
                    }
                } else if (ctx->table_kinds[i] == HIOS_CHILD_TABLE_PDPT) {
                    for (size_t j = 0; j < ctx->table_count; ++j) {
                        if (ctx->table_kinds[j] == HIOS_CHILD_TABLE_PT ||
                            ctx->table_kinds[j] == HIOS_CHILD_TABLE_PD) {
                            dependencies |= HIOS_ROLLBACK_DEPENDENCY(ctx->table_tokens[j]);
                        }
                    }
                }
                break;
            }
        } else if ((ctx->delete_actions &
                    HIOS_ROLLBACK_DEPENDENCY(token)) != 0) {
            dependencies = ctx->frame_unmap_actions |
                           ctx->table_unmap_actions | suspend_dependency |
                           tcb_delete_dependency;
        } else if (token == ctx->revoke_token) {
            dependencies = ctx->delete_actions;
        }
        if (dependencies != action->dependencies &&
            hios_rollback_set_dependencies(&ctx->journal, token,
                                           dependencies) != HIOS_ROLLBACK_OK) {
            return -1;
        }
    }
    return 0;
}

static int child_populate_frame_from_image(
    hios_child_vspace_context_t *ctx,
    const uint8_t *image_bytes, size_t image_size,
    seL4_CPtr frame, seL4_Word vaddr,
    uint64_t file_offset, uint64_t file_size)
{
    const uint64_t page_size = (uint64_t)1u << seL4_PageBits;
    if (image_bytes == NULL || image_size == 0u ||
        file_offset > image_size ||
        file_size > (uint64_t)image_size - file_offset ||
        file_size > page_size) {
        puts("HIOS_VSPACE_ERROR registered_image_segment_bounds");
        return -1;
    }
    uint16_t token = 0;
    if (child_track_staging_frame_map(ctx, frame, vaddr, &token) != 0)
        return -1;
    volatile uint8_t *destination = (volatile uint8_t *)(uintptr_t)vaddr;
    for (size_t i = 0; i < (size_t)page_size; ++i)
        destination[i] = 0;
    for (uint64_t i = 0; i < file_size; ++i)
        destination[i] = image_bytes[(size_t)(file_offset + i)];
    return child_unmap_frame_now(ctx, frame, token,
                                 "parent_registered_image_staging");
}

static int child_zero_parent_staging_frame(
    hios_child_vspace_context_t *ctx, seL4_CPtr frame,
    seL4_Word vaddr, bool keep_mapped)
{
    uint16_t token = 0;
    const int map_status = keep_mapped
        ? child_track_frame_map(ctx, frame, seL4_CapInitThreadVSpace,
                                vaddr, seL4_ReadWrite,
                                "parent_persistent_shared", &token)
        : child_track_staging_frame_map(ctx, frame, vaddr, &token);
    if (map_status != 0) {
        return -1;
    }
    volatile uint8_t *destination = (volatile uint8_t *)(uintptr_t)vaddr;
    const size_t page_size = (size_t)1 << seL4_PageBits;
    for (size_t i = 0; i < page_size; i++) {
        destination[i] = 0;
    }
    if (!keep_mapped) {
        return child_unmap_frame_now(ctx, frame, token, "parent_zero_staging");
    }
    return 0;
}

static int populate_frame_from_embedded_elf(seL4_CPtr frame, seL4_Word vaddr,
                                             uint64_t file_offset, uint64_t file_size)
{
    if (map_child_frame(frame, seL4_CapInitThreadVSpace, vaddr,
                        seL4_ReadWrite, "parent_elf_staging") != 0) {
        return -1;
    }
    volatile uint8_t *destination = (volatile uint8_t *)(uintptr_t)vaddr;
    const size_t page_size = (size_t)1 << seL4_PageBits;
    for (size_t i = 0; i < page_size; i++) {
        destination[i] = 0;
    }
    for (uint64_t i = 0; i < file_size; i++) {
        destination[i] = hios_child_payload_elf_start[file_offset + i];
    }
    return unmap_child_frame(frame, "parent_elf_staging");
}

static int zero_parent_staging_frame(seL4_CPtr frame, seL4_Word vaddr,
                                      bool keep_mapped)
{
    if (map_child_frame(frame, seL4_CapInitThreadVSpace, vaddr,
                        seL4_ReadWrite, "parent_zero_staging") != 0) {
        return -1;
    }
    volatile uint8_t *destination = (volatile uint8_t *)(uintptr_t)vaddr;
    const size_t page_size = (size_t)1 << seL4_PageBits;
    for (size_t i = 0; i < page_size; i++) {
        destination[i] = 0;
    }
    if (!keep_mapped) {
        return unmap_child_frame(frame, "parent_zero_staging");
    }
    return 0;
}

static int run_child_elf_in_separate_vspace(
    const seL4_BootInfo *bootinfo,
    seL4_CPtr frame_source,
    seL4_CPtr endpoint_slot,
    seL4_CPtr cnode_slot,
    seL4_CPtr tcb_slot,
    seL4_Word cspace_data,
    const hios_pm_launch_context_t *launch,
    hios_child_vspace_context_t *ctx)
{
    if (bootinfo->empty.end < bootinfo->empty.start ||
        bootinfo->empty.end - bootinfo->empty.start < HIOS_CHILD_VSPACE_SLOT_COUNT) {
        puts("HIOS_VSPACE_ERROR insufficient_empty_cspace_slots");
        return -1;
    }

    ctx->frame_source = frame_source;
    ctx->tcb_slot = tcb_slot;
    hios_rollback_init(&ctx->journal);
    ctx->staging_frame_unmap_token = 0;
    ctx->frame_unmap_actions = 0;
    ctx->table_unmap_actions = 0;
    ctx->delete_actions = 0;
    ctx->delete_count = 0;
    ctx->table_count = 0;
    ctx->suspend_token = 0;
    ctx->tcb_delete_token = 0;
    ctx->revoke_token = 0;
    ctx->tcb_running = false;

    if (launch == NULL || launch->manager == NULL || launch->app == NULL ||
        launch->app->image_bytes == NULL || launch->app->image_size == 0u ||
        launch->app->vfs_rights != 0u) {
        puts("HIOS_PM_LAUNCH_ERROR invalid_registered_application");
        return -1;
    }
    hios_pm_process_record_t process_record;
    if (hios_pm_manager_query(launch->manager, launch->instance_id,
                              launch->generation, &process_record) != HIOS_PM_OK ||
        process_record.state != HIOS_PM_PROCESS_RESERVED ||
        process_record.app_id != launch->app->app_id) {
        puts("HIOS_PM_LAUNCH_ERROR registered_instance_not_reserved");
        return -1;
    }
    const uint8_t *image_bytes = launch->app->image_bytes;
    const size_t image_size = launch->app->image_size;
    hios_elf_validation_result_t image_validation = {0};
    const hios_elf_status_t image_status = hios_elf_validate_child(
        image_bytes, image_size, (size_t)1u << seL4_PageBits,
        &image_validation);
    if (image_status != HIOS_ELF_OK) {
        printf("HIOS_PM_LAUNCH_ERROR registered_image_invalid status=%s\n",
               hios_elf_status_string(image_status));
        return -1;
    }
    const hios_elf64_ehdr_t *header =
        (const hios_elf64_ehdr_t *)image_bytes;
    const hios_elf64_phdr_t *program_headers =
        (const hios_elf64_phdr_t *)(image_bytes + (size_t)header->phoff);
    ctx->text_page_count = image_validation.executable_pages;
    if (ctx->text_page_count == 0u ||
        ctx->text_page_count > HIOS_CHILD_MAX_RX_PAGES) {
        puts("HIOS_VSPACE_ERROR invalid_child_rx_page_count");
        return -1;
    }

    const seL4_CPtr slot_base =
        bootinfo->empty.end - HIOS_CHILD_VSPACE_SLOT_COUNT;
    ctx->pml4_slot = slot_base;
    ctx->pdpt_slot = slot_base + 1u;
    ctx->pd_slot = slot_base + 2u;
    ctx->child_pt_slot = slot_base + 3u;
    ctx->parent_pt_slot = slot_base + 4u;
    ctx->parent_pt_reused = hios_framebuffer_page_table_mapped &&
        hios_framebuffer_page_table_vaddr == HIOS_CHILD_IMAGE_BASE;
    ctx->parent_pt_vaddr = ctx->parent_pt_reused
        ? (seL4_Word)HIOS_CHILD_IMAGE_BASE
        : (seL4_Word)HIOS_CHILD_PARENT_PT_ALIAS_BASE;
    ctx->parent_shared_vaddr = ctx->parent_pt_vaddr +
        ((seL4_Word)HIOS_SERVICE_SHARED_VADDR -
         (seL4_Word)HIOS_CHILD_IMAGE_BASE);
    if (ctx->parent_pt_reused) {
        ctx->parent_pt_slot = hios_framebuffer_page_table_slot;
    }
    for (size_t i = 0; i < HIOS_CHILD_MAX_RX_PAGES; ++i) {
        ctx->text_frame_slots[i] = slot_base + 5u + i;
    }
    ctx->rodata_frame_slot = slot_base + 5u + HIOS_CHILD_MAX_RX_PAGES;
    ctx->data_frame_slot = ctx->rodata_frame_slot + 1u;
    ctx->shared_parent_frame_slot = ctx->data_frame_slot + 1u;
    ctx->shared_child_frame_slot = ctx->shared_parent_frame_slot + 1u;
    ctx->stack_frame_slot = ctx->shared_child_frame_slot + 1u;
    ctx->ipc_frame_slot = ctx->stack_frame_slot + 1u;

    seL4_CPtr reserved_slots[HIOS_CHILD_VSPACE_SLOT_COUNT];
    size_t reserved_count = 0u;
    reserved_slots[reserved_count++] = ctx->pml4_slot;
    reserved_slots[reserved_count++] = ctx->pdpt_slot;
    reserved_slots[reserved_count++] = ctx->pd_slot;
    reserved_slots[reserved_count++] = ctx->child_pt_slot;
    reserved_slots[reserved_count++] = ctx->parent_pt_slot;
    for (size_t i = 0; i < HIOS_CHILD_MAX_RX_PAGES; ++i) {
        reserved_slots[reserved_count++] = ctx->text_frame_slots[i];
    }
    reserved_slots[reserved_count++] = ctx->rodata_frame_slot;
    reserved_slots[reserved_count++] = ctx->data_frame_slot;
    reserved_slots[reserved_count++] = ctx->shared_parent_frame_slot;
    reserved_slots[reserved_count++] = ctx->shared_child_frame_slot;
    reserved_slots[reserved_count++] = ctx->stack_frame_slot;
    reserved_slots[reserved_count++] = ctx->ipc_frame_slot;
    if (reserved_count != HIOS_CHILD_VSPACE_SLOT_COUNT) {
        puts("HIOS_VSPACE_ERROR internal_slot_layout_mismatch");
        return -1;
    }
    for (size_t i = 0; i < reserved_count; ++i) {
        if (ctx->parent_pt_reused && reserved_slots[i] == ctx->parent_pt_slot) {
            continue;
        }
        if (require_cap_tag(reserved_slots[i], HIOS_CAP_TAG_NULL,
                            "child_vspace_destination") != 0) {
            return -1;
        }
    }

    if (child_reserve_action(ctx, child_rollback_revoke_source,
                             (uintptr_t)frame_source, &ctx->revoke_token) != 0 ||
        child_reserve_action(ctx, child_rollback_delete_cap,
                             (uintptr_t)tcb_slot, &ctx->tcb_delete_token) != 0) {
        return -1;
    }
    if (child_retype_object(ctx, launch, frame_source, seL4_X64_PML4Object,
                            ctx->pml4_slot, "pml4", HIOS_RESOURCE_PAGE_TABLES, 1u) != 0 ||
        child_retype_object(ctx, launch, frame_source, seL4_X86_PDPTObject,
                            ctx->pdpt_slot, "pdpt", HIOS_RESOURCE_PAGE_TABLES, 1u) != 0 ||
        child_retype_object(ctx, launch, frame_source, seL4_X86_PageDirectoryObject,
                            ctx->pd_slot, "page_directory", HIOS_RESOURCE_PAGE_TABLES, 1u) != 0 ||
        child_retype_object(ctx, launch, frame_source, seL4_X86_PageTableObject,
                            ctx->child_pt_slot, "child_page_table", HIOS_RESOURCE_PAGE_TABLES, 1u) != 0) {
        return -1;
    }
    for (size_t page = 0; page < ctx->text_page_count; ++page) {
        if (child_retype_object(ctx, launch, frame_source, seL4_X86_4K,
                ctx->text_frame_slots[page], "child_text_rx_frame", HIOS_RESOURCE_FRAMES, 1u) != 0) {
            return -1;
        }
    }
    if (child_retype_object(ctx, launch, frame_source, seL4_X86_4K,
            ctx->rodata_frame_slot, "child_rodata_frame", HIOS_RESOURCE_FRAMES, 1u) != 0 ||
        child_retype_object(ctx, launch, frame_source, seL4_X86_4K,
            ctx->data_frame_slot, "child_data_frame", HIOS_RESOURCE_FRAMES, 1u) != 0 ||
        child_retype_object(ctx, launch, frame_source, seL4_X86_4K,
            ctx->shared_parent_frame_slot, "shared_parent_frame", HIOS_RESOURCE_FRAMES, 1u) != 0 ||
        child_retype_object(ctx, launch, frame_source, seL4_X86_4K,
            ctx->stack_frame_slot, "child_stack_frame", HIOS_RESOURCE_FRAMES, 1u) != 0 ||
        child_retype_object(ctx, launch, frame_source, seL4_X86_4K,
            ctx->ipc_frame_slot, "child_ipc_frame", HIOS_RESOURCE_FRAMES, 1u) != 0) {
        return -1;
    }
    if (!ctx->parent_pt_reused &&
        child_retype_object(ctx, launch, frame_source, seL4_X86_PageTableObject,
                            ctx->parent_pt_slot, "parent_shared_page_table", HIOS_RESOURCE_PAGE_TABLES, 1u) != 0) {
        return -1;
    }
    if (child_copy_cap(ctx, ctx->shared_parent_frame_slot,
                       ctx->shared_child_frame_slot, "shared_frame") != 0) {
        return -1;
    }

    const seL4_Error asid_result =
        seL4_X86_ASIDPool_Assign(seL4_CapInitThreadASIDPool, ctx->pml4_slot);
    if (asid_result != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR asid_assign_failed result=%u\n", (unsigned)asid_result);
        return -1;
    }
    if (child_track_table_map(ctx, HIOS_CHILD_TABLE_PDPT,
                              ctx->pdpt_slot, ctx->pml4_slot, 0) != 0 ||
        child_track_table_map(ctx, HIOS_CHILD_TABLE_PD,
                              ctx->pd_slot, ctx->pml4_slot, 0) != 0 ||
        child_track_table_map(ctx, HIOS_CHILD_TABLE_PT,
                              ctx->child_pt_slot, ctx->pml4_slot,
                              (seL4_Word)HIOS_CHILD_IMAGE_BASE) != 0) {
        return -1;
    }
    if (ctx->parent_pt_reused) {
        printf("HIOS_VSPACE_PARENT_PAGE_TABLE_REUSED cap_slot=%" PRIuPTR
               " vaddr=0x600000 source=gop_framebuffer result=0\n",
               (uintptr_t)ctx->parent_pt_slot);
    } else if (child_track_table_map(ctx, HIOS_CHILD_TABLE_PARENT_PT,
                                     ctx->parent_pt_slot,
                                     seL4_CapInitThreadVSpace,
                                     ctx->parent_pt_vaddr) != 0) {
        return -1;
    }

    for (seL4_Word i = 0; i < header->phnum; ++i) {
        const hios_elf64_phdr_t *ph = &program_headers[i];
        if (ph->type != HIOS_ELF_PT_LOAD) {
            continue;
        }
        if (ph->flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_X)) {
            const seL4_CapRights_t rx_rights =
                seL4_X86_CapRights_setExecute(seL4_CanRead, 1);
            const size_t page_size = (size_t)1u << seL4_PageBits;
            for (size_t page = 0; page < ctx->text_page_count; ++page) {
                const uint64_t page_offset = (uint64_t)page * page_size;
                const uint64_t remaining = ph->filesz > page_offset
                    ? ph->filesz - page_offset : 0u;
                const uint64_t file_chunk = remaining > page_size
                    ? page_size : remaining;
                const seL4_Word page_vaddr =
                    (seL4_Word)(ph->vaddr + page_offset);
                const seL4_CPtr frame_slot = ctx->text_frame_slots[page];
                if (child_populate_frame_from_image(
                        ctx, image_bytes, image_size, frame_slot,
                        HIOS_SERVICE_STAGING_VADDR,
                        ph->offset + page_offset, file_chunk) != 0) {
                    return -1;
                }
                const seL4_Error seal_result =
                    seL4_X86_Page_MakeExecutable(frame_slot);
                printf("HIOS_CHILD_FRAME_SEAL name=text_rx page=%zu vaddr=0x%" PRIxPTR
                       " result=%u\n", page, (uintptr_t)page_vaddr,
                       (unsigned)seal_result);
                if (seal_result != seL4_NoError) {
                    puts("HIOS_VSPACE_ERROR executable_frame_seal_failed");
                    return -1;
                }
                if (child_track_frame_map(ctx, frame_slot, ctx->pml4_slot,
                        page_vaddr, rx_rights, "text_rx", NULL) != 0) {
                    return -1;
                }
                printf("HIOS_CHILD_SEGMENT_PAGE_MAPPED name=text_rx page=%zu vaddr=0x%" PRIxPTR
                       " file_bytes=%" PRIu64 "\n",
                       page, (uintptr_t)page_vaddr, file_chunk);
            }
            continue;
        }

        seL4_CPtr frame_slot;
        seL4_CapRights_t child_rights;
        const char *segment_name;
        if (ph->flags == HIOS_ELF_PF_R) {
            frame_slot = ctx->rodata_frame_slot;
            child_rights = seL4_CanRead;
            segment_name = "rodata_r_nx";
        } else if (ph->flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_W)) {
            frame_slot = ctx->data_frame_slot;
            child_rights = seL4_ReadWrite;
            segment_name = "data_rw_nx";
        } else {
            puts("HIOS_VSPACE_ERROR unexpected_child_segment_flags");
            return -1;
        }
        if (child_populate_frame_from_image(
                ctx, image_bytes, image_size, frame_slot,
                HIOS_SERVICE_STAGING_VADDR,
                ph->offset, ph->filesz) != 0 ||
            child_track_frame_map(ctx, frame_slot, ctx->pml4_slot,
                (seL4_Word)ph->vaddr, child_rights, segment_name, NULL) != 0) {
            return -1;
        }
        printf("HIOS_CHILD_SEGMENT_MAPPED name=%s vaddr=0x%" PRIxPTR
               " filesz=%" PRIuPTR " memsz=%" PRIuPTR "\n",
               segment_name, (uintptr_t)ph->vaddr,
               (uintptr_t)ph->filesz, (uintptr_t)ph->memsz);
    }

    if (child_zero_parent_staging_frame(ctx, ctx->shared_parent_frame_slot,
                                        ctx->parent_shared_vaddr, true) != 0 ||
        child_track_frame_map(ctx, ctx->shared_child_frame_slot, ctx->pml4_slot,
                              0x00720000u, seL4_ReadWrite,
                              "shared_child_rw_nx", NULL) != 0 ||
        child_zero_parent_staging_frame(ctx, ctx->stack_frame_slot,
                                        HIOS_CHILD_STACK_VADDR, false) != 0 ||
        child_track_frame_map(ctx, ctx->stack_frame_slot, ctx->pml4_slot,
                              HIOS_CHILD_STACK_VADDR, seL4_ReadWrite,
                              "stack_rw_nx", NULL) != 0 ||
        child_zero_parent_staging_frame(ctx, ctx->ipc_frame_slot,
                                        HIOS_CHILD_IPC_VADDR, false) != 0 ||
        child_track_frame_map(ctx, ctx->ipc_frame_slot, ctx->pml4_slot,
                              HIOS_CHILD_IPC_VADDR, seL4_ReadWrite,
                              "ipc_rw_nx", NULL) != 0) {
        return -1;
    }

    const seL4_Error configure = seL4_TCB_Configure(
        tcb_slot, 2, cnode_slot, cspace_data,
        ctx->pml4_slot, 0, HIOS_CHILD_IPC_VADDR, ctx->ipc_frame_slot);
    if (configure != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR child_tcb_configure_failed result=%u\n", (unsigned)configure);
        return -1;
    }

    seL4_UserContext registers = {0};
    registers.rip = (seL4_Word)header->entry;
    registers.rsp = HIOS_CHILD_STACK_VADDR + (((seL4_Word)1 << seL4_PageBits) - 16);
    registers.rflags = 0x202;
    const seL4_Error write_registers =
        seL4_TCB_WriteRegisters(tcb_slot, false, 0, 9, &registers);
    if (write_registers != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR child_register_setup_failed result=%u\n", (unsigned)write_registers);
        return -1;
    }
    const seL4_Error child_tls_base =
        seL4_TCB_SetTLSBase(tcb_slot, (seL4_Word)HIOS_CHILD_TLS_BASE);
    if (child_tls_base != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR child_tls_base_failed result=%u\n",
               (unsigned)child_tls_base);
        return -1;
    }
    if (hios_pm_launch_transition(launch,
                                  HIOS_PM_PROCESS_CONSTRUCTED, 0) != 0)
        return -1;
    if (child_reserve_action(ctx, child_rollback_suspend, 0,
                             &ctx->suspend_token) != 0 ||
        child_set_dependencies(ctx) != 0) {
        return -1;
    }
    const seL4_Error resume = seL4_TCB_Resume(tcb_slot);
    if (resume != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR child_resume_failed result=%u\n", (unsigned)resume);
        (void)hios_rollback_mark_complete(&ctx->journal, ctx->suspend_token);
        ctx->suspend_token = 0;
        return -1;
    }
    ctx->tcb_running = true;
    if (hios_pm_launch_transition(launch,
                                  HIOS_PM_PROCESS_STARTED, 0) != 0) {
        (void)seL4_TCB_Suspend(tcb_slot);
        ctx->tcb_running = false;
        return -1;
    }

    seL4_Word badge = 0;
    const seL4_MessageInfo_t child_message = seL4_Recv(endpoint_slot, &badge);
    const seL4_Word child_message_label = seL4_MessageInfo_get_label(child_message);
    const seL4_Word child_message_length = seL4_MessageInfo_get_length(child_message);
    const seL4_Word child_message_word = seL4_GetMR(0);
    volatile seL4_Word *shared =
        (volatile seL4_Word *)(uintptr_t)ctx->parent_shared_vaddr;
    const seL4_Word expected_private =
        (seL4_Word)0x5052495641544531ULL + (seL4_Word)0x4348494c44524f31ULL;
    const seL4_Word expected_shared =
        (seL4_Word)0x48494f5356535041ULL ^ expected_private;
    printf("HIOS_CHILD_ISOLATED_IPC label=0x%" PRIxPTR
           " length=%" PRIuPTR " badge=%" PRIuPTR
           " mr0=0x%" PRIxPTR " shared=0x%" PRIxPTR "\n",
           (uintptr_t)child_message_label, (uintptr_t)child_message_length,
           (uintptr_t)badge, (uintptr_t)child_message_word, (uintptr_t)shared[0]);
    if (child_message_label != (seL4_Word)0x48494f53u ||
        child_message_length != 1 || child_message_word != expected_shared ||
        shared[0] != expected_shared) {
        puts("HIOS_VSPACE_ERROR isolated_child_shared_ipc_mismatch");
        return -1;
    }
    if (hios_pm_launch_transition(launch,
                                  HIOS_PM_PROCESS_RUNNING, 0) != 0) {
        (void)seL4_TCB_Suspend(tcb_slot);
        ctx->tcb_running = false;
        return -1;
    }

    const seL4_MessageInfo_t parent_memory_fault = seL4_Recv(endpoint_slot, &badge);
    const seL4_Word fault_ip = seL4_GetMR(seL4_VMFault_IP);
    const seL4_Word fault_address = seL4_GetMR(seL4_VMFault_Addr);
    const seL4_Word prefetch_fault = seL4_GetMR(seL4_VMFault_PrefetchFault);
    printf("HIOS_CHILD_ISOLATION_FAULT label=%" PRIuPTR
           " ip=0x%" PRIxPTR " addr=0x%" PRIxPTR
           " prefetch=%" PRIuPTR " shared_marker=0x%" PRIxPTR "\n",
           (uintptr_t)seL4_MessageInfo_get_label(parent_memory_fault),
           (uintptr_t)fault_ip, (uintptr_t)fault_address,
           (uintptr_t)prefetch_fault, (uintptr_t)shared[1]);
    if (!seL4_isVMFault_tag(parent_memory_fault) ||
        fault_address != HIOS_CHILD_PARENT_PROBE_VADDR ||
        prefetch_fault != 0 ||
        !child_elf_instruction_pointer_is_rx(image_bytes, image_size, fault_ip) ||
        shared[1] != HIOS_CHILD_PARENT_READ_MARKER ||
        shared[2] != 0) {
        puts("HIOS_VSPACE_ERROR parent_memory_was_not_isolated");
        return -1;
    }

    const seL4_Error suspend_after_parent_fault = seL4_TCB_Suspend(tcb_slot);
    if (suspend_after_parent_fault == seL4_NoError) {
        ctx->tcb_running = false;
    }
    if (suspend_after_parent_fault != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR suspend_after_parent_fault_failed result=%u\n",
               (unsigned)suspend_after_parent_fault);
        return -1;
    }

    if (hios_pm_launch_transition(
            launch, HIOS_PM_PROCESS_FAULTED,
            HIOS_PM_FAILURE_PARENT_ACCESS_PROBE) != 0)
        return -1;

    /* Re-enter a fixed child-code probe that writes to the unmapped page
     * immediately below the one-page child stack (the stack guard page).
     */
    seL4_UserContext guard_registers = {0};
    guard_registers.rip = 0x00600880u;
    guard_registers.rsp = HIOS_CHILD_STACK_VADDR + (((seL4_Word)1 << seL4_PageBits) - 16);
    guard_registers.rflags = 0x202;
    const seL4_Error guard_write_registers =
        seL4_TCB_WriteRegisters(tcb_slot, false, 0, 9, &guard_registers);
    if (guard_write_registers != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR guard_probe_registers_failed result=%u\n",
               (unsigned)guard_write_registers);
        return -1;
    }
    const seL4_Error guard_resume = seL4_TCB_Resume(tcb_slot);
    if (guard_resume != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR guard_probe_resume_failed result=%u\n", (unsigned)guard_resume);
        return -1;
    }
    ctx->tcb_running = true;
    const seL4_MessageInfo_t guard_fault = seL4_Recv(endpoint_slot, &badge);
    const seL4_Word guard_fault_ip = seL4_GetMR(seL4_VMFault_IP);
    const seL4_Word guard_fault_address = seL4_GetMR(seL4_VMFault_Addr);
    const seL4_Word guard_prefetch_fault = seL4_GetMR(seL4_VMFault_PrefetchFault);
    printf("HIOS_CHILD_GUARD_FAULT label=%" PRIuPTR
           " ip=0x%" PRIxPTR " addr=0x%" PRIxPTR " prefetch=%" PRIuPTR "\n",
           (uintptr_t)seL4_MessageInfo_get_label(guard_fault),
           (uintptr_t)guard_fault_ip, (uintptr_t)guard_fault_address,
           (uintptr_t)guard_prefetch_fault);
    if (!seL4_isVMFault_tag(guard_fault) ||
        guard_fault_address != 0x007ef000u || guard_prefetch_fault != 0 ||
        guard_fault_ip < 0x00600880u || guard_fault_ip >= 0x00600900u) {
        puts("HIOS_VSPACE_ERROR stack_guard_fault_not_observed");
        return -1;
    }
    const seL4_Error suspend_after_guard_fault = seL4_TCB_Suspend(tcb_slot);
    if (suspend_after_guard_fault == seL4_NoError) {
        ctx->tcb_running = false;
    }
    if (suspend_after_guard_fault != seL4_NoError) {
        printf("HIOS_VSPACE_ERROR suspend_after_guard_fault_failed result=%u\n",
               (unsigned)suspend_after_guard_fault);
        return -1;
    }

    printf("HIOS_CHILD_VSPACE_READY separate_pml4=1 asid_assigned=1"
           " private_segments=3 private_rx_pages=%u shared_frames=1"
           " parent_memory_fault=1 guard_page_fault=1\n",
           (unsigned)ctx->text_page_count);
    return 0;
}

static int cleanup_child_elf_vspace(hios_child_vspace_context_t *ctx)
{
    if (ctx == NULL || ctx->journal.count == 0) {
        return 0;
    }
    if (child_set_dependencies(ctx) != 0) {
        puts("HIOS_VSPACE_ERROR rollback_dependency_setup_failed");
        return -1;
    }
    const hios_rollback_status_t rollback = hios_rollback_execute(&ctx->journal);
    if (rollback != HIOS_ROLLBACK_OK) {
        printf("HIOS_VSPACE_ERROR rollback_incomplete pending=%" PRIuPTR "\n",
               (uintptr_t)hios_rollback_pending_count(&ctx->journal));
        return -1;
    }

    const seL4_CPtr slots[] = {
        ctx->pml4_slot, ctx->pdpt_slot, ctx->pd_slot, ctx->child_pt_slot,
        ctx->rodata_frame_slot, ctx->data_frame_slot,
        ctx->shared_parent_frame_slot, ctx->shared_child_frame_slot,
        ctx->stack_frame_slot, ctx->ipc_frame_slot
    };
    for (size_t i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        if (require_cap_tag(slots[i], HIOS_CAP_TAG_NULL,
                            "child_vspace_slot_after_rollback") != 0) {
            return -1;
        }
    }
    for (size_t i = 0; i < HIOS_CHILD_MAX_RX_PAGES; ++i) {
        if (require_cap_tag(ctx->text_frame_slots[i], HIOS_CAP_TAG_NULL,
                            "child_text_slot_after_rollback") != 0) {
            return -1;
        }
    }
    if (!ctx->parent_pt_reused &&
        require_cap_tag(ctx->parent_pt_slot, HIOS_CAP_TAG_NULL,
                        "parent_page_table_after_rollback") != 0) {
        return -1;
    }
    if (ctx->parent_pt_reused &&
        seL4_DebugCapIdentify(ctx->parent_pt_slot) == HIOS_CAP_TAG_NULL) {
        puts("HIOS_VSPACE_ERROR reused_parent_page_table_cap_disappeared");
        return -1;
    }
    if (require_cap_tag(ctx->frame_source, HIOS_CAP_TAG_UNTYPED,
                        "frame_source_after_rollback") != 0) {
        return -1;
    }
    if (hios_rollback_clear(&ctx->journal) != HIOS_ROLLBACK_OK) {
        return -1;
    }
    puts("HIOS_CHILD_VSPACE_CLEANUP revoke_frames=0 unmap_page_tables=0 release_asid=1");
    puts("HIOS_CHILD_VSPACE_CLEANUP journal=complete retry_safe=1");
    return 0;
}

static int cleanup_child_elf_vspace_with_retries(
    hios_child_vspace_context_t *ctx)
{
    for (unsigned attempt = 0; attempt < 3u; ++attempt) {
        if (cleanup_child_elf_vspace(ctx) == 0) {
            return 0;
        }
        printf("HIOS_VSPACE_ROLLBACK retry=%u pending=%" PRIuPTR "\n",
               attempt + 1u,
               (uintptr_t)hios_rollback_pending_count(&ctx->journal));
    }
    return -1;
}

typedef struct __attribute__((packed)) {
    uint64_t addr;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
    uint8_t bpp;
    uint8_t type;
    uint16_t reserved;
    uint8_t red_field_position;
    uint8_t red_mask_size;
    uint8_t green_field_position;
    uint8_t green_mask_size;
    uint8_t blue_field_position;
    uint8_t blue_mask_size;
} hios_multiboot2_fb_t;

_Static_assert(sizeof(hios_multiboot2_fb_t) == 30,
               "HIOS seL4 framebuffer extension must preserve GOP RGB masks");
_Static_assert((1u << seL4_PageBits) == HIOS_FB_PAGE_SIZE,
               "framebuffer planner page size must match the seL4 X64 base page");

#define HIOS_FB_BANNER_VADDR 0x0000008000000000u
#define HIOS_FB_BANNER_WIDTH 84u
#define HIOS_FB_BANNER_HEIGHT 7u
#define HIOS_FB_MAX_CARVE_STEPS 128u
#define HIOS_FB_MIN_UNTYPED_BITS 4u
#define HIOS_FB_PAGE_TABLE_MIN_UNTYPED_BITS 17u
#define HIOS_FB_MAX_UNTYPED_BITS 47u

static hios_multiboot2_fb_t hios_framebuffer_info;
static bool hios_framebuffer_info_valid;
static seL4_CPtr hios_framebuffer_device_untyped_slot;
static bool hios_framebuffer_device_untyped_valid;
static bool hios_framebuffer_scanout_capable;
static bool hios_framebuffer_mapped;
static seL4_Word hios_framebuffer_page_count;
static seL4_Word hios_framebuffer_carve_step_count;
static uint8_t hios_framebuffer_carve_size_bits[HIOS_FB_MAX_CARVE_STEPS];
static uint64_t hios_framebuffer_mapping_bytes;
static char hios_debug_screen_lines[HIOS_FB_DEBUG_MAX_ROWS][HIOS_FB_DEBUG_COLS + 1u];
static seL4_Word hios_debug_screen_line_count;
static seL4_Word hios_debug_screen_row_capacity;
/* Once the desktop owns scanout, the monochrome boot console must never
 * overwrite it. Later diagnostics remain serial-only. */
static bool hios_debug_screen_sealed;

static void hios_debug_screen_log(const char *message);
static int hios_debug_screen_verify(uint64_t *checksum_out);

static int validate_bootinfo(const seL4_BootInfo *bootinfo)
{
    if (bootinfo == NULL) {
        puts("HIOS_BOOTSTRAP_ERROR bootinfo=null");
        return -1;
    }
    if (bootinfo->numNodes == 0 || bootinfo->nodeID >= bootinfo->numNodes) {
        puts("HIOS_BOOTSTRAP_ERROR node_topology_invalid");
        return -1;
    }
    if (bootinfo->untyped.end < bootinfo->untyped.start) {
        puts("HIOS_BOOTSTRAP_ERROR untyped_region_inverted");
        return -1;
    }

    const seL4_Word untyped_count = bootinfo->untyped.end - bootinfo->untyped.start;
    if (untyped_count > HIOS_EXPECTED_MAX_UNTYPED_CAPS) {
        puts("HIOS_BOOTSTRAP_ERROR untyped_count_exceeds_profile");
        return -1;
    }
    if (bootinfo->empty.end < bootinfo->empty.start) {
        puts("HIOS_BOOTSTRAP_ERROR empty_region_inverted");
        return -1;
    }
    if (bootinfo->extraBIPages.end < bootinfo->extraBIPages.start) {
        puts("HIOS_BOOTSTRAP_ERROR extra_bi_pages_region_inverted");
        return -1;
    }

    const seL4_Word extra_pages =
        bootinfo->extraBIPages.end - bootinfo->extraBIPages.start;
    const seL4_Word page_size = (seL4_Word)1 << seL4_PageBits;
    if (extra_pages > ((seL4_Word)-1) / page_size) {
        puts("HIOS_BOOTSTRAP_ERROR extra_bi_pages_capacity_overflow");
        return -1;
    }
    const seL4_Word extra_capacity = extra_pages * page_size;
    if (bootinfo->extraLen > extra_capacity) {
        puts("HIOS_BOOTSTRAP_ERROR extra_bootinfo_length_exceeds_mapped_capacity");
        return -1;
    }

    printf("HIOS_BOOTINFO node=%" PRIuPTR "/%" PRIuPTR
           " cnode_bits=%" PRIuPTR
           " untyped_slots=%" PRIuPTR
           " empty_slots=%" PRIuPTR
           " extra_bytes=%" PRIuPTR "\n",
           (uintptr_t)bootinfo->nodeID,
           (uintptr_t)bootinfo->numNodes,
           (uintptr_t)bootinfo->initThreadCNodeSizeBits,
           (uintptr_t)untyped_count,
           (uintptr_t)(bootinfo->empty.end - bootinfo->empty.start),
           (uintptr_t)bootinfo->extraLen);
    return 0;
}


static bool report_framebuffer_device_untyped(
    const seL4_BootInfo *bootinfo,
    const hios_multiboot2_fb_t *fb,
    seL4_CPtr *slot_out)
{

    /*
     * The initial BootInfo Untyped caps are created with freeIndex=0 and no
     * children. We can therefore advance one selected device Untyped to the
     * GOP address by retyping a bounded sequence of aligned child Untypeds.
     * Every child consumes exactly 2^sizeBits bytes at the current cursor.
     * The frame caps are then retyped directly from the original source cap.
     *
     * seL4 17.0.0 explicitly permits UntypedObject creation from device
     * memory and preserves the device flag in the child cap. Prefix caps are
     * retained until after frame retype so the parent freeIndex cannot reset.
     */
    const hios_framebuffer_descriptor_t display = {
        .address = fb->addr,
        .pitch = fb->pitch,
        .width = fb->width,
        .height = fb->height,
        .bpp = fb->bpp,
        .type = fb->type
    };
    hios_framebuffer_mapping_plan_t mapping_plan = {0};
    const hios_framebuffer_plan_status_t scanout_status =
        hios_framebuffer_plan_scanout_mapping(&display, &mapping_plan);
    const bool scanout_capable = scanout_status == HIOS_FB_PLAN_OK;
    hios_framebuffer_plan_status_t plan_status = scanout_status;
    if (!scanout_capable) {
        /* Preserve the diagnostic-only path when Stage 1 cannot fit the GOP mode. */
        plan_status = hios_framebuffer_plan_debug_mapping(&display, &mapping_plan);
        if (plan_status != HIOS_FB_PLAN_OK) {
            const char *reason =
                plan_status == HIOS_FB_PLAN_UNALIGNED_BASE ? "unaligned_framebuffer_base" :
                plan_status == HIOS_FB_PLAN_UNSUPPORTED_MODE ? "unsupported_debug_console_mode" :
                plan_status == HIOS_FB_PLAN_BAD_PITCH ? "unsupported_debug_console_pitch" :
                plan_status == HIOS_FB_PLAN_OUTSIDE_FRAMEBUFFER ? "banner_exceeds_framebuffer" :
                plan_status == HIOS_FB_PLAN_EXCEEDS_MAPPING_LIMIT ? "debug_surface_exceeds_mapping_limit" :
                "banner_extent_or_physical_range_overflow";
            printf("HIOS_FRAMEBUFFER_DEVICE_UNTYPED_UNAVAILABLE reason=%s status=%d\n",
                   reason, (int)plan_status);
            return false;
        }
    }
    const uint64_t map_bytes = mapping_plan.mapped_bytes;
    hios_framebuffer_scanout_capable = scanout_capable;
    printf("HIOS_FRAMEBUFFER_DEBUG_PLAN resolution=%ux%u pitch=%u panel=%ux%u "
           "required_bytes=%" PRIu64 " mapped_bytes=%" PRIu64
           " pages=%u max_pages=%u vspace_span_bytes=%" PRIu64
           " full_scanout=%u\n",
           (unsigned)fb->width, (unsigned)fb->height, (unsigned)fb->pitch,
           HIOS_FB_DEBUG_WIDTH_PIXELS, (unsigned)fb->height,
           mapping_plan.required_bytes, mapping_plan.mapped_bytes,
           (unsigned)mapping_plan.page_count, HIOS_FB_MAX_FRAME_PAGES,
           HIOS_FB_VSPACE_SPAN_BYTES, scanout_capable ? 1u : 0u);

    const uint64_t framebuffer_end = fb->addr + map_bytes;
    const seL4_Word count = bootinfo->untyped.end - bootinfo->untyped.start;
    bool covering_device_region_seen = false;
    bool carve_limit_seen = false;
    bool have_best = false;
    seL4_Word best_slot = 0;
    seL4_Word best_size_bits = 0;
    seL4_Word best_step_count = 0;
    uint8_t best_steps[HIOS_FB_MAX_CARVE_STEPS] = {0};

    for (seL4_Word i = 0; i < count; ++i) {
        const seL4_UntypedDesc descriptor = bootinfo->untypedList[i];
        const seL4_Word region_bits = descriptor.sizeBits;
        if (!descriptor.isDevice ||
            region_bits < HIOS_FB_MIN_UNTYPED_BITS ||
            region_bits > HIOS_FB_MAX_UNTYPED_BITS ||
            region_bits >= seL4_WordBits) {
            continue;
        }

        const uint64_t region_bytes = (uint64_t)1 << region_bits;
        if ((descriptor.paddr & (region_bytes - 1)) != 0 ||
            descriptor.paddr > UINT64_MAX - region_bytes) {
            continue;
        }
        const uint64_t region_end = descriptor.paddr + region_bytes;
        if (fb->addr < descriptor.paddr || framebuffer_end > region_end) {
            continue;
        }
        covering_device_region_seen = true;

        uint64_t cursor = descriptor.paddr;
        seL4_Word step_count = 0;
        uint8_t candidate_steps[HIOS_FB_MAX_CARVE_STEPS] = {0};
        bool candidate_valid = true;

        while (cursor < fb->addr) {
            const uint64_t remaining = fb->addr - cursor;
            const unsigned remaining_bits =
                63u - (unsigned)__builtin_clzll(remaining);
            const unsigned alignment_bits =
                cursor == 0 ? HIOS_FB_MAX_UNTYPED_BITS :
                (unsigned)__builtin_ctzll(cursor);
            unsigned object_bits = remaining_bits;
            if (object_bits > alignment_bits) {
                object_bits = alignment_bits;
            }
            if (object_bits > region_bits) {
                object_bits = (unsigned)region_bits;
            }
            if (object_bits < HIOS_FB_MIN_UNTYPED_BITS) {
                candidate_valid = false;
                break;
            }
            if (step_count >= HIOS_FB_MAX_CARVE_STEPS) {
                carve_limit_seen = true;
                candidate_valid = false;
                break;
            }

            const uint64_t object_bytes = (uint64_t)1 << object_bits;
            if ((cursor & (object_bytes - 1)) != 0 ||
                object_bytes > remaining) {
                candidate_valid = false;
                break;
            }
            candidate_steps[step_count++] = (uint8_t)object_bits;
            cursor += object_bytes;
        }

        if (!candidate_valid || cursor != fb->addr) {
            continue;
        }

        if (!have_best || step_count < best_step_count ||
            (step_count == best_step_count && region_bits < best_size_bits)) {
            have_best = true;
            best_slot = bootinfo->untyped.start + i;
            best_size_bits = region_bits;
            best_step_count = step_count;
            memcpy(best_steps, candidate_steps,
                   (size_t)step_count * sizeof(candidate_steps[0]));
        }
    }

    if (!have_best) {
        if (carve_limit_seen) {
            puts("HIOS_FRAMEBUFFER_DEVICE_UNTYPED_UNAVAILABLE reason=carve_step_limit");
        } else if (covering_device_region_seen) {
            puts("HIOS_FRAMEBUFFER_DEVICE_UNTYPED_UNAVAILABLE reason=unalignable_prefix");
        } else {
            puts("HIOS_FRAMEBUFFER_DEVICE_UNTYPED_UNAVAILABLE reason=no_covering_device_untyped");
        }
        return false;
    }

    *slot_out = best_slot;
    hios_framebuffer_carve_step_count = best_step_count;
    hios_framebuffer_mapping_bytes = map_bytes;
    memcpy(hios_framebuffer_carve_size_bits, best_steps,
           (size_t)best_step_count * sizeof(best_steps[0]));

    const seL4_UntypedDesc selected =
        bootinfo->untypedList[best_slot - bootinfo->untyped.start];
    const uint64_t selected_end =
        selected.paddr + ((uint64_t)1 << selected.sizeBits);
    printf("HIOS_FRAMEBUFFER_DEVICE_UNTYPED_CARVE_PLAN slot=%" PRIuPTR
           " base=0x%" PRIx64 " end=0x%" PRIx64
           " framebuffer=0x%" PRIx64 " size_bits=%u"
           " mapped_bytes=%" PRIu64 " prefix_steps=%" PRIuPTR
           " exact_base=%u\n",
           (uintptr_t)best_slot, (uint64_t)selected.paddr, selected_end,
           fb->addr, (unsigned)selected.sizeBits, map_bytes,
           (uintptr_t)best_step_count, selected.paddr == fb->addr ? 1u : 0u);
    uint64_t planned_prefix_bytes = 0;
    for (seL4_Word i = 0; i < best_step_count; ++i) {
        const uint8_t bits = best_steps[i];
        const uint64_t bytes = (uint64_t)1 << bits;
        planned_prefix_bytes += bytes;
        printf("HIOS_FRAMEBUFFER_CARVE_PLAN_STEP index=%" PRIuPTR
               " size_bits=%u bytes=%" PRIu64 "\n",
               (uintptr_t)i, (unsigned)bits, bytes);
    }
    if (planned_prefix_bytes != fb->addr - selected.paddr) {
        puts("HIOS_FRAMEBUFFER_DEVICE_UNTYPED_UNAVAILABLE reason=planner_sum_mismatch");
        hios_framebuffer_carve_step_count = 0;
        hios_framebuffer_mapping_bytes = 0;
        return false;
    }
    return true;
}

static int validate_framebuffer_bootinfo(const seL4_BootInfo *bootinfo)
{
    const uint8_t *cursor =
        (const uint8_t *)bootinfo + seL4_BootInfoFrameSize;
    seL4_Word remaining = bootinfo->extraLen;
    uint32_t tsc_frequency_mhz = 0u;
    const hios_tsc_freq_status_t tsc_status =
        hios_tsc_frequency_parse_extra(
            cursor, (size_t)remaining, &tsc_frequency_mhz);
    bool found = false;

    hios_tsc_diag_frequency_mhz = 0u;
    if (tsc_status == HIOS_TSC_FREQ_STATUS_OK) {
        hios_tsc_diag_frequency_mhz = tsc_frequency_mhz;
        hios_tsc_diag_status = HIOS_TSC_DIAG_STATUS_READY;
        printf("HIOS_TSC_FREQUENCY_INFO_READY mhz=%" PRIu32
               " source=sel4_bootinfo_integer_mhz\n",
               tsc_frequency_mhz);
    } else if (tsc_status == HIOS_TSC_FREQ_STATUS_NOT_FOUND) {
        hios_tsc_diag_status = HIOS_TSC_DIAG_STATUS_UNAVAILABLE;
        puts("HIOS_TSC_FREQUENCY_INFO_UNAVAILABLE");
    } else {
        hios_tsc_diag_status = HIOS_TSC_DIAG_STATUS_INVALID;
        puts("HIOS_BOOTSTRAP_ERROR tsc_frequency_bootinfo_invalid");
        return -1;
    }

    while (remaining > 0) {
        if (remaining < sizeof(seL4_BootInfoHeader)) {
            puts("HIOS_BOOTSTRAP_ERROR truncated_extra_bootinfo_header");
            return -1;
        }

        seL4_BootInfoHeader header;
        memcpy(&header, cursor, sizeof(header));
        if (header.len < sizeof(header) || header.len > remaining) {
            puts("HIOS_BOOTSTRAP_ERROR invalid_extra_bootinfo_chunk_length");
            return -1;
        }

        if (header.id == SEL4_BOOTINFO_HEADER_X86_FRAMEBUFFER) {
            if (found || header.len != sizeof(header) + sizeof(hios_multiboot2_fb_t)) {
                puts("HIOS_BOOTSTRAP_ERROR framebuffer_bootinfo_chunk_invalid");
                return -1;
            }

            hios_multiboot2_fb_t fb;
            memcpy(&fb, cursor + sizeof(header), sizeof(fb));

            if (fb.addr == 0 || fb.pitch == 0 || fb.width == 0 || fb.height == 0 ||
                (fb.bpp != 8 && fb.bpp != 15 && fb.bpp != 16 &&
                 fb.bpp != 24 && fb.bpp != 32) || fb.type > 2) {
                puts("HIOS_BOOTSTRAP_ERROR framebuffer_bootinfo_fields_invalid");
                return -1;
            }

            const uint64_t minimum_pitch =
                ((uint64_t)fb.width * fb.bpp + 7u) / 8u;
            const uint64_t bytes = (uint64_t)fb.pitch * fb.height;
            if (fb.pitch < minimum_pitch || bytes == 0 ||
                fb.addr > UINT64_MAX - bytes) {
                puts("HIOS_BOOTSTRAP_ERROR framebuffer_bootinfo_range_invalid");
                return -1;
            }

            hios_framebuffer_info = fb;
            hios_framebuffer_info_valid = true;
            printf("HIOS_FRAMEBUFFER_INFO_READY address=0x%" PRIx64
                   " pitch=%" PRIu32 " width=%" PRIu32
                   " height=%" PRIu32 " bpp=%u type=%u bytes=%" PRIu64
                   " reserved=%u red=%u/%u green=%u/%u blue=%u/%u\n",
                   fb.addr, fb.pitch, fb.width, fb.height,
                   (unsigned)fb.bpp, (unsigned)fb.type, bytes,
                   (unsigned)fb.reserved,
                   (unsigned)fb.red_field_position, (unsigned)fb.red_mask_size,
                   (unsigned)fb.green_field_position, (unsigned)fb.green_mask_size,
                   (unsigned)fb.blue_field_position, (unsigned)fb.blue_mask_size);
            hios_framebuffer_device_untyped_valid =
                report_framebuffer_device_untyped(
                    bootinfo, &fb, &hios_framebuffer_device_untyped_slot);
            found = true;
        }

        cursor += header.len;
        remaining -= header.len;
    }

    if (!found) {
        puts("HIOS_FRAMEBUFFER_INFO_UNAVAILABLE");
    }
    return 0;
}

static untyped_candidate_t select_smallest_ram_untyped(const seL4_BootInfo *bootinfo,
                                                        seL4_Word minimum_bits)
{
    untyped_candidate_t selected = {0};
    const seL4_Word count = bootinfo->untyped.end - bootinfo->untyped.start;

    for (seL4_Word i = 0; i < count; ++i) {
        const seL4_UntypedDesc descriptor = bootinfo->untypedList[i];
        if (descriptor.isDevice || descriptor.sizeBits < minimum_bits ||
            !disjoint_from_framebuffer_page_table_source(bootinfo, &descriptor)) {
            continue;
        }
        if (!selected.found || descriptor.sizeBits < selected.descriptor.sizeBits) {
            selected.cap = bootinfo->untyped.start + i;
            selected.descriptor_index = i;
            selected.descriptor = descriptor;
            selected.found = true;
        }
    }
    return selected;
}

static untyped_candidate_t select_device_untyped(const seL4_BootInfo *bootinfo,
                                                  seL4_Word minimum_bits)
{
    untyped_candidate_t selected = {0};
    const seL4_Word count = bootinfo->untyped.end - bootinfo->untyped.start;

    for (seL4_Word i = 0; i < count; ++i) {
        const seL4_UntypedDesc descriptor = bootinfo->untypedList[i];
        if (!descriptor.isDevice || descriptor.sizeBits < minimum_bits) {
            continue;
        }
        selected.cap = bootinfo->untyped.start + i;
        selected.descriptor_index = i;
        selected.descriptor = descriptor;
        selected.found = true;
        break;
    }
    return selected;
}

static int require_cap_tag(seL4_CPtr slot, seL4_Uint32 expected, const char *label)
{
    const seL4_Uint32 actual = seL4_DebugCapIdentify(slot);
    if (actual != expected) {
        /*
         * Successful capability audits can cover thousands of slots. Keep
         * the serial channel quiet on the success path so firmware boot
         * acceptance is not delayed by diagnostic output.
         */
        printf("HIOS_CAP_TAG_ERROR label=%s slot=%" PRIuPTR
               " expected=%" PRIu32 " actual=%" PRIu32 "\n",
               label, (uintptr_t)slot, (uint32_t)expected, (uint32_t)actual);
        return -1;
    }
    return 0;
}

static int hios_i8042_read8(void *opaque, uint16_t port, uint8_t *value_out)
{
    const hios_i8042_port_context_t *context = opaque;
    if (context == NULL || value_out == NULL) return -1;

    seL4_CPtr cap;
    if (port == HIOS_I8042_DATA_PORT) cap = context->data_port_cap;
    else if (port == HIOS_I8042_STATUS_PORT) cap = context->status_port_cap;
    else return -1;

    const seL4_X86_IOPort_In8_t result = seL4_X86_IOPort_In8(cap, port);
    if (result.error != seL4_NoError) return -1;
    *value_out = result.result;
    return 0;
}

static int hios_i8042_write8(void *opaque, uint16_t port, uint8_t value)
{
    const hios_i8042_port_context_t *context = opaque;
    if (context == NULL) return -1;

    seL4_CPtr cap;
    if (port == HIOS_I8042_DATA_PORT) cap = context->data_port_cap;
    else if (port == HIOS_I8042_STATUS_PORT) cap = context->status_port_cap;
    else return -1;

    const seL4_Error error = seL4_X86_IOPort_Out8(
        cap, (seL4_Word)port, (seL4_Word)value);
    return error == seL4_NoError ? 0 : -1;
}

static int hios_input_i8042_setup(const seL4_BootInfo *bootinfo)
{
    if (bootinfo == NULL || hios_tsc_diag_frequency_mhz == 0u) {
        puts("HIOS_INPUT_I8042_UNAVAILABLE reason=monotonic_tsc_unavailable");
        return -1;
    }

    seL4_CPtr slots = 0;
    if (!find_empty_root_slot_range(bootinfo, 2u, &slots)) {
        puts("HIOS_INPUT_I8042_UNAVAILABLE reason=no_cspace_slots");
        return -1;
    }

    const int data_issue = seL4_X86_IOPortControl_Issue(
        seL4_CapIOPortControl,
        HIOS_I8042_DATA_PORT, HIOS_I8042_DATA_PORT,
        seL4_CapInitThreadCNode, slots, seL4_WordBits);
    if (data_issue != 0) {
        printf("HIOS_INPUT_I8042_UNAVAILABLE reason=data_port_cap status=%d\n",
               data_issue);
        return -1;
    }

    const int status_issue = seL4_X86_IOPortControl_Issue(
        seL4_CapIOPortControl,
        HIOS_I8042_STATUS_PORT, HIOS_I8042_STATUS_PORT,
        seL4_CapInitThreadCNode, slots + 1u, seL4_WordBits);
    if (status_issue != 0) {
        (void)seL4_CNode_Delete(
            seL4_CapInitThreadCNode, slots, seL4_WordBits);
        printf("HIOS_INPUT_I8042_UNAVAILABLE reason=status_port_cap status=%d\n",
               status_issue);
        return -1;
    }

    hios_i8042_ports.data_port_cap = slots;
    hios_i8042_ports.status_port_cap = slots + 1u;
    if (hios_input_broker_init(&hios_input_broker) != HIOS_INPUT_OK ||
        hios_input_i8042_init(
            &hios_input_i8042, &hios_input_broker,
            hios_i8042_read8, hios_i8042_write8, &hios_i8042_ports,
            HIOS_PS2_MOUSE_PACKET_MIN_BYTES) != HIOS_INPUT_OK) {
        (void)seL4_CNode_Delete(
            seL4_CapInitThreadCNode, slots, seL4_WordBits);
        (void)seL4_CNode_Delete(
            seL4_CapInitThreadCNode, slots + 1u, seL4_WordBits);
        puts("HIOS_INPUT_I8042_UNAVAILABLE reason=driver_initialization");
        return -1;
    }

    hios_input_tsc_base = hios_supervisor_read_tsc(NULL);
    hios_input_last_timestamp_ns = 1u;

    const hios_input_status_t mouse_status =
        hios_input_i8042_enable_mouse(&hios_input_i8042);
    hios_input_mouse_available = mouse_status == HIOS_INPUT_OK;
    if (mouse_status == HIOS_INPUT_OK) {
        puts("HIOS_INPUT_I8042_MOUSE_REPORTING enabled=1 ack=0xfa");
    } else if (mouse_status == HIOS_INPUT_NOT_FOUND) {
        puts("HIOS_INPUT_I8042_MOUSE_REPORTING enabled=0 reason=no_ack_or_device");
    } else {
        printf("HIOS_INPUT_I8042_MOUSE_REPORTING enabled=0 status=%d\n",
               (int)mouse_status);
    }

    hios_input_i8042_ready = true;
    printf("HIOS_INPUT_I8042_READY ports=0x60,0x64 access=read+bounded-write"
           " controller_writes=aux-enable,mouse-enable irq=none dma=none"
           " mode=set1 mouse_packet=%u wheel=%u\n",
           (unsigned)hios_input_i8042.mouse_packet_bytes,
           (unsigned)(hios_input_i8042.mouse_packet_bytes ==
                      HIOS_PS2_MOUSE_PACKET_MAX_BYTES));
    fflush(stdout);
    return 0;
}

static uint64_t hios_input_now_ns(void)
{
    const uint64_t ticks = hios_supervisor_read_tsc(NULL);
    if (ticks < hios_input_tsc_base) return hios_input_last_timestamp_ns;
    const uint64_t delta = ticks - hios_input_tsc_base;
    const uint64_t frequency = hios_tsc_diag_frequency_mhz;
    if (frequency == 0u) {
        /* A clock failure must not divide by zero or disable the independent
         * command poll budget used by the mailbox timeout path. */
        if (hios_input_last_timestamp_ns == 0u)
            hios_input_last_timestamp_ns = 1u;
        return hios_input_last_timestamp_ns;
    }
    const uint64_t whole = delta / frequency;
    const uint64_t remainder = delta % frequency;
    if (whole > UINT64_MAX / 1000u)
        return hios_input_last_timestamp_ns;
    const uint64_t whole_ns = whole * 1000u;
    const uint64_t fractional_ns = (remainder * 1000u) / frequency;
    if (fractional_ns > UINT64_MAX - whole_ns)
        return hios_input_last_timestamp_ns;
    uint64_t now_ns = whole_ns + fractional_ns;
    if (now_ns == 0u) now_ns = 1u;
    if (now_ns < hios_input_last_timestamp_ns)
        now_ns = hios_input_last_timestamp_ns;
    hios_input_last_timestamp_ns = now_ns;
    return now_ns;
}

static void hios_input_dispatch_pending_events(void)
{
    static uint32_t key_diagnostics = 0u;
    static uint32_t pointer_diagnostics = 0u;
    static uint32_t button_diagnostics = 0u;
    hios_input_event_t event;
    while (hios_input_pop(&hios_input_broker, &event) == HIOS_INPUT_OK) {
        if (event.type == HIOS_INPUT_EVENT_DEVICE_ADDED) {
            printf("HIOS_INPUT_DEVICE_ADDED id=%" PRIu32
                   " capabilities=0x%08" PRIx32 " transport=i8042\n",
                   event.device_id, event.data.device.capabilities);
            fflush(stdout);
            continue;
        }
        if (event.type == HIOS_INPUT_EVENT_DEVICE_REMOVED) continue;

        if (event.type == HIOS_INPUT_EVENT_KEY ||
            event.type == HIOS_INPUT_EVENT_POINTER_MOTION ||
            event.type == HIOS_INPUT_EVENT_POINTER_BUTTON)
            hios_input_user_activity_seen = true;

        if (event.type == HIOS_INPUT_EVENT_KEY &&
            key_diagnostics < 16u) {
            printf("HIOS_INPUT_KEY_EVENT usage=0x%02x pressed=%u"
                   " modifiers=0x%08" PRIx32 "\n",
                   (unsigned)event.data.key.usage,
                   (unsigned)event.data.key.pressed,
                   event.data.key.modifiers);
            ++key_diagnostics;
        } else if (event.type == HIOS_INPUT_EVENT_POINTER_MOTION &&
                   pointer_diagnostics < 8u) {
            printf("HIOS_INPUT_POINTER_MOTION dx16=%" PRId32
                   " dy16=%" PRId32 "\n",
                   event.data.pointer_motion.delta_x_16_16,
                   event.data.pointer_motion.delta_y_16_16);
            ++pointer_diagnostics;
        } else if (event.type == HIOS_INPUT_EVENT_POINTER_BUTTON &&
                   button_diagnostics < 8u) {
            printf("HIOS_INPUT_POINTER_BUTTON button=%u pressed=%u\n",
                   (unsigned)event.data.pointer_button.button,
                   (unsigned)event.data.pointer_button.pressed);
            ++button_diagnostics;
        }

        fflush(stdout);
        if (hios_desktop_boot_dispatch_input(&event) != 0) {
            puts("HIOS_INPUT_DESKTOP_DISPATCH_ERROR event_dropped=1");
            fflush(stdout);
        }
    }
}

static void hios_input_i8042_poll_once(void)
{
    if (!hios_input_i8042_ready) return;
    const uint64_t now_ns = hios_input_now_ns();
    size_t consumed = 0u;
    const hios_input_status_t status = hios_input_i8042_poll(
        &hios_input_i8042, now_ns, 8u, &consumed);
    hios_input_dispatch_pending_events();

    if (status == HIOS_INPUT_BAD_STATE) {
        hios_input_i8042_ready = false;
        puts("HIOS_INPUT_I8042_STOPPED reason=port_io_error");
    } else if (status != HIOS_INPUT_OK &&
               status != HIOS_INPUT_QUEUE_FULL &&
               status != HIOS_INPUT_BAD_EVENT) {
        printf("HIOS_INPUT_I8042_POLL_ERROR status=%d consumed=%zu\n",
               (int)status, consumed);
    }
}


static int hios_file_manager_snapshot_validate(
    const hios_file_manager_snapshot_t *snapshot,
    uint32_t app_id, uint64_t instance_id, uint64_t generation)
{
    if (snapshot == NULL ||
        snapshot->magic != HIOS_FILE_MANAGER_SNAPSHOT_MAGIC ||
        snapshot->version != HIOS_FILE_MANAGER_SNAPSHOT_VERSION ||
        snapshot->struct_size != sizeof(*snapshot) ||
        snapshot->app_id != app_id ||
        snapshot->instance_id != instance_id ||
        snapshot->generation != generation ||
        snapshot->rpc_status != 0 || snapshot->fs_status != 0 ||
        snapshot->entry_count > HIOS_FILE_MANAGER_SNAPSHOT_MAX_ENTRIES ||
        snapshot->truncated > 1u ||
        snapshot->path_length == 0u ||
        snapshot->path_length > HIOS_FILE_MANAGER_SNAPSHOT_PATH_BYTES ||
        snapshot->current_path[0] != '/' ||
        snapshot->current_path[snapshot->path_length] != '\0' ||
        memchr(snapshot->current_path, '\0', snapshot->path_length) != NULL)
        return -1;
    for (uint32_t i = 0u; i < snapshot->entry_count; ++i) {
        const hios_file_manager_snapshot_entry_t *entry =
            &snapshot->entries[i];
        if (entry->name_length == 0u ||
            entry->name_length >= HIOS_FILE_MANAGER_SNAPSHOT_NAME_BYTES ||
            entry->name[entry->name_length] != '\0' ||
            memchr(entry->name, '\0', entry->name_length) != NULL ||
            memchr(entry->name, '/', entry->name_length) != NULL ||
            (entry->node_type != HIOS_FILE_MANAGER_NODE_REGULAR &&
             entry->node_type != HIOS_FILE_MANAGER_NODE_DIRECTORY) ||
            (entry->name_length == 1u && entry->name[0] == '.') ||
            (entry->name_length == 2u && entry->name[0] == '.' &&
             entry->name[1] == '.'))
            return -1;
    }
    return 0;
}

static int hios_file_manager_publish_command(
    volatile hios_file_manager_command_t *mailbox,
    uint32_t app_id, uint64_t instance_id, uint64_t generation,
    uint64_t sequence, uint32_t opcode, uint32_t selected_index,
    const void *payload, size_t payload_length)
{
    if (mailbox == NULL || sequence == 0u ||
        payload_length > HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES ||
        (payload == NULL && payload_length != 0u) ||
        (opcode != HIOS_FILE_MANAGER_COMMAND_REFRESH &&
         opcode != HIOS_FILE_MANAGER_COMMAND_ENTER &&
         opcode != HIOS_FILE_MANAGER_COMMAND_PARENT &&
         opcode != HIOS_FILE_MANAGER_COMMAND_READ &&
         opcode != HIOS_FILE_MANAGER_COMMAND_EXIT &&
         opcode != HIOS_FILE_MANAGER_COMMAND_CREATE &&
         opcode != HIOS_FILE_MANAGER_COMMAND_WRITE &&
         opcode != HIOS_FILE_MANAGER_COMMAND_RENAME &&
         opcode != HIOS_FILE_MANAGER_COMMAND_DELETE &&
         opcode != HIOS_FILE_MANAGER_COMMAND_MKDIR) ||
        mailbox->magic != HIOS_FILE_MANAGER_COMMAND_MAGIC ||
        mailbox->version != HIOS_FILE_MANAGER_COMMAND_VERSION ||
        mailbox->struct_size != sizeof(*mailbox) ||
        mailbox->app_id != app_id ||
        mailbox->instance_id != instance_id ||
        mailbox->generation != generation)
        return -1;
    if (((opcode == HIOS_FILE_MANAGER_COMMAND_CREATE ||
          opcode == HIOS_FILE_MANAGER_COMMAND_MKDIR ||
          opcode == HIOS_FILE_MANAGER_COMMAND_RENAME) &&
         payload_length < 2u) ||
        (opcode == HIOS_FILE_MANAGER_COMMAND_WRITE &&
         payload_length == 0u) ||
        ((opcode == HIOS_FILE_MANAGER_COMMAND_REFRESH ||
          opcode == HIOS_FILE_MANAGER_COMMAND_ENTER ||
          opcode == HIOS_FILE_MANAGER_COMMAND_PARENT ||
          opcode == HIOS_FILE_MANAGER_COMMAND_READ ||
          opcode == HIOS_FILE_MANAGER_COMMAND_EXIT ||
          opcode == HIOS_FILE_MANAGER_COMMAND_DELETE) &&
         payload_length != 0u))
        return -1;

    const uint64_t request_sequence = __atomic_load_n(
        &mailbox->request_sequence, __ATOMIC_ACQUIRE);
    const uint64_t response_sequence = __atomic_load_n(
        &mailbox->response_sequence, __ATOMIC_ACQUIRE);
    if (request_sequence != response_sequence ||
        sequence <= response_sequence)
        return -1;
    mailbox->opcode = opcode;
    mailbox->selected_index = selected_index;
    mailbox->payload_length = (uint32_t)payload_length;
    mailbox->bytes_transferred = 0u;
    memset((void *)mailbox->payload, 0,
           HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES);
    if (payload_length != 0u)
        memcpy((void *)mailbox->payload, payload, payload_length);
    __atomic_store_n(&mailbox->request_sequence, sequence, __ATOMIC_RELEASE);
    return 0;
}

static int run_retype_experiment(const seL4_BootInfo *bootinfo, seL4_CPtr *endpoint_out, seL4_CPtr *endpoint_source_out)
{
    seL4_CPtr destination = 0;
    if (!find_empty_root_slot_range(bootinfo, 1u, &destination)) {
        puts("HIOS_RETYPE_ERROR no_empty_destination_slot");
        return -1;
    }

    const untyped_candidate_t ram =
        select_smallest_ram_untyped(bootinfo, seL4_EndpointBits);
    if (!ram.found) {
        puts("HIOS_RETYPE_ERROR no_sufficient_non_device_untyped");
        return -1;
    }
    const untyped_candidate_t device =
        select_device_untyped(bootinfo, seL4_EndpointBits);

    printf("HIOS_RETYPE_DESTINATION slot=%" PRIuPTR
           " bootinfo_empty_start=%" PRIuPTR "\n",
           (uintptr_t)destination, (uintptr_t)bootinfo->empty.start);
    if (require_cap_tag(destination, HIOS_CAP_TAG_NULL, "destination_initial") != 0) {
        puts("HIOS_RETYPE_ERROR initial_destination_not_null");
        return -1;
    }
    if (require_cap_tag(ram.cap, HIOS_CAP_TAG_UNTYPED, "ram_source_initial") != 0) {
        puts("HIOS_RETYPE_ERROR selected_ram_source_not_untyped");
        return -1;
    }

    printf("HIOS_RETYPE_SOURCE kind=ram slot=%" PRIuPTR
           " descriptor=%" PRIuPTR " paddr=0x%" PRIxPTR
           " size_bits=%u device=0\n",
           (uintptr_t)ram.cap, (uintptr_t)ram.descriptor_index,
           (uintptr_t)ram.descriptor.paddr, (unsigned)ram.descriptor.sizeBits);

    /* Invalid Untyped size (below seL4_MinUntypedBits) is rejected before
     * freeIndex handling. The destination must remain null.
     */
    const seL4_Error invalid_size = seL4_Untyped_Retype(
        ram.cap, seL4_UntypedObject, seL4_MinUntypedBits - 1,
        seL4_CapInitThreadCNode, 0, 0, destination, 1);
    printf("HIOS_RETYPE_NEGATIVE case=undersized_untyped expected=%u actual=%u\n",
           (unsigned)seL4_InvalidArgument, (unsigned)invalid_size);
    if (invalid_size != seL4_InvalidArgument ||
        require_cap_tag(destination, HIOS_CAP_TAG_NULL, "after_invalid_size") != 0 ||
        require_cap_tag(ram.cap, HIOS_CAP_TAG_UNTYPED, "ram_after_invalid_size") != 0) {
        puts("HIOS_RETYPE_ERROR invalid_size_negative_test_failed");
        return -1;
    }

    /* Request a CNode one bit larger than the selected untyped block. This
     * reaches the kernel's capacity check but must not invoke/reset the cap.
     */
    if (ram.descriptor.sizeBits < seL4_MaxUntypedBits) {
        const seL4_Word oversized_cnode_bits =
            (seL4_Word)ram.descriptor.sizeBits + 1 - seL4_SlotBits;
        const seL4_Error insufficient = seL4_Untyped_Retype(
            ram.cap, seL4_CapTableObject, oversized_cnode_bits,
            seL4_CapInitThreadCNode, 0, 0, destination, 1);
        printf("HIOS_RETYPE_NEGATIVE case=insufficient_memory expected=%u actual=%u"
               " requested_object_size_bits=%" PRIuPTR " source_size_bits=%u\n",
               (unsigned)seL4_NotEnoughMemory, (unsigned)insufficient,
               (uintptr_t)(oversized_cnode_bits + seL4_SlotBits),
               (unsigned)ram.descriptor.sizeBits);
        if (insufficient != seL4_NotEnoughMemory ||
            require_cap_tag(destination, HIOS_CAP_TAG_NULL, "after_insufficient_memory") != 0 ||
            require_cap_tag(ram.cap, HIOS_CAP_TAG_UNTYPED, "ram_after_insufficient_memory") != 0) {
            puts("HIOS_RETYPE_ERROR insufficient_memory_negative_test_failed");
            return -1;
        }
    } else {
        puts("HIOS_RETYPE_NEGATIVE case=insufficient_memory result=SKIP reason=source_at_max_size");
    }

    /* A device untyped must not create an Endpoint. The test is skipped only
     * if this platform exposes no sufficiently large device untyped.
     */
    if (device.found) {
        const seL4_Error device_result = seL4_Untyped_Retype(
            device.cap, seL4_EndpointObject, 0,
            seL4_CapInitThreadCNode, 0, 0, destination, 1);
        printf("HIOS_RETYPE_NEGATIVE case=device_source expected=%u actual=%u"
               " source_slot=%" PRIuPTR " paddr=0x%" PRIxPTR " size_bits=%u\n",
               (unsigned)seL4_InvalidArgument, (unsigned)device_result,
               (uintptr_t)device.cap, (uintptr_t)device.descriptor.paddr,
               (unsigned)device.descriptor.sizeBits);
        if (device_result != seL4_InvalidArgument ||
            require_cap_tag(destination, HIOS_CAP_TAG_NULL, "after_device_reject") != 0 ||
            require_cap_tag(device.cap, HIOS_CAP_TAG_UNTYPED, "device_after_reject") != 0) {
            puts("HIOS_RETYPE_ERROR device_negative_test_failed");
            return -1;
        }
    } else {
        puts("HIOS_RETYPE_NEGATIVE case=device_source result=SKIP reason=no_device_untyped");
    }

    /* Exactly one object is created: a fixed-size Endpoint (16 bytes on the
     * pinned X64 ABI). size_bits is ignored by getObjectSize for this type.
     */
    const seL4_Error result = seL4_Untyped_Retype(
        ram.cap, seL4_EndpointObject, 0,
        seL4_CapInitThreadCNode, 0, 0, destination, 1);
    printf("HIOS_RETYPE_CREATE type=endpoint object_size_bits=%u"
           " object_size_bytes=%" PRIuPTR " source_slot=%" PRIuPTR
           " destination_slot=%" PRIuPTR " result=%u\n",
           (unsigned)seL4_EndpointBits,
           (uintptr_t)((seL4_Word)1 << seL4_EndpointBits),
           (uintptr_t)ram.cap, (uintptr_t)destination, (unsigned)result);
    if (result != seL4_NoError) {
        puts("HIOS_RETYPE_ERROR endpoint_creation_failed");
        return -1;
    }

    if (require_cap_tag(destination, HIOS_CAP_TAG_ENDPOINT, "created_endpoint") != 0 ||
        require_cap_tag(ram.cap, HIOS_CAP_TAG_UNTYPED, "ram_source_after_create") != 0) {
        puts("HIOS_RETYPE_ERROR created_cap_verification_failed");
        return -1;
    }

    printf("HIOS_CAP_AUDIT_OK label=created_endpoint slot=%" PRIuPTR
           " tag=%" PRIu32 "\n",
           (uintptr_t)destination, (uint32_t)HIOS_CAP_TAG_ENDPOINT);

    /* The destination is now occupied. Retype into the source's own CNode
     * slot must fail before untyped freeIndex handling and leave both caps
     * intact. This does not allocate a second object.
     */
    const seL4_Error occupied = seL4_Untyped_Retype(
        ram.cap, seL4_EndpointObject, 0,
        seL4_CapInitThreadCNode, 0, 0, ram.cap, 1);
    printf("HIOS_RETYPE_NEGATIVE case=occupied_destination expected=%u actual=%u\n",
           (unsigned)seL4_DeleteFirst, (unsigned)occupied);
    if (occupied != seL4_DeleteFirst ||
        require_cap_tag(destination, HIOS_CAP_TAG_ENDPOINT, "endpoint_after_occupied_reject") != 0 ||
        require_cap_tag(ram.cap, HIOS_CAP_TAG_UNTYPED, "ram_after_occupied_reject") != 0) {
        puts("HIOS_RETYPE_ERROR occupied_destination_negative_test_failed");
        return -1;
    }

    *endpoint_out = destination;
    *endpoint_source_out = ram.cap;
    puts("HIOS_RETYPE_READY objects_created=1 type=endpoint device_authority=unchanged services=0");
    return 0;
}


static untyped_candidate_t select_ram_untyped_excluding(const seL4_BootInfo *bootinfo,
                                                         seL4_Word minimum_bits,
                                                         seL4_CPtr exclude_a,
                                                         seL4_CPtr exclude_b,
                                                         seL4_CPtr exclude_c,
                                                         seL4_CPtr exclude_d)
{
    untyped_candidate_t selected = {0};
    const seL4_Word count = bootinfo->untyped.end - bootinfo->untyped.start;

    for (seL4_Word i = 0; i < count; ++i) {
        const seL4_CPtr cap = bootinfo->untyped.start + i;
        const seL4_UntypedDesc descriptor = bootinfo->untypedList[i];
        if (descriptor.isDevice || descriptor.sizeBits < minimum_bits ||
            !disjoint_from_framebuffer_page_table_source(bootinfo, &descriptor) ||
            cap == exclude_a || cap == exclude_b || cap == exclude_c ||
            cap == exclude_d) {
            continue;
        }
        if (!selected.found || descriptor.sizeBits < selected.descriptor.sizeBits) {
            selected.cap = cap;
            selected.descriptor_index = i;
            selected.descriptor = descriptor;
            selected.found = true;
        }
    }
    return selected;
}

static untyped_candidate_t select_ram_untyped_inventory(
    const seL4_BootInfo *bootinfo, seL4_Word minimum_bits,
    const seL4_CPtr *excluded_caps, seL4_Word excluded_count)
{
    untyped_candidate_t selected = {0};
    const seL4_Word count = bootinfo->untyped.end - bootinfo->untyped.start;

    for (seL4_Word i = 0; i < count; ++i) {
        const seL4_CPtr cap = bootinfo->untyped.start + i;
        const seL4_UntypedDesc descriptor = bootinfo->untypedList[i];
        bool excluded = false;
        for (seL4_Word j = 0; j < excluded_count; ++j) {
            if (cap == excluded_caps[j]) {
                excluded = true;
                break;
            }
        }
        if (excluded || descriptor.isDevice || descriptor.sizeBits < minimum_bits ||
            !disjoint_from_framebuffer_page_table_source(bootinfo, &descriptor)) {
            continue;
        }
        if (!selected.found || descriptor.sizeBits < selected.descriptor.sizeBits) {
            selected.cap = cap;
            selected.descriptor_index = i;
            selected.descriptor = descriptor;
            selected.found = true;
        }
    }
    return selected;
}

static bool untyped_ranges_disjoint(const seL4_UntypedDesc *a,
                                    const seL4_UntypedDesc *b)
{
    if (a == NULL || b == NULL ||
        a->sizeBits >= seL4_WordBits || b->sizeBits >= seL4_WordBits) {
        return false;
    }
    const seL4_Word a_size = (seL4_Word)1 << a->sizeBits;
    const seL4_Word b_size = (seL4_Word)1 << b->sizeBits;
    const seL4_Word max_word = (seL4_Word)-1;
    if (a->paddr > max_word - a_size || b->paddr > max_word - b_size) {
        return false;
    }
    const seL4_Word a_end = a->paddr + a_size;
    const seL4_Word b_end = b->paddr + b_size;
    return a_end <= b->paddr || b_end <= a->paddr;
}

static int find_two_empty_parent_slots(const seL4_BootInfo *bootinfo,
                                       seL4_CPtr endpoint_slot,
                                       seL4_CPtr *first,
                                       seL4_CPtr *second)
{
    if (endpoint_slot == (seL4_CPtr)-1) {
        return -1;
    }
    seL4_Word found = 0;
    for (seL4_CPtr slot = endpoint_slot + 1; slot < bootinfo->empty.end; ++slot) {
        if (seL4_DebugCapIdentify(slot) != HIOS_CAP_TAG_NULL) {
            continue;
        }
        if (found == 0) {
            *first = slot;
            found = 1;
        } else {
            *second = slot;
            return 0;
        }
    }
    return -1;
}

static void __attribute__((no_stack_protector)) child_task_entry(void)
{
    child_slot0_tag = seL4_DebugCapIdentify(0);
    child_slot1_tag = seL4_DebugCapIdentify(1);
    child_slot2_tag = seL4_DebugCapIdentify(2);
    child_nonempty_slots = 0;
    child_result = 1;

    for (seL4_CPtr slot = 0; slot < (1u << HIOS_CHILD_CNODE_RADIX); ++slot) {
        const seL4_Uint32 tag = seL4_DebugCapIdentify(slot);
        if (tag != HIOS_CAP_TAG_NULL) {
            ++child_nonempty_slots;
        }
        if (((slot == 1 || slot == 2) && tag != HIOS_CAP_TAG_ENDPOINT) ||
            (slot != 1 && slot != 2 && tag != HIOS_CAP_TAG_NULL)) {
            child_result = 4;
        }
    }
    if (child_slot0_tag != HIOS_CAP_TAG_NULL) {
        child_result = 2;
    } else if (child_slot1_tag != HIOS_CAP_TAG_ENDPOINT ||
               child_slot2_tag != HIOS_CAP_TAG_ENDPOINT) {
        child_result = 3;
    }

    if (child_slot1_tag == HIOS_CAP_TAG_ENDPOINT) {
        seL4_SendWithMRs(1, seL4_MessageInfo_new(HIOS_CHILD_MESSAGE_LABEL, 0, 0, 0),
                       seL4_Null, seL4_Null, seL4_Null, seL4_Null);
    }

    for (;;) {
        seL4_Yield();
    }
}


#define HIOS_SERVICE_SLOT_COUNT 198u
#define HIOS_SERVICE_SERVER_BASE 8u
#define HIOS_SERVICE_SERVER_SLOT_COUNT 39u
#define HIOS_SERVICE_CLIENT_BASE 47u
#define HIOS_SERVICE_CLIENT_SLOT_COUNT 39u
#define HIOS_SERVICE_NOTIFICATION_SLOT 86u
#define HIOS_VFS_RPC_ENDPOINT_SLOT 87u
#define HIOS_VFS_CNODE_SLOT 88u
#define HIOS_VFS_TCB_SLOT 89u
#define HIOS_SERVICE_VFS_BASE 90u
#define HIOS_SERVICE_VFS_SLOT_COUNT 40u
#define HIOS_VFS_SHARED_OWNER_SLOT 130u
#define HIOS_VFS_STALE_HANDLE_SLOT 131u
#define HIOS_VFS_SHARED_OWNER_2_SLOT 132u
#define HIOS_VFS_SHARED_OWNER_2_VFS_SLOT 133u
#define HIOS_FS_CNODE_SLOT 134u
#define HIOS_FS_TCB_SLOT 135u
#define HIOS_FS_RPC_ENDPOINT_SLOT 136u
#define HIOS_FS_SHARED_OWNER_SLOT 137u
#define HIOS_SERVICE_FS_BASE 138u
#define HIOS_SERVICE_FS_SLOT_COUNT 46u
#define HIOS_FS_SHARED_OWNER_VFS_COPY_SLOT 184u
#define HIOS_VFS_CLIENT_PAGE_OWNER_BASE 186u
#define HIOS_VFS_CLIENT_PAGE_VFS_BASE 192u
#define HIOS_VFS_DYNAMIC_CLIENTS 8u
#define HIOS_FS_WRITER_WORKSPACE_FIRST_SLOT (HIOS_SERVICE_VFS_SLOT_COUNT + 1u)
#define HIOS_FS_WRITER_WORKSPACE_PAGES 4u
#define HIOS_FS_WRITER_REPLACEMENT_SLOT \
    (HIOS_FS_WRITER_WORKSPACE_FIRST_SLOT + HIOS_FS_WRITER_WORKSPACE_PAGES)
#define HIOS_FS_WRITER_WORKSPACE_VADDR ((seL4_Word)0x00643000u)
#define HIOS_FS_WRITER_REPLACEMENT_VADDR ((seL4_Word)0x00647000u)

_Static_assert(HIOS_SERVICE_SERVER_BASE + HIOS_SERVICE_SERVER_SLOT_COUNT <=
               HIOS_SERVICE_CLIENT_BASE,
               "server CSpace range overlaps client range");
_Static_assert(HIOS_SERVICE_CLIENT_BASE + HIOS_SERVICE_CLIENT_SLOT_COUNT ==
               HIOS_SERVICE_NOTIFICATION_SLOT,
               "client CSpace range must end at notification slot");
_Static_assert(HIOS_SERVICE_FS_BASE + HIOS_SERVICE_FS_SLOT_COUNT ==
               HIOS_FS_SHARED_OWNER_VFS_COPY_SLOT,
               "FS service range must end at the VFS owner copy");
_Static_assert(HIOS_FS_SHARED_OWNER_VFS_COPY_SLOT + 2u ==
               HIOS_VFS_CLIENT_PAGE_OWNER_BASE,
               "legacy FS/VFS root capabilities must end before the dynamic page bank");
_Static_assert(HIOS_VFS_CLIENT_PAGE_OWNER_BASE + 6u ==
               HIOS_VFS_CLIENT_PAGE_VFS_BASE,
               "VFS owner and mapped-copy page banks must be disjoint");
_Static_assert(HIOS_VFS_CLIENT_PAGE_VFS_BASE + 6u ==
               HIOS_SERVICE_SLOT_COUNT,
               "dynamic VFS page bank must fit the root CSpace reservation");
_Static_assert(HIOS_SERVICE_SLOT_COUNT == HIOS_SERVICE_SLOT_BLOCK,
               "root slot count must match the reserved block");
_Static_assert(HIOS_SERVICE_CLIENT_BASE + HIOS_SERVICE_CLIENT_SLOT_COUNT ==
               HIOS_SERVICE_NOTIFICATION_SLOT,
               "client CSpace range must end at notification slot");
_Static_assert(HIOS_SERVICE_VFS_BASE + HIOS_SERVICE_VFS_SLOT_COUNT ==
               HIOS_VFS_SHARED_OWNER_SLOT,
               "VFS CSpace range must end at VFS owner slot");
_Static_assert(HIOS_SERVICE_FS_BASE + HIOS_SERVICE_FS_SLOT_COUNT ==
               HIOS_FS_SHARED_OWNER_VFS_COPY_SLOT,
               "FS CSpace range must end at FS owner copy");
_Static_assert(HIOS_CHILD_MAX_RX_PAGES + 13u ==
               HIOS_SERVICE_VFS_SLOT_COUNT,
               "VFS service CSpace must include the private IO frame");
_Static_assert(HIOS_VFS_DYNAMIC_CLIENTS == HIOS_VFS_RPC_MAX_CLIENTS,
               "Bootstrap VFS page bank must match RPC client capacity");
_Static_assert(HIOS_VFS_DYNAMIC_CLIENTS == HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS,
               "PM binding page limit must match the VFS page bank");
_Static_assert(HIOS_VFS_SERVICE_DYNAMIC_SHARED_VADDR_BASE >
               HIOS_VFS_FS_RPC_SHARED_VADDR,
               "dynamic VFS pages must not overlap the FS RPC page");
_Static_assert(HIOS_FS_WRITER_WORKSPACE_FIRST_SLOT ==
               HIOS_SERVICE_VFS_SLOT_COUNT + 1u &&
               HIOS_FS_WRITER_REPLACEMENT_SLOT + 1u ==
               HIOS_SERVICE_FS_SLOT_COUNT,
               "FS writer workspace must follow VFS and FS-private IO frames");
_Static_assert(HIOS_SERVICE_CLIENT_BASE + HIOS_SERVICE_CLIENT_SLOT_COUNT <=
               HIOS_SERVICE_NOTIFICATION_SLOT,
               "client CSpace range overlaps VFS bootstrap caps");
_Static_assert(HIOS_VFS_TCB_SLOT + 1u <= HIOS_SERVICE_VFS_BASE,
               "VFS bootstrap caps overlap VFS service range");
_Static_assert(HIOS_SERVICE_VFS_BASE + HIOS_SERVICE_VFS_SLOT_COUNT <=
               HIOS_VFS_SHARED_OWNER_SLOT,
               "VFS service range overlaps VFS owner caps");
_Static_assert(HIOS_SERVICE_FS_BASE + HIOS_SERVICE_FS_SLOT_COUNT <=
               HIOS_FS_SHARED_OWNER_VFS_COPY_SLOT,
               "FS service range overlaps FS owner copy");
_Static_assert(HIOS_FS_SHARED_OWNER_VFS_COPY_SLOT + 1u <=
               HIOS_SERVICE_SLOT_BLOCK,
               "FS owner copy exceeds root service reservation");
_Static_assert(HIOS_VFS_SHARED_OWNER_2_VFS_SLOT + 1u <=
               HIOS_SERVICE_SLOT_BLOCK,
               "VFS owner caps exceed root service reservation");
_Static_assert(HIOS_SERVICE_SERVER_SLOT_COUNT <= HIOS_SERVICE_VFS_SLOT_COUNT &&
               HIOS_SERVICE_CLIENT_SLOT_COUNT <= HIOS_SERVICE_VFS_SLOT_COUNT,
               "service slot array is too small for role-specific layout");

#define HIOS_SERVICE_NOTIFICATION_TAG_SHIFT 8u
#define HIOS_SERVICE_NOTIFICATION_CLIENT_BADGE ((seL4_Word)0xc33u)
#define HIOS_SERVICE_STATUS_OK ((seL4_Word)0u)
#define HIOS_SERVICE_STATUS_NOTIFICATION_RECEIVED ((seL4_Word)5u)
#define HIOS_SERVICE_STATUS_RECOVERY_ACCEPTED ((seL4_Word)8u)
#define HIOS_SERVICE_STATUS_FILE_MANAGER_READY ((seL4_Word)9u)

enum {
    HIOS_SVC_PML4 = 0,
    HIOS_SVC_PDPT,
    HIOS_SVC_PD,
    HIOS_SVC_PT,
    HIOS_SVC_TEXT,
    HIOS_SVC_RODATA = HIOS_SVC_TEXT + HIOS_CHILD_MAX_RX_PAGES,
    HIOS_SVC_DATA,
    HIOS_SVC_STACK,
    HIOS_SVC_STACK_EXTRA,
    HIOS_SVC_IPC,
    HIOS_SVC_SHARED,
    HIOS_SVC_PRIVATE,
    HIOS_SVC_PRIVATE_WORKSPACE,
    HIOS_SVC_PRIVATE_IO
};

_Static_assert(HIOS_SERVICE_SERVER_SLOT_COUNT >
               HIOS_SVC_PRIVATE_WORKSPACE,
               "server root-slot range must include a private VFS client page");
_Static_assert(HIOS_SERVICE_CLIENT_SLOT_COUNT >
               HIOS_SVC_PRIVATE_WORKSPACE,
               "client root-slot range must include a private VFS client page");
_Static_assert(HIOS_FS_WRITER_WORKSPACE_FIRST_SLOT > HIOS_SVC_PRIVATE_IO,
               "FS writer workspace must not alias the VFS recovery IO frame");

typedef struct {
    seL4_CPtr cnode_slot;
    seL4_CPtr tcb_slot;
    seL4_CPtr slots[HIOS_SERVICE_FS_SLOT_COUNT];
    seL4_CPtr volume_frame_slots[HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT];
    uint64_t volume_created_mask;
    uint64_t volume_mapped_mask;
    uint16_t volume_unmap_token;
    uint16_t volume_delete_token;
    seL4_CPtr source_slot;
    seL4_Word role;
    seL4_Word generation;
    seL4_Word flags;
    seL4_Word slot_count;
    seL4_Word resource_service_id;
    hios_rollback_journal_t journal;
    uint16_t staging_frame_unmap_token;
    uint16_t rx_frame_unmap_token;
    uint16_t rx_frame_delete_token;
    uint32_t rx_frame_mapped_mask;
    uint32_t rx_frame_created_mask;
    uint8_t stack_pair_mapped_mask;
    uint64_t frame_unmap_actions;
    uint64_t table_unmap_actions;
    uint64_t vspace_delete_actions;
    uint64_t root_delete_actions;
    uint64_t root_aux_delete_actions;
    seL4_CPtr root_aux_slots[16];
    uint16_t root_aux_tokens[16];
    size_t root_aux_count;
    uint16_t vspace_delete_tokens[48];
    size_t vspace_delete_count;
    seL4_CPtr table_slots[3];
    uint8_t table_kinds[3];
    uint16_t table_tokens[3];
    size_t table_count;
    uint16_t suspend_token;
    uint16_t tcb_delete_token;
    uint16_t child_slot_tokens[9];
    uint16_t child_slots_minted_mask;
    uint16_t cnode_delete_token;
    uint16_t revoke_token;
    bool tcb_running;
    bool journal_ready;
    bool server;
} hios_service_context_t;

typedef struct {
    seL4_CPtr read_endpoint_slot;
    seL4_CPtr write_endpoint_slot;
    seL4_CPtr shared_frame_slot;
    seL4_CPtr shared_frame_copy_slot;
    uint64_t read_session;
    uint64_t recovery_session;
    uint64_t write_session;
} hios_vfs_block_grant_t;

static hios_word_t hios_resource_service_id_for_role(seL4_Word role)
{
    if (role == HIOS_SERVICE_SERVER_ROLE) return HIOS_RESOURCE_SERVER_ID;
    if (role == HIOS_SERVICE_CLIENT_ROLE) return HIOS_RESOURCE_CLIENT_ID;
    if (role == HIOS_SERVICE_SUPERVISOR_ROLE) return HIOS_RESOURCE_SUPERVISOR_ID;
    if (role == HIOS_SERVICE_DISPLAY_ROLE) return HIOS_RESOURCE_DISPLAY_ID;
    if (role == HIOS_SERVICE_VFS_ROLE) return HIOS_RESOURCE_VFS_ID;
    if (role == HIOS_SERVICE_BLOCK_ROLE) return HIOS_RESOURCE_BLOCK_ID;
    if (role == HIOS_SERVICE_FS_ROLE) return HIOS_RESOURCE_FS_ID;
    return 0;
}

static int hios_resource_accounting_initialize(void)
{
    hios_resource_ledger_init(&hios_resource_ledger);
    const hios_resource_word_t cspace_slots =
        (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX;
    const hios_resource_word_t rx_frames = hios_child_rx_page_count;
    if (rx_frames == 0u || rx_frames > HIOS_CHILD_MAX_RX_PAGES) {
        puts("HIOS_RESOURCE_ERROR invalid_child_rx_page_quota");
        return -1;
    }
#define SETQ(o,k,v) (hios_resource_set_quota(&hios_resource_ledger,(o),(k),(v))==HIOS_RESOURCE_STATUS_OK)
    if (!SETQ(HIOS_RESOURCE_SERVER_ID,HIOS_RESOURCE_TCB,1) ||
        !SETQ(HIOS_RESOURCE_CLIENT_ID,HIOS_RESOURCE_TCB,1) ||
        !SETQ(HIOS_RESOURCE_SUPERVISOR_ID,HIOS_RESOURCE_TCB,1) ||
        !SETQ(HIOS_RESOURCE_SERVER_ID,HIOS_RESOURCE_CSPACE_SLOTS,cspace_slots) ||
        !SETQ(HIOS_RESOURCE_CLIENT_ID,HIOS_RESOURCE_CSPACE_SLOTS,cspace_slots) ||
        !SETQ(HIOS_RESOURCE_SUPERVISOR_ID,HIOS_RESOURCE_CSPACE_SLOTS,cspace_slots) ||
        !SETQ(HIOS_RESOURCE_SERVER_ID,HIOS_RESOURCE_FRAMES,rx_frames + 6u) ||
        !SETQ(HIOS_RESOURCE_CLIENT_ID,HIOS_RESOURCE_FRAMES,rx_frames + 5u) ||
        !SETQ(HIOS_RESOURCE_SUPERVISOR_ID,HIOS_RESOURCE_FRAMES,rx_frames + 6u) ||
        !SETQ(HIOS_RESOURCE_SERVER_ID,HIOS_RESOURCE_PAGE_TABLES,4) ||
        !SETQ(HIOS_RESOURCE_CLIENT_ID,HIOS_RESOURCE_PAGE_TABLES,4) ||
        !SETQ(HIOS_RESOURCE_SUPERVISOR_ID,HIOS_RESOURCE_PAGE_TABLES,4) ||
        !SETQ(HIOS_RESOURCE_SUPERVISOR_ID,HIOS_RESOURCE_ENDPOINTS,0) ||
        !SETQ(HIOS_RESOURCE_SUPERVISOR_ID,HIOS_RESOURCE_NOTIFICATIONS,1) ||
        !SETQ(HIOS_RESOURCE_DISPLAY_ID,HIOS_RESOURCE_TCB,1) ||
        !SETQ(HIOS_RESOURCE_DISPLAY_ID,HIOS_RESOURCE_CSPACE_SLOTS,cspace_slots) ||
        !SETQ(HIOS_RESOURCE_DISPLAY_ID,HIOS_RESOURCE_FRAMES,rx_frames + 6u) ||
        !SETQ(HIOS_RESOURCE_DISPLAY_ID,HIOS_RESOURCE_PAGE_TABLES,4) ||
        !SETQ(HIOS_RESOURCE_DISPLAY_ID,HIOS_RESOURCE_ENDPOINTS,0) ||
        !SETQ(HIOS_RESOURCE_DISPLAY_ID,HIOS_RESOURCE_NOTIFICATIONS,1) ||
        !SETQ(HIOS_RESOURCE_VFS_ID,HIOS_RESOURCE_TCB,1) ||
        !SETQ(HIOS_RESOURCE_VFS_ID,HIOS_RESOURCE_CSPACE_SLOTS,cspace_slots) ||
        !SETQ(HIOS_RESOURCE_VFS_ID,HIOS_RESOURCE_FRAMES,rx_frames + 9u) ||
        !SETQ(HIOS_RESOURCE_VFS_ID,HIOS_RESOURCE_PAGE_TABLES,4) ||
        !SETQ(HIOS_RESOURCE_VFS_ID,HIOS_RESOURCE_ENDPOINTS,0) ||
        !SETQ(HIOS_RESOURCE_VFS_ID,HIOS_RESOURCE_NOTIFICATIONS,0) ||
        !SETQ(HIOS_RESOURCE_BLOCK_ID,HIOS_RESOURCE_TCB,1) ||
        !SETQ(HIOS_RESOURCE_BLOCK_ID,HIOS_RESOURCE_CSPACE_SLOTS,cspace_slots) ||
        !SETQ(HIOS_RESOURCE_BLOCK_ID,HIOS_RESOURCE_FRAMES,
              rx_frames + 6u + HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT) ||
        !SETQ(HIOS_RESOURCE_BLOCK_ID,HIOS_RESOURCE_PAGE_TABLES,4) ||
        !SETQ(HIOS_RESOURCE_BLOCK_ID,HIOS_RESOURCE_ENDPOINTS,1) ||
        !SETQ(HIOS_RESOURCE_BLOCK_ID,HIOS_RESOURCE_NOTIFICATIONS,0) ||
        !SETQ(HIOS_RESOURCE_FS_ID,HIOS_RESOURCE_TCB,1) ||
        !SETQ(HIOS_RESOURCE_FS_ID,HIOS_RESOURCE_CSPACE_SLOTS,cspace_slots) ||
        !SETQ(HIOS_RESOURCE_FS_ID,HIOS_RESOURCE_FRAMES,rx_frames + 14u) ||
        !SETQ(HIOS_RESOURCE_FS_ID,HIOS_RESOURCE_PAGE_TABLES,4) ||
        !SETQ(HIOS_RESOURCE_FS_ID,HIOS_RESOURCE_ENDPOINTS,0) ||
        !SETQ(HIOS_RESOURCE_FS_ID,HIOS_RESOURCE_NOTIFICATIONS,0) ||
        !SETQ(HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_FRAMES,10) ||
        !SETQ(HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_ENDPOINTS,5) ||
        !SETQ(HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_NOTIFICATIONS,1)) return -1;
#undef SETQ
    printf("HIOS_RESOURCE_QUOTAS_READY owners=8 services=7 rx_pages=%lu display_tcb=1 display_cspace_slots=16 display_frames=%lu display_page_tables=4 display_notifications=1 vfs_tcb=1 vfs_cspace_slots=16 vfs_frames=%lu vfs_page_tables=4 control_pool=1 supervisor_notifications=1 control_endpoints=5 control_notifications=1 control_frames=10\n",
           (unsigned long)rx_frames, (unsigned long)(rx_frames + 5u),
           (unsigned long)(rx_frames + 5u));
    return 0;
}

static int hios_resource_account_source(seL4_Word service_id,
                                        const seL4_UntypedDesc *descriptor)
{
    if (descriptor == NULL || descriptor->sizeBits >=
        (sizeof(hios_resource_word_t) * 8u)) {
        puts("HIOS_RESOURCE_ERROR invalid_untyped_descriptor");
        return -1;
    }
    const hios_resource_word_t bytes =
        (hios_resource_word_t)1u << descriptor->sizeBits;
    const int quota = hios_resource_set_quota(
        &hios_resource_ledger, service_id, HIOS_RESOURCE_UNTYPED_BYTES, bytes);
    const int reserve = quota == HIOS_RESOURCE_STATUS_OK
        ? hios_resource_reserve(&hios_resource_ledger, service_id,
                                HIOS_RESOURCE_UNTYPED_BYTES, bytes)
        : quota;
    if (reserve != HIOS_RESOURCE_STATUS_OK) {
        printf("HIOS_RESOURCE_ERROR untyped_reservation service=%lu bytes=%lu status=%d\n",
               (unsigned long)service_id, (unsigned long)bytes, reserve);
        return -1;
    }
    printf("HIOS_RESOURCE_UNTYPED_RESERVED service=%lu bytes=%lu\n",
           (unsigned long)service_id, (unsigned long)bytes);
    return 0;
}

static int hios_resource_release_service_after_revoke(seL4_Word service_id)
{
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        hios_resource_word_t quota = 0, used = 0, available = 0;
        if (hios_resource_query(&hios_resource_ledger, service_id, kind,
                                &quota, &used, &available) != HIOS_RESOURCE_STATUS_OK ||
            hios_resource_release(&hios_resource_ledger, service_id, kind,
                                  used) != HIOS_RESOURCE_STATUS_OK) {
            printf("HIOS_RESOURCE_ERROR release_after_revoke service=%lu kind=%lu\n",
                   (unsigned long)service_id, (unsigned long)kind);
            return -1;
        }
        (void)quota;
        (void)available;
    }
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        hios_resource_word_t quota = 0, used = 0, available = 0;
        if (hios_resource_query(&hios_resource_ledger, service_id, kind,
                                &quota, &used, &available) != HIOS_RESOURCE_STATUS_OK ||
            used != 0) {
            puts("HIOS_RESOURCE_ERROR usage_nonzero_after_revoke");
            return -1;
        }
        (void)quota;
        (void)available;
    }
    printf("HIOS_RESOURCE_RECLAIMED service=%lu source_revoke=1 usage_zero=1\n",
           (unsigned long)service_id);
    return 0;
}

static int hios_resource_verify_supervisor_retained(void)
{
    const hios_resource_word_t expected[HIOS_RESOURCE_KIND_COUNT] =
        {1u, 16u, (hios_resource_word_t)hios_child_rx_page_count + 6u,
         0u, 4u, 0u, 1u};
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        hios_resource_word_t quota = 0, used = 0, available = 0;
        if (hios_resource_query(&hios_resource_ledger,
                HIOS_RESOURCE_SUPERVISOR_ID, kind,
                &quota, &used, &available) != HIOS_RESOURCE_STATUS_OK ||
            available != 0u) {
            printf("HIOS_RESOURCE_ERROR supervisor_ledger_query kind=%lu quota=%lu used=%lu available=%lu\n",
                   (unsigned long)kind, (unsigned long)quota,
                   (unsigned long)used, (unsigned long)available);
            return -1;
        }
        if (kind == HIOS_RESOURCE_UNTYPED_BYTES) {
            if (quota == 0u || used != quota) {
                printf("HIOS_RESOURCE_ERROR supervisor_untyped kind=%lu quota=%lu used=%lu\n",
                       (unsigned long)kind, (unsigned long)quota,
                       (unsigned long)used);
                return -1;
            }
        } else if (quota != expected[kind] || used != expected[kind]) {
            printf("HIOS_RESOURCE_ERROR supervisor_usage kind=%lu quota=%lu used=%lu expected=%lu\n",
                   (unsigned long)kind, (unsigned long)quota,
                   (unsigned long)used, (unsigned long)expected[kind]);
            return -1;
        }
    }
    const seL4_CPtr required_slots[] = {
        hios_supervisor_source_slot, hios_supervisor_cnode_slot,
        hios_supervisor_tcb_slot, hios_supervisor_shared_owner_slot
    };
    for (size_t i = 0; i < sizeof(required_slots) / sizeof(required_slots[0]); ++i) {
        if (required_slots[i] == (seL4_CPtr)-1 ||
            seL4_DebugCapIdentify(required_slots[i]) == HIOS_CAP_TAG_NULL) {
            printf("HIOS_RESOURCE_ERROR supervisor_required_cap index=%lu slot=%" PRIuPTR "\n",
                   (unsigned long)i, (uintptr_t)required_slots[i]);
            return -1;
        }
    }
    if (hios_supervisor_notification_tag == 0 ||
        require_cap_tag(hios_supervisor_source_slot, HIOS_CAP_TAG_UNTYPED,
                        "supervisor_source") != 0 ||
        require_cap_tag(hios_supervisor_request_endpoint,
                        hios_supervisor_notification_tag,
                        "supervisor_request_notification") != 0 ||
        require_cap_tag(hios_supervisor_reply_endpoint,
                        hios_supervisor_notification_tag,
                        "supervisor_reply_notification") != 0) {
        puts("HIOS_RESOURCE_ERROR supervisor_notification_caps");
        return -1;
    }
    const seL4_Word supervisor_fixed_slots[] = {
        HIOS_SVC_PML4, HIOS_SVC_PDPT, HIOS_SVC_PD, HIOS_SVC_PT,
        HIOS_SVC_RODATA, HIOS_SVC_DATA, HIOS_SVC_STACK,
        HIOS_SVC_STACK_EXTRA, HIOS_SVC_IPC, HIOS_SVC_SHARED
    };
    for (size_t i = 0; i < sizeof(supervisor_fixed_slots) /
                            sizeof(supervisor_fixed_slots[0]); ++i) {
        const seL4_Word index = supervisor_fixed_slots[i];
        const seL4_Uint32 tag =
            seL4_DebugCapIdentify(hios_supervisor_vspace_slots[index]);
        if (tag == HIOS_CAP_TAG_NULL) {
            printf("HIOS_RESOURCE_ERROR supervisor_vspace_slot index=%" PRIuPTR
                   " slot=%" PRIuPTR " tag=%u\n",
                   (uintptr_t)index,
                   (uintptr_t)hios_supervisor_vspace_slots[index],
                   (unsigned)tag);
            return -1;
        }
    }
    for (seL4_Word page = 0; page < hios_child_rx_page_count; ++page) {
        const seL4_Word index = HIOS_SVC_TEXT + page;
        const seL4_Uint32 tag =
            seL4_DebugCapIdentify(hios_supervisor_vspace_slots[index]);
        if (tag == HIOS_CAP_TAG_NULL) {
            printf("HIOS_RESOURCE_ERROR supervisor_rx_slot page=%" PRIuPTR
                   " slot=%" PRIuPTR " tag=%u\n",
                   (uintptr_t)page,
                   (uintptr_t)hios_supervisor_vspace_slots[index],
                   (unsigned)tag);
            return -1;
        }
    }
    printf("HIOS_RESOURCE_SUPERVISOR_RETAINED tcb=1 cspace_slots=16 page_tables=4 frames=%u notifications=1 untyped=owned source_revoke=0\n",
           (unsigned)(hios_child_rx_page_count + 6u));
    return 0;
}
static int hios_resource_verify_display_resident(void)
{
    const hios_resource_word_t expected[HIOS_RESOURCE_KIND_COUNT] =
        {1u, 16u, (hios_resource_word_t)hios_child_rx_page_count + 6u,
         0u, 4u, 0u, 1u};
    if (!hios_display_service_resident ||
        hios_display_response_notification_slot == (seL4_CPtr)-1 ||
        hios_display_tcb_slot == (seL4_CPtr)-1 ||
        hios_display_cnode_slot == (seL4_CPtr)-1 ||
        hios_display_shared_owner_slot == (seL4_CPtr)-1 ||
        hios_display_source_slot == (seL4_CPtr)-1 ||
        hios_display_ipc_area == NULL || hios_display_generation == 0u ||
        hios_display_next_sequence == 0u) {
        puts("HIOS_RESOURCE_ERROR display_resident_context_missing");
        return -1;
    }
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        hios_resource_word_t quota = 0, used = 0, available = 0;
        if (hios_resource_query(&hios_resource_ledger, HIOS_RESOURCE_DISPLAY_ID,
                kind, &quota, &used, &available) != HIOS_RESOURCE_STATUS_OK ||
            available != 0u) {
            puts("HIOS_RESOURCE_ERROR display_resident_ledger_query");
            return -1;
        }
        if (kind == HIOS_RESOURCE_UNTYPED_BYTES) {
            if (quota < ((hios_resource_word_t)1u << 20) || used != quota) {
                puts("HIOS_RESOURCE_ERROR display_resident_untyped_mismatch");
                return -1;
            }
        } else if (quota != expected[kind] || used != expected[kind]) {
            printf("HIOS_RESOURCE_ERROR display_resident_usage kind=%lu quota=%lu used=%lu expected=%lu\n",
                   (unsigned long)kind, (unsigned long)quota,
                   (unsigned long)used, (unsigned long)expected[kind]);
            return -1;
        }
    }
    if (seL4_DebugCapIdentify(hios_display_response_notification_slot) ==
            HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(hios_display_tcb_slot) == HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(hios_display_cnode_slot) == HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(hios_display_shared_owner_slot) == HIOS_CAP_TAG_NULL ||
        require_cap_tag(hios_display_source_slot, HIOS_CAP_TAG_UNTYPED,
                        "display_resident_source") != 0) {
        puts("HIOS_RESOURCE_ERROR display_resident_caps_missing");
        return -1;
    }
    const seL4_Word display_fixed_slots[] = {
        HIOS_SVC_PML4, HIOS_SVC_PDPT, HIOS_SVC_PD, HIOS_SVC_PT,
        HIOS_SVC_RODATA, HIOS_SVC_DATA, HIOS_SVC_STACK,
        HIOS_SVC_STACK_EXTRA, HIOS_SVC_IPC, HIOS_SVC_SHARED
    };
    for (size_t i = 0; i < sizeof(display_fixed_slots) /
                            sizeof(display_fixed_slots[0]); ++i) {
        const seL4_Word index = display_fixed_slots[i];
        const seL4_Uint32 tag =
            seL4_DebugCapIdentify(hios_display_vspace_slots[index]);
        if (tag == HIOS_CAP_TAG_NULL) {
            printf("HIOS_RESOURCE_ERROR display_resident_vspace_missing index=%" PRIuPTR
                   " slot=%" PRIuPTR " tag=%u\n",
                   (uintptr_t)index,
                   (uintptr_t)hios_display_vspace_slots[index],
                   (unsigned)tag);
            return -1;
        }
    }
    for (seL4_Word page = 0; page < hios_child_rx_page_count; ++page) {
        const seL4_Word index = HIOS_SVC_TEXT + page;
        if (seL4_DebugCapIdentify(hios_display_vspace_slots[index]) ==
            HIOS_CAP_TAG_NULL) {
            printf("HIOS_RESOURCE_ERROR display_resident_rx_missing page=%" PRIuPTR "\n",
                   (uintptr_t)page);
            return -1;
        }
    }
    printf("HIOS_RESOURCE_DISPLAY_RETAINED tcb=1 cspace_slots=16 page_tables=4 frames=%u notifications=1 untyped=owned source_revoke=0\n",
           (unsigned)(hios_child_rx_page_count + 6u));
    return 0;
}

static int hios_resource_verify_control_pool_released(void)
{
    static const hios_resource_word_t expected[HIOS_RESOURCE_KIND_COUNT] =
        {0u, 0u, 10u, 0u, 0u, 5u, 1u};
    puts("HIOS_CONTROL_POOL_VERIFY_BEGIN");
    fflush(stdout);
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        hios_resource_word_t quota = 0u, used = 0u, available = 0u;
        const int query_status = hios_resource_query(
            &hios_resource_ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind,
            &quota, &used, &available);
        const hios_resource_word_t expected_quota =
            kind == HIOS_RESOURCE_UNTYPED_BYTES ? 0u : expected[kind];
        printf("HIOS_CONTROL_POOL_VERIFY_KIND kind=%lu query_status=%d"
               " quota=%lu used=%lu available=%lu expected=%lu\\n",
               (unsigned long)kind, query_status, (unsigned long)quota,
               (unsigned long)used, (unsigned long)available,
               (unsigned long)expected_quota);
        fflush(stdout);
        if (query_status != HIOS_RESOURCE_STATUS_OK || used != 0u ||
            available != quota ||
            (kind == HIOS_RESOURCE_UNTYPED_BYTES ? quota == 0u :
                                                   quota != expected[kind])) {
            printf("HIOS_CONTROL_POOL_VERIFY_ERROR kind=%lu\\n",
                   (unsigned long)kind);
            fflush(stdout);
            return -1;
        }
    }
    puts("HIOS_RESOURCE_CONTROL_POOL_RELEASED endpoints=5 notifications=1"
         " frames=10 untyped=owned source_revoke=1 usage_zero=1");
    fflush(stdout);
    return 0;
}

static int hios_resource_verify_transient_services_released(void)
{
    static const hios_resource_word_t services[] = {
        HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_CLIENT_ID, HIOS_RESOURCE_VFS_ID,
        HIOS_RESOURCE_BLOCK_ID
    };
    for (size_t i = 0; i < sizeof(services) / sizeof(services[0]); ++i) {
        for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
            hios_resource_word_t quota = 0, used = 0, available = 0;
            if (hios_resource_query(&hios_resource_ledger, services[i], kind,
                    &quota, &used, &available) != HIOS_RESOURCE_STATUS_OK ||
                used != 0u || available != quota) {
                printf("HIOS_RESOURCE_ERROR transient_service_not_released service=%lu kind=%lu used=%lu quota=%lu\n",
                       (unsigned long)services[i], (unsigned long)kind,
                       (unsigned long)used, (unsigned long)quota);
                return -1;
            }
        }
    }
    puts("HIOS_RESOURCE_TRANSIENT_SERVICES_RELEASED server=1 client=1 vfs=1 block=1 usage_zero=1");
    return 0;
}

#define HIOS_SERVICE_MODE_NO_PRIVATE_FAULT ((seL4_Word)1u)
#define HIOS_SERVICE_MODE_RECOVERY_CLIENT ((seL4_Word)2u)
#define HIOS_SERVICE_MODE_VFS_CLIENT ((seL4_Word)4u)

typedef enum {
    HIOS_SUPERVISOR_STOPPED = 0,
    HIOS_SUPERVISOR_STARTING,
    HIOS_SUPERVISOR_RUNNING,
    HIOS_SUPERVISOR_FAULTED,
    HIOS_SUPERVISOR_STOPPING
} hios_supervisor_state_t;

typedef struct {
    seL4_Word role;
    seL4_Word generation;
    hios_supervisor_state_t state;
} hios_supervisor_service_t;

static const char *hios_supervisor_state_name(hios_supervisor_state_t state)
{
    switch (state) {
    case HIOS_SUPERVISOR_STOPPED: return "stopped";
    case HIOS_SUPERVISOR_STARTING: return "starting";
    case HIOS_SUPERVISOR_RUNNING: return "running";
    case HIOS_SUPERVISOR_FAULTED: return "faulted";
    case HIOS_SUPERVISOR_STOPPING: return "stopping";
    }
    return "invalid";
}

static bool hios_supervisor_transition_allowed(hios_supervisor_state_t from,
                                               hios_supervisor_state_t to)
{
    return (from == HIOS_SUPERVISOR_STOPPED && to == HIOS_SUPERVISOR_STARTING) ||
           (from == HIOS_SUPERVISOR_STARTING && to == HIOS_SUPERVISOR_RUNNING) ||
           (from == HIOS_SUPERVISOR_RUNNING &&
            (to == HIOS_SUPERVISOR_FAULTED || to == HIOS_SUPERVISOR_STOPPING)) ||
           (from == HIOS_SUPERVISOR_FAULTED && to == HIOS_SUPERVISOR_STOPPING) ||
           (from == HIOS_SUPERVISOR_STOPPING && to == HIOS_SUPERVISOR_STOPPED);
}

static int hios_supervisor_transition(hios_supervisor_service_t *service,
                                      hios_supervisor_state_t next)
{
    if (service == NULL ||
        !hios_supervisor_transition_allowed(service->state, next)) {
        puts("HIOS_SUPERVISOR_ERROR illegal_state_transition");
        return -1;
    }
    const hios_supervisor_state_t previous = service->state;
    service->state = next;
    printf("HIOS_SUPERVISOR_STATE role=%" PRIuPTR " generation=%" PRIuPTR
           " from=%s to=%s\n",
           (uintptr_t)service->role, (uintptr_t)service->generation,
           hios_supervisor_state_name(previous), hios_supervisor_state_name(next));
    return 0;
}

static int hios_supervisor_test_transition_policy(void)
{
    if (hios_supervisor_transition_allowed(HIOS_SUPERVISOR_STOPPED,
                                           HIOS_SUPERVISOR_RUNNING) ||
        !hios_supervisor_transition_allowed(HIOS_SUPERVISOR_STOPPED,
                                            HIOS_SUPERVISOR_STARTING) ||
        !hios_supervisor_transition_allowed(HIOS_SUPERVISOR_RUNNING,
                                            HIOS_SUPERVISOR_FAULTED) ||
        !hios_supervisor_transition_allowed(HIOS_SUPERVISOR_FAULTED,
                                            HIOS_SUPERVISOR_STOPPING) ||
        !hios_supervisor_transition_allowed(HIOS_SUPERVISOR_STOPPING,
                                            HIOS_SUPERVISOR_STOPPED)) {
        puts("HIOS_SUPERVISOR_ERROR transition_policy_test_failed");
        return -1;
    }
    puts("HIOS_SUPERVISOR_TRANSITION_POLICY invalid=reject legal=bounded");
    hios_debug_screen_log("SUPERVISOR TRANSITION POLICY PASS");
    return 0;
}

static int retype_service_object(seL4_CPtr source, seL4_Word object_type,
                                 seL4_Word size_bits, seL4_CPtr destination,
                                 const char *name)
{
    const seL4_Error result = hios_fault_point(HIOS_FAULT_OP_RETYPE)
        ? seL4_InvalidArgument
        : seL4_Untyped_Retype(
            source, object_type, size_bits, seL4_CapInitThreadCNode,
            0, 0, destination, 1);
    const seL4_Word cap_tag = seL4_DebugCapIdentify(destination);
    if (result != seL4_NoError || cap_tag == HIOS_CAP_TAG_NULL) {
        /*
         * Successful retypes are accounted for by the service-level READY
         * summaries. Keep the serial channel bounded: per-object success
         * lines can overwhelm UEFI/OVMF serial output during large scans.
         * Preserve full failure evidence, including a successful kernel
         * retype whose destination cap cannot be identified.
         */
        printf("HIOS_SERVICE_ERROR retype_failed name=%s slot=%" PRIuPTR
               " size_bits=%" PRIuPTR " result=%u cap_tag=%" PRIuPTR "\n",
               name, (uintptr_t)destination, (uintptr_t)size_bits,
               (unsigned)result, (uintptr_t)cap_tag);
        return -1;
    }
    return 0;
}

static int retype_service_object_accounted(
    seL4_CPtr source, seL4_Word object_type, seL4_Word size_bits,
    seL4_CPtr destination, const char *name, seL4_Word service_id,
    hios_resource_word_t kind, hios_resource_word_t amount)
{
    if (service_id == 0 || amount == 0) {
        return retype_service_object(source, object_type, size_bits,
                                     destination, name);
    }
    const int reserved = hios_resource_reserve(
        &hios_resource_ledger, service_id, kind, amount);
    if (reserved != HIOS_RESOURCE_STATUS_OK) {
        printf("HIOS_RESOURCE_ERROR reserve_before_retype service=%lu kind=%lu amount=%lu status=%d\n",
               (unsigned long)service_id, (unsigned long)kind,
               (unsigned long)amount, reserved);
        return -1;
    }
    if (retype_service_object(source, object_type, size_bits,
                              destination, name) != 0) {
        /*
         * Roll back only when the destination is still NULL. If the kernel
         * returned success but post-retype cap verification failed, retain
         * the reservation: undercounting a possibly-created object is unsafe.
         */
        if (seL4_DebugCapIdentify(destination) == HIOS_CAP_TAG_NULL) {
            const int rolled_back = hios_resource_release(
                &hios_resource_ledger, service_id, kind, amount);
            if (rolled_back != HIOS_RESOURCE_STATUS_OK) {
                puts("HIOS_RESOURCE_ERROR reservation_rollback_failed");
            }
        } else {
            puts("HIOS_RESOURCE_ERROR allocation_state_uncertain_reservation_retained");
        }
        return -1;
    }
    return 0;
}


enum {
    HIOS_SERVICE_TABLE_PDPT = 1,
    HIOS_SERVICE_TABLE_PD = 2,
    HIOS_SERVICE_TABLE_PT = 3
};

static int service_rollback_suspend(void *opaque, uintptr_t resource)
{
    (void)resource;
    hios_service_context_t *ctx = opaque;
    if (ctx == NULL) {
        return -1;
    }
    if (!ctx->tcb_running) {
        return 0;
    }
    const seL4_Error error =
        (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
         hios_fault_point(HIOS_FAULT_OP_TCB_SUSPEND))
            ? seL4_InvalidArgument : seL4_TCB_Suspend(ctx->tcb_slot);
    if (error != seL4_NoError) {
        printf("HIOS_SERVICE_ROLLBACK suspend_failed role=%" PRIuPTR
               " result=%u\n", (uintptr_t)ctx->role, (unsigned)error);
        return -1;
    }
    ctx->tcb_running = false;
    return 0;
}

static int service_rollback_unmap_frame(void *opaque, uintptr_t resource)
{
    hios_service_context_t *ctx = opaque;
    if (ctx != NULL && ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
        hios_fault_point(HIOS_FAULT_OP_FRAME_UNMAP)) {
        return -1;
    }
    return seL4_X86_Page_Unmap((seL4_CPtr)resource) == seL4_NoError ? 0 : -1;
}

/* One rollback action owns the complete child RX mapping set. The bit mask
 * makes partially completed cleanup retryable without repeating successful
 * unmaps, and avoids consuming one journal token per text page. */
static int service_rollback_unmap_rx_frames(void *opaque, uintptr_t resource)
{
    (void)resource;
    hios_service_context_t *ctx = opaque;
    if (ctx == NULL) return -1;
    for (seL4_Word page = 0u; page < hios_child_rx_page_count; ++page) {
        const uint32_t bit = UINT32_C(1) << page;
        if ((ctx->rx_frame_mapped_mask & bit) == 0u) continue;
        if (service_rollback_unmap_frame(
                ctx, ctx->slots[HIOS_SVC_TEXT + page]) != 0)
            return -1;
        ctx->rx_frame_mapped_mask &= ~bit;
    }
    return 0;
}

/* FS TCB's twenty RX frame capabilities share one rollback action. The RX
 * mapping already uses a grouped mask/action; grouping cap deletion keeps the
 * fixed 64-entry journal bounded without weakening cleanup ordering. */
static int service_rollback_delete_rx_frames(void *opaque, uintptr_t resource)
{
    (void)resource;
    hios_service_context_t *ctx = opaque;
    if (ctx == NULL) return -1;
    for (seL4_Word page = 0u; page < hios_child_rx_page_count; ++page) {
        const uint32_t bit = UINT32_C(1) << page;
        if ((ctx->rx_frame_created_mask & bit) == 0u) continue;
        const seL4_CPtr slot = ctx->slots[HIOS_SVC_TEXT + page];
        if (seL4_DebugCapIdentify(slot) != HIOS_CAP_TAG_NULL &&
            seL4_CNode_Delete(seL4_CapInitThreadCNode,
                              slot, seL4_WordBits) != seL4_NoError)
            return -1;
        ctx->rx_frame_created_mask &= ~bit;
    }
    return 0;
}

/* The Block volume is backed by root-owned frames mapped into the Block TCB.
 * One grouped unmap and one grouped delete action keep the rollback journal
 * bounded while the masks make partially completed cleanup retry-safe. */
static int service_rollback_unmap_block_volume(
    void *opaque, uintptr_t resource)
{
    (void)resource;
    hios_service_context_t *ctx = opaque;
    if (ctx == NULL) return -1;
    for (size_t i = 0u; i < HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT; ++i) {
        const uint64_t bit = UINT64_C(1) << i;
        if ((ctx->volume_mapped_mask & bit) == 0u) continue;
        if (seL4_X86_Page_Unmap(ctx->volume_frame_slots[i]) != seL4_NoError)
            return -1;
        ctx->volume_mapped_mask &= ~bit;
    }
    return 0;
}

static int service_rollback_delete_block_volume(
    void *opaque, uintptr_t resource)
{
    (void)resource;
    hios_service_context_t *ctx = opaque;
    if (ctx == NULL) return -1;
    for (size_t i = 0u; i < HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT; ++i) {
        const uint64_t bit = UINT64_C(1) << i;
        if ((ctx->volume_created_mask & bit) == 0u) continue;
        const seL4_CPtr slot = ctx->volume_frame_slots[i];
        if (seL4_DebugCapIdentify(slot) != HIOS_CAP_TAG_NULL &&
            seL4_CNode_Delete(seL4_CapInitThreadCNode,
                              slot, seL4_WordBits) != seL4_NoError)
            return -1;
        if (hios_resource_release(
                &hios_resource_ledger, HIOS_RESOURCE_BLOCK_ID,
                HIOS_RESOURCE_FRAMES, 1u) != HIOS_RESOURCE_STATUS_OK)
            return -1;
        ctx->volume_created_mask &= ~bit;
    }
    return 0;
}

/* One rollback action owns both adjacent stack mappings. The mask makes
 * partial unmap failures retryable without repeating successful unmaps. */
static int service_zero_dispatch(
    hios_service_context_t *ctx, seL4_CPtr frame, seL4_Word vaddr,
    bool scrub, uint16_t *token_out);

static int service_rollback_unmap_stack_pair(void *opaque, uintptr_t resource)
{
    (void)resource;
    hios_service_context_t *ctx = opaque;
    if (ctx == NULL) return -1;
    if ((ctx->stack_pair_mapped_mask & 0x02u) != 0u) {
        if (service_rollback_unmap_frame(
                ctx, ctx->slots[HIOS_SVC_STACK]) != 0)
            return -1;
        ctx->stack_pair_mapped_mask &= (uint8_t)~0x02u;
    }
    if ((ctx->stack_pair_mapped_mask & 0x01u) != 0u) {
        if (service_rollback_unmap_frame(
                ctx, ctx->slots[HIOS_SVC_STACK_EXTRA]) != 0)
            return -1;
        ctx->stack_pair_mapped_mask &= (uint8_t)~0x01u;
    }
    return 0;
}

static int service_rollback_unmap_table(void *opaque, uintptr_t resource)
{
    hios_service_context_t *ctx = opaque;
    const size_t index = (size_t)resource;
    if (ctx == NULL || index >= ctx->table_count) {
        return -1;
    }
    if (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
        hios_fault_point(HIOS_FAULT_OP_TABLE_UNMAP)) {
        return -1;
    }
    seL4_Error error = seL4_InvalidArgument;
    switch (ctx->table_kinds[index]) {
    case HIOS_SERVICE_TABLE_PDPT:
        error = seL4_X86_PDPT_Unmap(ctx->table_slots[index]);
        break;
    case HIOS_SERVICE_TABLE_PD:
        error = seL4_X86_PageDirectory_Unmap(ctx->table_slots[index]);
        break;
    case HIOS_SERVICE_TABLE_PT:
        error = seL4_X86_PageTable_Unmap(ctx->table_slots[index]);
        break;
    default:
        return -1;
    }
    if (error != seL4_NoError) {
        printf("HIOS_SERVICE_ROLLBACK unmap_table_failed role=%" PRIuPTR
               " kind=%u result=%u\n", (uintptr_t)ctx->role,
               (unsigned)ctx->table_kinds[index], (unsigned)error);
        return -1;
    }
    return 0;
}

static int service_rollback_delete_cap(void *opaque, uintptr_t resource)
{
    hios_service_context_t *ctx = opaque;
    const seL4_CPtr slot = (seL4_CPtr)resource;
    if (ctx != NULL && ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
        hios_fault_point(HIOS_FAULT_OP_CAP_DELETE)) {
        return -1;
    }
    if (seL4_DebugCapIdentify(slot) == HIOS_CAP_TAG_NULL) {
        return 0;
    }
    return seL4_CNode_Delete(seL4_CapInitThreadCNode,
                             slot, seL4_WordBits) == seL4_NoError ? 0 : -1;
}

static int service_rollback_delete_child_slot(void *opaque, uintptr_t resource)
{
    hios_service_context_t *ctx = opaque;
    if (ctx == NULL || resource == 0 || resource > 9) {
        return -1;
    }
    const uint16_t bit = (uint16_t)(1u << ((unsigned)resource - 1u));
    if ((ctx->child_slots_minted_mask & bit) == 0) {
        return 0;
    }
    if (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
        hios_fault_point(HIOS_FAULT_OP_CHILD_CAP_DELETE)) {
        return -1;
    }
    if (seL4_CNode_Delete(ctx->cnode_slot, (seL4_CPtr)resource,
                         HIOS_CHILD_CNODE_RADIX) != seL4_NoError) {
        return -1;
    }
    ctx->child_slots_minted_mask &= (uint16_t)~bit;
    return 0;
}

static int service_rollback_revoke_source(void *opaque, uintptr_t resource)
{
    hios_service_context_t *ctx = opaque;
    if (ctx != NULL && ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
        hios_fault_point(HIOS_FAULT_OP_SOURCE_REVOKE)) {
        return -1;
    }
    return seL4_CNode_Revoke(seL4_CapInitThreadCNode,
                             (seL4_CPtr)resource, seL4_WordBits) == seL4_NoError
        ? 0 : -1;
}

static int service_reserve_action(hios_service_context_t *ctx,
                                  hios_rollback_fn callback,
                                  uintptr_t resource,
                                  uint16_t *token_out)
{
    const hios_rollback_status_t reserve_status =
        ctx == NULL || token_out == NULL
            ? HIOS_ROLLBACK_BAD_ARGUMENT
            : hios_rollback_push(&ctx->journal, callback, ctx, resource,
                                 HIOS_ROLLBACK_NO_DEPENDENCIES, token_out);
    if (reserve_status != HIOS_ROLLBACK_OK) {
        printf("HIOS_SERVICE_ERROR rollback_reservation_failed role=%" PRIuPTR
               " count=%u capacity=%u status=%d resource=%" PRIuPTR "\n",
               ctx != NULL ? (uintptr_t)ctx->role : 0u,
               ctx != NULL ? (unsigned)ctx->journal.count : 0u,
               (unsigned)HIOS_ROLLBACK_MAX_ACTIONS,
               (int)reserve_status, resource);
        return -1;
    }
    return 0;
}

static int service_transaction_begin(hios_service_context_t *ctx,
                                     seL4_CPtr service_source)
{
    if (ctx == NULL || hios_resource_service_id_for_role(ctx->role) == 0) {
        return -1;
    }
    hios_rollback_init(&ctx->journal);
    ctx->source_slot = service_source;
    ctx->resource_service_id = hios_resource_service_id_for_role(ctx->role);
    ctx->staging_frame_unmap_token = 0u;
    ctx->rx_frame_unmap_token = 0u;
    ctx->rx_frame_delete_token = 0u;
    ctx->rx_frame_mapped_mask = 0u;
    ctx->rx_frame_created_mask = 0u;
    ctx->volume_unmap_token = 0u;
    ctx->volume_delete_token = 0u;
    ctx->volume_created_mask = 0u;
    ctx->volume_mapped_mask = 0u;
    ctx->frame_unmap_actions = 0;
    ctx->table_unmap_actions = 0;
    ctx->vspace_delete_actions = 0;
    ctx->root_delete_actions = 0;
    ctx->root_aux_delete_actions = 0;
    ctx->root_aux_count = 0;
    for (size_t i = 0; i < sizeof(ctx->root_aux_slots) / sizeof(ctx->root_aux_slots[0]); ++i) {
        ctx->root_aux_slots[i] = (seL4_CPtr)-1;
        ctx->root_aux_tokens[i] = 0;
    }
    ctx->vspace_delete_count = 0;
    ctx->table_count = 0;
    ctx->suspend_token = 0;
    ctx->tcb_delete_token = 0;
    ctx->cnode_delete_token = 0;
    ctx->revoke_token = 0;
    ctx->tcb_running = false;
    ctx->child_slots_minted_mask = 0;
    for (size_t i = 0u; i < 9u; ++i)
        ctx->child_slot_tokens[i] = 0u;
    ctx->journal_ready = true;
    if (service_reserve_action(ctx, service_rollback_delete_rx_frames,
                               0u, &ctx->rx_frame_delete_token) != 0)
        return -1;
    ctx->vspace_delete_actions |=
        HIOS_ROLLBACK_DEPENDENCY(ctx->rx_frame_delete_token);
    if (service_reserve_action(ctx, service_rollback_delete_cap,
                               (uintptr_t)ctx->tcb_slot,
                               &ctx->tcb_delete_token) != 0) {
        return -1;
    }
    ctx->root_delete_actions |= HIOS_ROLLBACK_DEPENDENCY(ctx->tcb_delete_token);
    for (seL4_CPtr child_slot = 1; child_slot <= 9; ++child_slot) {
        /* VFS owns RPC (1) and FS proxy (7). FS owns receive (1),
         * Block READ (7), recovery (8), and persistent writer (9). */
        if (ctx->role == HIOS_SERVICE_VFS_ROLE) {
            if (child_slot != 1u && child_slot != 4u && child_slot != 7u)
                continue;
        } else if (ctx->role == HIOS_SERVICE_FS_ROLE) {
            if (child_slot != 1u && child_slot != 7u &&
                child_slot != 8u && child_slot != 9u)
                continue;
        } else if (child_slot >= 8u) {
            continue;
        }
        if (service_reserve_action(ctx, service_rollback_delete_child_slot,
                                   (uintptr_t)child_slot,
                                   &ctx->child_slot_tokens[child_slot - 1u]) != 0) {
            return -1;
        }
        ctx->root_delete_actions |= HIOS_ROLLBACK_DEPENDENCY(
            ctx->child_slot_tokens[child_slot - 1u]);
    }
    if (service_reserve_action(ctx, service_rollback_delete_cap,
                               (uintptr_t)ctx->cnode_slot,
                               &ctx->cnode_delete_token) != 0) {
        return -1;
    }
    ctx->root_delete_actions |= HIOS_ROLLBACK_DEPENDENCY(ctx->cnode_delete_token);
    if (service_reserve_action(ctx, service_rollback_revoke_source,
                               (uintptr_t)service_source,
                               &ctx->revoke_token) != 0) {
        return -1;
    }
    return 0;
}

static int service_add_root_aux_delete(hios_service_context_t *ctx,
                                        seL4_CPtr slot)
{
    if (ctx == NULL || !ctx->journal_ready ||
        ctx->root_aux_count >=
            sizeof(ctx->root_aux_slots) / sizeof(ctx->root_aux_slots[0])) {
        puts("HIOS_SERVICE_ERROR root_aux_delete_capacity");
        return -1;
    }
    for (size_t i = 0; i < ctx->root_aux_count; ++i) {
        if (ctx->root_aux_slots[i] == slot) {
            puts("HIOS_SERVICE_ERROR duplicate_root_aux_slot");
            return -1;
        }
    }
    uint16_t token = 0;
    if (service_reserve_action(ctx, service_rollback_delete_cap,
                               (uintptr_t)slot, &token) != 0) {
        return -1;
    }
    const size_t index = ctx->root_aux_count++;
    ctx->root_aux_slots[index] = slot;
    ctx->root_aux_tokens[index] = token;
    ctx->root_aux_delete_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    ctx->root_delete_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    return 0;
}

static int service_add_vspace_delete(hios_service_context_t *ctx,
                                     seL4_CPtr slot)
{
    if (ctx->vspace_delete_count >=
        sizeof(ctx->vspace_delete_tokens) / sizeof(ctx->vspace_delete_tokens[0])) {
        return -1;
    }
    uint16_t token = 0;
    if (service_reserve_action(ctx, service_rollback_delete_cap,
                               (uintptr_t)slot, &token) != 0) {
        return -1;
    }
    ctx->vspace_delete_tokens[ctx->vspace_delete_count++] = token;
    ctx->vspace_delete_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    return 0;
}

static int service_retype_object_accounted(
    hios_service_context_t *ctx, seL4_CPtr source, seL4_Word object_type,
    seL4_Word size_bits, seL4_CPtr destination, const char *name,
    hios_resource_word_t kind, hios_resource_word_t amount)
{
    if (service_add_vspace_delete(ctx, destination) != 0) {
        return -1;
    }
    if (retype_service_object_accounted(source, object_type, size_bits,
            destination, name, ctx->resource_service_id, kind, amount) == 0) {
        return 0;
    }
    if (seL4_DebugCapIdentify(destination) == HIOS_CAP_TAG_NULL) {
        const uint16_t token =
            ctx->vspace_delete_tokens[ctx->vspace_delete_count - 1u];
        (void)hios_rollback_mark_complete(&ctx->journal, token);
    }
    return -1;
}

static int service_retype_root_aux_object_accounted(
    hios_service_context_t *ctx, seL4_CPtr source, seL4_Word object_type,
    seL4_Word size_bits, seL4_CPtr destination, const char *name,
    hios_resource_word_t kind, hios_resource_word_t amount)
{
    if (ctx == NULL) {
        return -1;
    }
    const size_t index = ctx->root_aux_count;
    if (service_add_root_aux_delete(ctx, destination) != 0) {
        return -1;
    }
    const uint16_t token = ctx->root_aux_tokens[index];
    if (retype_service_object_accounted(source, object_type, size_bits,
            destination, name, ctx->resource_service_id, kind, amount) == 0) {
        return 0;
    }
    if (seL4_DebugCapIdentify(destination) == HIOS_CAP_TAG_NULL) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
    }
    return -1;
}

static int service_retype_root_aux_object_accounted_for_service(
    hios_service_context_t *ctx, seL4_CPtr source, seL4_Word object_type,
    seL4_Word size_bits, seL4_CPtr destination, const char *name,
    seL4_Word accounting_service_id,
    hios_resource_word_t kind, hios_resource_word_t amount)
{
    if (ctx == NULL || accounting_service_id == 0u) return -1;
    const size_t index = ctx->root_aux_count;
    if (service_add_root_aux_delete(ctx, destination) != 0) return -1;
    const uint16_t token = ctx->root_aux_tokens[index];
    if (retype_service_object_accounted(source, object_type, size_bits,
            destination, name, accounting_service_id, kind, amount) == 0)
        return 0;
    if (seL4_DebugCapIdentify(destination) == HIOS_CAP_TAG_NULL)
        (void)hios_rollback_mark_complete(&ctx->journal, token);
    return -1;
}

static int service_copy_root_aux_cap(hios_service_context_t *ctx,
                                     seL4_CPtr source, seL4_CPtr destination,
                                     const char *name)
{
    if (ctx == NULL) {
        return -1;
    }
    const size_t index = ctx->root_aux_count;
    if (service_add_root_aux_delete(ctx, destination) != 0) {
        return -1;
    }
    const uint16_t token = ctx->root_aux_tokens[index];
    const seL4_Error error = seL4_CNode_Copy(
        seL4_CapInitThreadCNode, destination, seL4_WordBits,
        seL4_CapInitThreadCNode, source, seL4_WordBits, seL4_ReadWrite);
    if (error == seL4_NoError &&
        seL4_DebugCapIdentify(destination) != HIOS_CAP_TAG_NULL) {
        return 0;
    }
    printf("HIOS_SUPERVISOR_ERROR root_aux_copy_failed name=%s result=%u\n",
           name != NULL ? name : "unnamed", (unsigned)error);
    if (seL4_DebugCapIdentify(destination) == HIOS_CAP_TAG_NULL) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
    }
    return -1;
}

static int service_copy_cap(hios_service_context_t *ctx,
                            seL4_CPtr source, seL4_CPtr destination,
                            const char *name)
{
    if (service_add_vspace_delete(ctx, destination) != 0) {
        return -1;
    }
    const seL4_Error error = seL4_CNode_Copy(
        seL4_CapInitThreadCNode, destination, seL4_WordBits,
        seL4_CapInitThreadCNode, source, seL4_WordBits, seL4_ReadWrite);
    if (error == seL4_NoError &&
        seL4_DebugCapIdentify(destination) != HIOS_CAP_TAG_NULL) {
        return 0;
    }
    printf("HIOS_SERVICE_ERROR shared_copy_failed name=%s role=%" PRIuPTR
           " result=%u\n", name != NULL ? name : "unnamed",
           (uintptr_t)ctx->role, (unsigned)error);
    if (seL4_DebugCapIdentify(destination) == HIOS_CAP_TAG_NULL) {
        const uint16_t token =
            ctx->vspace_delete_tokens[ctx->vspace_delete_count - 1u];
        (void)hios_rollback_mark_complete(&ctx->journal, token);
    }
    return -1;
}

static int service_track_stack_pair_map(hios_service_context_t *ctx)
{
    if (ctx == NULL) return -1;
    uint16_t token = 0u;
    ctx->stack_pair_mapped_mask = 0u;
    if (service_reserve_action(ctx, service_rollback_unmap_stack_pair,
                               0u, &token) != 0)
        return -1;
    ctx->frame_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);

    if (service_zero_dispatch(ctx, ctx->slots[HIOS_SVC_STACK_EXTRA],
                              HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    if (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
        hios_fault_point(HIOS_FAULT_OP_FRAME_MAP)) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    if (map_child_frame(ctx->slots[HIOS_SVC_STACK_EXTRA],
                        ctx->slots[HIOS_SVC_PML4],
                        HIOS_SERVICE_STACK_EXTRA_VADDR,
                        seL4_ReadWrite, "service_stack_extra_rw_nx") != 0) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    ctx->stack_pair_mapped_mask |= 0x01u;
    if (service_zero_dispatch(ctx, ctx->slots[HIOS_SVC_STACK],
                              HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0)
        return -1;
    if (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
        hios_fault_point(HIOS_FAULT_OP_FRAME_MAP))
        return -1;
    if (map_child_frame(ctx->slots[HIOS_SVC_STACK],
                        ctx->slots[HIOS_SVC_PML4],
                        HIOS_CHILD_STACK_VADDR,
                        seL4_ReadWrite, "service_stack_rw_nx") != 0)
        return -1;
    ctx->stack_pair_mapped_mask |= 0x02u;
    return 0;
}

static int service_track_frame_map(hios_service_context_t *ctx,
                                   seL4_CPtr frame, seL4_CPtr vspace,
                                   seL4_Word vaddr, seL4_CapRights_t rights,
                                   const char *name, uint16_t *token_out)
{
    uint16_t token = 0;
    if (service_reserve_action(ctx, service_rollback_unmap_frame,
                               (uintptr_t)frame, &token) != 0) {
        return -1;
    }
    ctx->frame_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    if (map_child_frame(frame, vspace, vaddr, rights, name) != 0) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    if (token_out != NULL) {
        *token_out = token;
    }
    return 0;
}

static int service_unmap_frame_now(hios_service_context_t *ctx,
                                   seL4_CPtr frame, uint16_t token,
                                   const char *name)
{
    if (unmap_child_frame(frame, name) != 0) {
        return -1;
    }
    return hios_rollback_mark_complete(&ctx->journal, token) ==
        HIOS_ROLLBACK_OK ? 0 : -1;
}

/*
 * ELF population is a sequential parent-VSpace staging operation. Reuse one
 * inverse token only for temporary map/fill/unmap cycles. A failed unmap
 * stays pending and retryable; persistent child mappings keep distinct
 * rollback actions.
 */
static int service_track_rx_frame_map(
    hios_service_context_t *ctx, seL4_CPtr frame, seL4_CPtr vspace,
    seL4_Word vaddr, seL4_CapRights_t rights, const char *name,
    seL4_Word page)
{
    if (ctx == NULL || page >= HIOS_CHILD_MAX_RX_PAGES) return -1;
    if (!ctx->journal_ready)
        return map_child_frame(frame, vspace, vaddr, rights, name);
    const uint32_t bit = UINT32_C(1) << page;
    if ((ctx->rx_frame_mapped_mask & bit) != 0u) return -1;
    if (ctx->rx_frame_unmap_token == 0u) {
        uint16_t token = 0u;
        if (service_reserve_action(ctx, service_rollback_unmap_rx_frames,
                                   0u, &token) != 0)
            return -1;
        ctx->rx_frame_unmap_token = token;
        ctx->frame_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    }
    if (map_child_frame(frame, vspace, vaddr, rights, name) != 0) {
        if (ctx->rx_frame_mapped_mask == 0u) {
            (void)hios_rollback_mark_complete(
                &ctx->journal, ctx->rx_frame_unmap_token);
            ctx->frame_unmap_actions &=
                ~HIOS_ROLLBACK_DEPENDENCY(ctx->rx_frame_unmap_token);
            ctx->rx_frame_unmap_token = 0u;
        }
        return -1;
    }
    ctx->rx_frame_mapped_mask |= bit;
    return 0;
}

static int service_track_staging_frame_map(hios_service_context_t *ctx,
                                           seL4_CPtr frame, seL4_Word vaddr,
                                           uint16_t *token_out)
{
    if (ctx == NULL || token_out == NULL) {
        return -1;
    }
    uint16_t token = ctx->staging_frame_unmap_token;
    if (token == 0u) {
        if (service_reserve_action(ctx, service_rollback_unmap_frame,
                                   (uintptr_t)frame, &token) != 0) {
            return -1;
        }
        ctx->staging_frame_unmap_token = token;
        ctx->frame_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    } else if (hios_rollback_rearm(&ctx->journal, token,
                                   (uintptr_t)frame) != HIOS_ROLLBACK_OK) {
        puts("HIOS_SERVICE_ERROR staging_unmap_action_rearm_failed");
        return -1;
    }
    if (map_child_frame(frame, seL4_CapInitThreadVSpace, vaddr,
                        seL4_ReadWrite, "service_parent_staging") != 0) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    *token_out = token;
    return 0;
}

static int service_populate_frame_from_embedded_elf(
    hios_service_context_t *ctx, seL4_CPtr frame, seL4_Word vaddr,
    uint64_t file_offset, uint64_t file_size)
{
    uint16_t token = 0;
    if (service_track_staging_frame_map(ctx, frame, vaddr, &token) != 0) {
        return -1;
    }
    volatile uint8_t *destination = (volatile uint8_t *)(uintptr_t)vaddr;
    const size_t page_size = (size_t)1 << seL4_PageBits;
    for (size_t i = 0; i < page_size; ++i) {
        destination[i] = 0;
    }
    for (uint64_t i = 0; i < file_size; ++i) {
        destination[i] = hios_child_payload_elf_start[file_offset + i];
    }
    return service_unmap_frame_now(ctx, frame, token, "service_parent_elf_staging");
}

static int service_zero_parent_staging_frame(
    hios_service_context_t *ctx, seL4_CPtr frame,
    seL4_Word vaddr, bool keep_mapped, uint16_t *token_out)
{
    uint16_t token = 0;
    const int map_status = keep_mapped
        ? service_track_frame_map(ctx, frame, seL4_CapInitThreadVSpace,
                                  vaddr, seL4_ReadWrite,
                                  "service_parent_persistent_zero", &token)
        : service_track_staging_frame_map(ctx, frame, vaddr, &token);
    if (map_status != 0) {
        return -1;
    }
    volatile uint8_t *destination = (volatile uint8_t *)(uintptr_t)vaddr;
    const size_t page_size = (size_t)1 << seL4_PageBits;
    for (size_t i = 0; i < page_size; ++i) {
        destination[i] = 0;
    }
    if (!keep_mapped) {
        return service_unmap_frame_now(ctx, frame, token,
                                       "service_parent_zero_staging");
    }
    if (token_out != NULL) {
        *token_out = token;
    }
    return 0;
}

static int service_track_table_map(hios_service_context_t *ctx,
                                   uint8_t kind, seL4_CPtr slot,
                                   seL4_CPtr vspace, seL4_Word vaddr)
{
    if (ctx->table_count >= 3u) {
        return -1;
    }
    const size_t index = ctx->table_count;
    ctx->table_slots[index] = slot;
    ctx->table_kinds[index] = kind;
    uint16_t token = 0;
    if (service_reserve_action(ctx, service_rollback_unmap_table,
                               (uintptr_t)index, &token) != 0) {
        return -1;
    }
    ctx->table_tokens[index] = token;
    ctx->table_unmap_actions |= HIOS_ROLLBACK_DEPENDENCY(token);
    ctx->table_count++;

    if (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
        hios_fault_point(HIOS_FAULT_OP_TABLE_MAP)) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        return -1;
    }
    seL4_Error error = seL4_InvalidArgument;
    switch (kind) {
    case HIOS_SERVICE_TABLE_PDPT:
        error = seL4_X86_PDPT_Map(slot, vspace, vaddr,
                                  seL4_X86_Default_VMAttributes);
        break;
    case HIOS_SERVICE_TABLE_PD:
        error = seL4_X86_PageDirectory_Map(slot, vspace, vaddr,
                                           seL4_X86_Default_VMAttributes);
        break;
    case HIOS_SERVICE_TABLE_PT:
        error = seL4_X86_PageTable_Map(slot, vspace, vaddr,
                                       seL4_X86_Default_VMAttributes);
        break;
    default:
        break;
    }
    if (error != seL4_NoError) {
        (void)hios_rollback_mark_complete(&ctx->journal, token);
        printf("HIOS_SERVICE_ERROR table_map_failed role=%" PRIuPTR
               " kind=%u result=%u\n", (uintptr_t)ctx->role,
               (unsigned)kind, (unsigned)error);
        return -1;
    }
    return 0;
}

static int service_set_dependencies(hios_service_context_t *ctx)
{
    const uint64_t suspend_dependency = ctx->suspend_token == 0 ? 0 :
        HIOS_ROLLBACK_DEPENDENCY(ctx->suspend_token);
    const uint64_t tcb_delete_dependency = ctx->tcb_delete_token == 0 ? 0 :
        HIOS_ROLLBACK_DEPENDENCY(ctx->tcb_delete_token);
    uint64_t child_slot_dependencies = 0;
    for (size_t i = 0; i < 9; ++i) {
        if (ctx->child_slot_tokens[i] != 0) {
            child_slot_dependencies |=
                HIOS_ROLLBACK_DEPENDENCY(ctx->child_slot_tokens[i]);
        }
    }
    for (uint16_t token = 1; token <= ctx->journal.count; ++token) {
        hios_rollback_action_t *action = &ctx->journal.actions[token - 1u];
        if (action->token != token || action->pending == 0) {
            continue;
        }
        uint64_t dependencies = action->dependencies;
        if (token == ctx->tcb_delete_token) {
            dependencies = suspend_dependency;
        } else if (token == ctx->cnode_delete_token) {
            dependencies = tcb_delete_dependency | child_slot_dependencies |
                           ctx->root_aux_delete_actions |
                           ctx->vspace_delete_actions;
        } else if ((ctx->root_aux_delete_actions &
                    HIOS_ROLLBACK_DEPENDENCY(token)) != 0) {
            dependencies = tcb_delete_dependency | child_slot_dependencies |
                           ctx->frame_unmap_actions | ctx->table_unmap_actions |
                           ctx->vspace_delete_actions;
        } else if ((ctx->root_delete_actions &
                    HIOS_ROLLBACK_DEPENDENCY(token)) != 0) {
            dependencies = tcb_delete_dependency;
        } else if ((ctx->frame_unmap_actions &
                    HIOS_ROLLBACK_DEPENDENCY(token)) != 0) {
            dependencies = suspend_dependency | tcb_delete_dependency;
        } else if ((ctx->table_unmap_actions &
                    HIOS_ROLLBACK_DEPENDENCY(token)) != 0) {
            dependencies = ctx->frame_unmap_actions |
                           suspend_dependency | tcb_delete_dependency;
            for (size_t i = 0; i < ctx->table_count; ++i) {
                if (ctx->table_tokens[i] != token) {
                    continue;
                }
                if (ctx->table_kinds[i] == HIOS_SERVICE_TABLE_PD) {
                    for (size_t j = 0; j < ctx->table_count; ++j) {
                        if (ctx->table_kinds[j] == HIOS_SERVICE_TABLE_PT) {
                            dependencies |= HIOS_ROLLBACK_DEPENDENCY(ctx->table_tokens[j]);
                        }
                    }
                } else if (ctx->table_kinds[i] == HIOS_SERVICE_TABLE_PDPT) {
                    for (size_t j = 0; j < ctx->table_count; ++j) {
                        if (ctx->table_kinds[j] == HIOS_SERVICE_TABLE_PT ||
                            ctx->table_kinds[j] == HIOS_SERVICE_TABLE_PD) {
                            dependencies |= HIOS_ROLLBACK_DEPENDENCY(ctx->table_tokens[j]);
                        }
                    }
                }
                break;
            }
        } else if ((ctx->vspace_delete_actions &
                    HIOS_ROLLBACK_DEPENDENCY(token)) != 0) {
            dependencies = ctx->frame_unmap_actions |
                           ctx->table_unmap_actions |
                           suspend_dependency | tcb_delete_dependency;
        } else if (token == ctx->revoke_token) {
            dependencies = ctx->root_delete_actions |
                           ctx->vspace_delete_actions;
        }
        if (dependencies != action->dependencies &&
            hios_rollback_set_dependencies(&ctx->journal, token,
                                           dependencies) != HIOS_ROLLBACK_OK) {
            return -1;
        }
    }
    return 0;
}


static int service_retype_dispatch(
    hios_service_context_t *ctx, seL4_CPtr source, seL4_Word object_type,
    seL4_Word size_bits, seL4_CPtr destination, const char *name,
    hios_resource_word_t kind, hios_resource_word_t amount)
{
    if (ctx->journal_ready) {
        return service_retype_object_accounted(ctx, source, object_type,
            size_bits, destination, name, kind, amount);
    }
    return retype_service_object_accounted(source, object_type, size_bits,
        destination, name, ctx->resource_service_id, kind, amount);
}

static int service_retype_block_volume_frames(
    hios_service_context_t *ctx, seL4_CPtr source,
    seL4_CPtr first_destination)
{
    if (ctx == NULL || ctx->resource_service_id != HIOS_RESOURCE_BLOCK_ID ||
        ctx->volume_delete_token != 0u)
        return -1;
    if (service_reserve_action(ctx, service_rollback_delete_block_volume,
                               0u, &ctx->volume_delete_token) != 0)
        return -1;
    ctx->vspace_delete_actions |=
        HIOS_ROLLBACK_DEPENDENCY(ctx->volume_delete_token);
    for (size_t i = 0u; i < HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT; ++i) {
        const uint64_t bit = UINT64_C(1) << i;
        const seL4_CPtr destination = first_destination + (seL4_CPtr)i;
        ctx->volume_frame_slots[i] = destination;
        const int status = retype_service_object_accounted(
            source, seL4_X86_4K, 0u, destination, "block_volume_frame",
            HIOS_RESOURCE_BLOCK_ID, HIOS_RESOURCE_FRAMES, 1u);
        if (seL4_DebugCapIdentify(destination) != HIOS_CAP_TAG_NULL)
            ctx->volume_created_mask |= bit;
        if (status != 0) return -1;
    }
    return 0;
}

static int service_map_block_volume_frames(
    hios_service_context_t *ctx, seL4_CPtr vspace)
{
    if (ctx == NULL || ctx->volume_created_mask !=
            ((UINT64_C(1) << HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT) - 1u) ||
        ctx->volume_unmap_token != 0u)
        return -1;
    if (service_reserve_action(ctx, service_rollback_unmap_block_volume,
                               0u, &ctx->volume_unmap_token) != 0)
        return -1;
    ctx->frame_unmap_actions |=
        HIOS_ROLLBACK_DEPENDENCY(ctx->volume_unmap_token);
    for (size_t i = 0u; i < HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT; ++i) {
        const uint64_t bit = UINT64_C(1) << i;
        const uintptr_t base = i < HIOS_BLOCK_TCB_VOLUME_FRAME_COUNT
            ? HIOS_BLOCK_TCB_VOLUME_VOLATILE_VADDR
            : HIOS_BLOCK_TCB_VOLUME_DURABLE_VADDR;
        const size_t page_index = i < HIOS_BLOCK_TCB_VOLUME_FRAME_COUNT
            ? i : i - HIOS_BLOCK_TCB_VOLUME_FRAME_COUNT;
        const seL4_Word vaddr = (seL4_Word)(base + page_index * 4096u);
        if (map_child_frame(ctx->volume_frame_slots[i], vspace, vaddr,
                            seL4_ReadWrite, "block_volume_ram") != 0)
            return -1;
        ctx->volume_mapped_mask |= bit;
    }
    return 0;
}

static int service_map_dispatch(
    hios_service_context_t *ctx, seL4_CPtr frame, seL4_CPtr vspace,
    seL4_Word vaddr, seL4_CapRights_t rights, const char *name)
{
    return ctx->journal_ready
        ? service_track_frame_map(ctx, frame, vspace, vaddr, rights, name, NULL)
        : map_child_frame(frame, vspace, vaddr, rights, name);
}

static int service_populate_dispatch(
    hios_service_context_t *ctx, seL4_CPtr frame, seL4_Word vaddr,
    uint64_t file_offset, uint64_t file_size)
{
    return ctx->journal_ready
        ? service_populate_frame_from_embedded_elf(ctx, frame, vaddr,
                                                   file_offset, file_size)
        : populate_frame_from_embedded_elf(frame, vaddr, file_offset, file_size);
}

static int service_zero_dispatch(
    hios_service_context_t *ctx, seL4_CPtr frame, seL4_Word vaddr,
    bool keep_mapped, uint16_t *token_out)
{
    if (ctx->journal_ready) {
        return service_zero_parent_staging_frame(ctx, frame, vaddr,
                                                  keep_mapped, token_out);
    }
    if (token_out != NULL) {
        *token_out = 0;
    }
    return zero_parent_staging_frame(frame, vaddr, keep_mapped);
}

static int service_table_map_dispatch(
    hios_service_context_t *ctx, uint8_t kind, seL4_CPtr slot,
    seL4_CPtr vspace, seL4_Word vaddr)
{
    if (ctx->journal_ready) {
        return service_track_table_map(ctx, kind, slot, vspace, vaddr);
    }
    seL4_Error error = seL4_InvalidArgument;
    if (kind == HIOS_SERVICE_TABLE_PDPT) {
        error = seL4_X86_PDPT_Map(slot, vspace, vaddr,
                                  seL4_X86_Default_VMAttributes);
    } else if (kind == HIOS_SERVICE_TABLE_PD) {
        error = seL4_X86_PageDirectory_Map(slot, vspace, vaddr,
                                           seL4_X86_Default_VMAttributes);
    } else if (kind == HIOS_SERVICE_TABLE_PT) {
        error = seL4_X86_PageTable_Map(slot, vspace, vaddr,
                                       seL4_X86_Default_VMAttributes);
    }
    if (error != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR table_map_failed role=%" PRIuPTR
               " kind=%u result=%u\n", (uintptr_t)ctx->role,
               (unsigned)kind, (unsigned)error);
        return -1;
    }
    return 0;
}

static int prepare_service_vspace(seL4_CPtr service_source,
                                  seL4_CPtr shared_owner_slot,
                                  hios_service_context_t *ctx)
{
    const seL4_Word resource_service_id =
        hios_resource_service_id_for_role(ctx->role);
    if (!ctx->journal_ready) {
        ctx->resource_service_id = resource_service_id;
    }
    const seL4_Word cspace_data =
        seL4_CNode_CapData_new(0, HIOS_CHILD_CNODE_GUARD_BITS).words[0];
    const hios_elf64_ehdr_t *header =
        (const hios_elf64_ehdr_t *)hios_child_payload_elf_start;
    const hios_elf64_phdr_t *program_headers =
        (const hios_elf64_phdr_t *)(hios_child_payload_elf_start + header->phoff);
    const size_t rx_pages = hios_child_rx_page_count;
    if (rx_pages == 0u || rx_pages > HIOS_CHILD_MAX_RX_PAGES) {
        puts("HIOS_SERVICE_ERROR invalid_child_rx_page_count");
        return -1;
    }
    const char *prefix = ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE ? "supervisor" :
                         ctx->role == HIOS_SERVICE_DISPLAY_ROLE ? "display" :
                         ctx->role == HIOS_SERVICE_VFS_ROLE ? "vfs" :
                         ctx->role == HIOS_SERVICE_BLOCK_ROLE ? "block" :
                         ctx->server ? "server" : "client";

    if (service_retype_dispatch(ctx,
            service_source, seL4_X64_PML4Object, 0,
            ctx->slots[HIOS_SVC_PML4], "service_pml4",
            HIOS_RESOURCE_PAGE_TABLES, 1) != 0 ||
        service_retype_dispatch(ctx,
            service_source, seL4_X86_PDPTObject, 0,
            ctx->slots[HIOS_SVC_PDPT], "service_pdpt",
            HIOS_RESOURCE_PAGE_TABLES, 1) != 0 ||
        service_retype_dispatch(ctx,
            service_source, seL4_X86_PageDirectoryObject, 0,
            ctx->slots[HIOS_SVC_PD], "service_page_directory",
            HIOS_RESOURCE_PAGE_TABLES, 1) != 0 ||
        service_retype_dispatch(ctx,
            service_source, seL4_X86_PageTableObject, 0,
            ctx->slots[HIOS_SVC_PT], "service_page_table",
            HIOS_RESOURCE_PAGE_TABLES, 1) != 0) {
        return -1;
    }
    for (size_t page = 0; page < rx_pages; ++page) {
        const seL4_CPtr frame_slot = ctx->slots[HIOS_SVC_TEXT + page];
        if (ctx->rx_frame_delete_token == 0u || page >= 32u)
            return -1;
        const int retype_status = retype_service_object_accounted(
            service_source, seL4_X86_4K, 0, frame_slot,
            "service_text_rx_frame", ctx->resource_service_id,
            HIOS_RESOURCE_FRAMES, 1u);
        if (seL4_DebugCapIdentify(frame_slot) != HIOS_CAP_TAG_NULL)
            ctx->rx_frame_created_mask |= UINT32_C(1) << page;
        if (retype_status != 0) return -1;
    }
    if (service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
            ctx->slots[HIOS_SVC_RODATA], "service_rodata_frame",
            HIOS_RESOURCE_FRAMES, 1) != 0 ||
        service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
            ctx->slots[HIOS_SVC_DATA], "service_data_frame",
            HIOS_RESOURCE_FRAMES, 1) != 0 ||
        service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
            ctx->slots[HIOS_SVC_STACK], "service_stack_frame",
            HIOS_RESOURCE_FRAMES, 1) != 0 ||
        service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
            ctx->slots[HIOS_SVC_STACK_EXTRA], "service_stack_extra_frame",
            HIOS_RESOURCE_FRAMES, 1) != 0 ||
        service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
            ctx->slots[HIOS_SVC_IPC], "service_ipc_frame",
            HIOS_RESOURCE_FRAMES, 1) != 0) {
        return -1;
    }

    const seL4_Error shared_copy = ctx->journal_ready
        ? (service_copy_cap(ctx, shared_owner_slot,
                            ctx->slots[HIOS_SVC_SHARED], "service_shared") == 0
            ? seL4_NoError : seL4_InvalidArgument)
        : seL4_CNode_Copy(
            seL4_CapInitThreadCNode, ctx->slots[HIOS_SVC_SHARED], seL4_WordBits,
            seL4_CapInitThreadCNode, shared_owner_slot, seL4_WordBits,
            seL4_ReadWrite);
    printf("HIOS_SERVICE_SHARED_COPY role=%" PRIuPTR " result=%u\n",
           (uintptr_t)ctx->role, (unsigned)shared_copy);
    if (shared_copy != seL4_NoError) {
        puts("HIOS_SERVICE_ERROR shared_frame_copy_failed");
        return -1;
    }

    if ((ctx->server || ctx->role == HIOS_SERVICE_VFS_ROLE ||
         ctx->role == HIOS_SERVICE_FS_ROLE) &&
        service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
                              ctx->slots[HIOS_SVC_PRIVATE],
                              ctx->role == HIOS_SERVICE_VFS_ROLE
                                  ? "vfs_private_snapshot_frame"
                                  : "server_private_frame",
                              HIOS_RESOURCE_FRAMES, 1) != 0) {
        return -1;
    }

    if ((ctx->role == HIOS_SERVICE_VFS_ROLE || ctx->role == HIOS_SERVICE_FS_ROLE) &&
        (service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
            ctx->slots[HIOS_SVC_PRIVATE_WORKSPACE],
            "vfs_recovery_workspace_frame", HIOS_RESOURCE_FRAMES, 1) != 0 ||
         service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
            ctx->slots[HIOS_SVC_PRIVATE_IO],
            "vfs_recovery_io_frame", HIOS_RESOURCE_FRAMES, 1) != 0)) {
        return -1;
    }
    if (ctx->role == HIOS_SERVICE_FS_ROLE) {
        for (seL4_Word page = 0u; page < HIOS_FS_WRITER_WORKSPACE_PAGES + 1u; ++page) {
            const seL4_CPtr slot = page < HIOS_FS_WRITER_WORKSPACE_PAGES
                ? ctx->slots[HIOS_FS_WRITER_WORKSPACE_FIRST_SLOT + page]
                : ctx->slots[HIOS_FS_WRITER_REPLACEMENT_SLOT];
            if (service_retype_dispatch(ctx, service_source, seL4_X86_4K, 0,
                    slot, "fs_writer_private_frame",
                    HIOS_RESOURCE_FRAMES, 1u) != 0)
                return -1;
        }
    }

    const seL4_Error asid = seL4_X86_ASIDPool_Assign(
        seL4_CapInitThreadASIDPool, ctx->slots[HIOS_SVC_PML4]);
    if (asid != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR asid_assign role=%s result=%u\n",
               prefix, (unsigned)asid);
        return -1;
    }
    if (service_table_map_dispatch(ctx, HIOS_SERVICE_TABLE_PDPT,
            ctx->slots[HIOS_SVC_PDPT], ctx->slots[HIOS_SVC_PML4], 0) != 0 ||
        service_table_map_dispatch(ctx, HIOS_SERVICE_TABLE_PD,
            ctx->slots[HIOS_SVC_PD], ctx->slots[HIOS_SVC_PML4], 0) != 0 ||
        service_table_map_dispatch(ctx, HIOS_SERVICE_TABLE_PT,
            ctx->slots[HIOS_SVC_PT], ctx->slots[HIOS_SVC_PML4],
            0x00600000u) != 0) {
        printf("HIOS_SERVICE_ERROR page_table_setup role=%s failed\n", prefix);
        return -1;
    }

    for (seL4_Word i = 0; i < header->phnum; ++i) {
        const hios_elf64_phdr_t *ph = &program_headers[i];
        if (ph->type != HIOS_ELF_PT_LOAD) {
            continue;
        }
        if (ph->flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_X)) {
            const seL4_CapRights_t rx_rights =
                seL4_X86_CapRights_setExecute(seL4_CanRead, 1);
            const size_t page_size = (size_t)1u << seL4_PageBits;
            for (size_t page = 0; page < rx_pages; ++page) {
                const uint64_t page_offset = (uint64_t)page * page_size;
                const uint64_t remaining = ph->filesz > page_offset
                    ? ph->filesz - page_offset : 0u;
                const uint64_t file_chunk = remaining > page_size
                    ? page_size : remaining;
                const seL4_Word page_vaddr =
                    (seL4_Word)(ph->vaddr + page_offset);
                const seL4_CPtr frame_slot =
                    ctx->slots[HIOS_SVC_TEXT + page];
                if (service_populate_dispatch(ctx, frame_slot,
                        HIOS_SERVICE_STAGING_VADDR,
                        ph->offset + page_offset, file_chunk) != 0) {
                    return -1;
                }
                const seL4_Error seal_result =
                    seL4_X86_Page_MakeExecutable(frame_slot);
                printf("HIOS_SERVICE_FRAME_SEAL role=%s name=text_rx page=%zu result=%u\n",
                       prefix, page, (unsigned)seal_result);
                if (seal_result != seL4_NoError) {
                    puts("HIOS_SERVICE_ERROR executable_frame_seal_failed");
                    return -1;
                }
                if (service_track_rx_frame_map(ctx, frame_slot,
                        ctx->slots[HIOS_SVC_PML4], page_vaddr,
                        rx_rights, "text_rx", (seL4_Word)page) != 0) {
                    return -1;
                }
                printf("HIOS_SERVICE_SEGMENT_PAGE role=%s name=text_rx page=%zu vaddr=0x%" PRIxPTR "\n",
                       prefix, page, (uintptr_t)page_vaddr);
            }
            continue;
        }

        seL4_CPtr frame_slot;
        seL4_CapRights_t rights;
        const char *segment_name;
        if (ph->flags == HIOS_ELF_PF_R) {
            frame_slot = ctx->slots[HIOS_SVC_RODATA];
            rights = seL4_CanRead;
            segment_name = "rodata_r_nx";
        } else if (ph->flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_W)) {
            frame_slot = ctx->slots[HIOS_SVC_DATA];
            rights = seL4_ReadWrite;
            segment_name = "data_rw_nx";
        } else {
            puts("HIOS_SERVICE_ERROR unexpected_elf_segment_flags");
            return -1;
        }
        if (service_populate_dispatch(ctx, frame_slot,
                HIOS_SERVICE_STAGING_VADDR, ph->offset, ph->filesz) != 0 ||
            service_map_dispatch(ctx, frame_slot,
                ctx->slots[HIOS_SVC_PML4], (seL4_Word)ph->vaddr,
                rights, segment_name) != 0) {
            return -1;
        }
        printf("HIOS_SERVICE_SEGMENT role=%s name=%s vaddr=0x%" PRIxPTR "\n",
               prefix, segment_name, (uintptr_t)ph->vaddr);
    }

    if (service_track_stack_pair_map(ctx) != 0 ||
        service_zero_dispatch(ctx, ctx->slots[HIOS_SVC_IPC],
                              HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
        service_map_dispatch(ctx, ctx->slots[HIOS_SVC_IPC],
                             ctx->slots[HIOS_SVC_PML4], HIOS_CHILD_IPC_VADDR,
                             seL4_ReadWrite, "service_ipc_rw_nx") != 0 ||
        service_map_dispatch(ctx, ctx->slots[HIOS_SVC_SHARED],
                             ctx->slots[HIOS_SVC_PML4], HIOS_SERVICE_SHARED_VADDR,
                             seL4_ReadWrite, "service_shared_rw_nx") != 0) {
        return -1;
    }
    printf("HIOS_SERVICE_SHARED_MAP role=%s vaddr=0x%" PRIxPTR
           " source_unmapped=1 result=0\n",
           prefix, (uintptr_t)HIOS_SERVICE_SHARED_VADDR);

    if (ctx->server) {
        uint16_t private_staging_token = 0;
        if (service_zero_dispatch(ctx, ctx->slots[HIOS_SVC_PRIVATE],
                                  HIOS_SERVICE_STAGING_VADDR, true,
                                  &private_staging_token) != 0) {
            return -1;
        }
        *(volatile seL4_Word *)(uintptr_t)HIOS_SERVICE_STAGING_VADDR =
            HIOS_SERVICE_PRIVATE_SERVER_MARKER;
        const int private_unmap = ctx->journal_ready
            ? service_unmap_frame_now(ctx, ctx->slots[HIOS_SVC_PRIVATE],
                                      private_staging_token,
                                      "server_private_staging")
            : unmap_child_frame(ctx->slots[HIOS_SVC_PRIVATE],
                                "server_private_staging");
        if (private_unmap != 0 ||
            service_map_dispatch(ctx, ctx->slots[HIOS_SVC_PRIVATE],
                                 ctx->slots[HIOS_SVC_PML4],
                                 HIOS_SERVICE_PRIVATE_SERVER_VADDR,
                                 seL4_ReadWrite, "server_private_rw_nx") != 0) {
            return -1;
        }
    } else if (ctx->role == HIOS_SERVICE_VFS_ROLE || ctx->role == HIOS_SERVICE_FS_ROLE) {
        if (service_zero_dispatch(ctx, ctx->slots[HIOS_SVC_PRIVATE],
                                  HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
            service_map_dispatch(ctx, ctx->slots[HIOS_SVC_PRIVATE],
                                 ctx->slots[HIOS_SVC_PML4],
                                 HIOS_VFS_SERVICE_PRIVATE_SNAPSHOT_VADDR,
                                 seL4_ReadWrite, "vfs_private_snapshot_rw_nx") != 0) {
            puts("HIOS_VFS_PRIVATE_STORE_MAP_ERROR");
            return -1;
        }
        if (service_zero_dispatch(ctx,
                ctx->slots[HIOS_SVC_PRIVATE_WORKSPACE],
                HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
            service_map_dispatch(ctx,
                ctx->slots[HIOS_SVC_PRIVATE_WORKSPACE],
                ctx->slots[HIOS_SVC_PML4],
                (seL4_Word)0x00641000u, seL4_ReadWrite,
                "vfs_recovery_workspace_rw_nx") != 0 ||
            service_zero_dispatch(ctx,
                ctx->slots[HIOS_SVC_PRIVATE_IO],
                HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
            service_map_dispatch(ctx,
                ctx->slots[HIOS_SVC_PRIVATE_IO],
                ctx->slots[HIOS_SVC_PML4],
                (seL4_Word)0x00642000u, seL4_ReadWrite,
                "vfs_recovery_io_rw_nx") != 0) {
            puts("HIOS_VFS_RECOVERY_WORKSPACE_MAP_ERROR");
            return -1;
        }
        puts("HIOS_VFS_PRIVATE_STORE_MAP_PASS vaddr=0x640000 rw_nx=1 owner=vfs_tcb only=1");
        puts("HIOS_VFS_RECOVERY_WORKSPACE_MAP_PASS vaddr=0x641000 io_vaddr=0x642000 rw_nx=1 owner=vfs_tcb only=1");
        if (ctx->role == HIOS_SERVICE_FS_ROLE) {
            for (seL4_Word page = 0u;
                 page < HIOS_FS_WRITER_WORKSPACE_PAGES + 1u; ++page) {
                const seL4_CPtr frame = page < HIOS_FS_WRITER_WORKSPACE_PAGES
                    ? ctx->slots[HIOS_FS_WRITER_WORKSPACE_FIRST_SLOT + page]
                    : ctx->slots[HIOS_FS_WRITER_REPLACEMENT_SLOT];
                const seL4_Word address = page < HIOS_FS_WRITER_WORKSPACE_PAGES
                    ? HIOS_FS_WRITER_WORKSPACE_VADDR + page * 4096u
                    : HIOS_FS_WRITER_REPLACEMENT_VADDR;
                if (service_zero_dispatch(ctx, frame,
                        HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
                    service_map_dispatch(ctx, frame,
                        ctx->slots[HIOS_SVC_PML4], address,
                        seL4_ReadWrite, "fs_writer_private_rw_nx") != 0)
                    return -1;
            }
            puts("HIOS_FS_WRITER_PRIVATE_MAP_PASS workspace=0x643000 bytes=16384 replacement=0x647000 bytes=4096");
        }
    }

    const seL4_Error configure =
        (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
         hios_fault_point(HIOS_FAULT_OP_TCB_CONFIGURE))
            ? seL4_InvalidArgument
            : seL4_TCB_Configure(
                ctx->tcb_slot, 4, ctx->cnode_slot, cspace_data,
                ctx->slots[HIOS_SVC_PML4], 0,
                HIOS_CHILD_IPC_VADDR, ctx->slots[HIOS_SVC_IPC]);
    if (configure != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR tcb_configure role=%s result=%u\n",
               prefix, (unsigned)configure);
        return -1;
    }
    const seL4_Error priority =
        (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
         hios_fault_point(HIOS_FAULT_OP_TCB_SET_PRIORITY))
            ? seL4_InvalidArgument
            : seL4_TCB_SetPriority(
                ctx->tcb_slot, seL4_CapInitThreadTCB, HIOS_CHILD_PRIORITY);
    if (priority != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR tcb_priority role=%s result=%u\n",
               prefix, (unsigned)priority);
        return -1;
    }

    seL4_UserContext registers = {0};
    registers.rip = (seL4_Word)header->entry;
    registers.rsp = HIOS_CHILD_STACK_VADDR +
                    (((seL4_Word)1 << seL4_PageBits) - 16);
    registers.rflags = 0x202;
    registers.fs_base = (seL4_Word)HIOS_CHILD_TLS_BASE;
    registers.rdi = ctx->role;
    registers.rsi = ctx->generation;
    registers.rdx = ctx->flags;
    const seL4_Error write_registers =
        (ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE &&
         hios_fault_point(HIOS_FAULT_OP_TCB_WRITE_REGISTERS))
            ? seL4_InvalidArgument
            : seL4_TCB_WriteRegisters(
                ctx->tcb_slot, false, 0, 9, &registers);
    if (write_registers != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR write_registers role=%s result=%u\n",
               prefix, (unsigned)write_registers);
        return -1;
    }
    const seL4_Error tls_base =
        seL4_TCB_SetTLSBase(ctx->tcb_slot, (seL4_Word)HIOS_CHILD_TLS_BASE);
    if (tls_base != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR tls_base role=%s result=%u\n",
               prefix, (unsigned)tls_base);
        return -1;
    }
    if (ctx->journal_ready) {
        if (service_reserve_action(ctx, service_rollback_suspend, 0,
                                   &ctx->suspend_token) != 0 ||
            service_set_dependencies(ctx) != 0) {
            return -1;
        }
    }
    return 0;
}


/*
 * Phase-1 resident-supervisor proof.
 *
 * This creates a separate supervisor TCB, CSpace, PML4/VSpace and ASID. The
 * child receives one response Notification cap; requests are published in a shared page and observed by bounded sequence polling. The
 * guardian retains the TCB, CNode and source Untyped caps. Service-management
 * authority remains in the root task in this phase; this is not yet the final
 * delegated service manager.
 */
typedef struct {
    seL4_CPtr response_notification;
} hios_supervisor_notification_context_t;

static bool hios_fault_point(hios_fault_operation_t operation)
{
    if (!hios_fault_injection_supervisor_scope &&
        !hios_fault_injection_pm_vfs_scope) {
        return false;
    }
    if (hios_fault_injector_should_fail(&hios_fault_injector, operation) == 0) {
        return false;
    }
    printf("HIOS_FAULT_INJECTION_TRIGGERED operation=%s occurrence=%u\n",
           hios_fault_operation_name(operation),
           hios_fault_injector.matching_calls);
    return true;
}

static void hios_cpuid_read(
    uint32_t leaf, uint32_t subleaf,
    uint32_t *eax_out, uint32_t *ebx_out,
    uint32_t *ecx_out, uint32_t *edx_out)
{
    uint32_t eax = leaf;
    uint32_t ebx = 0;
    uint32_t ecx = subleaf;
    uint32_t edx = 0;
    __asm__ volatile("cpuid"
                     : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx)
                     :
                     : "memory");
    if (eax_out != NULL) *eax_out = eax;
    if (ebx_out != NULL) *ebx_out = ebx;
    if (ecx_out != NULL) *ecx_out = ecx;
    if (edx_out != NULL) *edx_out = edx;
}

static bool hios_deadline_clock_available(void)
{
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    hios_cpuid_read(1u, 0u, &eax, &ebx, &ecx, &edx);
    if ((edx & (1u << 4)) == 0) {
        puts("HIOS_SUPERVISOR_IPC_CLOCK unavailable=tsc_instruction_missing");
        return false;
    }

    hios_cpuid_read(0x80000000u, 0u, &eax, NULL, NULL, NULL);
    if (eax >= 0x80000007u) {
        hios_cpuid_read(0x80000007u, 0u, &eax, &ebx, &ecx, &edx);
        if ((edx & (1u << 8)) != 0) {
            puts("HIOS_SUPERVISOR_IPC_CLOCK source=invariant_tsc test_only=0");
            return true;
        }
    }

#if HIOS_ALLOW_NONINVARIANT_TSC_TEST_ONLY
    puts("HIOS_SUPERVISOR_IPC_CLOCK source=noninvariant_tsc test_only=1 vcpus=1");
    return true;
#else
    puts("HIOS_SUPERVISOR_IPC_CLOCK unavailable=invariant_tsc_required");
    return false;
#endif
}

static hios_supervisor_ipc_u64_t hios_supervisor_read_tsc(void *opaque)
{
    (void)opaque;
    uint32_t low = 0, high = 0;
    __asm__ volatile("lfence\n\trdtsc\n\tlfence"
                     : "=a"(low), "=d"(high) : : "memory");
    return ((uint64_t)high << 32) | low;
}

static int hios_supervisor_poll_response(void *opaque, hios_supervisor_ipc_u64_t *badge_out)
{
    hios_supervisor_notification_context_t *context = opaque;
    if (context == NULL || badge_out == NULL ||
        context->response_notification == (seL4_CPtr)-1 ||
        hios_fault_point(HIOS_FAULT_OP_NOTIFICATION_POLL)) {
        return -1;
    }
    seL4_Word badge = 0;
    (void)seL4_NBRecv(context->response_notification, &badge);
    *badge_out = (uint64_t)badge;
    return badge == 0 ? 0 : 1;
}

static void hios_supervisor_ipc_yield(void *opaque)
{
    (void)opaque;
    seL4_Yield();
}

static const hios_supervisor_ipc_ops_t hios_supervisor_ipc_ops = {
    .poll_response = hios_supervisor_poll_response,
    .read_ticks = hios_supervisor_read_tsc,
    .yield = hios_supervisor_ipc_yield
};

static int hios_supervisor_set_root_priority(seL4_Word priority)
{
    if (hios_supervisor_tcb_slot == (seL4_CPtr)-1 ||
        priority > HIOS_CHILD_PRIORITY) {
        puts("HIOS_SUPERVISOR_IPC_ERROR scheduler_authority_unavailable");
        return -1;
    }
    static bool authority_identity_logged;
    if (!authority_identity_logged) {
        const seL4_Uint32 authority_tag =
            seL4_DebugCapIdentify(hios_supervisor_tcb_slot);
        printf("HIOS_SUPERVISOR_AUTHORITY slot=%" PRIuPTR " tag=%u priority=%" PRIuPTR "\n",
               (uintptr_t)hios_supervisor_tcb_slot, (unsigned)authority_tag,
               (uintptr_t)priority);
        authority_identity_logged = true;
    }
    const seL4_Error error = seL4_TCB_SetPriority(
        seL4_CapInitThreadTCB, hios_supervisor_tcb_slot, priority);
    if (error != seL4_NoError) {
        printf("HIOS_SUPERVISOR_IPC_ERROR root_priority result=%u priority=%" PRIuPTR "\n",
               (unsigned)error, (uintptr_t)priority);
        return -1;
    }
    return 0;
}

static int hios_supervisor_wait_ready_bounded(
    seL4_CPtr request_notification,
    seL4_CPtr response_notification,
    seL4_Word expected_generation)
{
    if (hios_supervisor_ipc_area == NULL ||
        expected_generation == 0 ||
        !hios_deadline_clock_available()) {
        puts("HIOS_SUPERVISOR_IPC_ERROR ready_precondition_failed invariant_tsc_required=1");
        return -1;
    }

    (void)request_notification;
    hios_supervisor_notification_context_t context = {
        response_notification
    };
    if (hios_supervisor_set_root_priority(HIOS_CHILD_PRIORITY) != 0)
        return -1;
    const hios_supervisor_ipc_status_t status =
        hios_supervisor_ipc_wait_ready(
            hios_supervisor_ipc_area, &hios_supervisor_ipc_ops, &context,
            HIOS_SUPERVISOR_RESPONSE_BADGE, expected_generation,
            HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS,
            HIOS_SUPERVISOR_IPC_MAX_POLLS);
    if (status != HIOS_SUPERVISOR_IPC_OK) {
        printf("HIOS_SUPERVISOR_IPC_ERROR ready status=%d timeout_ticks=%" PRIu64
               " max_polls=%" PRIu64 "\n",
               (int)status, HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS,
               HIOS_SUPERVISOR_IPC_MAX_POLLS);
        return -1;
    }
    return 0;
}

static int hios_supervisor_rpc_call(
    seL4_CPtr request_notification,
    seL4_CPtr response_notification,
    seL4_Word request_id,
    seL4_Word opcode,
    seL4_Word service_id,
    seL4_Word generation,
    seL4_Word value,
    hios_supervisor_ipc_response_t *response_out)
{
    if (hios_supervisor_ipc_area == NULL || response_out == NULL ||
        request_id == 0) {
        return -1;
    }
    const hios_supervisor_ipc_request_t request = {
        .wire = HIOS_SUPERVISOR_WIRE_HEADER(
            HIOS_SUPERVISOR_PROTOCOL_VERSION, opcode, service_id),
        .request_id = request_id,
        .generation = generation,
        .value = value
    };
    (void)request_notification;
    hios_supervisor_notification_context_t context = {
        response_notification
    };
    if (hios_supervisor_set_root_priority(HIOS_CHILD_PRIORITY) != 0)
        return -1;
    const hios_supervisor_ipc_status_t status = hios_supervisor_ipc_call(
        hios_supervisor_ipc_area, &hios_supervisor_ipc_ops, &context,
        HIOS_SUPERVISOR_RESPONSE_BADGE,
        HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS,
        HIOS_SUPERVISOR_IPC_MAX_POLLS,
        &request, response_out);
    if (status != HIOS_SUPERVISOR_IPC_OK) {
        printf("HIOS_SUPERVISOR_IPC_ERROR rpc id=%" PRIuPTR
               " opcode=%" PRIuPTR " status=%d timeout_ticks=%" PRIu64
               " max_polls=%" PRIu64 "\n",
               (uintptr_t)request_id, (uintptr_t)opcode, (int)status,
               HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS,
               HIOS_SUPERVISOR_IPC_MAX_POLLS);
        return -1;
    }
    return 0;
}

static int hios_supervisor_test_rpc(
    seL4_CPtr request_notification,
    seL4_CPtr response_notification,
    seL4_Word request_id,
    seL4_Word opcode,
    seL4_Word service_id,
    seL4_Word generation,
    seL4_Word value,
    seL4_Word expected_status,
    seL4_Word expected_generation,
    seL4_Word expected_state,
    seL4_Word expected_action)
{
    hios_supervisor_ipc_response_t response = {0};
    if (hios_supervisor_rpc_call(
            request_notification, response_notification,
            request_id, opcode, service_id, generation, value,
            &response) != 0) {
        return -1;
    }

    const seL4_Word reply_wire = (seL4_Word)response.wire;
    const seL4_Word status_state = (seL4_Word)response.status_state;
    if (HIOS_SUPERVISOR_WIRE_VERSION(reply_wire) !=
            HIOS_SUPERVISOR_PROTOCOL_VERSION ||
        HIOS_SUPERVISOR_WIRE_OPCODE(reply_wire) != opcode ||
        HIOS_SUPERVISOR_WIRE_SERVICE_ID(reply_wire) != service_id ||
        response.request_id != request_id ||
        HIOS_SUPERVISOR_WIRE_STATUS(status_state) != expected_status ||
        HIOS_SUPERVISOR_WIRE_STATE(status_state) != expected_state ||
        HIOS_SUPERVISOR_WIRE_ACTION(status_state) != expected_action ||
        response.generation != expected_generation ||
        response.notification_badge != HIOS_SUPERVISOR_RESPONSE_BADGE) {
        printf("HIOS_SUPERVISOR_ERROR bounded_rpc id=%" PRIuPTR
               " op=%" PRIuPTR " status=%" PRIuPTR
               " expected=%" PRIuPTR " sequence=%llu\n",
               (uintptr_t)request_id, (uintptr_t)opcode,
               (uintptr_t)HIOS_SUPERVISOR_WIRE_STATUS(status_state),
               (uintptr_t)expected_status, (unsigned long long)response.sequence);
        return -1;
    }
    return 0;
}

/* The shared-page transport provides the response data. Construct the old
 * logical reply envelope only for the pure, independently tested wire decoder.
 */
static int hios_supervisor_event_peek(
    seL4_CPtr request_notification,
    seL4_CPtr response_notification,
    seL4_Word expected_sequence,
    seL4_Word requested_service_id,
    seL4_Word requested_generation,
    hios_guardian_event_t *event)
{
    if (event == NULL || expected_sequence == 0 ||
        requested_service_id == 0 || requested_generation == 0) {
        puts("HIOS_GUARDIAN_ERROR invalid_event_peek_arguments");
        return -1;
    }

    hios_supervisor_ipc_response_t response = {0};
    if (hios_supervisor_rpc_call(
            request_notification, response_notification,
            expected_sequence, HIOS_SUPERVISOR_OP_EVENT_PEEK,
            requested_service_id, requested_generation, 0,
            &response) != 0) {
        puts("HIOS_GUARDIAN_ERROR event_peek_transport_failed");
        return -1;
    }

    const hios_supervisor_reply_frame_t frame = {
        (hios_word_t)HIOS_SUPERVISOR_REPLY_LABEL,
        4u,
        0u,
        0u,
        (hios_word_t)response.wire,
        (hios_word_t)response.request_id,
        (hios_word_t)response.status_state,
        (hios_word_t)response.generation
    };
    hios_supervisor_event_t decoded = {0};
    const hios_supervisor_wire_decode_status_t status =
        hios_supervisor_decode_event_peek_reply(
            (hios_word_t)expected_sequence, &frame, &decoded);
    if (status != HIOS_SUPERVISOR_WIRE_DECODE_OK) {
        printf("HIOS_GUARDIAN_ERROR event_peek_reply_invalid sequence=%lu decode=%lu\n",
               (unsigned long)expected_sequence, (unsigned long)status);
        return -1;
    }

    event->sequence = decoded.sequence;
    event->service_id = decoded.service_id;
    event->generation = decoded.generation;
    event->type = decoded.type;
    return 0;
}

static int hios_supervisor_event_ack(
    seL4_CPtr request_endpoint, seL4_CPtr reply_endpoint,
    const hios_guardian_event_t *event)
{
    if (event == NULL || event->sequence == 0 ||
        event->service_id == 0 || event->generation == 0) {
        puts("HIOS_GUARDIAN_ERROR invalid_event_ack_arguments");
        return -1;
    }
    return hios_supervisor_test_rpc(
        request_endpoint, reply_endpoint, event->sequence,
        HIOS_SUPERVISOR_OP_EVENT_ACK, event->service_id,
        event->generation, 0, HIOS_SUPERVISOR_STATUS_OK,
        event->generation, event->type, HIOS_SUPERVISOR_ACTION_NONE);
}

static seL4_Word hios_next_supervisor_rpc_id(void)
{
    if (hios_supervisor_rpc_id == (seL4_Word)-1) return 0;
    return hios_supervisor_rpc_id++;
}

static int hios_supervisor_runtime_register(
    seL4_CPtr request_endpoint, seL4_CPtr reply_endpoint,
    seL4_Word service_id, seL4_Word generation)
{
    const seL4_Word request_id = hios_next_supervisor_rpc_id();
    if (request_id == 0 ||
        hios_supervisor_test_rpc(request_endpoint, reply_endpoint, request_id,
            HIOS_SUPERVISOR_OP_REGISTER, service_id, generation,
            HIOS_SUPERVISOR_STATE_STARTING, HIOS_SUPERVISOR_STATUS_OK,
            generation, HIOS_SUPERVISOR_STATE_STARTING,
            HIOS_SUPERVISOR_ACTION_NONE) != 0) {
        return -1;
    }
    return 0;
}

static int hios_supervisor_runtime_transition(
    seL4_CPtr request_endpoint, seL4_CPtr reply_endpoint,
    seL4_Word service_id, seL4_Word generation, seL4_Word next_state)
{
    const seL4_Word request_id = hios_next_supervisor_rpc_id();
    const seL4_Word action = next_state == HIOS_SUPERVISOR_STATE_FAULTED
        ? HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN
        : HIOS_SUPERVISOR_ACTION_NONE;
    if (request_id == 0 ||
        hios_supervisor_test_rpc(request_endpoint, reply_endpoint, request_id,
            HIOS_SUPERVISOR_OP_TRANSITION, service_id, generation, next_state,
            HIOS_SUPERVISOR_STATUS_OK, generation, next_state, action) != 0) {
        return -1;
    }
    return 0;
}

static int hios_supervisor_runtime_unregister(
    seL4_CPtr request_endpoint, seL4_CPtr reply_endpoint,
    seL4_Word service_id, seL4_Word generation)
{
    const seL4_Word request_id = hios_next_supervisor_rpc_id();
    if (request_id == 0 ||
        hios_supervisor_test_rpc(request_endpoint, reply_endpoint, request_id,
            HIOS_SUPERVISOR_OP_UNREGISTER, service_id, generation, 0,
            HIOS_SUPERVISOR_STATUS_OK, generation, HIOS_SUPERVISOR_STATE_STOPPED,
            HIOS_SUPERVISOR_ACTION_NONE) != 0) {
        return -1;
    }
    return 0;
}

static int hios_supervisor_publish_event(
    seL4_CPtr request_endpoint, seL4_CPtr reply_endpoint,
    seL4_Word service_id, seL4_Word generation, seL4_Word event_type,
    seL4_Word observed_state, seL4_Word *sequence_out)
{
    if (hios_guardian_event_sequence == 0 ||
        hios_guardian_event_sequence == (seL4_Word)-1) {
        puts("HIOS_GUARDIAN_ERROR event_sequence_exhausted");
        return -1;
    }
    const seL4_Word sequence = hios_guardian_event_sequence++;
    const seL4_Word action = event_type == HIOS_SUPERVISOR_EVENT_FAULTED
        ? HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN
        : HIOS_SUPERVISOR_ACTION_NONE;
    puts("HIOS_SUPERVISOR_EVENT_PUSH_BEGIN");
    printf("HIOS_SUPERVISOR_EVENT_PUSH_DETAIL sequence=%" PRIuPTR
           " service=%" PRIuPTR " type=%" PRIuPTR "\n",
           (uintptr_t)sequence, (uintptr_t)service_id, (uintptr_t)event_type);
    if (hios_supervisor_test_rpc(request_endpoint, reply_endpoint, sequence,
            HIOS_SUPERVISOR_OP_EVENT_PUSH, service_id, generation, event_type,
            HIOS_SUPERVISOR_STATUS_OK, generation, observed_state, action) != 0) {
        puts("HIOS_GUARDIAN_ERROR event_push_failed");
        return -1;
    }
    puts("HIOS_SUPERVISOR_EVENT_PUSH_PASS");

    hios_guardian_event_t peeked_event = {0};
    if (hios_supervisor_event_peek(request_endpoint, reply_endpoint,
            sequence, service_id, generation, &peeked_event) != 0) {
        puts("HIOS_GUARDIAN_ERROR event_peek_failed");
        return -1;
    }
    puts("HIOS_SUPERVISOR_EVENT_PEEK_PASS");

    if (event_type == HIOS_SUPERVISOR_EVENT_FAULTED) {
        const hios_guardian_result_t decision =
            hios_guardian_validate_fault_event(
                sequence, service_id, generation, observed_state,
                &peeked_event);
        if (decision.decision != HIOS_GUARDIAN_DECISION_RESTART_INTENT ||
            decision.reason != HIOS_GUARDIAN_REASON_NONE) {
            printf("HIOS_GUARDIAN_ERROR fault_event_rejected sequence=%lu reason=%lu\n",
                   (unsigned long)sequence, (unsigned long)decision.reason);
            return -1;
        }
        printf("HIOS_GUARDIAN_RESTART_AUTHORIZED service=%lu generation=%lu sequence=%lu identity=verified state=faulted\n",
               (unsigned long)peeked_event.service_id,
               (unsigned long)peeked_event.generation,
               (unsigned long)peeked_event.sequence);
        if (sequence_out != NULL) *sequence_out = peeked_event.sequence;
    } else if (peeked_event.sequence != sequence ||
               peeked_event.service_id != service_id ||
               peeked_event.generation != generation ||
               peeked_event.type != event_type) {
        puts("HIOS_GUARDIAN_ERROR nonfault_event_identity_mismatch");
        return -1;
    }

    /* ACK the decoded queue-head tuple only after validation has succeeded. */
    if (hios_supervisor_event_ack(request_endpoint, reply_endpoint,
                                  &peeked_event) != 0) {
        puts("HIOS_GUARDIAN_ERROR exact_event_ack_failed");
        return -1;
    }
    puts("HIOS_SUPERVISOR_EVENT_ACK_PASS");
    return 0;
}

static int cleanup_service_vspace_with_retries(hios_service_context_t *ctx);

static int run_persistent_supervisor_tcb_experiment(
    const seL4_BootInfo *bootinfo,
    seL4_CPtr endpoint_source,
    seL4_CPtr cnode_source,
    seL4_CPtr tcb_source,
    seL4_CPtr frame_source)
{
    if (remember_untyped_source(endpoint_source) != 0 ||
        remember_untyped_source(cnode_source) != 0 ||
        remember_untyped_source(tcb_source) != 0 ||
        remember_untyped_source(frame_source) != 0) {
        return -1;
    }

    const untyped_candidate_t supervisor_source =
        select_ram_untyped_inventory(bootinfo, 18,
                                    hios_used_untyped_caps,
                                    hios_used_untyped_count);
    if (!supervisor_source.found || supervisor_source.descriptor.isDevice) {
        puts("HIOS_SUPERVISOR_ERROR no_dedicated_non_device_untyped_source");
        return -1;
    }
    for (seL4_Word i = 0; i < hios_used_untyped_count; ++i) {
        const seL4_CPtr used = hios_used_untyped_caps[i];
        const seL4_UntypedDesc descriptor =
            bootinfo->untypedList[used - bootinfo->untyped.start];
        if (!untyped_ranges_disjoint(&supervisor_source.descriptor, &descriptor)) {
            puts("HIOS_SUPERVISOR_ERROR supervisor_source_overlaps_existing_pool");
            return -1;
        }
    }
    if (remember_untyped_source(supervisor_source.cap) != 0) {
        return -1;
    }
    hios_supervisor_source_slot = supervisor_source.cap;

    enum {
        SUPERVISOR_ROOT_SLOT_COUNT = 5 + HIOS_SERVICE_SERVER_SLOT_COUNT,
        SUPERVISOR_RESPONSE_NOTIFICATION = 0,
        SUPERVISOR_CNODE = 1,
        SUPERVISOR_TCB = 2,
        SUPERVISOR_SHARED_OWNER = 3,
        SUPERVISOR_SHARED_ROOT_MAPPING = 4,
        SUPERVISOR_VSPACE_BASE = 5
    };
    seL4_CPtr root_slots = 0;
    if (!find_empty_root_slot_range(bootinfo, SUPERVISOR_ROOT_SLOT_COUNT,
                                    &root_slots)) {
        puts("HIOS_SUPERVISOR_ERROR no_root_cspace_slot_range");
        return -1;
    }

    const seL4_CPtr response_notification = root_slots + SUPERVISOR_RESPONSE_NOTIFICATION;
    /* The child polls the shared request sequence; only responses need a
     * Notification. The legacy request/reply variables below alias this cap. */
    const seL4_CPtr request_notification = response_notification;
    const seL4_CPtr request_endpoint = response_notification;
    const seL4_CPtr reply_endpoint = response_notification;
    const seL4_CPtr supervisor_cnode = root_slots + SUPERVISOR_CNODE;
    const seL4_CPtr supervisor_tcb = root_slots + SUPERVISOR_TCB;
    const seL4_CPtr shared_owner = root_slots + SUPERVISOR_SHARED_OWNER;
    const seL4_CPtr shared_root_mapping =
        root_slots + SUPERVISOR_SHARED_ROOT_MAPPING;

    static hios_service_context_t supervisor;
    memset(&supervisor, 0, sizeof(supervisor));
    supervisor.cnode_slot = supervisor_cnode;
    supervisor.tcb_slot = supervisor_tcb;
    supervisor.role = HIOS_SERVICE_SUPERVISOR_ROLE;
    supervisor.generation = 1;
    supervisor.flags = 0;
    supervisor.slot_count = HIOS_SERVICE_SERVER_SLOT_COUNT;
    supervisor.server = false;
    for (seL4_Word i = 0; i < supervisor.slot_count; ++i) {
        supervisor.slots[i] =
            root_slots + SUPERVISOR_VSPACE_BASE + i;
        hios_supervisor_vspace_slots[i] = supervisor.slots[i];
    }

    hios_fault_injection_supervisor_scope = true;
    if (service_transaction_begin(&supervisor, supervisor_source.cap) != 0) {
        puts("HIOS_SUPERVISOR_ERROR transaction_begin_failed");
        goto supervisor_fail;
    }
    if (hios_resource_account_source(HIOS_RESOURCE_SUPERVISOR_ID,
                                     &supervisor_source.descriptor) != 0 ||
        service_retype_root_aux_object_accounted(
            &supervisor, supervisor_source.cap, seL4_NotificationObject, 0,
            response_notification, "supervisor_response_notification",
            HIOS_RESOURCE_NOTIFICATIONS, 1) != 0 ||
        retype_service_object_accounted(
            supervisor_source.cap, seL4_CapTableObject,
            HIOS_CHILD_CNODE_RADIX, supervisor_cnode, "supervisor_cnode",
            HIOS_RESOURCE_SUPERVISOR_ID, HIOS_RESOURCE_CSPACE_SLOTS,
            (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX) != 0 ||
        retype_service_object_accounted(
            supervisor_source.cap, seL4_TCBObject, 0, supervisor_tcb,
            "supervisor_tcb", HIOS_RESOURCE_SUPERVISOR_ID,
            HIOS_RESOURCE_TCB, 1) != 0 ||
        service_retype_root_aux_object_accounted(
            &supervisor, supervisor_source.cap, seL4_X86_4K, 0,
            shared_owner, "supervisor_shared_owner_frame",
            HIOS_RESOURCE_FRAMES, 1) != 0 ||
        service_copy_root_aux_cap(&supervisor, shared_owner,
            shared_root_mapping, "supervisor_shared_root_mapping") != 0) {
        puts("HIOS_SUPERVISOR_ERROR root_object_creation_failed");
        goto supervisor_fail;
    }
    hios_supervisor_cnode_slot = supervisor_cnode;
    hios_supervisor_tcb_slot = supervisor_tcb;
    hios_supervisor_shared_owner_slot = shared_owner;

    hios_supervisor_notification_tag = seL4_DebugCapIdentify(response_notification);
    if (hios_supervisor_notification_tag == HIOS_CAP_TAG_NULL ||
        hios_supervisor_notification_tag == HIOS_CAP_TAG_ENDPOINT) {
        puts("HIOS_SUPERVISOR_ERROR notification_cap_tag_invalid");
        goto supervisor_fail;
    }

    if (service_track_frame_map(
            &supervisor, shared_root_mapping, seL4_CapInitThreadVSpace,
            HIOS_SUPERVISOR_SHARED_ROOT_VADDR, seL4_ReadWrite,
            "supervisor_parent_shared_page", NULL) != 0) {
        puts("HIOS_SUPERVISOR_ERROR shared_page_root_map_failed");
        goto supervisor_fail;
    }
    volatile uint8_t *shared_page =
        (volatile uint8_t *)(uintptr_t)HIOS_SUPERVISOR_SHARED_ROOT_VADDR;
    for (size_t i = 0; i < ((size_t)1u << seL4_PageBits); ++i) {
        shared_page[i] = 0;
    }
    hios_supervisor_ipc_area =
        (hios_supervisor_ipc_area_t *)(uintptr_t)HIOS_SUPERVISOR_SHARED_ROOT_VADDR;
    hios_supervisor_ipc_area_init(hios_supervisor_ipc_area);
    puts("HIOS_SUPERVISOR_SHARED_OWNER_UNMAPPED root_mapping_copy=1 child_copy_source=1");

    supervisor.flags = (seL4_Word)hios_supervisor_notification_tag;
    const seL4_CapRights_t send_only = seL4_CanWrite;
    const seL4_Error response_mint = hios_fault_point(HIOS_FAULT_OP_MINT)
        ? seL4_InvalidArgument
        : seL4_CNode_Mint(
            supervisor_cnode, 2, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, response_notification, seL4_WordBits,
            send_only, HIOS_SUPERVISOR_RESPONSE_BADGE);
    if (response_mint != seL4_NoError) {
        printf("HIOS_SUPERVISOR_ERROR response_notification_mint result=%u\n",
               (unsigned)response_mint);
        goto supervisor_fail;
    }
    supervisor.child_slots_minted_mask |= (uint8_t)(1u << 1);

    if (prepare_service_vspace(supervisor_source.cap, shared_owner,
                               &supervisor) != 0) {
        puts("HIOS_SUPERVISOR_ERROR separate_vspace_setup_failed");
        goto supervisor_fail;
    }
    /* Treat the resume attempt conservatively: rollback always suspends before
     * deleting the TCB, even if the syscall's result is unexpected. */
    supervisor.tcb_running = true;
    const seL4_Error resume = hios_fault_point(HIOS_FAULT_OP_TCB_RESUME)
        ? seL4_InvalidArgument : seL4_TCB_Resume(supervisor_tcb);
    if (resume != seL4_NoError) {
        printf("HIOS_SUPERVISOR_ERROR tcb_resume result=%u\n", (unsigned)resume);
        goto supervisor_fail;
    }

    const seL4_Error supervisor_mcp =
        seL4_TCB_SetMCPriority(supervisor_tcb, seL4_CapInitThreadTCB,
                               HIOS_CHILD_PRIORITY);
    if (supervisor_mcp != seL4_NoError) {
        printf("HIOS_SUPERVISOR_ERROR child_mcp_setup result=%u\n",
               (unsigned)supervisor_mcp);
        goto supervisor_fail;
    }
    const seL4_Error supervisor_priority =
        seL4_TCB_SetPriority(supervisor_tcb, seL4_CapInitThreadTCB,
                             HIOS_CHILD_PRIORITY);
    if (supervisor_priority != seL4_NoError) {
        printf("HIOS_SUPERVISOR_ERROR child_priority_setup result=%u\n",
               (unsigned)supervisor_priority);
        goto supervisor_fail;
    }
    if (hios_supervisor_wait_ready_bounded(
            request_notification, response_notification, 1) != 0) {
        puts("HIOS_SUPERVISOR_ERROR bounded_ready_handshake_failed");
        goto supervisor_fail;
    }
    puts("HIOS_SUPERVISOR_SCHEDULER mode=shared_priority cooperative_yield=1 root_priority=child_priority");
#if HIOS_FAULT_INJECT_STARTUP_ABORT
    puts("HIOS_FAULT_INJECTION_STARTUP_ABORT after_ready=1");
    goto supervisor_fail;
#endif
    puts("HIOS_PERSISTENT_SUPERVISOR_TCB_READY cspace=separate vspace=separate"
         " asid=assigned notification_caps=1 shared_page=1 delegated_untyped=0 device_caps=0");
    hios_debug_screen_log("PERSISTENT SUPERVISOR TCB READY");

    /* Fixed two-service ledger is exercised over the resident seL4 IPC path. */
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,1u,1u,0u,0u,0u,2u,0u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,2u,1u,0u,1u,0u,0u,1u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,3u,2u,1u,1u,1u,0u,1u,1u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,4u,2u,1u,1u,1u,4u,1u,1u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,5u,3u,1u,1u,0u,7u,1u,1u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,6u,3u,1u,1u,2u,0u,1u,2u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,7u,3u,1u,0u,3u,2u,1u,2u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,8u,4u,1u,0u,0u,0u,1u,2u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,9u,3u,1u,1u,3u,0u,1u,3u,HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,25u,HIOS_SUPERVISOR_OP_EVENT_PUSH,1u,1u,HIOS_SUPERVISOR_EVENT_FAULTED,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_STATE_FAULTED,HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,25u,HIOS_SUPERVISOR_OP_EVENT_PEEK,1u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_FAULTED,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,25u,HIOS_SUPERVISOR_OP_EVENT_ACK,1u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_FAULTED,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,25u,HIOS_SUPERVISOR_OP_EVENT_PEEK,1u,1u,0u,HIOS_SUPERVISOR_STATUS_QUEUE_EMPTY,1u,HIOS_SUPERVISOR_STATE_STOPPED,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    puts("HIOS_SUPERVISOR_GUARDIAN_INTENT action=ESCALATE_FAULT_TO_GUARDIAN service=1 capability_grant=0 guardian_executes=0");
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,10u,3u,1u,1u,4u,0u,1u,4u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,11u,3u,1u,1u,0u,0u,1u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,12u,5u,1u,1u,0u,0u,1u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,13u,4u,1u,0u,0u,8u,1u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,14u,2u,1u,1u,1u,2u,1u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,15u,2u,1u,2u,1u,0u,2u,1u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,16u,3u,1u,2u,2u,0u,2u,2u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,17u,2u,2u,1u,1u,0u,1u,1u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,18u,3u,2u,1u,2u,0u,1u,2u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,30u,HIOS_SUPERVISOR_OP_EVENT_PUSH,2u,1u,HIOS_SUPERVISOR_EVENT_RUNNING,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,31u,HIOS_SUPERVISOR_OP_EVENT_PUSH,2u,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_STATE_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,30u,HIOS_SUPERVISOR_OP_EVENT_PEEK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,31u,HIOS_SUPERVISOR_OP_EVENT_ACK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_STALE_EVENT,1u,HIOS_SUPERVISOR_EVENT_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,30u,HIOS_SUPERVISOR_OP_EVENT_PEEK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,30u,HIOS_SUPERVISOR_OP_EVENT_ACK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,31u,HIOS_SUPERVISOR_OP_EVENT_PEEK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,31u,HIOS_SUPERVISOR_OP_EVENT_ACK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,31u,HIOS_SUPERVISOR_OP_EVENT_PEEK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_QUEUE_EMPTY,1u,HIOS_SUPERVISOR_STATE_STOPPED,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    for (seL4_Word sequence=32; sequence<=35; ++sequence) {
        if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,sequence,HIOS_SUPERVISOR_OP_EVENT_PUSH,2u,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_STATE_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    }
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,36u,HIOS_SUPERVISOR_OP_EVENT_PUSH,2u,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_STATUS_QUEUE_FULL,1u,HIOS_SUPERVISOR_STATE_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,33u,HIOS_SUPERVISOR_OP_EVENT_ACK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_STALE_EVENT,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,32u,HIOS_SUPERVISOR_OP_EVENT_ACK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,36u,HIOS_SUPERVISOR_OP_EVENT_PUSH,2u,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_STATE_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    for (seL4_Word sequence=33; sequence<=36; ++sequence) {
        if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,sequence,HIOS_SUPERVISOR_OP_EVENT_PEEK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
        if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,sequence,HIOS_SUPERVISOR_OP_EVENT_ACK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    }
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,36u,HIOS_SUPERVISOR_OP_EVENT_PEEK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_QUEUE_EMPTY,1u,HIOS_SUPERVISOR_STATE_STOPPED,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,36u,HIOS_SUPERVISOR_OP_EVENT_PUSH,2u,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_STATUS_STALE_EVENT,1u,HIOS_SUPERVISOR_STATE_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,37u,HIOS_SUPERVISOR_OP_EVENT_PUSH,2u,1u,99u,HIOS_SUPERVISOR_STATUS_BAD_EVENT,1u,HIOS_SUPERVISOR_STATE_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,37u,HIOS_SUPERVISOR_OP_EVENT_PUSH,2u,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_STATE_RUNNING,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,37u,HIOS_SUPERVISOR_OP_EVENT_PEEK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,37u,HIOS_SUPERVISOR_OP_EVENT_ACK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_OK,1u,HIOS_SUPERVISOR_EVENT_HEALTHY,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,37u,HIOS_SUPERVISOR_OP_EVENT_PEEK,2u,1u,0u,HIOS_SUPERVISOR_STATUS_QUEUE_EMPTY,1u,HIOS_SUPERVISOR_STATE_STOPPED,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    puts("HIOS_SUPERVISOR_EVENT_QUEUE_PASS capacity=4 sequence_monotonic=1 peek_non_destructive=1 ack_exact_head=1 backpressure=1 retry_without_sequence_loss=1 replay_rejected=1 authority=guardian_request_endpoint_only");
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,19u,5u,2u,1u,0u,6u,1u,2u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,20u,3u,2u,1u,4u,0u,1u,4u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,21u,3u,2u,1u,0u,0u,1u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,22u,5u,2u,1u,0u,0u,1u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,23u,2u,99u,1u,1u,5u,1u,0u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    if (hios_supervisor_test_rpc(request_endpoint,reply_endpoint,24u,9u,1u,2u,0u,3u,2u,2u,HIOS_SUPERVISOR_ACTION_NONE)!=0) goto supervisor_fail;
    puts("HIOS_SUPERVISOR_LEDGER_PASS services=2 monotonic_generations=1 bounded_transitions=1 stale_rejected=1 query=1 fault_escalation_intent=1 guardian_policy=host-tested event_queue=1 capacity=4 authority=endpoint_only");

    /* Return the test registry to an empty state before real service generations. */
    if (hios_supervisor_test_rpc(request_endpoint, reply_endpoint, 40u,
            HIOS_SUPERVISOR_OP_TRANSITION, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
            2u, HIOS_SUPERVISOR_STATE_STOPPING, HIOS_SUPERVISOR_STATUS_OK,
            2u, HIOS_SUPERVISOR_STATE_STOPPING, HIOS_SUPERVISOR_ACTION_NONE) != 0 ||
        hios_supervisor_test_rpc(request_endpoint, reply_endpoint, 41u,
            HIOS_SUPERVISOR_OP_TRANSITION, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
            2u, HIOS_SUPERVISOR_STATE_STOPPED, HIOS_SUPERVISOR_STATUS_OK,
            2u, HIOS_SUPERVISOR_STATE_STOPPED, HIOS_SUPERVISOR_ACTION_NONE) != 0 ||
        hios_supervisor_test_rpc(request_endpoint, reply_endpoint, 42u,
            HIOS_SUPERVISOR_OP_UNREGISTER, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
            2u, 0u, HIOS_SUPERVISOR_STATUS_OK, 2u,
            HIOS_SUPERVISOR_STATE_STOPPED, HIOS_SUPERVISOR_ACTION_NONE) != 0) {
        puts("HIOS_SUPERVISOR_ERROR test_registry_reset_failed");
        goto supervisor_fail;
    }

    if (seL4_DebugCapIdentify(supervisor_tcb) == HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(supervisor_cnode) == HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(supervisor_source.cap) != HIOS_CAP_TAG_UNTYPED) {
        puts("HIOS_SUPERVISOR_ERROR guardian_recovery_caps_missing");
        goto supervisor_fail;
    }
    hios_supervisor_request_endpoint = request_endpoint;
    hios_supervisor_reply_endpoint = reply_endpoint;
    printf("HIOS_PERSISTENT_SUPERVISOR_LOOP_READY tcb=%" PRIuPTR
           " cnode=%" PRIuPTR " source=%" PRIuPTR
           " vspace=separate asid=assigned events=5 stale_generation_rejected=1"
           " resident=1 guardian=root-task delegated_untyped=0 device_caps=0\n",
           (uintptr_t)supervisor_tcb, (uintptr_t)supervisor_cnode,
           (uintptr_t)supervisor_source.cap);
    hios_fault_injection_supervisor_scope = false;
#if HIOS_ALLOW_NONINVARIANT_TSC_TEST_ONLY
    puts("HIOS_SUPERVISOR_IPC_READY transport=shared_page+response_notification"
         " deadline_source=tsc test_only=1 timeout_ticks=250000000 max_polls=1000000");
#else
    puts("HIOS_SUPERVISOR_IPC_READY transport=shared_page+response_notification"
         " deadline_source=invariant_tsc test_only=0 timeout_ticks=250000000 max_polls=1000000");
#endif
    hios_debug_screen_log("PERSISTENT SUPERVISOR LOOP READY");
    return 0;
supervisor_fail:
    puts("HIOS_SUPERVISOR_ERROR startup_rollback_started");
    for (;;) {
        if (cleanup_service_vspace_with_retries(&supervisor) == 0) {
            break;
        }
        seL4_Yield();
    }
    hios_supervisor_request_endpoint = (seL4_CPtr)-1;
    hios_supervisor_reply_endpoint = (seL4_CPtr)-1;
    hios_supervisor_ipc_area = NULL;
    hios_supervisor_notification_tag = 0;
    hios_fault_injection_supervisor_scope = false;
    hios_supervisor_source_slot = (seL4_CPtr)-1;
    hios_supervisor_cnode_slot = (seL4_CPtr)-1;
    hios_supervisor_tcb_slot = (seL4_CPtr)-1;
    hios_supervisor_shared_owner_slot = (seL4_CPtr)-1;
    for (size_t i = 0; i < sizeof(hios_supervisor_vspace_slots) /
                            sizeof(hios_supervisor_vspace_slots[0]); ++i) {
        hios_supervisor_vspace_slots[i] = (seL4_CPtr)-1;
    }
    puts("HIOS_SUPERVISOR_STARTUP_ROLLBACK_PASS source_revoked=1 root_caps_deleted=1 child_caps_deleted=1 tcb_stopped=1");
    return -1;

}

static int cleanup_service_vspace(hios_service_context_t *ctx)
{
    if (ctx == NULL || !ctx->journal_ready) {
        return 0;
    }
    const char *prefix = ctx->role == HIOS_SERVICE_SUPERVISOR_ROLE
        ? "supervisor" : ctx->role == HIOS_SERVICE_DISPLAY_ROLE
        ? "display" : ctx->role == HIOS_SERVICE_VFS_ROLE
        ? "vfs" : ctx->role == HIOS_SERVICE_FS_ROLE
        ? "fs" : ctx->role == HIOS_SERVICE_BLOCK_ROLE
        ? "block" : ctx->server ? "server" : "client";
    if (service_set_dependencies(ctx) != 0) {
        puts("HIOS_SERVICE_ERROR rollback_dependency_setup_failed");
        return -1;
    }
    const hios_rollback_status_t status = hios_rollback_execute(&ctx->journal);
    if (status != HIOS_ROLLBACK_OK) {
        printf("HIOS_SERVICE_ROLLBACK incomplete role=%s pending=%" PRIuPTR "\n",
               prefix, (uintptr_t)hios_rollback_pending_count(&ctx->journal));
        return -1;
    }
    if (ctx->revoke_token == 0 &&
        seL4_CNode_Revoke(seL4_CapInitThreadCNode,
                          ctx->source_slot, seL4_WordBits) != seL4_NoError) {
        puts("HIOS_SERVICE_ERROR fallback_source_revoke_failed");
        return -1;
    }
    for (seL4_Word i = 0; i < ctx->slot_count; ++i) {
        if (require_cap_tag(ctx->slots[i], HIOS_CAP_TAG_NULL,
                            "service_vspace_slot_after_rollback") != 0) {
            return -1;
        }
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE vspace_slots_verified");
    fflush(stdout);
    printf("HIOS_SERVICE_CLEANUP_STAGE root_aux_begin count=%" PRIuPTR "\n",
           (uintptr_t)ctx->root_aux_count);
    fflush(stdout);
    if (ctx->root_aux_count >
        sizeof(ctx->root_aux_slots) / sizeof(ctx->root_aux_slots[0])) {
        puts("HIOS_SERVICE_ERROR root_aux_slot_count_invalid");
        return -1;
    }
    for (size_t i = 0; i < ctx->root_aux_count; ++i) {
        if (require_cap_tag(ctx->root_aux_slots[i], HIOS_CAP_TAG_NULL,
                            "service_root_aux_slot_after_rollback") != 0) {
            return -1;
        }
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE root_aux_verified");
    fflush(stdout);
    puts("HIOS_SERVICE_CLEANUP_STAGE tcb_tag_begin");
    fflush(stdout);
    if (require_cap_tag(ctx->tcb_slot, HIOS_CAP_TAG_NULL,
                        "service_tcb_after_rollback") != 0) {
        puts("HIOS_SERVICE_CLEANUP_ERROR tcb_cap_not_null");
        fflush(stdout);
        return -1;
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE cnode_tag_begin");
    fflush(stdout);
    if (require_cap_tag(ctx->cnode_slot, HIOS_CAP_TAG_NULL,
                        "service_cnode_after_rollback") != 0) {
        puts("HIOS_SERVICE_CLEANUP_ERROR cnode_cap_not_null");
        fflush(stdout);
        return -1;
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE source_tag_begin");
    fflush(stdout);
    if (require_cap_tag(ctx->source_slot, HIOS_CAP_TAG_UNTYPED,
                        "service_source_after_rollback") != 0) {
        puts("HIOS_SERVICE_CLEANUP_ERROR source_cap_not_untyped");
        fflush(stdout);
        return -1;
    }
    if (ctx->child_slots_minted_mask != 0) {
        puts("HIOS_SERVICE_CLEANUP_ERROR child_slots_still_minted");
        fflush(stdout);
        return -1;
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE resource_release_begin");
    fflush(stdout);
    if (hios_resource_release_service_after_revoke(ctx->resource_service_id) != 0) {
        printf("HIOS_SERVICE_ERROR resource_release_after_revoke role=%s\n", prefix);
        fflush(stdout);
        return -1;
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE resource_release_pass");
    fflush(stdout);
    puts("HIOS_SERVICE_CLEANUP_STAGE rollback_clear_begin");
    fflush(stdout);
    if (hios_rollback_clear(&ctx->journal) != HIOS_ROLLBACK_OK) {
        puts("HIOS_SERVICE_CLEANUP_ERROR rollback_clear_failed");
        fflush(stdout);
        return -1;
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE rollback_clear_pass");
    fflush(stdout);
    ctx->journal_ready = false;
    ctx->tcb_running = false;
    puts("HIOS_SERVICE_VSPACE_CLEANUP journal=complete tcb_deleted=1 source_revoked=1");
    return 0;
}

static int cleanup_service_vspace_with_retries(hios_service_context_t *ctx)
{
    for (unsigned attempt = 0; attempt < 3u; ++attempt) {
        if (cleanup_service_vspace(ctx) == 0) {
            return 0;
        }
        printf("HIOS_SERVICE_ROLLBACK retry=%u pending=%" PRIuPTR "\n",
               attempt + 1u,
               ctx == NULL ? 0 :
               (uintptr_t)hios_rollback_pending_count(&ctx->journal));
    }
    return -1;
}

static void fail_closed_service_cleanup(
    hios_service_context_t *vfs, hios_service_context_t *client,
    hios_service_context_t *server, hios_service_context_t *fs,
    hios_service_context_t *block,
    seL4_CPtr endpoint_source_slot, seL4_CPtr control_source_slot)
{
    puts("HIOS_SERVICE_ERROR fail_closed_cleanup_started");
    for (;;) {
        const int vfs_cleanup = cleanup_service_vspace_with_retries(vfs);
        const int client_cleanup = cleanup_service_vspace_with_retries(client);
        const int server_cleanup = cleanup_service_vspace_with_retries(server);
        const int fs_cleanup = cleanup_service_vspace_with_retries(fs);
        const int block_cleanup = cleanup_service_vspace_with_retries(block);
        if (vfs_cleanup == 0 && client_cleanup == 0 &&
            server_cleanup == 0 && fs_cleanup == 0 && block_cleanup == 0) {
            break;
        }
        seL4_Yield();
    }
    printf("HIOS_SERVICE_FAIL_CLOSED_SERVICES_RECLAIMED vfs=1 client=1 server=1 fs=%u block=%u\n",
           fs != NULL && fs->journal_ready ? 1u : 0u,
           block != NULL && block->journal_ready ? 1u : 0u);
    for (;;) {
        if (seL4_CNode_Revoke(seL4_CapInitThreadCNode,
                              endpoint_source_slot, seL4_WordBits) == seL4_NoError) break;
        seL4_Yield();
    }
    for (;;) {
        if (seL4_CNode_Revoke(seL4_CapInitThreadCNode,
                              control_source_slot, seL4_WordBits) == seL4_NoError) break;
        seL4_Yield();
    }
    for (;;) {
        if (hios_resource_release_service_after_revoke(
                HIOS_RESOURCE_CONTROL_POOL_ID) == 0) break;
        seL4_Yield();
    }
    puts("HIOS_SERVICE_ERROR fail_closed_cleanup_complete");
}

#define HIOS_SERVICE_FAIL_CLEANUP() \
    do { \
        fail_closed_service_cleanup(&vfs, &client, &server, &fs, block_context, \
                                    endpoint_source_slot, control_source.cap); \
        return -1; \
    } while (0)

static int hios_vfs_root_join(
    seL4_CPtr endpoint, uint64_t client_badge, uint32_t page_slot,
    uint32_t rights, const char *scope_path, size_t scope_length,
    uint64_t *session_out, uint64_t *mount_id_out,
    char *server_scope_out, size_t server_scope_capacity,
    size_t *server_scope_length_out)
{
    if (endpoint == 0u || client_badge == 0u || rights == 0u ||
        scope_path == NULL || scope_length == 0u ||
        scope_length > HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES ||
        session_out == NULL || mount_id_out == NULL ||
        server_scope_out == NULL || server_scope_capacity < scope_length ||
        server_scope_length_out == NULL)
        return -1;

    seL4_IPCBuffer *ipc = seL4_GetIPCBuffer();
    const size_t path_words =
        (scope_length + sizeof(seL4_Word) - 1u) / sizeof(seL4_Word);
    memset(&ipc->msg[4], 0, (1u + path_words) * sizeof(seL4_Word));
    ipc->msg[4] = (seL4_Word)scope_length;
    memcpy(&ipc->msg[5], scope_path, scope_length);

    seL4_Word mr0 = (seL4_Word)client_badge;
    seL4_Word mr1 = (seL4_Word)page_slot;
    seL4_Word mr2 = (seL4_Word)rights;
    seL4_Word mr3 = 0u; /* zero selects the namespace default mount */
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        endpoint,
        seL4_MessageInfo_new(HIOS_VFS_RPC_ENDPOINT_ROOT_JOIN_LABEL,
                             0u, 0u, (seL4_Word)(5u + path_words)),
        &mr0, &mr1, &mr2, &mr3);
    if (seL4_MessageInfo_get_label(reply) !=
            HIOS_VFS_RPC_ENDPOINT_CONTROL_REPLY_LABEL ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u ||
        mr0 != 0u || mr1 == 0u || mr2 == 0u ||
        mr3 != (seL4_Word)rights)
        return -2;

    const size_t server_scope_length = (size_t)ipc->msg[4];
    const size_t server_scope_words =
        (server_scope_length + sizeof(seL4_Word) - 1u) /
        sizeof(seL4_Word);
    if (server_scope_length == 0u ||
        server_scope_length > HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES ||
        server_scope_length > server_scope_capacity ||
        server_scope_length != scope_length ||
        seL4_MessageInfo_get_length(reply) !=
            (seL4_Word)(5u + server_scope_words) ||
        memcmp(&ipc->msg[5], scope_path, scope_length) != 0)
        return -3;

    memset(server_scope_out, 0, server_scope_capacity);
    memcpy(server_scope_out, &ipc->msg[5], server_scope_length);
    *server_scope_length_out = server_scope_length;
    *session_out = (uint64_t)mr1;
    *mount_id_out = (uint64_t)mr2;
    return 0;
}

static int hios_vfs_root_revoke(
    seL4_CPtr endpoint, uint64_t client_badge, uint64_t session)
{
    if (endpoint == 0u || client_badge == 0u || session == 0u)
        return -1;
    seL4_Word mr0 = (seL4_Word)client_badge;
    seL4_Word mr1 = (seL4_Word)session;
    seL4_Word mr2 = 1u; /* root has already suspended the exact client TCB */
    seL4_Word mr3 = 0u;
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        endpoint,
        seL4_MessageInfo_new(HIOS_VFS_RPC_ENDPOINT_ROOT_REVOKE_LABEL,
                             0u, 0u, 3u),
        &mr0, &mr1, &mr2, &mr3);
    return seL4_MessageInfo_get_label(reply) ==
               HIOS_VFS_RPC_ENDPOINT_CONTROL_REPLY_LABEL &&
           seL4_MessageInfo_get_length(reply) == 4u &&
           seL4_MessageInfo_get_extraCaps(reply) == 0u &&
           mr0 == 0u ? 0 : -2;
}


static int hios_vfs_root_stop(seL4_CPtr endpoint)
{
    if (endpoint == 0u) return -1;
    seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        endpoint,
        seL4_MessageInfo_new(HIOS_VFS_RPC_ENDPOINT_ROOT_STOP_LABEL,
                             0u, 0u, 0u),
        &mr0, &mr1, &mr2, &mr3);
    return seL4_MessageInfo_get_label(reply) ==
               HIOS_VFS_RPC_ENDPOINT_CONTROL_REPLY_LABEL &&
           seL4_MessageInfo_get_length(reply) == 4u &&
           seL4_MessageInfo_get_extraCaps(reply) == 0u &&
           mr0 == 0u ? 0 : -2;
}



/*
 * Attach one already-constructed PM child to the isolated VFS service.
 * All authority inputs are derived from the PM record and sealed manifest;
 * the caller only supplies trusted Bootstrap capability/page inventories.
 */
static int hios_pm_vfs_attach_client(
    hios_pm_manager_t *manager,
    hios_pm_vfs_binding_table_t *bindings,
    hios_service_context_t *child,
    seL4_CPtr vfs_endpoint,
    const seL4_CPtr page_owner_slots[HIOS_VFS_DYNAMIC_CLIENTS],
    const seL4_CPtr page_service_slots[HIOS_VFS_DYNAMIC_CLIENTS],
    uint64_t instance_id,
    uint64_t process_generation,
    hios_pm_vfs_binding_handle_t *binding_handle_out,
    uint32_t *page_slot_out,
    uint64_t *badge_out,
    uint64_t *session_out,
    uint64_t *mount_id_out,
    char *scope_out,
    size_t scope_capacity,
    size_t *scope_length_out)
{
    if (manager == NULL || bindings == NULL || child == NULL ||
        vfs_endpoint == 0u || page_owner_slots == NULL ||
        page_service_slots == NULL || instance_id == 0u ||
        process_generation == 0u || binding_handle_out == NULL ||
        page_slot_out == NULL || badge_out == NULL || session_out == NULL ||
        mount_id_out == NULL || scope_out == NULL ||
        scope_capacity < HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES ||
        scope_length_out == NULL || !child->journal_ready ||
        child->tcb_running || child->cnode_slot == 0u ||
        child->slots[HIOS_SVC_PRIVATE_WORKSPACE] == 0u)
        return -1;

    hios_pm_process_record_t process;
    if (hios_pm_manager_query(manager, instance_id, process_generation,
            &process) != HIOS_PM_OK ||
        process.state != HIOS_PM_PROCESS_CONSTRUCTED)
        return -2;
    const hios_pm_app_manifest_t *app =
        hios_pm_manager_find_app(manager, process.app_id);
    if (app == NULL || app->vfs_rights == 0u ||
        app->mount_scope[0] != '/' ||
        memchr(app->mount_scope, '\0', sizeof(app->mount_scope)) == NULL)
        return -3;

    const size_t scope_length = strlen(app->mount_scope);
    uint32_t page_slot = HIOS_VFS_DYNAMIC_CLIENTS;
    if (scope_length == 0u ||
        scope_length >= sizeof(app->mount_scope) ||
        hios_pm_vfs_binding_find_free_page_slot(bindings, &page_slot) !=
            HIOS_PM_VFS_BINDING_OK ||
        page_slot >= HIOS_VFS_DYNAMIC_CLIENTS ||
        page_owner_slots[page_slot] == 0u ||
        page_service_slots[page_slot] == 0u)
        return -4;

    uint64_t badge = 0u;
    if (hios_pm_vfs_binding_derive_badge(
            instance_id, process_generation, &badge) !=
        HIOS_PM_VFS_BINDING_OK)
        return -5;

    hios_pm_vfs_binding_handle_t binding = {0};
    if (hios_pm_vfs_binding_prepare(
            bindings, manager, instance_id, process_generation,
            badge, (uint32_t)child->cnode_slot, 6u, page_slot,
            (uint32_t)page_owner_slots[page_slot],
            (uint32_t)page_service_slots[page_slot], &binding) !=
        HIOS_PM_VFS_BINDING_OK)
        return -6;

    const seL4_Error endpoint =
        hios_fault_point(HIOS_FAULT_OP_PM_VFS_ENDPOINT_MINT)
            ? seL4_InvalidArgument
            : seL4_CNode_Mint(
                child->cnode_slot, 6u, HIOS_CHILD_CNODE_RADIX,
                seL4_CapInitThreadCNode, vfs_endpoint, seL4_WordBits,
                seL4_CapRights_new(1, 0, 0, 1), (seL4_Word)badge);
    if (endpoint != seL4_NoError)
        return -7;
    child->child_slots_minted_mask |= (uint16_t)(1u << 5);

    if (hios_fault_point(HIOS_FAULT_OP_PM_VFS_PAGE_COPY) ||
        service_copy_cap(child, page_owner_slots[page_slot],
            child->slots[HIOS_SVC_PRIVATE_WORKSPACE],
            "pm_vfs_private_shared_page") != 0)
        return -8;
    if (hios_fault_point(HIOS_FAULT_OP_PM_VFS_PAGE_MAP) ||
        service_track_frame_map(child,
            child->slots[HIOS_SVC_PRIVATE_WORKSPACE],
            child->slots[HIOS_SVC_PML4], HIOS_VFS_CLIENT_SHARED_VADDR,
            seL4_ReadWrite, "pm_vfs_private_shared_rw_nx", NULL) != 0)
        return -8;

    uint64_t session = 0u, mount_id = 0u;
    char accepted_scope[HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES] = {0};
    size_t accepted_scope_length = 0u;
    if (hios_fault_point(HIOS_FAULT_OP_PM_VFS_JOIN) ||
        hios_vfs_root_join(
            vfs_endpoint, badge, page_slot, app->vfs_rights,
            app->mount_scope, scope_length, &session, &mount_id,
            accepted_scope, sizeof(accepted_scope),
            &accepted_scope_length) != 0)
        return -9;

    if (hios_fault_point(HIOS_FAULT_OP_PM_VFS_SESSION_ACTIVATE)) {
        if (hios_vfs_root_revoke(vfs_endpoint, badge, session) == 0) {
            puts("HIOS_PM_VFS_ATTACH_FAULT_SESSION_REVOKED badge_bound=1 quiesced=1");
        } else {
            puts("HIOS_PM_VFS_ATTACH_FAULT_SESSION_REVOKE_FAILED");
            return -12;
        }
        return -10;
    }

    const hios_pm_vfs_binding_status_t activated =
        hios_pm_vfs_binding_activate(
            bindings, binding, session, badge, mount_id,
            app->vfs_rights, accepted_scope, accepted_scope_length);
    if (activated != HIOS_PM_VFS_BINDING_OK) {
        /* The TCB is still suspended: revoke immediately before fail-closed
           construction rollback. */
        if (hios_vfs_root_revoke(vfs_endpoint, badge, session) == 0) {
            (void)hios_pm_vfs_binding_confirm_quiesced(bindings, binding);
            (void)hios_pm_vfs_binding_confirm_session_revoked(bindings, binding);
        }
        return -10;
    }
    if (hios_pm_manager_transition(manager, instance_id,
            process_generation, HIOS_PM_PROCESS_VFS_GRANTED, 0) != HIOS_PM_OK) {
        if (hios_vfs_root_revoke(vfs_endpoint, badge, session) == 0) {
            (void)hios_pm_vfs_binding_confirm_quiesced(bindings, binding);
            (void)hios_pm_vfs_binding_confirm_session_revoked(bindings, binding);
        }
        return -11;
    }

    memset(scope_out, 0, scope_capacity);
    memcpy(scope_out, accepted_scope, accepted_scope_length);
    *binding_handle_out = binding;
    *page_slot_out = page_slot;
    *badge_out = badge;
    *session_out = session;
    *mount_id_out = mount_id;
    *scope_length_out = accepted_scope_length;
    return 0;
}

static int run_two_service_ipc_experiment(const seL4_BootInfo *bootinfo,
                                           seL4_CPtr endpoint_source_slot,
                                           seL4_CPtr cnode_source_slot,
                                           seL4_CPtr tcb_source_slot,
                                           seL4_CPtr frame_source_slot,
                                           seL4_CPtr supervisor_request_endpoint,
                                           seL4_CPtr supervisor_reply_endpoint,
                                           seL4_Word service_generation,
                                           bool expect_private_fault,
                                           hios_supervisor_service_t *server_state,
                                           hios_supervisor_service_t *client_state,
                                           const hios_vfs_block_grant_t *block_grant,
                                           hios_service_context_t *block_context)
{
    if (server_state == NULL || client_state == NULL ||
        ((block_grant == NULL) != (block_context == NULL)) ||
        (block_grant != NULL &&
         (block_grant->read_endpoint_slot == (seL4_CPtr)-1 ||
          block_grant->shared_frame_slot == (seL4_CPtr)-1 ||
          block_grant->write_endpoint_slot == (seL4_CPtr)-1 ||
          block_grant->shared_frame_copy_slot == (seL4_CPtr)-1 ||
          block_grant->read_session == 0u ||
          block_grant->recovery_session == 0u ||
          block_grant->write_session == 0u)) ||
        server_state->role != HIOS_SERVICE_SERVER_ROLE ||
        client_state->role != HIOS_SERVICE_CLIENT_ROLE ||
        server_state->state != HIOS_SUPERVISOR_STOPPED ||
        client_state->state != HIOS_SUPERVISOR_STOPPED ||
        service_generation == 0) {
        puts("HIOS_SUPERVISOR_ERROR invalid_service_generation_state");
        return -1;
    }

    /* Root-owned PM instances and their privileged VFS binding ledger.
     * These records name the two concrete child TCBs below; app-visible
     * process metadata never receives endpoint or page capability slots. */
    static hios_pm_registry_t vfs_pm_registry;
    static hios_pm_manager_t vfs_pm_manager;
    static hios_pm_vfs_binding_table_t vfs_pm_bindings;
    static bool vfs_pm_bindings_initialized;
#if HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED
    static bool vfs_restart_previous_valid;
    static uint64_t vfs_restart_previous_incarnation;
    static uint64_t vfs_restart_previous_badges[2];
    static uint64_t vfs_restart_previous_sessions[2];
    static uint32_t vfs_restart_previous_pages[2];
    static uint64_t vfs_restart_last_badges[2];
    static uint64_t vfs_restart_last_sessions[2];
    static uint32_t vfs_restart_last_pages[2];
#endif
    hios_pm_app_manifest_t vfs_pm_apps[2];
    const uint32_t vfs_read_only_rights =
        HIOS_PM_VFS_RIGHT_STAT | HIOS_PM_VFS_RIGHT_OPEN |
        HIOS_PM_VFS_RIGHT_READ | HIOS_PM_VFS_RIGHT_CLOSE |
        HIOS_PM_VFS_RIGHT_OPENDIR | HIOS_PM_VFS_RIGHT_READDIR |
        HIOS_PM_VFS_RIGHT_CLOSEDIR;
    const uint32_t vfs_client_rights[2] = {
        vfs_read_only_rights,
        block_grant != NULL ? HIOS_PM_VFS_RIGHT_MASK : vfs_read_only_rights
    };
    memset(vfs_pm_apps, 0, sizeof(vfs_pm_apps));
    for (size_t i = 0u; i < 2u; ++i) {
        vfs_pm_apps[i].app_id = UINT32_C(0x48565331) + (uint32_t)i;
        vfs_pm_apps[i].source_component_id = UINT32_C(0x48565341) + (uint32_t)i;
        vfs_pm_apps[i].flags = HIOS_PM_APP_ENABLED | HIOS_PM_APP_SINGLE_INSTANCE;
        vfs_pm_apps[i].max_instances = 1u;
        vfs_pm_apps[i].image_bytes = hios_child_payload_elf_start;
        vfs_pm_apps[i].image_size = (size_t)(hios_child_payload_elf_end -
                                             hios_child_payload_elf_start);
        memcpy(vfs_pm_apps[i].image_sha256, hios_child_payload_sha256,
               sizeof(vfs_pm_apps[i].image_sha256));
        (void)snprintf(vfs_pm_apps[i].label, sizeof(vfs_pm_apps[i].label),
                       "VFS-client-%u", (unsigned)i);
        memcpy(vfs_pm_apps[i].mount_scope, "/", 2u);
        vfs_pm_apps[i].vfs_rights = vfs_client_rights[i];
        vfs_pm_apps[i].resource_quota[HIOS_RESOURCE_TCB] = 1u;
        vfs_pm_apps[i].resource_quota[HIOS_RESOURCE_CSPACE_SLOTS] = 16u;
        vfs_pm_apps[i].resource_quota[HIOS_RESOURCE_FRAMES] =
            HIOS_CHILD_MAX_RX_PAGES + 9u;
        vfs_pm_apps[i].resource_quota[HIOS_RESOURCE_PAGE_TABLES] = 4u;
        vfs_pm_apps[i].resource_quota[HIOS_RESOURCE_ENDPOINTS] = 5u;
        vfs_pm_apps[i].resource_quota[HIOS_RESOURCE_NOTIFICATIONS] = 1u;
    }
    if (hios_pm_registry_init(&vfs_pm_registry, vfs_pm_apps, 2u) != HIOS_PM_OK ||
        hios_pm_manager_init(&vfs_pm_manager, &vfs_pm_registry) != HIOS_PM_OK) {
        puts("HIOS_PM_VFS_ERROR trusted_catalog_or_binding_init");
        return -1;
    }
    if (!vfs_pm_bindings_initialized) {
        if (hios_pm_vfs_binding_table_init(&vfs_pm_bindings) !=
                HIOS_PM_VFS_BINDING_OK) {
            puts("HIOS_PM_VFS_ERROR binding_table_init");
            return -1;
        }
        vfs_pm_bindings_initialized = true;
    }
    const uint64_t vfs_pm_incarnation = vfs_pm_bindings.service_incarnation;
    if (vfs_pm_incarnation == 0u) {
        puts("HIOS_PM_VFS_ERROR invalid_service_incarnation");
        return -1;
    }
    printf("HIOS_PM_VFS_SERVICE_INCARNATION_START incarnation=%" PRIu64 "\n",
           vfs_pm_incarnation);
    uint64_t vfs_pm_instance_ids[2] = {0u, 0u};
    uint64_t vfs_pm_generations[2] = {0u, 0u};
    const hios_resource_word_t vfs_pm_resource_amounts[HIOS_RESOURCE_KIND_COUNT] = {
        [HIOS_RESOURCE_TCB] = 1u,
        [HIOS_RESOURCE_CSPACE_SLOTS] = 16u,
        [HIOS_RESOURCE_FRAMES] = HIOS_CHILD_MAX_RX_PAGES + 6u,
        [HIOS_RESOURCE_PAGE_TABLES] = 4u,
        [HIOS_RESOURCE_ENDPOINTS] = 5u,
        [HIOS_RESOURCE_NOTIFICATIONS] = 1u
    };
    for (size_t instance = 0u; instance < 2u; ++instance) {
        if (hios_pm_manager_begin(&vfs_pm_manager, vfs_pm_apps[instance].app_id,
                &vfs_pm_instance_ids[instance],
                &vfs_pm_generations[instance]) != HIOS_PM_OK ||
            hios_pm_manager_transition(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                HIOS_PM_PROCESS_RESERVED, 0) != HIOS_PM_OK) {
            puts("HIOS_PM_VFS_ERROR instance_reservation");
            return -1;
        }
        for (size_t kind = 0u; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
            if (vfs_pm_resource_amounts[kind] == 0u) continue;
            if (hios_pm_manager_reserve_resource(&vfs_pm_manager,
                    vfs_pm_instance_ids[instance],
                    vfs_pm_generations[instance], kind,
                    vfs_pm_resource_amounts[kind]) != HIOS_PM_OK) {
                puts("HIOS_PM_VFS_ERROR resource_quota_reservation");
                return -1;
            }
        }
    }
    hios_pm_vfs_binding_handle_t vfs_pm_binding_handles[2] = {{0}};
    puts("HIOS_PM_VFS_INSTANCES_RESERVED instances=2 image=build-bound metadata_separated=1");

    hios_supervisor_service_t vfs_state = {
        .role = HIOS_SERVICE_VFS_ROLE,
        .generation = service_generation,
        .state = HIOS_SUPERVISOR_STOPPED
    };
    hios_supervisor_service_t fs_state = {
        .role = HIOS_SERVICE_FS_ROLE,
        .generation = service_generation,
        .state = HIOS_SUPERVISOR_STOPPED
    };
    server_state->generation = service_generation;
    client_state->generation = service_generation;
    if (hios_supervisor_transition(server_state, HIOS_SUPERVISOR_STARTING) != 0 ||
        hios_supervisor_transition(client_state, HIOS_SUPERVISOR_STARTING) != 0 ||
        hios_supervisor_transition(&vfs_state, HIOS_SUPERVISOR_STARTING) != 0 ||
        hios_supervisor_runtime_register(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_SERVER_ID, service_generation) != 0 ||
        hios_supervisor_runtime_register(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_CLIENT_ID, service_generation) != 0 ||
        hios_supervisor_runtime_register(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_VFS_ID, service_generation) != 0 ||
        hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_SERVER_ID, service_generation,
            HIOS_SUPERVISOR_EVENT_STARTING, HIOS_SUPERVISOR_STATE_STARTING, NULL) != 0 ||
        hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_CLIENT_ID, service_generation,
            HIOS_SUPERVISOR_EVENT_STARTING, HIOS_SUPERVISOR_STATE_STARTING, NULL) != 0) {
        puts("HIOS_SUPERVISOR_ERROR runtime_registration_failed");
        return -1;
    }
    if (block_grant != NULL &&
        (hios_supervisor_transition(&fs_state, HIOS_SUPERVISOR_STARTING) != 0 ||
         hios_supervisor_runtime_register(supervisor_request_endpoint,
             supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
             service_generation) != 0 ||
         hios_supervisor_publish_event(supervisor_request_endpoint,
             supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
             service_generation, HIOS_SUPERVISOR_EVENT_STARTING,
             HIOS_SUPERVISOR_STATE_STARTING, NULL) != 0)) {
        puts("HIOS_SUPERVISOR_ERROR fs_runtime_registration_failed");
        return -1;
    }
    seL4_CPtr block = 0;
    if (!find_empty_root_slot_range(bootinfo, HIOS_SERVICE_SLOT_BLOCK, &block)) {
        puts("HIOS_SERVICE_ERROR insufficient_root_cspace_slots");
        return -1;
    }
    for (seL4_Word i = 0; i < HIOS_SERVICE_SLOT_BLOCK; i++) {
        if (require_cap_tag(block + i, HIOS_CAP_TAG_NULL, "service_root_destination") != 0) {
            puts("HIOS_SERVICE_ERROR root_destination_not_empty");
            return -1;
        }
    }

    seL4_CPtr excluded_caps[40] = {0};
    seL4_Word excluded_count = 0;
    for (seL4_Word i = 0; i < hios_used_untyped_count; ++i) {
        if (excluded_count >= 40) {
            puts("HIOS_SERVICE_ERROR untyped_exclusion_inventory_full");
            return -1;
        }
        excluded_caps[excluded_count++] = hios_used_untyped_caps[i];
    }
    const seL4_CPtr initial_sources[] = {
        endpoint_source_slot, cnode_source_slot, tcb_source_slot, frame_source_slot
    };
    for (seL4_Word i = 0; i < sizeof(initial_sources) / sizeof(initial_sources[0]); ++i) {
        bool already_excluded = false;
        for (seL4_Word j = 0; j < excluded_count; ++j) {
            if (excluded_caps[j] == initial_sources[i]) already_excluded = true;
        }
        if (!already_excluded) {
            if (excluded_count >= 40) return -1;
            excluded_caps[excluded_count++] = initial_sources[i];
        }
    }
    const untyped_candidate_t server_source =
        select_ram_untyped_inventory(bootinfo, 18, excluded_caps, excluded_count);
    if (!server_source.found || server_source.descriptor.isDevice) {
        puts("HIOS_SERVICE_ERROR no_server_256k_ram_untyped");
        return -1;
    }
    if (remember_untyped_source(server_source.cap) != 0 ||
        excluded_count >= 40) return -1;
    excluded_caps[excluded_count++] = server_source.cap;

    const untyped_candidate_t client_source =
        select_ram_untyped_inventory(bootinfo, 18, excluded_caps, excluded_count);
    if (!client_source.found || client_source.descriptor.isDevice) {
        puts("HIOS_SERVICE_ERROR no_client_256k_ram_untyped");
        return -1;
    }
    if (remember_untyped_source(client_source.cap) != 0 ||
        excluded_count >= 40) return -1;
    excluded_caps[excluded_count++] = client_source.cap;

    /* VFS additionally owns three private recovery frames and the
       expanded 13-page code image; keep a larger disjoint RAM pool for it. */
    const untyped_candidate_t vfs_source =
        select_ram_untyped_inventory(bootinfo, 18, excluded_caps, excluded_count);
    if (!vfs_source.found || vfs_source.descriptor.isDevice) {
        puts("HIOS_VFS_SERVICE_ERROR no_vfs_256k_ram_untyped");
        return -1;
    }
    if (remember_untyped_source(vfs_source.cap) != 0 ||
        excluded_count >= 40) return -1;
    excluded_caps[excluded_count++] = vfs_source.cap;

    untyped_candidate_t fs_source = {0};
    if (block_grant != NULL) {
        fs_source = select_ram_untyped_inventory(
            bootinfo, 18, excluded_caps, excluded_count);
        if (!fs_source.found || fs_source.descriptor.isDevice ||
            remember_untyped_source(fs_source.cap) != 0 ||
            excluded_count >= 40) {
            puts("HIOS_FS_SERVICE_ERROR no_fs_256k_ram_untyped");
            return -1;
        }
        excluded_caps[excluded_count++] = fs_source.cap;
    }

    const untyped_candidate_t control_source =
        select_ram_untyped_inventory(bootinfo, 17, excluded_caps, excluded_count);
    if (!control_source.found || control_source.descriptor.isDevice) {
        puts("HIOS_SERVICE_ERROR no_control_128k_ram_untyped");
        return -1;
    }
    if (remember_untyped_source(control_source.cap) != 0) return -1;

    const seL4_UntypedDesc endpoint_desc =
        bootinfo->untypedList[endpoint_source_slot - bootinfo->untyped.start];
    const seL4_UntypedDesc cnode_desc =
        bootinfo->untypedList[cnode_source_slot - bootinfo->untyped.start];
    const seL4_UntypedDesc tcb_desc =
        bootinfo->untypedList[tcb_source_slot - bootinfo->untyped.start];
    const seL4_UntypedDesc frame_desc =
        bootinfo->untypedList[frame_source_slot - bootinfo->untyped.start];
    const seL4_UntypedDesc reserved_sources[] = {
        endpoint_desc, cnode_desc, tcb_desc, frame_desc
    };
    const untyped_candidate_t owned_sources[] = {
        server_source, client_source, vfs_source, control_source, fs_source
    };
    const seL4_Word owned_source_count = block_grant != NULL ? 5u : 4u;
    for (seL4_Word i = 0; i < owned_source_count; ++i) {
        if (owned_sources[i].descriptor.isDevice) {
            puts("HIOS_SERVICE_ERROR device_untyped_selected_for_service");
            return -1;
        }
        for (seL4_Word j = i + 1; j < owned_source_count; ++j) {
            if (!untyped_ranges_disjoint(&owned_sources[i].descriptor,
                                         &owned_sources[j].descriptor)) {
                puts("HIOS_SERVICE_ERROR service_untyped_ranges_overlap");
                return -1;
            }
        }
        for (seL4_Word j = 0; j < 4; ++j) {
            if (!untyped_ranges_disjoint(&owned_sources[i].descriptor,
                                         &reserved_sources[j])) {
                puts("HIOS_SERVICE_ERROR service_untyped_overlaps_existing_source");
                return -1;
            }
        }
        for (seL4_Word j = 0; j < hios_used_untyped_count; ++j) {
            const seL4_CPtr used_cap = hios_used_untyped_caps[j];
            if (used_cap == owned_sources[i].cap) continue;
            const seL4_UntypedDesc used_desc =
                bootinfo->untypedList[used_cap - bootinfo->untyped.start];
            if (!untyped_ranges_disjoint(&owned_sources[i].descriptor, &used_desc)) {
                puts("HIOS_SERVICE_ERROR service_untyped_overlaps_prior_pool");
                return -1;
            }
        }
    }
    printf("HIOS_SERVICE_SOURCE role=server slot=%" PRIuPTR " descriptor=%" PRIuPTR
           " paddr=0x%" PRIxPTR " size_bits=%u\n",
           (uintptr_t)server_source.cap, (uintptr_t)server_source.descriptor_index,
           (uintptr_t)server_source.descriptor.paddr, (unsigned)server_source.descriptor.sizeBits);
    printf("HIOS_SERVICE_SOURCE role=client slot=%" PRIuPTR " descriptor=%" PRIuPTR
           " paddr=0x%" PRIxPTR " size_bits=%u\n",
           (uintptr_t)client_source.cap, (uintptr_t)client_source.descriptor_index,
           (uintptr_t)client_source.descriptor.paddr, (unsigned)client_source.descriptor.sizeBits);
    printf("HIOS_SERVICE_SOURCE role=vfs slot=%" PRIuPTR " descriptor=%" PRIuPTR
           " paddr=0x%" PRIxPTR " size_bits=%u\n",
           (uintptr_t)vfs_source.cap, (uintptr_t)vfs_source.descriptor_index,
           (uintptr_t)vfs_source.descriptor.paddr, (unsigned)vfs_source.descriptor.sizeBits);
    printf("HIOS_SERVICE_SOURCE role=control slot=%" PRIuPTR " descriptor=%" PRIuPTR
           " paddr=0x%" PRIxPTR " size_bits=%u\n",
           (uintptr_t)control_source.cap, (uintptr_t)control_source.descriptor_index,
           (uintptr_t)control_source.descriptor.paddr, (unsigned)control_source.descriptor.sizeBits);
    if (block_grant != NULL) {
        printf("HIOS_SERVICE_SOURCE role=fs slot=%" PRIuPTR " descriptor=%" PRIuPTR
               " paddr=0x%" PRIxPTR " size_bits=%u\n",
               (uintptr_t)fs_source.cap, (uintptr_t)fs_source.descriptor_index,
               (uintptr_t)fs_source.descriptor.paddr,
               (unsigned)fs_source.descriptor.sizeBits);
    }

    if (hios_resource_account_source(HIOS_RESOURCE_SERVER_ID, &server_source.descriptor) != 0 ||
        hios_resource_account_source(HIOS_RESOURCE_CLIENT_ID, &client_source.descriptor) != 0 ||
        hios_resource_account_source(HIOS_RESOURCE_VFS_ID, &vfs_source.descriptor) != 0 ||
        (block_grant != NULL &&
         hios_resource_account_source(HIOS_RESOURCE_FS_ID, &fs_source.descriptor) != 0) ||
        hios_resource_account_source(HIOS_RESOURCE_CONTROL_POOL_ID, &control_source.descriptor) != 0) {
        return -1;
    }

    const seL4_CPtr request_endpoint = block + 0;
    const seL4_CPtr response_endpoint = block + 1;
    const seL4_CPtr monitor_endpoint = block + 2;
    const seL4_CPtr server_cnode = block + 3;
    const seL4_CPtr server_tcb = block + 4;
    const seL4_CPtr client_cnode = block + 5;
    const seL4_CPtr client_tcb = block + 6;
    const seL4_CPtr shared_owner = block + 7;
    /* One event endpoint receives normal supervisor messages and TCB faults. */
    const seL4_CPtr fault_endpoint_slot = monitor_endpoint;
    const seL4_CPtr notification_slot = block + HIOS_SERVICE_NOTIFICATION_SLOT;
    const seL4_CPtr vfs_endpoint = block + HIOS_VFS_RPC_ENDPOINT_SLOT;
    const seL4_CPtr vfs_cnode = block + HIOS_VFS_CNODE_SLOT;
    const seL4_CPtr vfs_tcb = block + HIOS_VFS_TCB_SLOT;
    const seL4_CPtr vfs_shared_owner = block + HIOS_VFS_SHARED_OWNER_SLOT;
    const seL4_CPtr stale_handle_slot = block + HIOS_VFS_STALE_HANDLE_SLOT;
    const seL4_CPtr vfs_shared_owner_2 = block + HIOS_VFS_SHARED_OWNER_2_SLOT;
    const seL4_CPtr vfs_shared_owner_2_vfs = block + HIOS_VFS_SHARED_OWNER_2_VFS_SLOT;
    const seL4_CPtr fs_cnode = block + HIOS_FS_CNODE_SLOT;
    const seL4_CPtr fs_tcb = block + HIOS_FS_TCB_SLOT;
    const seL4_CPtr fs_endpoint = block + HIOS_FS_RPC_ENDPOINT_SLOT;
    const seL4_CPtr fs_shared_owner = block + HIOS_FS_SHARED_OWNER_SLOT;
    const seL4_CPtr fs_shared_owner_vfs_copy =
        block + HIOS_FS_SHARED_OWNER_VFS_COPY_SLOT;

    if (retype_service_object_accounted(control_source.cap,seL4_EndpointObject,0,request_endpoint,"request_endpoint",HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_ENDPOINTS,1)!=0 ||
        retype_service_object_accounted(control_source.cap,seL4_EndpointObject,0,response_endpoint,"response_endpoint",HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_ENDPOINTS,1)!=0 ||
        retype_service_object_accounted(control_source.cap,seL4_EndpointObject,0,monitor_endpoint,"supervisor_event_endpoint",HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_ENDPOINTS,1)!=0 ||
        retype_service_object_accounted(server_source.cap, seL4_CapTableObject,
                              HIOS_CHILD_CNODE_RADIX, server_cnode, "server_cnode",
                              HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_CSPACE_SLOTS,
                              (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX) != 0 ||
        retype_service_object_accounted(server_source.cap, seL4_TCBObject, 0,
                              server_tcb, "server_tcb", HIOS_RESOURCE_SERVER_ID,
                              HIOS_RESOURCE_TCB, 1) != 0 ||
        retype_service_object_accounted(client_source.cap, seL4_CapTableObject,
                              HIOS_CHILD_CNODE_RADIX, client_cnode, "client_cnode",
                              HIOS_RESOURCE_CLIENT_ID, HIOS_RESOURCE_CSPACE_SLOTS,
                              (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX) != 0 ||
        retype_service_object_accounted(client_source.cap, seL4_TCBObject, 0,
                              client_tcb, "client_tcb", HIOS_RESOURCE_CLIENT_ID,
                              HIOS_RESOURCE_TCB, 1) != 0 ||
        retype_service_object_accounted(vfs_source.cap, seL4_CapTableObject,
                              HIOS_CHILD_CNODE_RADIX, vfs_cnode, "vfs_cnode",
                              HIOS_RESOURCE_VFS_ID, HIOS_RESOURCE_CSPACE_SLOTS,
                              (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX) != 0 ||
        retype_service_object_accounted(vfs_source.cap, seL4_TCBObject, 0,
                              vfs_tcb, "vfs_tcb", HIOS_RESOURCE_VFS_ID,
                              HIOS_RESOURCE_TCB, 1) != 0 ||
        retype_service_object_accounted(control_source.cap,seL4_X86_4K,0,shared_owner,"service_shared_owner_frame",HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_FRAMES,1)!=0 ||
        retype_service_object_accounted(control_source.cap,seL4_X86_4K,0,vfs_shared_owner,"vfs_private_shared_page_1",HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_FRAMES,1)!=0 ||
        retype_service_object_accounted(control_source.cap,seL4_X86_4K,0,vfs_shared_owner_2,"vfs_private_shared_page_2",HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_FRAMES,1)!=0 ||
        retype_service_object_accounted(control_source.cap,seL4_NotificationObject,0,notification_slot,"service_notification",HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_NOTIFICATIONS,1)!=0 ||
        retype_service_object_accounted(control_source.cap,seL4_EndpointObject,0,vfs_endpoint,"vfs_rpc_endpoint",HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_ENDPOINTS,1)!=0 ||
         (block_grant != NULL &&
          (retype_service_object_accounted(fs_source.cap,seL4_CapTableObject,
               HIOS_CHILD_CNODE_RADIX,fs_cnode,"fs_cnode",
               HIOS_RESOURCE_FS_ID,HIOS_RESOURCE_CSPACE_SLOTS,
               (hios_resource_word_t)1u<<HIOS_CHILD_CNODE_RADIX)!=0 ||
           retype_service_object_accounted(fs_source.cap,seL4_TCBObject,0,
               fs_tcb,"fs_tcb",HIOS_RESOURCE_FS_ID,HIOS_RESOURCE_TCB,1)!=0 ||
           retype_service_object_accounted(control_source.cap,seL4_EndpointObject,0,
               fs_endpoint,"fs_rpc_endpoint",HIOS_RESOURCE_CONTROL_POOL_ID,
               HIOS_RESOURCE_ENDPOINTS,1)!=0 ||
           retype_service_object_accounted(control_source.cap,seL4_X86_4K,0,
               fs_shared_owner,"fs_internal_rpc_shared_page",
               HIOS_RESOURCE_CONTROL_POOL_ID,HIOS_RESOURCE_FRAMES,1)!=0))) {
        return -1;
    }

    /*
     * seL4 tracks mapping state per frame capability. Keep independent copies
     * for the server-client VSpace and the VFS-service VSpace.
     */
    const seL4_Uint32 vfs_shared_owner_2_tag =
        seL4_DebugCapIdentify(vfs_shared_owner_2);
    const seL4_Error vfs_shared_owner_2_vfs_copy = seL4_CNode_Copy(
        seL4_CapInitThreadCNode, vfs_shared_owner_2_vfs, seL4_WordBits,
        seL4_CapInitThreadCNode, vfs_shared_owner_2, seL4_WordBits,
        seL4_ReadWrite);
    if (vfs_shared_owner_2_tag == HIOS_CAP_TAG_NULL ||
        vfs_shared_owner_2_vfs_copy != seL4_NoError ||
        require_cap_tag(vfs_shared_owner_2_vfs, vfs_shared_owner_2_tag,
                        "vfs_shared_page_2_vfs_copy") != 0) {
        printf("HIOS_VFS_SERVICE_ERROR shared_page_2_cap_copy result=%u\n",
               (unsigned)vfs_shared_owner_2_vfs_copy);
        return -1;
    }
    puts("HIOS_VFS_SHARED_CAP_COPY page=2 copies=2 result=0");

    const seL4_Uint32 notification_tag = seL4_DebugCapIdentify(notification_slot);
    if (notification_tag == HIOS_CAP_TAG_NULL ||
        notification_tag == HIOS_CAP_TAG_ENDPOINT) {
        puts("HIOS_SUPERVISOR_ERROR notification_object_tag_invalid");
        return -1;
    }
    printf("HIOS_NOTIFICATION_OBJECT_READY cap_tag=%u client_badge=0x%" PRIxPTR "\n",
           (unsigned)notification_tag,
           (uintptr_t)HIOS_SERVICE_NOTIFICATION_CLIENT_BADGE);

    const seL4_Error stale_copy = seL4_CNode_Copy(
        seL4_CapInitThreadCNode, stale_handle_slot, seL4_WordBits,
        seL4_CapInitThreadCNode, request_endpoint, seL4_WordBits,
        seL4_CapRights_new(1, 1, 1, 1));
    if (stale_copy != seL4_NoError ||
        require_cap_tag(stale_handle_slot, HIOS_CAP_TAG_ENDPOINT,
                        "stale_endpoint_before_revoke") != 0) {
        printf("HIOS_SUPERVISOR_ERROR stale_endpoint_copy result=%u\n",
               (unsigned)stale_copy);
        return -1;
    }

    static hios_service_context_t server;
    static hios_service_context_t client;
    static hios_service_context_t vfs;
    static hios_service_context_t fs;
    memset(&server, 0, sizeof(server));
    memset(&client, 0, sizeof(client));
    memset(&vfs, 0, sizeof(vfs));
    memset(&fs, 0, sizeof(fs));
    server.cnode_slot = server_cnode;
    server.tcb_slot = server_tcb;
    server.role = HIOS_SERVICE_SERVER_ROLE;
    server.generation = service_generation;
    server.flags = ((seL4_Word)notification_tag << HIOS_SERVICE_NOTIFICATION_TAG_SHIFT) |
                   HIOS_SERVICE_MODE_VFS_CLIENT;
    server.slot_count = HIOS_SERVICE_SERVER_SLOT_COUNT;
    server.server = true;
    client.cnode_slot = client_cnode;
    client.tcb_slot = client_tcb;
    client.role = HIOS_SERVICE_CLIENT_ROLE;
    client.generation = service_generation;
    client.flags = ((seL4_Word)notification_tag << HIOS_SERVICE_NOTIFICATION_TAG_SHIFT) |
                   (expect_private_fault ? 0 : HIOS_SERVICE_MODE_NO_PRIVATE_FAULT);
    client.slot_count = HIOS_SERVICE_CLIENT_SLOT_COUNT;
    client.server = false;
    vfs.cnode_slot = vfs_cnode;
    vfs.tcb_slot = vfs_tcb;
    vfs.role = HIOS_SERVICE_VFS_ROLE;
    vfs.generation = service_generation;
    /* The VFS starts with the short-lived recovery session; it seals it
       after replay and then uses the separate READ+INFO session. */
    vfs.flags = block_grant != NULL
        ? (seL4_Word)block_grant->recovery_session : 0u;
    vfs.slot_count = HIOS_SERVICE_VFS_SLOT_COUNT;
    vfs.server = false;
    if (block_grant != NULL) {
        fs.cnode_slot = fs_cnode;
        fs.tcb_slot = fs_tcb;
        fs.role = HIOS_SERVICE_FS_ROLE;
        fs.generation = service_generation;
        fs.flags = (seL4_Word)block_grant->recovery_session;
        fs.slot_count = HIOS_SERVICE_FS_SLOT_COUNT;
        fs.server = false;
    }

    for (seL4_Word i = 0; i < server.slot_count; i++) {
        server.slots[i] = block + HIOS_SERVICE_SERVER_BASE + i;
    }
    for (seL4_Word i = 0; i < client.slot_count; i++) {
        client.slots[i] = block + HIOS_SERVICE_CLIENT_BASE + i;
    }
    for (seL4_Word i = 0; i < vfs.slot_count; i++) {
        vfs.slots[i] = block + HIOS_SERVICE_VFS_BASE + i;
    }
    if (block_grant != NULL) {
        for (seL4_Word i = 0; i < fs.slot_count; i++) {
            fs.slots[i] = block + HIOS_SERVICE_FS_BASE + i;
        }
    }

    if (service_transaction_begin(&server, server_source.cap) != 0 ||
        service_transaction_begin(&client, client_source.cap) != 0 ||
        service_transaction_begin(&vfs, vfs_source.cap) != 0 ||
        (block_grant != NULL &&
         service_transaction_begin(&fs, fs_source.cap) != 0)) {
        puts("HIOS_SERVICE_ERROR transaction_begin_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    seL4_CPtr vfs_client_page_owner_slots[HIOS_VFS_DYNAMIC_CLIENTS] = {
        vfs_shared_owner, vfs_shared_owner_2
    };
    seL4_CPtr vfs_client_page_service_slots[HIOS_VFS_DYNAMIC_CLIENTS] = {
        vfs.slots[HIOS_SVC_SHARED],
        vfs_shared_owner_2_vfs
    };
    for (size_t page = 2u; page < HIOS_VFS_DYNAMIC_CLIENTS; ++page) {
        const seL4_CPtr owner_slot =
            block + HIOS_VFS_CLIENT_PAGE_OWNER_BASE + (seL4_CPtr)(page - 2u);
        const seL4_CPtr service_slot =
            block + HIOS_VFS_CLIENT_PAGE_VFS_BASE + (seL4_CPtr)(page - 2u);
        if (service_retype_root_aux_object_accounted_for_service(
                &vfs, control_source.cap, seL4_X86_4K, 0u, owner_slot,
                "vfs_dynamic_client_page_owner", HIOS_RESOURCE_CONTROL_POOL_ID,
                HIOS_RESOURCE_FRAMES, 1u) != 0 ||
            service_copy_root_aux_cap(
                &vfs, owner_slot, service_slot,
                "vfs_dynamic_client_page_vfs_copy") != 0) {
            puts("HIOS_VFS_SERVICE_ERROR dynamic_page_bank_setup");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        vfs_client_page_owner_slots[page] = owner_slot;
        vfs_client_page_service_slots[page] = service_slot;
    }
    puts("HIOS_VFS_DYNAMIC_PAGE_BANK_READY slots=8 root_owned=1 service_mapped=1");
    if (block_grant != NULL &&
        (service_add_root_aux_delete(&fs, fs_endpoint) != 0 ||
         service_add_root_aux_delete(&fs, fs_shared_owner) != 0 ||
         service_copy_root_aux_cap(&fs, fs_shared_owner,
             fs_shared_owner_vfs_copy, "fs_rpc_shared_page_vfs_copy") != 0)) {
        puts("HIOS_FS_SERVICE_ERROR root_aux_registration_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    const seL4_CapRights_t fault_rights = seL4_CapRights_new(1, 0, 0, 1);
    const seL4_Error server_req = seL4_CNode_Mint(
        server_cnode, 1, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, request_endpoint, seL4_WordBits,
        seL4_CanRead, 0);
    const seL4_Error server_reply = seL4_CNode_Mint(
        server_cnode, 2, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, response_endpoint, seL4_WordBits,
        seL4_CanWrite, HIOS_SERVICE_SERVER_BADGE);
    const seL4_Error server_monitor = seL4_CNode_Mint(
        server_cnode, 3, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, monitor_endpoint, seL4_WordBits,
        seL4_CanWrite, HIOS_SERVICE_SERVER_BADGE);
    const seL4_Error server_fault = seL4_CNode_Mint(
        server_cnode, 4, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, fault_endpoint_slot, seL4_WordBits,
        fault_rights, HIOS_SERVICE_SERVER_BADGE);
    const seL4_Error client_req = seL4_CNode_Mint(
        client_cnode, 1, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, request_endpoint, seL4_WordBits,
        seL4_CanWrite, HIOS_SERVICE_CLIENT_BADGE);
    const seL4_Error client_reply = seL4_CNode_Mint(
        client_cnode, 2, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, response_endpoint, seL4_WordBits,
        seL4_CanRead, 0);
    const seL4_Error client_monitor = seL4_CNode_Mint(
        client_cnode, 3, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, monitor_endpoint, seL4_WordBits,
        seL4_CanWrite, HIOS_SERVICE_CLIENT_BADGE);
    const seL4_Error client_fault = seL4_CNode_Mint(
        client_cnode, 4, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, fault_endpoint_slot, seL4_WordBits,
        fault_rights, HIOS_SERVICE_CLIENT_BADGE);
    const seL4_Error server_notification = seL4_CNode_Mint(
        server_cnode, 5, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, notification_slot, seL4_WordBits,
        seL4_CanRead, 0);
    const seL4_Error client_notification = seL4_CNode_Mint(
        client_cnode, 5, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, notification_slot, seL4_WordBits,
        seL4_CanWrite, HIOS_SERVICE_NOTIFICATION_CLIENT_BADGE);
    const seL4_Error vfs_server_endpoint = seL4_CNode_Mint(
        vfs_cnode, 1, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, vfs_endpoint, seL4_WordBits,
        seL4_CanRead, 0);
    const seL4_Error vfs_fault_endpoint = seL4_CNode_Mint(
        vfs_cnode, HIOS_VFS_RPC_ENDPOINT_FAULT_SLOT, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, fault_endpoint_slot, seL4_WordBits,
        fault_rights, HIOS_VFS_SERVICE_FAULT_BADGE);
    const seL4_Error vfs_fs_service_endpoint =
        block_grant == NULL ? seL4_NoError : seL4_CNode_Mint(
            vfs_cnode, 7, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, fs_endpoint, seL4_WordBits,
            seL4_CapRights_new(1, 0, 0, 1),
            (seL4_Word)HIOS_FS_RPC_VFS_BADGE);
    const seL4_Error fs_server_endpoint =
        block_grant == NULL ? seL4_NoError : seL4_CNode_Mint(
            fs_cnode, 1, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, fs_endpoint, seL4_WordBits,
            seL4_CanRead, 0);
    const seL4_Error fs_block_service_endpoint =
        block_grant == NULL ? seL4_NoError : seL4_CNode_Mint(
            fs_cnode, 7, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, block_grant->read_endpoint_slot,
            seL4_WordBits, seL4_CapRights_new(1, 0, 0, 1),
            (seL4_Word)HIOS_BLOCK_TCB_VFS_READ_CLIENT_BADGE);
    const seL4_Error fs_block_recovery_endpoint =
        block_grant == NULL ? seL4_NoError : seL4_CNode_Mint(
            fs_cnode, 8, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, block_grant->read_endpoint_slot,
            seL4_WordBits, seL4_CapRights_new(1, 0, 0, 1),
            (seL4_Word)HIOS_BLOCK_TCB_VFS_RECOVERY_CLIENT_BADGE);
    /* The source is already a narrowly-righted, badged endpoint (0xf40).
       Copy it as-is; seL4 forbids minting a second badge onto a badged cap. */
    const seL4_Error fs_block_write_endpoint =
        block_grant == NULL ? seL4_NoError : seL4_CNode_Copy(
            fs_cnode, 9, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, block_grant->write_endpoint_slot,
            seL4_WordBits, seL4_CapRights_new(1, 0, 0, 1));
    const seL4_Error mint_results[10] = {
        server_req, server_reply, server_monitor, server_fault, server_notification,
        client_req, client_reply, client_monitor, client_fault, client_notification
    };
    for (size_t i = 0; i < 5; ++i) {
        if (mint_results[i] == seL4_NoError) {
            server.child_slots_minted_mask |= (uint8_t)(1u << i);
        }
        if (mint_results[i + 5] == seL4_NoError) {
            client.child_slots_minted_mask |= (uint8_t)(1u << i);
        }
    }
    if (vfs_server_endpoint == seL4_NoError) {
        vfs.child_slots_minted_mask |= (uint8_t)1u;
    }
    if (vfs_fault_endpoint == seL4_NoError) {
        vfs.child_slots_minted_mask |= (uint8_t)(1u << 3);
    }
    if (block_grant != NULL &&
        vfs_fs_service_endpoint == seL4_NoError)
        vfs.child_slots_minted_mask |= (uint8_t)(1u << 6);
    if (block_grant != NULL && fs_server_endpoint == seL4_NoError)
        fs.child_slots_minted_mask |= (uint8_t)1u;
    if (block_grant != NULL &&
        fs_block_service_endpoint == seL4_NoError)
        fs.child_slots_minted_mask |= (uint8_t)(1u << 6);
    if (block_grant != NULL &&
        fs_block_recovery_endpoint == seL4_NoError)
        fs.child_slots_minted_mask |= (uint16_t)(1u << 7);
    if (block_grant != NULL &&
        fs_block_write_endpoint == seL4_NoError)
        fs.child_slots_minted_mask |= (uint16_t)(1u << 8);
    if (server_req != seL4_NoError || server_reply != seL4_NoError ||
        server_monitor != seL4_NoError || server_fault != seL4_NoError ||
        server_notification != seL4_NoError ||
        client_req != seL4_NoError || client_reply != seL4_NoError ||
        client_monitor != seL4_NoError || client_fault != seL4_NoError ||
        client_notification != seL4_NoError ||
        vfs_server_endpoint != seL4_NoError ||
        vfs_fault_endpoint != seL4_NoError ||
        vfs_fs_service_endpoint != seL4_NoError ||
        fs_server_endpoint != seL4_NoError ||
        fs_block_service_endpoint != seL4_NoError ||
        fs_block_recovery_endpoint != seL4_NoError ||
        fs_block_write_endpoint != seL4_NoError) {
         printf("HIOS_SERVICE_ERROR capability_delegation server=%u/%u/%u/%u/%u client=%u/%u/%u/%u/%u vfs=%u/%u fs=%u/%u/%u/%u\n",
                (unsigned)server_req, (unsigned)server_reply, (unsigned)server_monitor,
                (unsigned)server_fault, (unsigned)server_notification,
                (unsigned)client_req, (unsigned)client_reply,
                (unsigned)client_monitor, (unsigned)client_fault,
                (unsigned)client_notification,
                (unsigned)vfs_server_endpoint, (unsigned)vfs_fs_service_endpoint,
                (unsigned)fs_server_endpoint, (unsigned)fs_block_service_endpoint,
                (unsigned)fs_block_recovery_endpoint, (unsigned)fs_block_write_endpoint);
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    if (service_zero_parent_staging_frame(&server, shared_owner,
            HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
        service_zero_parent_staging_frame(&vfs, vfs_shared_owner,
            HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
        service_zero_parent_staging_frame(&vfs, vfs_shared_owner_2,
            HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
        prepare_service_vspace(server_source.cap, shared_owner, &server) != 0 ||
        prepare_service_vspace(client_source.cap, shared_owner, &client) != 0 ||
        prepare_service_vspace(vfs_source.cap, vfs_shared_owner, &vfs) != 0 ||
        (block_grant != NULL &&
         prepare_service_vspace(fs_source.cap, fs_shared_owner, &fs) != 0) ||
        service_track_frame_map(&vfs, vfs_shared_owner_2_vfs,
            vfs.slots[HIOS_SVC_PML4], HIOS_VFS_SERVICE_SHARED_VADDR_2,
            seL4_ReadWrite, "vfs_client2_shared_rw_nx", NULL) != 0) {
        puts("HIOS_SERVICE_ERROR vspace_prepare_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    for (size_t page = 2u; page < HIOS_VFS_DYNAMIC_CLIENTS; ++page) {
        if (service_zero_parent_staging_frame(&vfs,
                vfs_client_page_owner_slots[page],
                HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
            service_track_frame_map(&vfs,
                vfs_client_page_service_slots[page],
                vfs.slots[HIOS_SVC_PML4],
                HIOS_VFS_SERVICE_DYNAMIC_SHARED_VADDR_BASE +
                    (seL4_Word)((page - 2u) * 4096u),
                seL4_ReadWrite, "vfs_dynamic_client_private_page", NULL) != 0) {
            puts("HIOS_VFS_SERVICE_ERROR dynamic_page_mapping");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    if (block_grant != NULL &&
        (service_copy_cap(&fs, block_grant->shared_frame_slot,
             block_grant->shared_frame_copy_slot,
             "fs_block_service_shared_page") != 0 ||
         service_track_frame_map(&fs, block_grant->shared_frame_copy_slot,
             fs.slots[HIOS_SVC_PML4], HIOS_VFS_BLOCK_SHARED_VADDR,
             seL4_ReadWrite, "fs_block_service_shared_rw_nx", NULL) != 0)) {
        puts("HIOS_FS_SERVICE_ERROR shared_page_delegation");
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    for (size_t instance = 0u; instance < 2u; ++instance) {
        if (hios_pm_manager_transition(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                HIOS_PM_PROCESS_CONSTRUCTED, 0) != HIOS_PM_OK) {
            puts("HIOS_PM_VFS_ERROR child_construction_not_committed");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    puts("HIOS_PM_VFS_CHILDREN_CONSTRUCTED instances=2 separate_tcb=1 separate_cspace=1 separate_vspace=1");

    if (block_grant != NULL) {
        uint16_t fs_startup_mapping_token = 0u;
        if (service_track_frame_map(&fs, fs_shared_owner_vfs_copy,
                seL4_CapInitThreadVSpace, HIOS_SERVICE_STAGING_VADDR,
                seL4_CapRights_new(0, 0, 1, 0),
                "fs_startup_status_ro", &fs_startup_mapping_token) != 0 ||
            hios_supervisor_set_root_priority(HIOS_CHILD_PRIORITY) != 0) {
            puts("HIOS_FS_SERVICE_ERROR startup_observer_setup");
            HIOS_SERVICE_FAIL_CLEANUP();
        }

        const seL4_Error fs_resume = seL4_TCB_Resume(fs_tcb);
        if (fs_resume != seL4_NoError) {
            printf("HIOS_FS_SERVICE_ERROR resume=%u\n",
                   (unsigned)fs_resume);
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        fs.tcb_running = true;
        puts("HIOS_FS_SERVICE_TCB_STARTED role=fs cspace=dedicated vspace=dedicated block_caps=fs_only");

        volatile const hios_fs_rpc_shared_page_t *fs_startup =
            (volatile const hios_fs_rpc_shared_page_t *)(uintptr_t)
                HIOS_SERVICE_STAGING_VADDR;
        const uint64_t fs_start_ticks = hios_supervisor_read_tsc(NULL);
        seL4_Word fs_ready = 0u;
        int32_t fs_start_status = 0;
        for (seL4_Word poll = 0;
             poll < HIOS_SUPERVISOR_IPC_MAX_POLLS; ++poll) {
            __asm__ volatile("mfence" ::: "memory");
            if (fs_startup->ready_marker == HIOS_FS_RPC_FAILED_MARKER) {
                fs_start_status = fs_startup->status;
                break;
            }
            if (fs_startup->magic == HIOS_FS_RPC_MAGIC &&
                fs_startup->version == HIOS_FS_RPC_VERSION &&
                fs_startup->ready_marker == HIOS_FS_RPC_READY_MARKER &&
                fs_startup->status == 0) {
                fs_ready = 1u;
                break;
            }
            if ((uint64_t)(hios_supervisor_read_tsc(NULL) -
                           fs_start_ticks) >=
                HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS) {
                fs_start_status = -1300;
                break;
            }
            seL4_Yield();
        }
        /* Preserve diagnostics while the observer mapping is still live.
         * The page is unmapped immediately below; dereferencing fs_startup
         * after that point faults in the root task at staging VA 0x590000. */
        const uint64_t fs_ready_marker = fs_startup->ready_marker;
        if (service_unmap_frame_now(&fs, fs_shared_owner_vfs_copy,
                fs_startup_mapping_token, "fs_startup_status_ro") != 0) {
            puts("HIOS_FS_SERVICE_ERROR startup_observer_unmap");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        if (fs_ready == 0u) {
            printf("HIOS_FS_SERVICE_ERROR not_ready status=%d marker=0x%llx\n",
                   (int)fs_start_status,
                   (unsigned long long)fs_ready_marker);
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        if (service_track_frame_map(&vfs, fs_shared_owner_vfs_copy,
                vfs.slots[HIOS_SVC_PML4], HIOS_VFS_FS_RPC_SHARED_VADDR,
                seL4_ReadWrite, "vfs_fs_rpc_shared_rw_nx", NULL) != 0) {
            puts("HIOS_FS_SERVICE_ERROR vfs_proxy_page_map");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        puts("HIOS_FS_SERVICE_READY recovery_replayed=1 backend_mounted=1 vfs_proxy_page=0x723000");
        if (hios_supervisor_transition(&fs_state, HIOS_SUPERVISOR_RUNNING) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
                service_generation, HIOS_SUPERVISOR_STATE_RUNNING) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
                service_generation, HIOS_SUPERVISOR_EVENT_RUNNING,
                HIOS_SUPERVISOR_STATE_RUNNING, NULL) != 0) {
            puts("HIOS_FS_SERVICE_ERROR supervisor_running_transition");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }

    const seL4_Error vfs_resume = seL4_TCB_Resume(vfs_tcb);
    if (vfs_resume != seL4_NoError) {
        printf("HIOS_VFS_SERVICE_ERROR resume=%u\n", (unsigned)vfs_resume);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    vfs.tcb_running = true;
    puts("HIOS_VFS_FAULT_ENDPOINT_READY badge=0x5f5 child_slot=4 monitor_endpoint=1");
    puts("HIOS_VFS_SERVICE_TCB_STARTED role=vfs endpoint=receive-only cspace=dedicated vspace=dedicated shared_page=private");

    /*
     * Bootstrap observes only the startup fields of the private VFS page.
     * The temporary root mapping is read-only and is removed before clients
     * start; normal request/response traffic remains VFS<->client only.
     */
    uint16_t vfs_startup_mapping_token = 0;
    if (service_track_frame_map(&vfs, vfs_shared_owner,
            seL4_CapInitThreadVSpace, HIOS_SERVICE_STAGING_VADDR,
            seL4_CapRights_new(0, 0, 1, 0), "vfs_startup_status_ro",
            &vfs_startup_mapping_token) != 0 ||
        hios_supervisor_set_root_priority(HIOS_CHILD_PRIORITY) != 0) {
        puts("HIOS_VFS_SERVICE_ERROR startup_observer_setup");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    volatile const hios_vfs_rpc_shared_page_t *vfs_startup =
        (volatile const hios_vfs_rpc_shared_page_t *)(uintptr_t)
            HIOS_SERVICE_STAGING_VADDR;
    const uint64_t vfs_start_ticks = hios_supervisor_read_tsc(NULL);
    seL4_Word vfs_ready = 0;
    int32_t vfs_start_status = 0;
    for (seL4_Word poll = 0; poll < HIOS_SUPERVISOR_IPC_MAX_POLLS; ++poll) {
        __asm__ volatile("mfence" ::: "memory");
        if (vfs_startup->reserved == HIOS_VFS_RPC_SERVER_FAILED_MARKER) {
            vfs_start_status = vfs_startup->transport_status;
            break;
        }
        if (vfs_startup->reserved == HIOS_VFS_RPC_SERVER_READY_MARKER &&
            vfs_startup->session != 0u) {
            if (vfs_startup->legacy[7] !=
                HIOS_VFS_RPC_PRIVATE_STORE_PROBE_MARKER ||
                (block_grant != NULL &&
                 (vfs_startup->block_service_marker !=
                    HIOS_VFS_RPC_EXT4_RECOVERY_REPLAY_PASS_MARKER ||
                  vfs_startup->legacy[5] !=
                    HIOS_VFS_RPC_EXT4_RUNTIME_MOUNT_READ_PASS_MARKER))) {
                vfs_start_status = -1201;
                break;
            }
            vfs_ready = 1u;
            break;
        }
        if ((uint64_t)(hios_supervisor_read_tsc(NULL) - vfs_start_ticks) >=
            HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS) {
            vfs_start_status = -1200;
            break;
        }
        seL4_Yield();
    }
    const seL4_Word vfs_start_marker = vfs_startup->reserved;
    if (service_unmap_frame_now(&vfs, vfs_shared_owner,
            vfs_startup_mapping_token, "vfs_startup_status_ro") != 0) {
        puts("HIOS_VFS_SERVICE_ERROR startup_observer_unmap");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    if (vfs_ready == 0u) {
        printf("HIOS_VFS_SERVICE_ERROR ready_barrier status=%d marker=0x%08lx\n",
               (int)vfs_start_status, (unsigned long)vfs_start_marker);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    puts("HIOS_VFS_PRIVATE_RECOVERY_STORE_PASS frame_bytes=4096 capacity=192 copy_only=1 scrub=1 synthetic_probe=1");
    if (block_grant != NULL)
        puts("HIOS_VFS_BLOCK_SERVICE_INTEGRATION_PASS endpoint_cspace_slot=7 badge=0xd20 session_rights=READ_INFO shared_frame_alias=private call=1");
    puts("HIOS_VFS_SERVICE_READY_BARRIER_PASS startup_mapping=read-only removed_before_clients=1");

    /*
     * Attach every constructed child through the same Process Manager adapter.
     * The manifest, not the UI/caller, supplies VFS rights and mount scope.
     */
    uint64_t vfs_client_badges[2] = {0u, 0u};
    uint64_t vfs_client_sessions[2] = {0u, 0u};
    uint64_t vfs_client_mounts[2] = {0u, 0u};
    char vfs_client_scopes[2][HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES] = {{0}};
    size_t vfs_client_scope_lengths[2] = {0u, 0u};
    hios_service_context_t *vfs_children[2] = {&client, &server};

    uint32_t vfs_client_page_indices[2] = {0u, 0u};
    hios_fault_injection_pm_vfs_scope = true;
    for (size_t instance = 0u; instance < 2u; ++instance) {
        const int attach_status = hios_pm_vfs_attach_client(
            &vfs_pm_manager, &vfs_pm_bindings,
            vfs_children[instance], vfs_endpoint,
            vfs_client_page_owner_slots,
            vfs_client_page_service_slots,
            vfs_pm_instance_ids[instance],
            vfs_pm_generations[instance],
            &vfs_pm_binding_handles[instance],
            &vfs_client_page_indices[instance],
            &vfs_client_badges[instance],
            &vfs_client_sessions[instance],
            &vfs_client_mounts[instance],
            vfs_client_scopes[instance],
            sizeof(vfs_client_scopes[instance]),
            &vfs_client_scope_lengths[instance]);
        if (attach_status != 0) {
            hios_fault_injection_pm_vfs_scope = false;
            printf("HIOS_PM_VFS_ERROR generic_child_attach instance=%zu status=%d\n",
                   instance, attach_status);
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        hios_pm_vfs_binding_record_t binding_record = {0};
        if (hios_pm_vfs_binding_query(&vfs_pm_bindings,
                vfs_pm_binding_handles[instance], &binding_record) !=
                HIOS_PM_VFS_BINDING_OK ||
            binding_record.vfs_incarnation != vfs_pm_incarnation) {
            puts("HIOS_PM_VFS_ERROR binding_incarnation_mismatch");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
#if HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED
        vfs_restart_last_badges[instance] = vfs_client_badges[instance];
        vfs_restart_last_sessions[instance] = vfs_client_sessions[instance];
        vfs_restart_last_pages[instance] = vfs_client_page_indices[instance];
#endif
    }
    hios_fault_injection_pm_vfs_scope = false;
#if HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED
    if (vfs_restart_previous_valid) {
        if (vfs_pm_incarnation != vfs_restart_previous_incarnation + 1u) {
            puts("HIOS_PM_VFS_ERROR restart_incarnation_not_advanced");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        for (size_t instance = 0u; instance < 2u; ++instance) {
            if (vfs_client_badges[instance] !=
                    vfs_restart_previous_badges[instance] ||
                vfs_client_page_indices[instance] !=
                    vfs_restart_previous_pages[instance] ||
                vfs_client_sessions[instance] ==
                    vfs_restart_previous_sessions[instance]) {
                puts("HIOS_PM_VFS_ERROR restart_identity_or_session_fence");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
        }
        printf("HIOS_PM_VFS_LIVE_SESSION_RESTART_PASS old_incarnation=%" PRIu64
               " new_incarnation=%" PRIu64
               " badges_reused=2 page_slots_reused=2 session_tokens_rotated=2\n",
               vfs_restart_previous_incarnation, vfs_pm_incarnation);
        vfs_restart_previous_valid = false;
    }
#endif
    if (vfs_client_mounts[0] == 0u ||
        vfs_client_mounts[0] != vfs_client_mounts[1]) {
        puts("HIOS_VFS_SERVICE_ERROR root_dynamic_join_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    printf("HIOS_PM_VFS_BINDINGS_ACTIVE instances=2 adapter=generic badge=instance_generation page_slots=%u,%u manifest_rights=1 manifest_scope=1\n",
           (unsigned)vfs_client_page_indices[0],
           (unsigned)vfs_client_page_indices[1]);
    puts("HIOS_VFS_DYNAMIC_JOIN_PASS root_badge=0 clients=2 capacity=8 private_pages=2 badge_bound=1 path_scoped=1");

    puts("HIOS_VFS_SHARED_MAP role=client vaddr=0x730000 source_unmapped=1 result=0");
    puts("HIOS_VFS_SHARED_MAP role=client2 vaddr=0x730000 source_unmapped=1 result=0");
    puts("HIOS_VFS_SHARED_MAP role=vfs_client2 vaddr=0x721000 source_unmapped=1 result=0");

    /* Publish the PM identity in the tail of the shared page, disjoint from
     * the generic service ping area and the File Manager result snapshot. */
    uint16_t file_manager_launch_token = 0u;
    if (service_track_frame_map(&server, shared_owner,
            seL4_CapInitThreadVSpace, HIOS_SERVICE_STAGING_VADDR,
            seL4_ReadWrite, "file_manager_launch_descriptor",
            &file_manager_launch_token) != 0) {
        puts("HIOS_FILE_MANAGER_ERROR launch_descriptor_map");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    volatile hios_file_manager_launch_t *file_manager_launch =
        (volatile hios_file_manager_launch_t *)(uintptr_t)
            (HIOS_SERVICE_STAGING_VADDR + HIOS_FILE_MANAGER_LAUNCH_OFFSET);
    file_manager_launch->magic = HIOS_FILE_MANAGER_LAUNCH_MAGIC;
    file_manager_launch->version = HIOS_FILE_MANAGER_SNAPSHOT_VERSION;
    file_manager_launch->app_id = vfs_pm_apps[1].app_id;
    file_manager_launch->instance_id = vfs_pm_instance_ids[1];
    file_manager_launch->generation = vfs_pm_generations[1];
    __asm__ volatile("mfence" ::: "memory");
    if (service_unmap_frame_now(&server, shared_owner,
            file_manager_launch_token, "file_manager_launch_descriptor") != 0) {
        puts("HIOS_FILE_MANAGER_ERROR launch_descriptor_unmap");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    printf("HIOS_FILE_MANAGER_LAUNCH_IDENTITY app_id=%" PRIu32
           " instance=%" PRIu64 " generation=%" PRIu64 "\n",
           vfs_pm_apps[1].app_id, vfs_pm_instance_ids[1],
           vfs_pm_generations[1]);

    const seL4_Error server_resume = seL4_TCB_Resume(server_tcb);
    if (server_resume != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR server_resume result=%u\n", (unsigned)server_resume);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    server.tcb_running = true;
    const seL4_Error client_resume = seL4_TCB_Resume(client_tcb);
    if (client_resume != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR client_resume result=%u\n", (unsigned)client_resume);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    client.tcb_running = true;
    for (size_t instance = 0u; instance < 2u; ++instance) {
        if (hios_pm_manager_transition(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                HIOS_PM_PROCESS_STARTED, 0) != HIOS_PM_OK) {
            puts("HIOS_PM_VFS_ERROR start_transition");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    puts("HIOS_PM_VFS_CHILDREN_STARTED instances=2 tcb_resume_confirmed=1");
    puts("HIOS_SERVICE_CHILDREN_RESUMED server=1 client=1");
    if (hios_supervisor_transition(server_state, HIOS_SUPERVISOR_RUNNING) != 0 ||
        hios_supervisor_transition(client_state, HIOS_SUPERVISOR_RUNNING) != 0) {
        puts("HIOS_SUPERVISOR_ERROR local_start_transition_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    puts("HIOS_SUPERVISOR_RUNTIME_BEGIN role=server");
    if (hios_supervisor_runtime_transition(supervisor_request_endpoint,
            supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
            server_state->generation, HIOS_SUPERVISOR_STATE_RUNNING) != 0) {
        puts("HIOS_SUPERVISOR_ERROR runtime_server_transition_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    puts("HIOS_SUPERVISOR_RUNTIME_PASS role=server");
    puts("HIOS_SUPERVISOR_RUNTIME_BEGIN role=client");
    if (hios_supervisor_runtime_transition(supervisor_request_endpoint,
            supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
            client_state->generation, HIOS_SUPERVISOR_STATE_RUNNING) != 0) {
        puts("HIOS_SUPERVISOR_ERROR runtime_client_transition_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    puts("HIOS_SUPERVISOR_RUNTIME_PASS role=client");
    if (hios_supervisor_publish_event(supervisor_request_endpoint,
            supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
            server_state->generation, HIOS_SUPERVISOR_EVENT_RUNNING,
            HIOS_SUPERVISOR_STATE_RUNNING, NULL) != 0 ||
        hios_supervisor_publish_event(supervisor_request_endpoint,
            supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
            client_state->generation, HIOS_SUPERVISOR_EVENT_RUNNING,
            HIOS_SUPERVISOR_STATE_RUNNING, NULL) != 0) {
        puts("HIOS_SUPERVISOR_ERROR runtime_start_event_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    puts("HIOS_SERVICE_MONITOR_LOOP_BEGIN");
    seL4_Word seen_roles = 0;
    seL4_Word service_events = 0;
    seL4_Word fault_events = 0;
    seL4_Word vfs_fault_events = 0;
    static hios_file_manager_snapshot_t file_manager_snapshot;
    uint16_t file_manager_shared_page_token = 0u;
    volatile hios_file_manager_command_t *file_manager_mailbox = NULL;
    bool file_manager_shared_page_mapped = false;
    bool file_manager_ready = false;
    bool file_manager_command_pending = false;
    /*
     * A mailbox timeout is not a shortcut around lifecycle teardown. Stop
     * dispatch, drain the monitor stream, then let the common PM/VFS path
     * quiesce the exact instances and revoke their sessions before reclaim.
     */
    bool file_manager_command_timed_out = false;
    const bool file_manager_auto_exit =
        HIOS_FILE_MANAGER_AUTOMATED_TEST != 0 || expect_private_fault ||
        !hios_desktop_interactive_ready;
    uint64_t file_manager_next_sequence = 1u;
    uint64_t file_manager_pending_sequence = 0u;
    uint32_t file_manager_pending_opcode = HIOS_FILE_MANAGER_COMMAND_NONE;
    uint64_t file_manager_pending_deadline_ns = 0u;
    uint64_t file_manager_pending_polls = 0u;
    uint32_t file_manager_automated_stage = 0u;
    uint64_t file_manager_auto_exit_deadline_ns = 0u;

    /*
     * Keep the isolated app and its own badge-bound VFS session alive while
     * Bootstrap pumps input and forwards one sequence-bound command at a
     * time. The shared page is mapped only after the exact app generation
     * publishes READY; all display/scanout work stays in this root task.
     */
    /*
     * A File Manager command timeout is a terminal monitor condition: do not
     * keep waiting for unrelated service-status events from a child that may
     * be the one that stopped making progress. Break into the common ordered
     * PM/VFS teardown below; the timeout path still validates the expected
     * private-fault event and the File Manager READY identity.
     */
    while (!file_manager_command_timed_out &&
           (seen_roles != 3u ||
            (expect_private_fault && fault_events != 1u) ||
            (!expect_private_fault && fault_events != 0u) ||
            !file_manager_ready)) {
        if (file_manager_ready && file_manager_mailbox != NULL) {
            hios_input_i8042_poll_once();

            if (file_manager_command_pending) {
                const uint64_t now_ns = hios_input_now_ns();
                if (file_manager_pending_polls <
                    HIOS_SUPERVISOR_IPC_MAX_POLLS)
                    ++file_manager_pending_polls;
                if (file_manager_pending_deadline_ns == 0u ||
                    now_ns >= file_manager_pending_deadline_ns ||
                    file_manager_pending_polls >=
                        HIOS_SUPERVISOR_IPC_MAX_POLLS) {
                    printf("HIOS_FILE_MANAGER_ERROR command_response_timeout"
                           " opcode=%" PRIu32 " sequence=%" PRIu64 "\n",
                           file_manager_pending_opcode,
                           file_manager_pending_sequence);
                    file_manager_command_timed_out = true;
                    file_manager_command_pending = false;
                    file_manager_pending_deadline_ns = 0u;
                    file_manager_pending_polls = 0u;
                    puts("HIOS_FILE_MANAGER_TIMEOUT_RECOVERY_BEGIN"
                         " action=stop_accepting_commands");
                }
                if (!file_manager_command_timed_out) {
                    const uint64_t response_sequence = __atomic_load_n(
                        &file_manager_mailbox->response_sequence, __ATOMIC_ACQUIRE);
                    if (response_sequence == file_manager_pending_sequence) {
                        __atomic_thread_fence(__ATOMIC_ACQUIRE);
                        if (file_manager_mailbox->magic !=
                                HIOS_FILE_MANAGER_COMMAND_MAGIC ||
                            file_manager_mailbox->version !=
                                HIOS_FILE_MANAGER_COMMAND_VERSION ||
                            file_manager_mailbox->struct_size !=
                                sizeof(*file_manager_mailbox) ||
                            file_manager_mailbox->app_id != vfs_pm_apps[1].app_id ||
                            file_manager_mailbox->instance_id !=
                                vfs_pm_instance_ids[1] ||
                            file_manager_mailbox->generation !=
                                vfs_pm_generations[1] ||
                            __atomic_load_n(
                                &file_manager_mailbox->request_sequence,
                                __ATOMIC_ACQUIRE) != file_manager_pending_sequence) {
                            puts("HIOS_FILE_MANAGER_ERROR command_response_identity");
                            HIOS_SERVICE_FAIL_CLEANUP();
                        }
                        const int32_t rpc_status =
                            file_manager_mailbox->rpc_status;
                        const int32_t fs_status =
                            file_manager_mailbox->fs_status;
                        const uint32_t response_bytes =
                            file_manager_mailbox->bytes_transferred;
                        const bool expected_read_only_create_denial =
                            file_manager_auto_exit &&
                            file_manager_pending_opcode ==
                                HIOS_FILE_MANAGER_COMMAND_CREATE &&
                            block_grant == NULL &&
                            rpc_status == (int32_t)HIOS_VFS_RPC_OK &&
                            fs_status == (int32_t)HIOS_VFS_PERMISSION_DENIED;
                        if (rpc_status != 0 || fs_status != 0) {
                            printf("HIOS_FILE_MANAGER_COMMAND_REJECTED opcode=%" PRIu32
                                   " sequence=%" PRIu64 " rpc=%" PRId32
                                   " fs=%" PRId32 "\n",
                                   file_manager_pending_opcode,
                                   file_manager_pending_sequence,
                                   rpc_status, fs_status);
                            if (expected_read_only_create_denial) {
                                puts("HIOS_FILE_MANAGER_READ_ONLY_CREATE_DENIED_PASS manifest_rights=read_only namespace_unchanged=1");
                                file_manager_automated_stage = 12u;
                                file_manager_auto_exit_deadline_ns =
                                    hios_input_now_ns();
                            } else if (file_manager_auto_exit) {
                                HIOS_SERVICE_FAIL_CLEANUP();
                            }
                        } else {
                            if (file_manager_pending_opcode !=
                                    HIOS_FILE_MANAGER_COMMAND_EXIT) {
                                __asm__ volatile("mfence" ::: "memory");
                                memcpy(&file_manager_snapshot,
                                    (const void *)(uintptr_t)
                                        HIOS_SERVICE_STAGING_VADDR,
                                    sizeof(file_manager_snapshot));
                                if (hios_file_manager_snapshot_validate(
                                        &file_manager_snapshot,
                                        vfs_pm_apps[1].app_id,
                                        vfs_pm_instance_ids[1],
                                        vfs_pm_generations[1]) != 0 ||
                                    hios_desktop_boot_set_file_manager_snapshot(
                                        &file_manager_snapshot) != 0) {
                                    puts("HIOS_FILE_MANAGER_ERROR command_snapshot_invalid");
                                    HIOS_SERVICE_FAIL_CLEANUP();
                                }
                            }
                            if (file_manager_pending_opcode ==
                                    HIOS_FILE_MANAGER_COMMAND_READ) {
                                const uint8_t *read_data =
                                    (const uint8_t *)(uintptr_t)
                                        file_manager_mailbox->payload;
                                /* The automated non-interactive acceptance path
                                 * validates the bytes below; it has no visible preview
                                 * surface to update. Only require renderer acceptance
                                 * when the interactive desktop is actually active.
                                 */
                                if (hios_desktop_interactive_ready &&
                                    hios_desktop_boot_set_file_manager_preview(
                                        read_data, response_bytes) != 0) {
                                    puts("HIOS_FILE_MANAGER_ERROR read_preview");
                                    HIOS_SERVICE_FAIL_CLEANUP();
                                }
                                if (file_manager_auto_exit) {
                                    static const char expected[] =
                                        "HIOS File Manager CI\n";
                                    if (response_bytes != sizeof(expected) - 1u ||
                                        memcmp(read_data, expected,
                                               sizeof(expected) - 1u) != 0) {
                                        puts("HIOS_FILE_MANAGER_ERROR readback_mismatch");
                                        HIOS_SERVICE_FAIL_CLEANUP();
                                    }
                                    printf("HIOS_FILE_MANAGER_READBACK_PASS bytes=%" PRIu32 "\n",
                                           response_bytes);
                                }
                            }
                            printf("HIOS_FILE_MANAGER_COMMAND_PASS opcode=%" PRIu32
                                   " sequence=%" PRIu64 " bytes=%" PRIu32 "\n",
                                   file_manager_pending_opcode,
                                   file_manager_pending_sequence,
                                   response_bytes);
                        }
                        file_manager_command_pending = false;
                        file_manager_pending_deadline_ns = 0u;
                        file_manager_pending_polls = 0u;
                        if (file_manager_auto_exit) {
                            if (file_manager_automated_stage == 12u &&
                                file_manager_pending_opcode !=
                                    HIOS_FILE_MANAGER_COMMAND_EXIT) {
                                /* Keep serving bounded user actions during the live UI window. */
                            } else {
                                switch (file_manager_pending_opcode) {
                                case HIOS_FILE_MANAGER_COMMAND_REFRESH:
                                    file_manager_automated_stage = 2u;
                                    break;
                                case HIOS_FILE_MANAGER_COMMAND_CREATE:
                                    file_manager_automated_stage = 4u;
                                    break;
                                case HIOS_FILE_MANAGER_COMMAND_WRITE:
                                    file_manager_automated_stage = 6u;
                                    break;
                                case HIOS_FILE_MANAGER_COMMAND_READ:
                                    file_manager_automated_stage = 8u;
                                    break;
                                case HIOS_FILE_MANAGER_COMMAND_RENAME:
                                    file_manager_automated_stage = 10u;
                                    break;
                                case HIOS_FILE_MANAGER_COMMAND_DELETE:
                                    file_manager_automated_stage = 12u;
                                    file_manager_auto_exit_deadline_ns =
                                        hios_input_now_ns() +
                                        (hios_input_user_activity_seen
                                            ? UINT64_C(15000000000) : 0u);
                                    printf("HIOS_FILE_MANAGER_INTERACTION_WINDOW input_seen=%u delay_ms=%u\n",
                                           hios_input_user_activity_seen ? 1u : 0u,
                                           hios_input_user_activity_seen ? 15000u : 0u);
                                    puts("HIOS_FILE_MANAGER_RW_ROUNDTRIP_PASS create=1 write=1 read=1 rename=1 delete=1 sync=4");
                                    break;
                                case HIOS_FILE_MANAGER_COMMAND_EXIT:
                                    file_manager_automated_stage = 14u;
                                    break;
                                default:
                                    puts("HIOS_FILE_MANAGER_ERROR unexpected_automated_opcode");
                                    HIOS_SERVICE_FAIL_CLEANUP();
                                }
                            }
                        }
                    }
                }
            }

            if (!file_manager_command_pending &&
                !file_manager_command_timed_out) {
                uint32_t command_opcode = HIOS_FILE_MANAGER_COMMAND_NONE;
                uint32_t selected_index = 0u;
                uint8_t command_payload[HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES] = {0u};
                size_t command_payload_length = 0u;
                if (file_manager_auto_exit) {
                    static char file_name[HIOS_FILE_MANAGER_SNAPSHOT_NAME_BYTES] =
                        "hios-fm-ci-0.tmp";
                    static char renamed_name[HIOS_FILE_MANAGER_SNAPSHOT_NAME_BYTES] =
                        "hios-fm-ci-renamed-0.tmp";
                    static const uint8_t initial_data[] = "initial contents\n";
                    static const uint8_t updated_data[] = "HIOS File Manager CI\n";
                    if (file_manager_automated_stage == 0u) {
                        command_opcode = HIOS_FILE_MANAGER_COMMAND_REFRESH;
                        file_manager_automated_stage = 1u;
                    } else if (file_manager_automated_stage == 2u) {
                        /* The disposable QEMU volume is freshly seeded for
                         * each cold boot. Include the monotonic clock in the
                         * smoke path so repeated CI attempts never collide
                         * with a stale root entry left by an earlier run.
                         */
                        const uint64_t ci_nonce = hios_input_now_ns();
                        const int file_written = snprintf(
                            file_name, sizeof(file_name),
                            "hios-ci-%016" PRIx64 ".tmp", ci_nonce);
                        const int renamed_written = snprintf(
                            renamed_name, sizeof(renamed_name),
                            "hios-ci-renamed-%016" PRIx64 ".tmp", ci_nonce);
                        if (file_written <= 0 || renamed_written <= 0 ||
                            (size_t)file_written >= sizeof(file_name) ||
                            (size_t)renamed_written >= sizeof(renamed_name)) {
                            puts("HIOS_FILE_MANAGER_ERROR ci_path_format");
                            HIOS_SERVICE_FAIL_CLEANUP();
                        }
                        printf("HIOS_FILE_MANAGER_CI_PATH nonce=%016" PRIx64
                               " create=%s rename=%s entries=%" PRIu32
                               " directory=%s path_length=%" PRIu32 "\n",
                               ci_nonce, file_name, renamed_name,
                               file_manager_snapshot.entry_count,
                               file_manager_snapshot.current_path,
                               file_manager_snapshot.path_length);
                        for (uint32_t entry = 0u;
                             entry < file_manager_snapshot.entry_count; ++entry) {
                            const hios_file_manager_snapshot_entry_t *existing =
                                &file_manager_snapshot.entries[entry];
                            printf("HIOS_FILE_MANAGER_CI_EXISTING index=%" PRIu32
                                   " name=%.*s length=%u type=%u\n",
                                   entry, (int)existing->name_length,
                                   existing->name, (unsigned)existing->name_length,
                                   (unsigned)existing->node_type);
                        }
                        const size_t name_length = (size_t)file_written;
                        command_payload[0] = (uint8_t)name_length;
                        memcpy(command_payload + 1u, file_name, name_length);
                        memcpy(command_payload + 1u + name_length,
                               initial_data, sizeof(initial_data) - 1u);
                        command_payload_length =
                            1u + name_length + sizeof(initial_data) - 1u;
                        command_opcode = HIOS_FILE_MANAGER_COMMAND_CREATE;
                        file_manager_automated_stage = 3u;
                    } else if (file_manager_automated_stage == 4u ||
                               file_manager_automated_stage == 6u) {
                        const char *wanted_name = file_name;
                        const size_t wanted_length = strlen(file_name);
                        bool found = false;
                        for (uint32_t entry = 0u;
                             entry < file_manager_snapshot.entry_count; ++entry) {
                            const hios_file_manager_snapshot_entry_t *candidate =
                                &file_manager_snapshot.entries[entry];
                            if (candidate->name_length == wanted_length &&
                                memcmp(candidate->name, wanted_name,
                                       wanted_length) == 0 &&
                                candidate->node_type ==
                                    HIOS_FILE_MANAGER_NODE_REGULAR) {
                                selected_index = entry;
                                found = true;
                                break;
                            }
                        }
                        if (!found) {
                            puts("HIOS_FILE_MANAGER_ERROR ci_file_not_found");
                            HIOS_SERVICE_FAIL_CLEANUP();
                        }
                        if (file_manager_automated_stage == 4u) {
                            memcpy(command_payload, updated_data,
                                   sizeof(updated_data) - 1u);
                            command_payload_length =
                                sizeof(updated_data) - 1u;
                            command_opcode = HIOS_FILE_MANAGER_COMMAND_WRITE;
                            file_manager_automated_stage = 5u;
                        } else {
                            command_opcode = HIOS_FILE_MANAGER_COMMAND_READ;
                            file_manager_automated_stage = 7u;
                        }
                    } else if (file_manager_automated_stage == 8u) {
                        const size_t name_length = strlen(file_name);
                        bool found = false;
                        for (uint32_t entry = 0u;
                             entry < file_manager_snapshot.entry_count; ++entry) {
                            const hios_file_manager_snapshot_entry_t *candidate =
                                &file_manager_snapshot.entries[entry];
                            if (candidate->name_length == name_length &&
                                memcmp(candidate->name, file_name,
                                       name_length) == 0) {
                                selected_index = entry;
                                found = true;
                                break;
                            }
                        }
                        if (!found) {
                            puts("HIOS_FILE_MANAGER_ERROR ci_file_not_found_for_rename");
                            HIOS_SERVICE_FAIL_CLEANUP();
                        }
                        const size_t renamed_length = strlen(renamed_name);
                        command_payload[0] = (uint8_t)renamed_length;
                        memcpy(command_payload + 1u,
                               renamed_name, renamed_length);
                        command_payload_length = 1u + renamed_length;
                        command_opcode = HIOS_FILE_MANAGER_COMMAND_RENAME;
                        file_manager_automated_stage = 9u;
                    } else if (file_manager_automated_stage == 10u) {
                        const size_t name_length = strlen(renamed_name);
                        bool found = false;
                        for (uint32_t entry = 0u;
                             entry < file_manager_snapshot.entry_count; ++entry) {
                            const hios_file_manager_snapshot_entry_t *candidate =
                                &file_manager_snapshot.entries[entry];
                            if (candidate->name_length == name_length &&
                                memcmp(candidate->name, renamed_name,
                                       name_length) == 0) {
                                selected_index = entry;
                                found = true;
                                break;
                            }
                        }
                        if (!found) {
                            puts("HIOS_FILE_MANAGER_ERROR ci_file_not_found_for_delete");
                            HIOS_SERVICE_FAIL_CLEANUP();
                        }
                        command_opcode = HIOS_FILE_MANAGER_COMMAND_DELETE;
                        file_manager_automated_stage = 11u;
                    } else if (file_manager_automated_stage == 12u) {
                        hios_desktop_file_manager_action_t action;
                        const int action_ready =
                            hios_desktop_boot_take_file_manager_action(&action);
                        if (action_ready < 0) {
                            puts("HIOS_FILE_MANAGER_ERROR desktop_action_dequeue");
                            HIOS_SERVICE_FAIL_CLEANUP();
                        }
                        if (action_ready > 0) {
                            command_opcode = action.opcode;
                            selected_index = action.selected_index;
                            command_payload_length = action.payload_length;
                            if (command_payload_length >
                                HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES) {
                                puts("HIOS_FILE_MANAGER_ERROR desktop_action_payload");
                                HIOS_SERVICE_FAIL_CLEANUP();
                            }
                            if (command_payload_length != 0u)
                                memcpy(command_payload, action.payload,
                                       command_payload_length);
                            if (command_opcode ==
                                HIOS_FILE_MANAGER_COMMAND_EXIT)
                                file_manager_automated_stage = 13u;
                        } else if (file_manager_auto_exit_deadline_ns == 0u ||
                            hios_input_now_ns() >=
                                file_manager_auto_exit_deadline_ns) {
                            command_opcode = HIOS_FILE_MANAGER_COMMAND_EXIT;
                            file_manager_automated_stage = 13u;
                        }
                    }
                } else {
                    hios_desktop_file_manager_action_t action;
                    const int action_ready =
                        hios_desktop_boot_take_file_manager_action(&action);
                    if (action_ready < 0) {
                        puts("HIOS_FILE_MANAGER_ERROR desktop_action_dequeue");
                        HIOS_SERVICE_FAIL_CLEANUP();
                    }
                    if (action_ready > 0) {
                        command_opcode = action.opcode;
                        selected_index = action.selected_index;
                        command_payload_length = action.payload_length;
                        if (command_payload_length >
                            HIOS_FILE_MANAGER_COMMAND_PAYLOAD_BYTES) {
                            puts("HIOS_FILE_MANAGER_ERROR desktop_action_payload");
                            HIOS_SERVICE_FAIL_CLEANUP();
                        }
                        if (command_payload_length != 0u)
                            memcpy(command_payload, action.payload,
                                   command_payload_length);
                    }
                }
                if (command_opcode != HIOS_FILE_MANAGER_COMMAND_NONE) {
                    if (hios_file_manager_publish_command(
                            file_manager_mailbox, vfs_pm_apps[1].app_id,
                            vfs_pm_instance_ids[1], vfs_pm_generations[1],
                            file_manager_next_sequence, command_opcode,
                            selected_index, command_payload,
                            command_payload_length) != 0) {
                        puts("HIOS_FILE_MANAGER_ERROR command_publish");
                        HIOS_SERVICE_FAIL_CLEANUP();
                    }
                    file_manager_pending_sequence = file_manager_next_sequence;
                    ++file_manager_next_sequence;
                    file_manager_pending_opcode = command_opcode;
#if HIOS_FILE_MANAGER_TEST_FORCE_TIMEOUT
                    const uint64_t command_timeout_ns = UINT64_C(250000000);
#else
                    const uint64_t command_timeout_ns = UINT64_C(15000000000);
#endif
                    const uint64_t command_start_ns = hios_input_now_ns();
                    file_manager_pending_deadline_ns =
                        command_timeout_ns > UINT64_MAX - command_start_ns
                            ? UINT64_MAX
                            : command_start_ns + command_timeout_ns;
                    file_manager_pending_polls = 0u;
                    file_manager_command_pending = true;
                    printf("HIOS_FILE_MANAGER_COMMAND_SENT opcode=%" PRIu32
                           " sequence=%" PRIu64 "\n",
                           command_opcode, file_manager_pending_sequence);
                }
            }
        }

        seL4_Word badge = 0u;
        const seL4_MessageInfo_t info =
            seL4_NBRecv(monitor_endpoint, &badge);
        if (badge == 0u) {
            seL4_Yield();
            continue;
        }
        const seL4_Word mr0 = seL4_GetMR(0u);
        const seL4_Word mr1 = seL4_GetMR(1u);
        const seL4_Word mr2 = seL4_GetMR(2u);
        const seL4_Word mr3 = seL4_GetMR(3u);
        if (seL4_isVMFault_tag(info)) {
            const seL4_Word fault_ip = mr0;
            const seL4_Word fault_address = mr1;
            const seL4_Word prefetch = mr2;
            printf("HIOS_SUPERVISOR_EVENT type=vm_fault badge=0x%" PRIxPTR
                   " ip=0x%" PRIxPTR " addr=0x%" PRIxPTR
                   " prefetch=%" PRIuPTR "\n",
                   (uintptr_t)badge, (uintptr_t)fault_ip,
                   (uintptr_t)fault_address, (uintptr_t)prefetch);
            if (badge == HIOS_VFS_SERVICE_FAULT_BADGE) {
                if (vfs_fault_events != 0u || prefetch > 1u ||
                    !child_elf_instruction_pointer_is_rx(
                        hios_child_payload_elf_start,
                        (size_t)(hios_child_payload_elf_end -
                                 hios_child_payload_elf_start),
                        fault_ip)) {
                    puts("HIOS_VFS_SERVICE_FAULT_ERROR invalid_fault_event");
                    HIOS_SERVICE_FAIL_CLEANUP();
                }
                ++vfs_fault_events;
                printf("HIOS_VFS_SERVICE_FAULT_DETECTED badge=0x%" PRIxPTR
                       " ip=0x%" PRIxPTR " addr=0x%" PRIxPTR
                       " prefetch=%" PRIuPTR " action=fail_closed\n",
                       (uintptr_t)badge, (uintptr_t)fault_ip,
                       (uintptr_t)fault_address, (uintptr_t)prefetch);
                HIOS_SERVICE_FAIL_CLEANUP();
            }
            if (!expect_private_fault || fault_events != 0u ||
                badge != HIOS_SERVICE_CLIENT_BADGE ||
                fault_address != HIOS_VFS_SERVICE_PRIVATE_SNAPSHOT_VADDR ||
                prefetch != 0u || !child_elf_instruction_pointer_is_rx(
                    hios_child_payload_elf_start,
                    (size_t)(hios_child_payload_elf_end -
                             hios_child_payload_elf_start),
                    fault_ip)) {
                puts("HIOS_SUPERVISOR_ERROR unexpected_or_invalid_fault_event");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
            seL4_Word guardian_sequence = 0u;
            if (hios_supervisor_transition(client_state,
                    HIOS_SUPERVISOR_FAULTED) != 0 ||
                hios_supervisor_runtime_transition(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
                    client_state->generation,
                    HIOS_SUPERVISOR_STATE_FAULTED) != 0 ||
                hios_supervisor_publish_event(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
                    client_state->generation,
                    HIOS_SUPERVISOR_EVENT_FAULTED,
                    HIOS_SUPERVISOR_STATE_FAULTED,
                    &guardian_sequence) != 0 ||
                guardian_sequence == 0u) {
                puts("HIOS_GUARDIAN_ERROR actual_fault_not_authorized");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
            ++fault_events;
            /* The VFS/File Manager TCBs share the serial diagnostic stream.
             * Emit acceptance markers only after the event count, guardian
             * transition, restart and lifecycle cleanup have all been
             * validated by the root task; otherwise concurrent puts can
             * interleave at character granularity and corrupt CI evidence.
             */
            continue;
        }

        const seL4_Word role = mr0;
        const seL4_Word generation = mr1;
        const seL4_Word status = mr2;
        const seL4_Word processed = mr3;
        printf("HIOS_SERVICE_MONITOR label=0x%" PRIxPTR " badge=0x%" PRIxPTR
               " role=%" PRIuPTR " generation=%" PRIuPTR
               " status=%" PRIuPTR " processed=%" PRIuPTR "\n",
               (uintptr_t)seL4_MessageInfo_get_label(info), (uintptr_t)badge,
               (uintptr_t)role, (uintptr_t)generation,
               (uintptr_t)status, (uintptr_t)processed);

        if (seL4_MessageInfo_get_label(info) != HIOS_SERVICE_STATUS_LABEL ||
            seL4_MessageInfo_get_length(info) != 4u ||
            seL4_MessageInfo_get_extraCaps(info) != 0u ||
            generation != service_generation) {
            puts("HIOS_SERVICE_ERROR monitor_validation_failed");
            HIOS_SERVICE_FAIL_CLEANUP();
        }

        if (status == HIOS_SERVICE_STATUS_FILE_MANAGER_READY) {
            if (file_manager_ready || role != HIOS_SERVICE_SERVER_ROLE ||
                badge != HIOS_SERVICE_SERVER_BADGE ||
                processed > HIOS_FILE_MANAGER_SNAPSHOT_MAX_ENTRIES ||
                service_track_frame_map(&server, shared_owner,
                    seL4_CapInitThreadVSpace, HIOS_SERVICE_STAGING_VADDR,
                    seL4_ReadWrite, "file_manager_live_command_page",
                    &file_manager_shared_page_token) != 0) {
                puts("HIOS_FILE_MANAGER_ERROR ready_identity_or_shared_map");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
            file_manager_shared_page_mapped = true;
            file_manager_mailbox =
                (volatile hios_file_manager_command_t *)(uintptr_t)
                    (HIOS_SERVICE_STAGING_VADDR +
                     HIOS_FILE_MANAGER_COMMAND_OFFSET);
            __asm__ volatile("mfence" ::: "memory");
            memcpy(&file_manager_snapshot,
                (const void *)(uintptr_t)HIOS_SERVICE_STAGING_VADDR,
                sizeof(file_manager_snapshot));
            if (hios_file_manager_snapshot_validate(
                    &file_manager_snapshot, vfs_pm_apps[1].app_id,
                    vfs_pm_instance_ids[1], vfs_pm_generations[1]) != 0 ||
                file_manager_mailbox->magic !=
                    HIOS_FILE_MANAGER_COMMAND_MAGIC ||
                file_manager_mailbox->version !=
                    HIOS_FILE_MANAGER_COMMAND_VERSION ||
                file_manager_mailbox->struct_size !=
                    sizeof(*file_manager_mailbox) ||
                file_manager_mailbox->app_id != vfs_pm_apps[1].app_id ||
                file_manager_mailbox->instance_id !=
                    vfs_pm_instance_ids[1] ||
                file_manager_mailbox->generation !=
                    vfs_pm_generations[1] ||
                __atomic_load_n(&file_manager_mailbox->request_sequence,
                                __ATOMIC_ACQUIRE) != 0u ||
                __atomic_load_n(&file_manager_mailbox->response_sequence,
                                __ATOMIC_ACQUIRE) != 0u ||
                hios_desktop_boot_set_file_manager_snapshot(
                    &file_manager_snapshot) != 0) {
                puts("HIOS_FILE_MANAGER_ERROR snapshot_or_command_page_invalid");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
            file_manager_ready = true;
            printf("HIOS_FILE_MANAGER_SNAPSHOT_PASS app_id=%" PRIu32
                   " instance=%" PRIu64 " generation=%" PRIu64
                   " entries=%" PRIu32 " truncated=%" PRIu32 "\n",
                   file_manager_snapshot.app_id,
                   file_manager_snapshot.instance_id,
                   file_manager_snapshot.generation,
                   file_manager_snapshot.entry_count,
                   file_manager_snapshot.truncated);
            puts("HIOS_FILE_MANAGER_COMMAND_CHANNEL_ACTIVE mailbox=shared-page-tail"
                 " sequence=single-flight identity=app-instance-generation"
                 " app_vfs_session=live root_gop=exclusive");
            continue;
        }

        const seL4_Word expected_badge =
            role == HIOS_SERVICE_SERVER_ROLE ? HIOS_SERVICE_SERVER_BADGE :
            role == HIOS_SERVICE_CLIENT_ROLE ? HIOS_SERVICE_CLIENT_BADGE : 0u;
        const seL4_Word expected_status =
            role == HIOS_SERVICE_SERVER_ROLE
                ? HIOS_SERVICE_STATUS_NOTIFICATION_RECEIVED
                : role == HIOS_SERVICE_CLIENT_ROLE
                    ? HIOS_SERVICE_STATUS_OK : (seL4_Word)-1;
        if (badge != expected_badge || status != expected_status ||
            processed != 4u ||
            (role != HIOS_SERVICE_SERVER_ROLE &&
             role != HIOS_SERVICE_CLIENT_ROLE)) {
            puts("HIOS_SERVICE_ERROR monitor_validation_failed");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        const seL4_Word role_bit =
            role == HIOS_SERVICE_SERVER_ROLE ? 1u : 2u;
        if ((seen_roles & role_bit) != 0u) {
            puts("HIOS_SERVICE_ERROR duplicate_service_status");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        seen_roles |= role_bit;
        ++service_events;
        if (role == HIOS_SERVICE_SERVER_ROLE) {
            printf("HIOS_NOTIFICATION_EVENT_READY generation=%" PRIuPTR
                   " badge=0x%" PRIxPTR " asynchronous=1\n",
                   (uintptr_t)generation,
                   (uintptr_t)HIOS_SERVICE_NOTIFICATION_CLIENT_BADGE);
        }
    }

    if ((!file_manager_command_timed_out &&
         (seen_roles != 3u || service_events != 2u)) ||
        (expect_private_fault && fault_events != 1u) ||
        (!expect_private_fault && fault_events != 0u) ||
        !file_manager_ready ||
        (file_manager_auto_exit && !file_manager_command_timed_out &&
         file_manager_automated_stage != 14u)) {
        puts("HIOS_SUPERVISOR_ERROR event_stream_incomplete");
        HIOS_SERVICE_FAIL_CLEANUP();
    }


    printf("HIOS_FILE_MANAGER_SNAPSHOT_PASS app_id=%" PRIu32
           " instance=%" PRIu64 " generation=%" PRIu64
           " entries=%" PRIu32 " truncated=%" PRIu32 "\n",
           file_manager_snapshot.app_id, file_manager_snapshot.instance_id,
           file_manager_snapshot.generation, file_manager_snapshot.entry_count,
           file_manager_snapshot.truncated);

    for (size_t instance = 0u; instance < 2u; ++instance) {
        const bool client_faulted = instance == 0u && fault_events != 0u;
        const hios_pm_process_state_t next_state = client_faulted
            ? HIOS_PM_PROCESS_FAULTED : HIOS_PM_PROCESS_RUNNING;
        const int32_t reason = client_faulted
            ? HIOS_PM_FAILURE_PARENT_ACCESS_PROBE : 0;
        if (hios_pm_manager_transition(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                next_state, reason) != HIOS_PM_OK) {
            puts("HIOS_PM_VFS_ERROR runtime_transition");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    puts("HIOS_PM_VFS_RUNTIME_STATE_PASS running=1 faulted_client_represented=1");
    /* The client reports success only after the VFS service has revoked its
     * session, closed all handles, and published SERVER_DONE in the private page. */
    if (hios_supervisor_transition(&vfs_state, HIOS_SUPERVISOR_RUNNING) != 0 ||
        hios_supervisor_runtime_transition(supervisor_request_endpoint,
            supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
            service_generation, HIOS_SUPERVISOR_STATE_RUNNING) != 0) {
        puts("HIOS_VFS_SERVICE_ERROR supervisor_running_transition");
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    for (size_t instance = 0u; instance < 2u; ++instance) {
        if (hios_pm_manager_transition(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                HIOS_PM_PROCESS_STOPPING, 0) != HIOS_PM_OK) {
            puts("HIOS_PM_VFS_ERROR stopping_transition");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    /* The clients have reported completion and no longer need their VFS
     * mappings. Quiesce both exact TCBs before granting the VFS revoke. */
    const seL4_Error server_quiesce = seL4_TCB_Suspend(server_tcb);
    const seL4_Error client_quiesce = seL4_TCB_Suspend(client_tcb);
    if (server_quiesce != seL4_NoError ||
        client_quiesce != seL4_NoError) {
        printf("HIOS_VFS_SERVICE_ERROR client_quiesce server=%u client=%u\n",
               (unsigned)server_quiesce, (unsigned)client_quiesce);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    for (size_t instance = 0u; instance < 2u; ++instance) {
        if (hios_pm_manager_transition(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                HIOS_PM_PROCESS_QUIESCED, 0) != HIOS_PM_OK ||
            hios_pm_vfs_binding_confirm_quiesced(
                &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                HIOS_PM_VFS_BINDING_OK) {
            puts("HIOS_PM_VFS_ERROR quiescence_not_committed");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    puts("HIOS_PM_VFS_QUIESCED instances=2 kernel_suspend=1 binding_quiesced=1");
#if HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED
    if (expect_private_fault && block_grant == NULL) {
        puts("HIOS_VFS_SERVICE_CRASH_INJECTION_BEGIN clients_quiesced=1 active_sessions=2 backend_service=0");
        for (size_t instance = 0u; instance < 2u; ++instance) {
            vfs_restart_previous_badges[instance] = vfs_restart_last_badges[instance];
            vfs_restart_previous_sessions[instance] = vfs_restart_last_sessions[instance];
            vfs_restart_previous_pages[instance] = vfs_restart_last_pages[instance];
        }
        vfs_restart_previous_incarnation = vfs_pm_incarnation;
        vfs_restart_previous_valid = true;
        seL4_Send(vfs_endpoint, seL4_MessageInfo_new(
            HIOS_VFS_RPC_ENDPOINT_ROOT_STOP_LABEL, 0u, 0u, 0u));
        bool vfs_fault_received = false;
        for (unsigned poll = 0u; poll < 100000u; ++poll) {
            seL4_Word fault_badge = 0u;
            const seL4_MessageInfo_t fault_info =
                seL4_NBRecv(monitor_endpoint, &fault_badge);
            if (fault_badge == 0u) {
                seL4_Yield();
                continue;
            }
            const seL4_Word fault_ip = seL4_GetMR(0u);
            const seL4_Word fault_address = seL4_GetMR(1u);
            const seL4_Word prefetch = seL4_GetMR(2u);
            if (fault_badge != HIOS_VFS_SERVICE_FAULT_BADGE ||
                !seL4_isVMFault_tag(fault_info) ||
                fault_address != (seL4_Word)0x00500000u ||
                prefetch != 0u ||
                !child_elf_instruction_pointer_is_rx(
                    hios_child_payload_elf_start,
                    (size_t)(hios_child_payload_elf_end -
                             hios_child_payload_elf_start),
                    fault_ip)) {
                puts("HIOS_VFS_SERVICE_CRASH_ERROR unexpected_fault_event");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
            printf("HIOS_VFS_SERVICE_CRASH_EVENT_PASS fault_badge=0x%" PRIxPTR
                   " fault_ip_rx=1 fault_address=0x%" PRIxPTR
                   " clients_quiesced=1 active_sessions=2 backend_service=0\n",
                   (uintptr_t)fault_badge, (uintptr_t)fault_address);
            vfs_fault_received = true;
            break;
        }
        if (!vfs_fault_received) {
            puts("HIOS_VFS_SERVICE_CRASH_ERROR fault_event_timeout");
            HIOS_SERVICE_FAIL_CLEANUP();
        }

        if (hios_supervisor_transition(&vfs_state, HIOS_SUPERVISOR_FAULTED) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
                service_generation, HIOS_SUPERVISOR_STATE_FAULTED) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
                service_generation, HIOS_SUPERVISOR_EVENT_FAULTED,
                HIOS_SUPERVISOR_STATE_FAULTED, NULL) != 0 ||
            hios_supervisor_transition(server_state, HIOS_SUPERVISOR_STOPPING) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
                server_state->generation, HIOS_SUPERVISOR_STATE_STOPPING) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
                server_state->generation, HIOS_SUPERVISOR_EVENT_STOPPING,
                HIOS_SUPERVISOR_STATE_STOPPING, NULL) != 0 ||
            hios_supervisor_transition(client_state, HIOS_SUPERVISOR_STOPPING) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
                client_state->generation, HIOS_SUPERVISOR_STATE_STOPPING) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
                client_state->generation, HIOS_SUPERVISOR_EVENT_STOPPING,
                HIOS_SUPERVISOR_STATE_STOPPING, NULL) != 0 ||
            hios_supervisor_transition(&vfs_state, HIOS_SUPERVISOR_STOPPING) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
                service_generation, HIOS_SUPERVISOR_STATE_STOPPING) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
                service_generation, HIOS_SUPERVISOR_EVENT_STOPPING,
                HIOS_SUPERVISOR_STATE_STOPPING, NULL) != 0) {
            puts("HIOS_VFS_SERVICE_CRASH_ERROR supervisor_fault_retirement");
            HIOS_SERVICE_FAIL_CLEANUP();
        }

        puts("HIOS_VFS_SERVICE_CRASH_FAIL_CLOSED_BEGIN vfs_tcb=1 fs_backend_tcb=0 block_tcb=0 clients=2");
        fail_closed_service_cleanup(&vfs, &client, &server, &fs, block_context,
                                    endpoint_source_slot, control_source.cap);

        if (hios_supervisor_transition(server_state, HIOS_SUPERVISOR_STOPPED) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
                server_state->generation, HIOS_SUPERVISOR_STATE_STOPPED) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
                server_state->generation, HIOS_SUPERVISOR_EVENT_STOPPED,
                HIOS_SUPERVISOR_STATE_STOPPED, NULL) != 0 ||
            hios_supervisor_runtime_unregister(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_SERVER_ID,
                server_state->generation) != 0 ||
            hios_supervisor_transition(client_state, HIOS_SUPERVISOR_STOPPED) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
                client_state->generation, HIOS_SUPERVISOR_STATE_STOPPED) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
                client_state->generation, HIOS_SUPERVISOR_EVENT_STOPPED,
                HIOS_SUPERVISOR_STATE_STOPPED, NULL) != 0 ||
            hios_supervisor_runtime_unregister(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_CLIENT_ID,
                client_state->generation) != 0 ||
            hios_supervisor_transition(&vfs_state, HIOS_SUPERVISOR_STOPPED) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
                service_generation, HIOS_SUPERVISOR_STATE_STOPPED) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
                service_generation, HIOS_SUPERVISOR_EVENT_STOPPED,
                HIOS_SUPERVISOR_STATE_STOPPED, NULL) != 0 ||
            hios_supervisor_runtime_unregister(supervisor_request_endpoint,
                supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
                service_generation) != 0) {
            puts("HIOS_VFS_SERVICE_CRASH_ERROR supervisor_unregister_after_cleanup");
            return -1;
        }

        for (size_t instance = 0u; instance < 2u; ++instance) {
            if (hios_pm_vfs_binding_confirm_service_dead(
                    &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                    HIOS_PM_VFS_BINDING_OK ||
                hios_pm_vfs_binding_confirm_endpoint_revoked(
                    &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                    HIOS_PM_VFS_BINDING_OK ||
                hios_pm_vfs_binding_confirm_page_unmapped(
                    &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                    HIOS_PM_VFS_BINDING_OK ||
                hios_pm_vfs_binding_release(
                    &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                    HIOS_PM_VFS_BINDING_OK ||
                hios_pm_manager_transition(&vfs_pm_manager,
                    vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                    HIOS_PM_PROCESS_REVOKED, 0) != HIOS_PM_OK) {
                puts("HIOS_PM_VFS_ERROR service_death_binding_retirement");
                return -1;
            }
            hios_pm_process_record_t process = {0};
            if (hios_pm_manager_query(&vfs_pm_manager,
                    vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                    &process) != HIOS_PM_OK) {
                puts("HIOS_PM_VFS_ERROR service_death_resource_query");
                return -1;
            }
            for (size_t kind = 0u; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
                if (process.resource_used[kind] == 0u) continue;
                if (hios_pm_manager_release_resource(&vfs_pm_manager,
                        vfs_pm_instance_ids[instance],
                        vfs_pm_generations[instance], kind,
                        process.resource_used[kind]) != HIOS_PM_OK) {
                    puts("HIOS_PM_VFS_ERROR service_death_resource_release");
                    return -1;
                }
            }
            if (hios_pm_manager_transition(&vfs_pm_manager,
                    vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                    HIOS_PM_PROCESS_RECLAIMED, 0) != HIOS_PM_OK) {
                puts("HIOS_PM_VFS_ERROR service_death_process_reclaim");
                return -1;
            }
        }
        uint64_t restarted_incarnation = 0u;
        if (hios_pm_vfs_binding_advance_incarnation(
                &vfs_pm_bindings, vfs_pm_incarnation,
                &restarted_incarnation) != HIOS_PM_VFS_BINDING_OK ||
            restarted_incarnation != vfs_pm_incarnation + 1u) {
            puts("HIOS_PM_VFS_ERROR service_death_incarnation_advance");
            return -1;
        }
        printf("HIOS_PM_VFS_SERVICE_DEATH_FENCE_RUNTIME_PASS bindings=2 old_incarnation=%" PRIu64
               " new_incarnation=%" PRIu64
               " service_dead=1 endpoint_descendants=0 pages_unmapped=1 resources_reclaimed=1\n",
               vfs_pm_incarnation, restarted_incarnation);

        if (service_generation == (seL4_Word)-1) {
            puts("HIOS_VFS_SERVICE_CRASH_ERROR generation_exhausted");
            return -1;
        }
        const seL4_Word restarted_generation = service_generation + 1u;
        printf("HIOS_VFS_LIVE_RESTART_BEGIN old_generation=%" PRIuPTR
               " new_generation=%" PRIuPTR " old_incarnation=%" PRIu64
               " new_incarnation=%" PRIu64 "\n",
               (uintptr_t)service_generation, (uintptr_t)restarted_generation,
               vfs_pm_incarnation, restarted_incarnation);
        if (run_two_service_ipc_experiment(
                bootinfo, endpoint_source_slot, cnode_source_slot,
                tcb_source_slot, frame_source_slot,
                supervisor_request_endpoint, supervisor_reply_endpoint,
                restarted_generation, false, server_state, client_state,
                NULL, NULL) != 0 ||
            server_state->state != HIOS_SUPERVISOR_STOPPED ||
            client_state->state != HIOS_SUPERVISOR_STOPPED ||
            server_state->generation != restarted_generation ||
            client_state->generation != restarted_generation) {
            puts("HIOS_VFS_SERVICE_CRASH_ERROR replacement_service_start");
            return -1;
        }
        printf("HIOS_VFS_LIVE_RESTART_PASS old_incarnation=%" PRIu64
               " new_incarnation=%" PRIu64 " generation=%" PRIuPTR
               " clients=2 fresh_sessions=1\n",
               vfs_pm_incarnation, restarted_incarnation,
               (uintptr_t)restarted_generation);
        return 0;
    }
#endif

    if (hios_vfs_root_revoke(
            vfs_endpoint, vfs_client_badges[0],
            vfs_client_sessions[0]) != 0 ||
        hios_vfs_root_revoke(
            vfs_endpoint, vfs_client_badges[1],
            vfs_client_sessions[1]) != 0 ||
        hios_vfs_root_stop(vfs_endpoint) != 0) {
        puts("HIOS_VFS_SERVICE_ERROR root_revoke_or_stop_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    for (size_t instance = 0u; instance < 2u; ++instance) {
        if (hios_pm_vfs_binding_confirm_session_revoked(
                &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                HIOS_PM_VFS_BINDING_OK) {
            puts("HIOS_PM_VFS_ERROR session_revoke_not_committed");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    puts("HIOS_PM_VFS_SESSIONS_REVOKED instances=2 server_acknowledged=1");
    puts("HIOS_VFS_ROOT_REVOKE_PASS clients=2 tcb_quiesced=1 handles_closed=1 sessions_revoked=1 namespace_unmounted=1");

    /* The File Manager child TCBs are already suspended and the VFS server
     * has acknowledged exact-session revocation. Only now remove the root
     * mailbox alias, so no live child can retain access to a page being
     * retired or reused. */
    if (!file_manager_shared_page_mapped ||
        service_unmap_frame_now(&server, shared_owner,
            file_manager_shared_page_token,
            "file_manager_live_command_page") != 0) {
        puts("HIOS_FILE_MANAGER_ERROR command_page_unmap");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    file_manager_shared_page_mapped = false;
    printf("HIOS_FILE_MANAGER_COMMAND_PAGE_UNMAPPED after_quiesce=1 session_revoked=1 timed_out=%u\n",
           file_manager_command_timed_out ? 1u : 0u);

    puts("HIOS_VFS_RPC_ISOLATED_PASS server_tcb=1 server_cspace=1 server_vspace=1 receive_only_endpoint=1 private_client_page=1 stat=1 open=1 read=1 close=1 read_only_session=1 mutation_denied=1 replay_rejected=1 session_revoked=1 unmounted=1");
    puts("HIOS_VFS_MULTI_CLIENT_PASS clients=2 distinct_badges=1 distinct_pages=1 peer_session_denied=1 replay_rejected=1 session_revoked=1 unmounted=1");
    puts("HIOS_VFS_RPC_ENDPOINT_TESTS_PASSED kernel_badge=1 stat=1 open=1 read=1 close=1 create_denied=1 replay_rejected=1");
    printf("HIOS_VFS_SERVICE_REGISTRY_PASS id=4 generation=%lu state=running\n", (unsigned long)service_generation);

    printf("HIOS_SUPERVISOR_EVENT_STREAM_READY endpoint=shared service_events=%" PRIuPTR
           " fault_events=%" PRIuPTR " badge_routing=1\n",
           (uintptr_t)service_events, (uintptr_t)fault_events);
    if (!expect_private_fault) {
        printf("HIOS_SERVICE_PRIVATE_FAULT_SKIPPED generation=%" PRIuPTR "\n",
               (uintptr_t)service_generation);
    }

    if (expect_private_fault && !file_manager_command_timed_out) {
        /*
         * Both VFS clients were suspended above so their exact sessions could
         * be revoked safely. The generation-1 server is also the recovery
         * peer for the replacement client; resume it now that VFS has
         * acknowledged revoke/unmount, before the replacement sends its ping.
         */
        const seL4_Error recovery_server_resume = seL4_TCB_Resume(server_tcb);
        if (recovery_server_resume != seL4_NoError) {
            printf("HIOS_SUPERVISOR_ERROR recovery_server_resume result=%u\n",
                   (unsigned)recovery_server_resume);
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        server.tcb_running = true;
        puts("HIOS_SUPERVISOR_SERVER_RESUMED_FOR_RECOVERY endpoint=preserved vfs_session=revoked");

        /* Stop and revoke only the failed client. The generation-1 server stays
         * RUNNING and blocked on its existing request endpoint. */
        if (hios_supervisor_runtime_transition(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
                HIOS_SUPERVISOR_STATE_STOPPING) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
                HIOS_SUPERVISOR_EVENT_STOPPING, HIOS_SUPERVISOR_STATE_STOPPING, NULL) != 0 ||
            hios_supervisor_transition(client_state, HIOS_SUPERVISOR_STOPPING) != 0) {
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        if (cleanup_service_vspace_with_retries(&client) != 0) {
            puts("HIOS_SUPERVISOR_ERROR failed_client_teardown rollback_incomplete");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        bool failed_client_caps_gone =
            seL4_DebugCapIdentify(client.cnode_slot) == HIOS_CAP_TAG_NULL &&
            seL4_DebugCapIdentify(client.tcb_slot) == HIOS_CAP_TAG_NULL &&
            seL4_DebugCapIdentify(client_source.cap) == HIOS_CAP_TAG_UNTYPED &&
            client.child_slots_minted_mask == 0;
        for (seL4_Word i = 0; i < client.slot_count; ++i) {
            if (seL4_DebugCapIdentify(client.slots[i]) != HIOS_CAP_TAG_NULL) {
                failed_client_caps_gone = false;
            }
        }
        const bool original_server_retained =
            seL4_DebugCapIdentify(server.cnode_slot) != HIOS_CAP_TAG_NULL &&
            seL4_DebugCapIdentify(server.tcb_slot) != HIOS_CAP_TAG_NULL &&
            seL4_DebugCapIdentify(server.slots[HIOS_SVC_PML4]) != HIOS_CAP_TAG_NULL &&
            seL4_DebugCapIdentify(server.slots[HIOS_SVC_TEXT]) != HIOS_CAP_TAG_NULL &&
            seL4_DebugCapIdentify(server.slots[HIOS_SVC_DATA]) != HIOS_CAP_TAG_NULL &&
            seL4_DebugCapIdentify(server_source.cap) == HIOS_CAP_TAG_UNTYPED &&
            seL4_DebugCapIdentify(control_source.cap) == HIOS_CAP_TAG_UNTYPED &&
            server_state->state == HIOS_SUPERVISOR_RUNNING;
        if (!failed_client_caps_gone || !original_server_retained) {
            printf("HIOS_SUPERVISOR_ERROR client_only_revoke client_gone=%u server_running=%u\n",
                   failed_client_caps_gone ? 1u : 0u,
                   original_server_retained ? 1u : 0u);
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        puts("HIOS_SERVICE_REVOKE_ISOLATION client_source_revoked=1 client_caps_gone=1"
             " server_caps_retained=1 server_still_running=1 control_caps_retained=1");
        if (hios_supervisor_transition(client_state, HIOS_SUPERVISOR_STOPPED) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
                HIOS_SUPERVISOR_STATE_STOPPED) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
                HIOS_SUPERVISOR_EVENT_STOPPED, HIOS_SUPERVISOR_STATE_STOPPED, NULL) != 0 ||
            hios_supervisor_runtime_unregister(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation) != 0) {
            HIOS_SERVICE_FAIL_CLEANUP();
        }

        /* Recreate only the client using the same reclaimed client-owned Untyped. */
        if (hios_resource_account_source(HIOS_RESOURCE_CLIENT_ID, &client_source.descriptor) != 0) {
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        client_state->generation = service_generation + 1;
        client.cnode_slot = client_cnode;
        client.tcb_slot = client_tcb;
        client.role = HIOS_SERVICE_CLIENT_ROLE;
        client.generation = service_generation + 1;
        client.flags = ((seL4_Word)notification_tag << HIOS_SERVICE_NOTIFICATION_TAG_SHIFT) |
                       HIOS_SERVICE_MODE_RECOVERY_CLIENT;
        client.slot_count = HIOS_SERVICE_CLIENT_SLOT_COUNT;
        client.server = false;
        for (seL4_Word i = 0; i < client.slot_count; i++) {
            client.slots[i] = block + HIOS_SERVICE_CLIENT_BASE + i;
        }
        if (service_transaction_begin(&client, client_source.cap) != 0) {
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        if (hios_supervisor_transition(client_state, HIOS_SUPERVISOR_STARTING) != 0 ||
            hios_supervisor_runtime_register(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
                HIOS_SUPERVISOR_EVENT_STARTING, HIOS_SUPERVISOR_STATE_STARTING, NULL) != 0 ||
            retype_service_object_accounted(client_source.cap, seL4_CapTableObject,
                                  HIOS_CHILD_CNODE_RADIX, client_cnode,
                                  "replacement_client_cnode", HIOS_RESOURCE_CLIENT_ID,
                                  HIOS_RESOURCE_CSPACE_SLOTS,
                                  (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX) != 0 ||
            retype_service_object_accounted(client_source.cap, seL4_TCBObject, 0,
                                  client_tcb, "replacement_client_tcb",
                                  HIOS_RESOURCE_CLIENT_ID, HIOS_RESOURCE_TCB, 1) != 0) {
            puts("HIOS_SUPERVISOR_ERROR replacement_client_object_creation");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        const seL4_Error replacement_client_req = seL4_CNode_Mint(
            client_cnode, 1, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, request_endpoint, seL4_WordBits,
            seL4_CanWrite, HIOS_SERVICE_CLIENT_BADGE);
        const seL4_Error replacement_client_reply = seL4_CNode_Mint(
            client_cnode, 2, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, response_endpoint, seL4_WordBits,
            seL4_CanRead, 0);
        const seL4_Error replacement_client_monitor = seL4_CNode_Mint(
            client_cnode, 3, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, monitor_endpoint, seL4_WordBits,
            seL4_CanWrite, HIOS_SERVICE_CLIENT_BADGE);
        const seL4_Error replacement_client_fault = seL4_CNode_Mint(
            client_cnode, 4, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, fault_endpoint_slot, seL4_WordBits,
            fault_rights, HIOS_SERVICE_CLIENT_BADGE);
        const seL4_Error replacement_client_notification = seL4_CNode_Mint(
            client_cnode, 5, HIOS_CHILD_CNODE_RADIX,
            seL4_CapInitThreadCNode, notification_slot, seL4_WordBits,
            seL4_CanWrite, HIOS_SERVICE_NOTIFICATION_CLIENT_BADGE);
        const seL4_Error replacement_mints[5] = {
            replacement_client_req, replacement_client_reply,
            replacement_client_monitor, replacement_client_fault,
            replacement_client_notification
        };
        for (size_t i = 0; i < 5; ++i) {
            if (replacement_mints[i] == seL4_NoError) {
                client.child_slots_minted_mask |= (uint8_t)(1u << i);
            }
        }
        if (replacement_client_req != seL4_NoError ||
            replacement_client_reply != seL4_NoError ||
            replacement_client_monitor != seL4_NoError ||
            replacement_client_fault != seL4_NoError ||
            replacement_client_notification != seL4_NoError ||
            service_zero_parent_staging_frame(&client, shared_owner,
                HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0 ||
            prepare_service_vspace(client_source.cap, shared_owner, &client) != 0) {
            printf("HIOS_SUPERVISOR_ERROR replacement_client_setup req=%u reply=%u monitor=%u fault=%u notification=%u\n",
                   (unsigned)replacement_client_req, (unsigned)replacement_client_reply,
                   (unsigned)replacement_client_monitor, (unsigned)replacement_client_fault,
                   (unsigned)replacement_client_notification);
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        const seL4_Error replacement_client_resume = seL4_TCB_Resume(client_tcb);
        if (replacement_client_resume != seL4_NoError) {
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        client.tcb_running = true;
        if (hios_supervisor_transition(client_state, HIOS_SUPERVISOR_RUNNING) != 0 ||
            hios_supervisor_runtime_transition(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
                HIOS_SUPERVISOR_STATE_RUNNING) != 0 ||
            hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
                HIOS_SUPERVISOR_EVENT_RUNNING, HIOS_SUPERVISOR_STATE_RUNNING, NULL) != 0) {
            printf("HIOS_SUPERVISOR_ERROR replacement_client_resume result=%u\n",
                   (unsigned)replacement_client_resume);
            HIOS_SERVICE_FAIL_CLEANUP();
        }

        seL4_Word recovery_seen_roles = 0;
        for (seL4_Word i = 0; i < 2; ++i) {
            seL4_Word badge = 0, role = 0, generation = 0, status = 0, processed = 0;
            const seL4_MessageInfo_t info = seL4_RecvWithMRs(
                monitor_endpoint, &badge, &role, &generation, &status, &processed);
            printf("HIOS_SERVICE_RECOVERY_MONITOR label=0x%" PRIxPTR " badge=0x%" PRIxPTR
                   " role=%" PRIuPTR " generation=%" PRIuPTR
                   " status=%" PRIuPTR " processed=%" PRIuPTR "\n",
                   (uintptr_t)seL4_MessageInfo_get_label(info), (uintptr_t)badge,
                   (uintptr_t)role, (uintptr_t)generation,
                   (uintptr_t)status, (uintptr_t)processed);
            const seL4_Word expected_badge =
                role == HIOS_SERVICE_SERVER_ROLE ? HIOS_SERVICE_SERVER_BADGE :
                role == HIOS_SERVICE_CLIENT_ROLE ? HIOS_SERVICE_CLIENT_BADGE : 0;
            const seL4_Word expected_generation =
                role == HIOS_SERVICE_SERVER_ROLE ? service_generation :
                role == HIOS_SERVICE_CLIENT_ROLE ? service_generation + 1 : 0;
            const seL4_Word expected_status =
                role == HIOS_SERVICE_SERVER_ROLE ? HIOS_SERVICE_STATUS_RECOVERY_ACCEPTED :
                role == HIOS_SERVICE_CLIENT_ROLE ? HIOS_SERVICE_STATUS_OK : (seL4_Word)-1;
            const seL4_Word expected_processed =
                role == HIOS_SERVICE_SERVER_ROLE ? 5 :
                role == HIOS_SERVICE_CLIENT_ROLE ? 1 : 0;
            if (seL4_MessageInfo_get_label(info) != HIOS_SERVICE_STATUS_LABEL ||
                seL4_MessageInfo_get_length(info) != 4 ||
                seL4_MessageInfo_get_extraCaps(info) != 0 ||
                badge != expected_badge || generation != expected_generation ||
                status != expected_status || processed != expected_processed ||
                (role != HIOS_SERVICE_SERVER_ROLE && role != HIOS_SERVICE_CLIENT_ROLE)) {
                puts("HIOS_SUPERVISOR_ERROR replacement_recovery_monitor_invalid");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
            const seL4_Word role_bit =
                role == HIOS_SERVICE_SERVER_ROLE ? 1 : 2;
            if ((recovery_seen_roles & role_bit) != 0) {
                puts("HIOS_SUPERVISOR_ERROR duplicate_recovery_monitor_status");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
            recovery_seen_roles |= role_bit;
        }
        if (recovery_seen_roles != 3 ||
            server_state->generation != service_generation ||
            server_state->state != HIOS_SUPERVISOR_RUNNING ||
            client_state->generation != service_generation + 1 ||
            client_state->state != HIOS_SUPERVISOR_RUNNING) {
            puts("HIOS_SUPERVISOR_ERROR independent_client_restart_state_invalid");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        printf("HIOS_INDEPENDENT_CLIENT_RESTART_READY old_client_generation=%" PRIuPTR
               " new_client_generation=%" PRIuPTR " server_generation=%" PRIuPTR
               " client_only_revoke=1 server_kept_running=1 recovery_ping=1\n",
               (uintptr_t)service_generation, (uintptr_t)(service_generation + 1),
               (uintptr_t)service_generation);
    }

    if (hios_supervisor_runtime_transition(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_SERVER_ID, server_state->generation,
            HIOS_SUPERVISOR_STATE_STOPPING) != 0 ||
        hios_supervisor_runtime_transition(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
            HIOS_SUPERVISOR_STATE_STOPPING) != 0 ||
        hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_SERVER_ID, server_state->generation,
            HIOS_SUPERVISOR_EVENT_STOPPING, HIOS_SUPERVISOR_STATE_STOPPING, NULL) != 0 ||
        hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
            HIOS_SUPERVISOR_EVENT_STOPPING, HIOS_SUPERVISOR_STATE_STOPPING, NULL) != 0 ||
        hios_supervisor_transition(server_state, HIOS_SUPERVISOR_STOPPING) != 0 ||
        hios_supervisor_transition(client_state, HIOS_SUPERVISOR_STOPPING) != 0) {
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    if (hios_supervisor_transition(&vfs_state, HIOS_SUPERVISOR_STOPPING) != 0 ||
        hios_supervisor_runtime_transition(supervisor_request_endpoint,
            supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
            service_generation, HIOS_SUPERVISOR_STATE_STOPPING) != 0) {
        puts("HIOS_VFS_SERVICE_ERROR supervisor_stopping_transition");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    if (block_grant != NULL &&
        (hios_supervisor_transition(&fs_state, HIOS_SUPERVISOR_STOPPING) != 0 ||
         hios_supervisor_runtime_transition(supervisor_request_endpoint,
             supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
             service_generation, HIOS_SUPERVISOR_STATE_STOPPING) != 0 ||
         hios_supervisor_publish_event(supervisor_request_endpoint,
             supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
             service_generation, HIOS_SUPERVISOR_EVENT_STOPPING,
             HIOS_SUPERVISOR_STATE_STOPPING, NULL) != 0)) {
        puts("HIOS_FS_SERVICE_ERROR supervisor_stopping_transition");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    if (cleanup_service_vspace_with_retries(&client) != 0 ||
        cleanup_service_vspace_with_retries(&server) != 0 ||
        cleanup_service_vspace_with_retries(&vfs) != 0 ||
        (block_grant != NULL &&
         cleanup_service_vspace_with_retries(&fs) != 0)) {
        puts("HIOS_SERVICE_ERROR service_vspace_cleanup_failed");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    for (size_t instance = 0u; instance < 2u; ++instance) {
        if (hios_pm_vfs_binding_confirm_endpoint_revoked(
                &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                HIOS_PM_VFS_BINDING_OK ||
            hios_pm_vfs_binding_confirm_page_unmapped(
                &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                HIOS_PM_VFS_BINDING_OK ||
            hios_pm_vfs_binding_release(
                &vfs_pm_bindings, vfs_pm_binding_handles[instance]) !=
                HIOS_PM_VFS_BINDING_OK ||
            hios_pm_manager_transition(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                HIOS_PM_PROCESS_REVOKED, 0) != HIOS_PM_OK) {
            puts("HIOS_PM_VFS_ERROR teardown_order_not_committed");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        hios_pm_process_record_t process;
        if (hios_pm_manager_query(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                &process) != HIOS_PM_OK) {
            puts("HIOS_PM_VFS_ERROR final_record_query");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
        for (size_t kind = 0u; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
            if (process.resource_used[kind] == 0u) continue;
            if (hios_pm_manager_release_resource(&vfs_pm_manager,
                    vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                    kind, process.resource_used[kind]) != HIOS_PM_OK) {
                puts("HIOS_PM_VFS_ERROR resource_release_after_revoke");
                HIOS_SERVICE_FAIL_CLEANUP();
            }
        }
        if (hios_pm_manager_transition(&vfs_pm_manager,
                vfs_pm_instance_ids[instance], vfs_pm_generations[instance],
                HIOS_PM_PROCESS_RECLAIMED, 0) != HIOS_PM_OK) {
            puts("HIOS_PM_VFS_ERROR process_reclaim_not_committed");
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    puts("HIOS_PM_VFS_RECLAIMED instances=2 ordered_teardown=1");
    if (require_cap_tag(client_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "client_source_after_final_revoke") != 0 ||
        require_cap_tag(server_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "server_source_after_final_revoke") != 0 ||
        require_cap_tag(vfs_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "vfs_source_after_final_revoke") != 0 ||
        (block_grant != NULL &&
         require_cap_tag(fs_source.cap, HIOS_CAP_TAG_UNTYPED,
                         "fs_source_after_final_revoke") != 0)) {
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    printf("HIOS_SERVICE_CLIENT_POOL_FINAL_REVOKE generation=%" PRIuPTR " descendants=0\n",
           (uintptr_t)client_state->generation);
    printf("HIOS_SERVICE_SERVER_POOL_FINAL_REVOKE generation=%" PRIuPTR " descendants=0\n",
           (uintptr_t)server_state->generation);
    puts("HIOS_VFS_SERVICE_REVOKED tcb_deleted=1 cspace_deleted=1 vspace_unmapped=1 endpoint_revoked=1 source_untyped_restored=1");
    if (hios_supervisor_transition(server_state, HIOS_SUPERVISOR_STOPPED) != 0 ||
        hios_supervisor_transition(client_state, HIOS_SUPERVISOR_STOPPED) != 0 ||
        hios_supervisor_transition(&vfs_state, HIOS_SUPERVISOR_STOPPED) != 0 ||
        (block_grant != NULL &&
         hios_supervisor_transition(&fs_state, HIOS_SUPERVISOR_STOPPED) != 0)) {
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    const seL4_Error delete_shared_owner =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, shared_owner, seL4_WordBits);
    const seL4_Error delete_request =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, request_endpoint, seL4_WordBits);
    const seL4_Error delete_response =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, response_endpoint, seL4_WordBits);
    const seL4_Error delete_event_endpoint =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, monitor_endpoint, seL4_WordBits);
    const seL4_Error delete_notification =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, notification_slot, seL4_WordBits);
    const seL4_Error delete_vfs_endpoint =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, vfs_endpoint, seL4_WordBits);
    if (delete_shared_owner != seL4_NoError ||
        delete_request != seL4_NoError ||
        delete_response != seL4_NoError ||
        delete_event_endpoint != seL4_NoError ||
        delete_notification != seL4_NoError ||
        delete_vfs_endpoint != seL4_NoError) {
        printf("HIOS_SERVICE_ERROR delete_control_objects owner=%u request=%u response=%u event=%u notification=%u vfs_endpoint=%u\n",
               (unsigned)delete_shared_owner, (unsigned)delete_request,
               (unsigned)delete_response, (unsigned)delete_event_endpoint,
               (unsigned)delete_notification, (unsigned)delete_vfs_endpoint);
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    if (hios_supervisor_runtime_transition(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_SERVER_ID, server_state->generation,
            HIOS_SUPERVISOR_STATE_STOPPED) != 0 ||
        hios_supervisor_runtime_transition(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
            HIOS_SUPERVISOR_STATE_STOPPED) != 0 ||
        hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_SERVER_ID, server_state->generation,
            HIOS_SUPERVISOR_EVENT_STOPPED, HIOS_SUPERVISOR_STATE_STOPPED, NULL) != 0 ||
        hios_supervisor_publish_event(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation,
            HIOS_SUPERVISOR_EVENT_STOPPED, HIOS_SUPERVISOR_STATE_STOPPED, NULL) != 0 ||
        hios_supervisor_runtime_unregister(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_SERVER_ID, server_state->generation) != 0 ||
        hios_supervisor_runtime_unregister(supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_CLIENT_ID, client_state->generation) != 0 ||
        hios_supervisor_runtime_transition(supervisor_request_endpoint,
            supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
            service_generation, HIOS_SUPERVISOR_STATE_STOPPED) != 0 ||
        hios_supervisor_runtime_unregister(supervisor_request_endpoint,
            supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_VFS_ID,
            service_generation) != 0 ||
        (block_grant != NULL &&
         (hios_supervisor_runtime_transition(supervisor_request_endpoint,
              supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
              service_generation, HIOS_SUPERVISOR_STATE_STOPPED) != 0 ||
          hios_supervisor_publish_event(supervisor_request_endpoint,
              supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
              service_generation, HIOS_SUPERVISOR_EVENT_STOPPED,
              HIOS_SUPERVISOR_STATE_STOPPED, NULL) != 0 ||
          hios_supervisor_runtime_unregister(supervisor_request_endpoint,
              supervisor_reply_endpoint, HIOS_SUPERVISOR_SERVICE_FS_ID,
              service_generation) != 0))) {
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    if (seL4_DebugCapIdentify(stale_handle_slot) == HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(request_endpoint) != HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(control_source.cap) != HIOS_CAP_TAG_UNTYPED) {
        puts("HIOS_SUPERVISOR_ERROR control_domain_changed_by_server_revoke");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    const seL4_Error revoke_control_source = seL4_CNode_Revoke(
        seL4_CapInitThreadCNode, control_source.cap, seL4_WordBits);
    if (revoke_control_source != seL4_NoError ||
        seL4_DebugCapIdentify(stale_handle_slot) != HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(control_source.cap) != HIOS_CAP_TAG_UNTYPED) {
        printf("HIOS_SUPERVISOR_ERROR control_source_revoke result=%u\n",
               (unsigned)revoke_control_source);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    /*
     * Verify the complete root-side service slot block, but do not emit one
     * serial line per empty slot. On UEFI/OVMF the 1,137-line audit can consume
     * the boot acceptance deadline before the final GOP readback checkpoint.
     * Keep the exhaustive kernel-capability check and report only a mismatch.
     */
    for (seL4_Word i = 0; i < HIOS_SERVICE_SLOT_BLOCK; i++) {
        const seL4_Uint32 actual = seL4_DebugCapIdentify(block + i);
        if (actual != HIOS_CAP_TAG_NULL) {
            printf("HIOS_CAP_TAG label=service_slot_after_cleanup"
                   " slot=%" PRIuPTR " expected=%" PRIu32 " actual=%" PRIu32 "\n",
                   (uintptr_t)(block + i), (uint32_t)HIOS_CAP_TAG_NULL,
                   (uint32_t)actual);
            puts("HIOS_SERVICE_ERROR root_slot_leaked");
            fflush(stdout);
            HIOS_SERVICE_FAIL_CLEANUP();
        }
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE root_slots_verified");
    fflush(stdout);
    puts("HIOS_SERVICE_CLEANUP_STAGE retained_sources_begin");
    fflush(stdout);
    if (require_cap_tag(client_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "client_source_retained_after_revoke") != 0) {
        puts("HIOS_SERVICE_CLEANUP_ERROR client_source_not_retained");
        fflush(stdout);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    if (require_cap_tag(server_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "server_source_retained_after_revoke") != 0) {
        puts("HIOS_SERVICE_CLEANUP_ERROR server_source_not_retained");
        fflush(stdout);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    if (require_cap_tag(vfs_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "vfs_source_retained_after_revoke") != 0) {
        puts("HIOS_SERVICE_CLEANUP_ERROR vfs_source_not_retained");
        fflush(stdout);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    if (require_cap_tag(control_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "control_source_retained_after_revoke") != 0) {
        puts("HIOS_SERVICE_CLEANUP_ERROR control_source_not_retained");
        fflush(stdout);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    puts("HIOS_SERVICE_CLEANUP_STAGE retained_sources_verified");
    fflush(stdout);
    puts("HIOS_CONTROL_POOL_RELEASE_BEGIN");
    fflush(stdout);
    if (hios_resource_release_service_after_revoke(
            HIOS_RESOURCE_CONTROL_POOL_ID) != 0) {
        puts("HIOS_CONTROL_POOL_RELEASE_ERROR");
        fflush(stdout);
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    puts("HIOS_CONTROL_POOL_RELEASE_PASS");
    fflush(stdout);
    if (hios_resource_verify_control_pool_released() != 0) {
        puts("HIOS_SUPERVISOR_ERROR control_pool_ledger_verification_failed");
        fflush(stdout);
        HIOS_SERVICE_FAIL_CLEANUP();
    }

    printf("HIOS_SERVICE_GENERATION_READY generation=%" PRIuPTR
           " expected_private_fault=%u stale_cap_revoked=1\n",
           (uintptr_t)service_generation, expect_private_fault ? 1u : 0u);
    uint64_t next_vfs_incarnation = 0u;
    if (hios_pm_vfs_binding_advance_incarnation(
            &vfs_pm_bindings, vfs_pm_incarnation,
            &next_vfs_incarnation) != HIOS_PM_VFS_BINDING_OK ||
        next_vfs_incarnation != vfs_pm_incarnation + 1u) {
        puts("HIOS_PM_VFS_ERROR normal_shutdown_incarnation_advance");
        HIOS_SERVICE_FAIL_CLEANUP();
    }
    printf("HIOS_PM_VFS_INCARNATION_ADVANCED old=%" PRIu64
           " new=%" PRIu64 " bindings_retired=2 tcb_deleted=1 endpoints_revoked=1 pages_unmapped=1\n",
           vfs_pm_incarnation, next_vfs_incarnation);
    puts("HIOS_SERVICE_SOURCE_DOMAINS server=1 client=1 vfs=1 control=1 physical_nonoverlap=1");
    puts("HIOS_SERVICE_SOURCE_CLEANUP server=1 client=1 vfs=1 control=1 all_root_slots_null=1");
    printf("HIOS_TWO_SERVICE_IPC_READY services=2 separate_cspaces=1 separate_vspaces=1"
           " requests=4 invalid_operation=1 stale_generation=1 shared_frame=1"
           " notification=1 separate_untyped_sources=1 selective_revoke=1"
           " recovery_ping=%u independent_client_restart=%u peer_private_fault=1 cleanup=1\n",
           file_manager_command_timed_out ? 0u : 1u,
           file_manager_command_timed_out ? 0u : 1u);
    if (file_manager_command_timed_out) {
        puts("HIOS_FILE_MANAGER_TIMEOUT_RECOVERY_PASS"
             " tcb_quiesced=1 sessions_revoked=1 mailbox_unmapped=1 resources_reclaimed=1");
        return -1;
    }
    return 0;
}

#undef HIOS_SERVICE_FAIL_CLEANUP

static void hios_display_memory_barrier(void)
{
    __asm__ volatile("mfence" ::: "memory");
}

static int hios_display_wait_for_notification(
    seL4_CPtr response_notification,
    volatile hios_display_ipc_area_t *area,
    seL4_Word expected_sequence,
    seL4_Word generation)
{
    if (response_notification == (seL4_CPtr)-1 || area == NULL || generation == 0)
        return -1;
    if (hios_supervisor_set_root_priority(HIOS_CHILD_PRIORITY) != 0)
        return -1;

    const uint64_t started = hios_supervisor_read_tsc(NULL);
    int received = -1;
    bool timed_out = true;
    for (uint64_t polls = 0; polls < HIOS_SUPERVISOR_IPC_MAX_POLLS; ++polls) {
        seL4_Word badge = 0;
        (void)seL4_NBRecv(response_notification, &badge);
        if (badge != 0) {
            hios_display_memory_barrier();
            if (badge == HIOS_DISPLAY_NOTIFICATION_BADGE &&
                (expected_sequence == 0
                    ? area->ready_generation == generation
                    : area->response_sequence == expected_sequence &&
                      area->response_generation == generation)) {
                received = 0;
            }
            timed_out = false;
            break;
        }
        if (hios_supervisor_read_tsc(NULL) - started >=
            HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS) {
            break;
        }
        seL4_Yield();
    }

    if (received == 0) return 0;
    return timed_out ? -2 : -1;
}

static int hios_display_command(
    seL4_CPtr response_notification,
    volatile hios_display_ipc_area_t *area,
    seL4_Word generation,
    seL4_Word sequence,
    seL4_Word request_generation,
    seL4_Word opcode,
    seL4_Word value,
    seL4_Word expected_status,
    seL4_Word expected_value)
{
    if (area == NULL || sequence == 0 || generation == 0)
        return -1;
    area->request_generation = request_generation;
    area->request_opcode = opcode;
    area->request_value = value;
    hios_display_memory_barrier();
    area->request_sequence = sequence;
    hios_display_memory_barrier();
    if (hios_display_wait_for_notification(
            response_notification, area, sequence, generation) != 0) {
        printf("HIOS_DISPLAY_ERROR bounded_ipc_timeout sequence=%" PRIuPTR "\n",
               (uintptr_t)sequence);
        return -1;
    }
    if (area->response_sequence != sequence ||
        area->response_generation != generation ||
        area->response_status != expected_status ||
        area->response_value != expected_value) {
        printf("HIOS_DISPLAY_ERROR response_mismatch sequence=%" PRIuPTR
               " status=%" PRIu64 " expected_status=%" PRIuPTR
               " value=0x%" PRIx64 " expected_value=0x%" PRIxPTR "\n",
               (uintptr_t)sequence, area->response_status,
               (uintptr_t)expected_status, area->response_value,
               (uintptr_t)expected_value);
        return -1;
    }
    return 0;
}

static int run_display_service_tcb_experiment(
    const seL4_BootInfo *bootinfo,
    seL4_CPtr supervisor_request_endpoint,
    seL4_CPtr supervisor_reply_endpoint)
{
    const seL4_Word generation = 1u;
    hios_supervisor_service_t display_state = {
        .role = HIOS_SERVICE_DISPLAY_ROLE,
        .generation = generation,
        .state = HIOS_SUPERVISOR_STOPPED
    };
    static hios_service_context_t display;
    bool registry_registered = false;
    bool display_expected_fault_triggered = false;
    const char *display_fault_scenario = NULL;
    memset(&display, 0, sizeof(display));

    if (hios_supervisor_transition(&display_state,
                                   HIOS_SUPERVISOR_STARTING) != 0) {
        puts("HIOS_DISPLAY_ERROR local_starting_transition");
        return -1;
    }

    const untyped_candidate_t display_source =
        select_ram_untyped_inventory(bootinfo, 20u,
                                     hios_used_untyped_caps,
                                     hios_used_untyped_count);
    if (!display_source.found || display_source.descriptor.isDevice) {
        puts("HIOS_DISPLAY_ERROR no_dedicated_non_device_untyped_source");
        return -1;
    }
    for (seL4_Word i = 0; i < hios_used_untyped_count; ++i) {
        const seL4_CPtr used = hios_used_untyped_caps[i];
        const seL4_UntypedDesc descriptor =
            bootinfo->untypedList[used - bootinfo->untyped.start];
        if (!untyped_ranges_disjoint(&display_source.descriptor, &descriptor)) {
            puts("HIOS_DISPLAY_ERROR source_overlaps_existing_pool");
            return -1;
        }
    }
    if (remember_untyped_source(display_source.cap) != 0) {
        puts("HIOS_DISPLAY_ERROR source_tracking_failed");
        return -1;
    }
    printf("HIOS_DISPLAY_SERVICE_SOURCE_DOMAIN slot=%" PRIuPTR
           " descriptor=%" PRIuPTR " size_bits=%u non_device=1 nonoverlap=1\n",
           (uintptr_t)display_source.cap,
           (uintptr_t)display_source.descriptor_index,
           (unsigned)display_source.descriptor.sizeBits);

    enum {
        DISPLAY_ROOT_SLOT_COUNT = 5 + HIOS_SERVICE_SERVER_SLOT_COUNT,
        DISPLAY_RESPONSE_NOTIFICATION = 0,
        DISPLAY_CNODE = 1,
        DISPLAY_TCB = 2,
        DISPLAY_SHARED_OWNER = 3,
        DISPLAY_SHARED_ROOT_MAPPING = 4,
        DISPLAY_VSPACE_BASE = 5
    };
    seL4_CPtr root_slots = 0;
    if (!find_empty_root_slot_range(bootinfo, DISPLAY_ROOT_SLOT_COUNT,
                                    &root_slots)) {
        puts("HIOS_DISPLAY_ERROR no_root_cspace_slot_range");
        return -1;
    }
    for (seL4_Word i = 0; i < DISPLAY_ROOT_SLOT_COUNT; ++i) {
        if (require_cap_tag(root_slots + i, HIOS_CAP_TAG_NULL,
                            "display_root_destination") != 0) {
            puts("HIOS_DISPLAY_ERROR root_destination_not_empty");
            return -1;
        }
    }

    const seL4_CPtr response_notification = root_slots + DISPLAY_RESPONSE_NOTIFICATION;
    const seL4_CPtr cnode = root_slots + DISPLAY_CNODE;
    const seL4_CPtr tcb = root_slots + DISPLAY_TCB;
    const seL4_CPtr shared_owner = root_slots + DISPLAY_SHARED_OWNER;
    const seL4_CPtr shared_root_mapping =
        root_slots + DISPLAY_SHARED_ROOT_MAPPING;

    display.cnode_slot = cnode;
    display.tcb_slot = tcb;
    display.role = HIOS_SERVICE_DISPLAY_ROLE;
    display.generation = generation;
    display.flags = 0;
    display.slot_count = HIOS_SERVICE_SERVER_SLOT_COUNT;
    display.server = false;
    for (seL4_Word i = 0; i < display.slot_count; ++i)
        display.slots[i] = root_slots + DISPLAY_VSPACE_BASE + i;

    if (service_transaction_begin(&display, display_source.cap) != 0 ||
        hios_resource_account_source(HIOS_RESOURCE_DISPLAY_ID,
                                    &display_source.descriptor) != 0 ||
        retype_service_object_accounted(
            display_source.cap, seL4_CapTableObject, HIOS_CHILD_CNODE_RADIX,
            cnode, "display_cnode", HIOS_RESOURCE_DISPLAY_ID,
            HIOS_RESOURCE_CSPACE_SLOTS,
            (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX) != 0 ||
        retype_service_object_accounted(
            display_source.cap, seL4_TCBObject, 0, tcb, "display_tcb",
            HIOS_RESOURCE_DISPLAY_ID, HIOS_RESOURCE_TCB, 1) != 0 ||
        service_retype_root_aux_object_accounted(
            &display, display_source.cap, seL4_NotificationObject, 0,
            response_notification, "display_response_notification",
            HIOS_RESOURCE_NOTIFICATIONS, 1) != 0 ||
        service_retype_root_aux_object_accounted(
            &display, display_source.cap, seL4_X86_4K, 0,
            shared_owner, "display_private_ipc_owner",
            HIOS_RESOURCE_FRAMES, 1) != 0) {
        puts("HIOS_DISPLAY_ERROR object_construction_failed");
        goto display_fail;
    }

    const seL4_Uint32 notification_tag = seL4_DebugCapIdentify(response_notification);
    if (notification_tag == HIOS_CAP_TAG_NULL ||
        notification_tag == HIOS_CAP_TAG_ENDPOINT) {
        puts("HIOS_DISPLAY_ERROR notification_cap_tag_invalid");
        goto display_fail;
    }
    display.flags = (seL4_Word)notification_tag;
    const seL4_Error mint_response_notification = seL4_CNode_Mint(
        cnode, 2, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, response_notification, seL4_WordBits,
        seL4_CanWrite, HIOS_DISPLAY_NOTIFICATION_BADGE);
    if (mint_response_notification != seL4_NoError) {
        printf("HIOS_DISPLAY_ERROR response_notification_mint result=%u\n",
               (unsigned)mint_response_notification);
        goto display_fail;
    }
    display.child_slots_minted_mask |= (uint8_t)(1u << 1);

    if (prepare_service_vspace(display_source.cap, shared_owner,
                               &display) != 0) {
        puts("HIOS_DISPLAY_ERROR isolated_vspace_setup_failed");
        goto display_fail;
    }
    if (service_copy_root_aux_cap(&display, shared_owner,
            shared_root_mapping, "display_parent_shared_mapping") != 0 ||
        service_track_frame_map(
            &display, shared_root_mapping, seL4_CapInitThreadVSpace,
            HIOS_DISPLAY_SHARED_ROOT_VADDR, seL4_ReadWrite,
            "display_parent_private_ipc", NULL) != 0) {
        puts("HIOS_DISPLAY_ERROR parent_ipc_mapping_setup_failed");
        goto display_fail;
    }

    volatile hios_display_ipc_area_t *area =
        (volatile hios_display_ipc_area_t *)(uintptr_t)
            HIOS_DISPLAY_SHARED_ROOT_VADDR;
    memset((void *)(uintptr_t)HIOS_DISPLAY_SHARED_ROOT_VADDR, 0,
           sizeof(hios_display_ipc_area_t));
    area->magic = HIOS_DISPLAY_IPC_MAGIC;
    area->version = HIOS_DISPLAY_IPC_VERSION;
    area->generation = generation;
    hios_display_memory_barrier();

    puts("HIOS_DISPLAY_SCHEDULER mode=shared_priority cooperative_yield=1 root_priority=child_priority");

    printf("HIOS_DISPLAY_SERVICE_TCB_CONFIGURED role=%u generation=%" PRIuPTR
           " cspace_slots=16 separate_vspace=1 private_ipc=1 notifications=1 notification_tag=%u gop_frames=0\n",
           (unsigned)HIOS_SERVICE_DISPLAY_ROLE, (uintptr_t)generation,
           (unsigned)notification_tag);

#if HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT
    display.tcb_running = false;
    display_fault_scenario = "ready_timeout";
    puts("HIOS_DISPLAY_FAULT_INJECT scenario=ready_timeout");
    const int injected_ready_status = hios_display_wait_for_notification(
        response_notification, area, 0, generation);
    if (injected_ready_status != -2) {
        printf("HIOS_DISPLAY_ERROR expected_ready_timeout result=%d\n",
               injected_ready_status);
        goto display_fail;
    }
    puts("HIOS_DISPLAY_FAULT_TIMEOUT_OBSERVED bounded=1 child_resumed=0");
    display_expected_fault_triggered = true;
    goto display_fail;
#else
    display.tcb_running = true;
    const seL4_Error resume = seL4_TCB_Resume(tcb);
    if (resume != seL4_NoError) {
        display.tcb_running = false;
        printf("HIOS_DISPLAY_ERROR tcb_resume result=%u\n", (unsigned)resume);
        goto display_fail;
    }
    const seL4_Error display_priority =
        seL4_TCB_SetPriority(tcb, seL4_CapInitThreadTCB,
                             HIOS_CHILD_PRIORITY);
    if (display_priority != seL4_NoError) {
        printf("HIOS_DISPLAY_ERROR child_priority_setup result=%u\n",
               (unsigned)display_priority);
        goto display_fail;
    }
    if (hios_display_wait_for_notification(
            response_notification, area, 0, generation) != 0) {
        puts("HIOS_DISPLAY_ERROR ready_notification_timeout");
        goto display_fail;
    }
    puts("HIOS_DISPLAY_SERVICE_CSPACE_READY slots=16 nonempty=1 response=CanWrite all_other_slots_null=1");
    puts("HIOS_DISPLAY_SERVICE_TCB_READY role=display generation=1 separate_cspace=1 separate_vspace=1 private_ipc=1 notifications=1 gop_frames=0");
#if HIOS_FAULT_INJECT_DISPLAY_AFTER_READY
    display_fault_scenario = "after_ready";
    display_expected_fault_triggered = true;
    puts("HIOS_DISPLAY_FAULT_INJECT scenario=after_ready");
    goto display_fail;
#endif
#endif

    if (hios_supervisor_runtime_register(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation) != 0) {
        puts("HIOS_DISPLAY_ERROR supervisor_register_failed");
        goto display_fail;
    }
    registry_registered = true;
    if (hios_supervisor_publish_event(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
            HIOS_SUPERVISOR_EVENT_STARTING, HIOS_SUPERVISOR_STATE_STARTING,
            NULL) != 0 ||
        hios_supervisor_transition(&display_state,
                                   HIOS_SUPERVISOR_RUNNING) != 0 ||
        hios_supervisor_runtime_transition(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
            HIOS_SUPERVISOR_STATE_RUNNING) != 0 ||
        hios_supervisor_publish_event(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
            HIOS_SUPERVISOR_EVENT_RUNNING, HIOS_SUPERVISOR_STATE_RUNNING,
            NULL) != 0) {
        puts("HIOS_DISPLAY_ERROR supervisor_running_transition_failed");
        goto display_fail;
    }

    const seL4_Word ping_value = (seL4_Word)0x48494f5344495350ULL;
    if (hios_display_command(response_notification, area, generation, 1u, generation,
            HIOS_DISPLAY_IPC_OP_PING, ping_value,
            HIOS_DISPLAY_IPC_STATUS_OK,
            ping_value ^ HIOS_DISPLAY_IPC_RESULT_XOR) != 0 ||
        hios_display_command(response_notification, area, generation, 2u, generation,
            0xdeadU, 0u,
            HIOS_DISPLAY_IPC_STATUS_BAD_OPERATION, 0u) != 0 ||
        hios_display_command(response_notification, area, generation, 3u, generation - 1u,
            HIOS_DISPLAY_IPC_OP_PING, ping_value,
            HIOS_DISPLAY_IPC_STATUS_STALE_GENERATION, 0u) != 0) {
        puts("HIOS_DISPLAY_ERROR ipc_contract_failed");
        goto display_fail;
    }
    puts("HIOS_DISPLAY_SERVICE_IPC_PASS commands=ping,bad_operation,stale_generation response_badge_verified=1 bounded=1");

    if (hios_supervisor_test_rpc(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            43u, HIOS_SUPERVISOR_OP_QUERY,
            HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation, 0u,
            HIOS_SUPERVISOR_STATUS_OK, generation,
            HIOS_SUPERVISOR_STATE_RUNNING,
            HIOS_SUPERVISOR_ACTION_NONE) != 0) {
        puts("HIOS_DISPLAY_ERROR supervisor_registry_not_running");
        goto display_fail;
    }
    puts("HIOS_DISPLAY_SERVICE_REGISTRY_PASS id=3 generation=1 state=running");

    hios_display_response_notification_slot = response_notification;
    hios_display_tcb_slot = tcb;
    hios_display_cnode_slot = cnode;
    hios_display_shared_owner_slot = shared_owner;
    hios_display_source_slot = display_source.cap;
    hios_display_ipc_area = area;
    hios_display_generation = generation;
    hios_display_next_sequence = 4u;
    for (seL4_Word i = 0; i < HIOS_SERVICE_VSPACE_SLOT_COUNT; ++i)
        hios_display_vspace_slots[i] = display.slots[i];
    hios_display_service_resident = true;
    if (hios_resource_verify_display_resident() != 0) {
        hios_display_service_resident = false;
        goto display_fail;
    }

    puts("HIOS_DISPLAY_SERVICE_TCB_RESIDENT role=display generation=1 cspace_slots=16 separate_vspace=1 private_ipc=1 notifications=1 supervisor_state=running resources_active=1 gop_frames=0");
    puts("HIOS_DISPLAY_SERVICE_GOP_AUTHORITY frames=0 physical_mapping=0 bootstrap_writer_retained=1");
    return 0;

display_fail:
    if (display.journal_ready) {
        if (cleanup_service_vspace_with_retries(&display) != 0) {
            puts("HIOS_DISPLAY_ERROR fail_closed_cleanup_incomplete");
            for (;;) seL4_Yield();
        }
    }
    if (display_expected_fault_triggered) {
        if (registry_registered ||
            require_cap_tag(display_source.cap, HIOS_CAP_TAG_UNTYPED,
                            "display_fault_source_after_revoke") != 0) {
            puts("HIOS_DISPLAY_ERROR fault_source_or_registry_not_clean");
            return -1;
        }
        for (seL4_Word i = 0; i < DISPLAY_ROOT_SLOT_COUNT; ++i) {
            if (seL4_DebugCapIdentify(root_slots + i) != HIOS_CAP_TAG_NULL) {
                puts("HIOS_DISPLAY_ERROR fault_root_capability_leak");
                return -1;
            }
        }
        for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
            hios_resource_word_t quota = 0, used = 0, available = 0;
            if (hios_resource_query(&hios_resource_ledger,
                    HIOS_RESOURCE_DISPLAY_ID, kind,
                    &quota, &used, &available) != HIOS_RESOURCE_STATUS_OK ||
                used != 0 || available != quota) {
                puts("HIOS_DISPLAY_ERROR fault_resource_usage_not_zero");
                return -1;
            }
        }
        printf("HIOS_DISPLAY_STARTUP_ROLLBACK_PASS scenario=%s tcb_reclaimed=1 cspace_deleted=1 vspace_deleted=1 child_caps_deleted=1 root_caps_zero=1 source_reclaimed=1 resources_zero=1 registry_unchanged=1 gop_frames=0\n",
               display_fault_scenario != NULL ? display_fault_scenario : "unknown");
        return 1;
    }
    if (registry_registered) {
        if (display_state.state == HIOS_SUPERVISOR_STARTING) {
            if (hios_supervisor_transition(&display_state,
                                           HIOS_SUPERVISOR_RUNNING) == 0 &&
                hios_supervisor_runtime_transition(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
                    HIOS_SUPERVISOR_STATE_RUNNING) == 0) {
                (void)hios_supervisor_publish_event(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
                    HIOS_SUPERVISOR_EVENT_RUNNING, HIOS_SUPERVISOR_STATE_RUNNING,
                    NULL);
            }
        }
        if (display_state.state == HIOS_SUPERVISOR_RUNNING) {
            if (hios_supervisor_transition(&display_state,
                                           HIOS_SUPERVISOR_FAULTED) == 0 &&
                hios_supervisor_runtime_transition(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
                    HIOS_SUPERVISOR_STATE_FAULTED) == 0) {
                (void)hios_supervisor_publish_event(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
                    HIOS_SUPERVISOR_EVENT_FAULTED, HIOS_SUPERVISOR_STATE_FAULTED,
                    NULL);
            }
        }
        if (display_state.state == HIOS_SUPERVISOR_FAULTED) {
            if (hios_supervisor_transition(&display_state,
                                           HIOS_SUPERVISOR_STOPPING) == 0 &&
                hios_supervisor_runtime_transition(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
                    HIOS_SUPERVISOR_STATE_STOPPING) == 0) {
                (void)hios_supervisor_publish_event(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
                    HIOS_SUPERVISOR_EVENT_STOPPING, HIOS_SUPERVISOR_STATE_STOPPING,
                    NULL);
            }
        }
        if (display_state.state == HIOS_SUPERVISOR_STOPPING &&
            hios_supervisor_transition(&display_state,
                                       HIOS_SUPERVISOR_STOPPED) == 0 &&
            hios_supervisor_runtime_transition(
                supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
                HIOS_SUPERVISOR_STATE_STOPPED) == 0) {
            (void)hios_supervisor_publish_event(
                supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation,
                HIOS_SUPERVISOR_EVENT_STOPPED, HIOS_SUPERVISOR_STATE_STOPPED,
                NULL);
            (void)hios_supervisor_runtime_unregister(
                supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_DISPLAY_ID, generation);
        }
    }
    return -1;
}


static int hios_block_tcb_call(
    seL4_CPtr endpoint,
    volatile hios_block_tcb_shared_page_t *shared,
    const hios_block_service_request_t *request,
    const void *write_data, size_t write_bytes,
    void *read_data, size_t read_capacity,
    hios_block_service_response_t *response_out,
    hios_block_service_status_t *status_out)
{
    if (endpoint == (seL4_CPtr)-1 || shared == NULL || request == NULL ||
        response_out == NULL || status_out == NULL ||
        shared->magic != HIOS_BLOCK_TCB_PAGE_MAGIC ||
        shared->version != HIOS_BLOCK_TCB_PROTOCOL_VERSION ||
        shared->session == 0u ||
        (request->session != shared->session &&
         request->session != shared->read_session) ||
        (request->session == shared->read_session &&
         (shared->read_session == 0u ||
          request->opcode != HIOS_BLOCK_SERVICE_OP_READ))) {
        return -1;
    }

    if (request->opcode == HIOS_BLOCK_SERVICE_OP_WRITE) {
        if (write_data == NULL || write_bytes != request->data_bytes ||
            write_bytes > sizeof(shared->data)) return -1;
        memcpy((void *)(uintptr_t)shared->data, write_data, write_bytes);
        shared->data_bytes = (uint32_t)write_bytes;
    } else if (request->opcode == HIOS_BLOCK_SERVICE_OP_READ) {
        if (read_data == NULL || read_capacity < request->data_bytes ||
            request->data_bytes > sizeof(shared->data)) return -1;
        shared->data_bytes = request->data_bytes;
    } else if (request->opcode == HIOS_BLOCK_SERVICE_OP_FLUSH ||
               request->opcode == HIOS_BLOCK_SERVICE_OP_INFO) {
        if (write_data != NULL || write_bytes != 0u ||
            read_data != NULL || read_capacity != 0u ||
            request->data_bytes != 0u) return -1;
        shared->data_bytes = 0u;
    } else {
        return -1;
    }

    memcpy((void *)(uintptr_t)&shared->request, request, sizeof(*request));
    shared->transport_status = UINT32_MAX;
    __asm__ volatile("mfence" ::: "memory");

    seL4_Word mr0 = (seL4_Word)request->sequence;
    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        endpoint,
        seL4_MessageInfo_new(HIOS_BLOCK_TCB_REQUEST_LABEL, 0u, 0u, 1u),
        &mr0, NULL, NULL, NULL);
    if (seL4_MessageInfo_get_label(reply) != HIOS_BLOCK_TCB_REPLY_LABEL ||
        seL4_MessageInfo_get_length(reply) != 1u ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u) {
        return -1;
    }
    const int32_t call_status = (int32_t)mr0;
    __asm__ volatile("mfence" ::: "memory");
    if ((int32_t)shared->transport_status != call_status) return -1;
    memcpy(response_out, (const void *)(uintptr_t)&shared->response,
           sizeof(*response_out));
    if (response_out->magic != HIOS_BLOCK_SERVICE_MAGIC ||
        response_out->version != HIOS_BLOCK_SERVICE_VERSION ||
        response_out->sequence != request->sequence ||
        response_out->status != call_status) {
        return -1;
    }
    *status_out = (hios_block_service_status_t)call_status;
    if (request->opcode == HIOS_BLOCK_SERVICE_OP_READ &&
        *status_out == HIOS_BLOCK_SERVICE_OK) {
        if (response_out->bytes_transferred > read_capacity ||
            response_out->bytes_transferred > sizeof(shared->data)) return -1;
        memcpy(read_data, (const void *)(uintptr_t)shared->data,
               response_out->bytes_transferred);
    }
    return 0;
}

static void hios_block_tcb_request_init(
    hios_block_service_request_t *request,
    uint32_t opcode, uint64_t sequence, uint64_t session,
    uint64_t relative_lba, uint32_t block_count, uint32_t data_bytes)
{
    memset(request, 0, sizeof(*request));
    request->magic = HIOS_BLOCK_SERVICE_MAGIC;
    request->version = HIOS_BLOCK_SERVICE_VERSION;
    request->opcode = opcode;
    request->sequence = sequence;
    request->session = session;
    request->relative_lba = relative_lba;
    request->block_count = block_count;
    request->data_bytes = data_bytes;
}

typedef struct {
    seL4_CPtr endpoint;
    volatile hios_block_tcb_shared_page_t *shared;
} hios_block_tcb_client_transport_t;

static hios_block_service_status_t hios_block_tcb_client_transport_call(
    void *transport_context,
    uint64_t caller_badge,
    const hios_block_service_request_t *request,
    hios_block_service_response_t *response,
    void *staging_buffer,
    size_t staging_bytes)
{
    hios_block_tcb_client_transport_t *transport = transport_context;
    if (transport == NULL || transport->endpoint == (seL4_CPtr)-1 ||
        transport->shared == NULL ||
        caller_badge != HIOS_BLOCK_TCB_READ_CLIENT_BADGE ||
        request == NULL || response == NULL ||
        request->opcode != HIOS_BLOCK_SERVICE_OP_READ ||
        staging_buffer == NULL ||
        staging_bytes < request->data_bytes ||
        request->session != transport->shared->read_session)
        return HIOS_BLOCK_SERVICE_UNAUTHORIZED;

    hios_block_service_status_t status = HIOS_BLOCK_SERVICE_PROVIDER_PROTOCOL_ERROR;
    if (hios_block_tcb_call(
            transport->endpoint, transport->shared, request,
            NULL, 0u, staging_buffer, staging_bytes,
            response, &status) != 0)
        return HIOS_BLOCK_SERVICE_PROVIDER_PROTOCOL_ERROR;
    return status;
}

static int run_block_service_tcb_experiment(
    const seL4_BootInfo *bootinfo,
    seL4_CPtr supervisor_request_endpoint,
    seL4_CPtr supervisor_reply_endpoint,
    seL4_CPtr endpoint_source_slot,
    seL4_CPtr cnode_source_slot,
    seL4_CPtr tcb_source_slot,
    seL4_CPtr frame_source_slot)
{
    enum {
        BLOCK_ROOT_ENDPOINT = 0,
        BLOCK_ROOT_CLIENT_ENDPOINT = 1,
        BLOCK_ROOT_CNODE = 2,
        BLOCK_ROOT_TCB = 3,
        BLOCK_ROOT_SHARED_OWNER = 4,
        BLOCK_ROOT_SHARED_MAPPING = 5,
        BLOCK_ROOT_READ_CLIENT_ENDPOINT = 6,
        BLOCK_ROOT_VFS_SHARED_COPY = 7,
        BLOCK_ROOT_VFS_WRITE_CLIENT_ENDPOINT = 8,
        BLOCK_ROOT_VSPACE_BASE = 9,
        BLOCK_ROOT_VOLUME_FRAME_BASE =
            BLOCK_ROOT_VSPACE_BASE + HIOS_SERVICE_SERVER_SLOT_COUNT,
        BLOCK_ROOT_SLOT_COUNT = BLOCK_ROOT_VOLUME_FRAME_BASE +
            HIOS_BLOCK_TCB_TOTAL_VOLUME_FRAME_COUNT
    };
    const seL4_Word generation = 7u;
    hios_supervisor_service_t block_state = {
        .role = HIOS_SERVICE_BLOCK_ROLE,
        .generation = generation,
        .state = HIOS_SUPERVISOR_STOPPED
    };
    static hios_service_context_t block;
    memset(&block, 0, sizeof(block));
    bool registry_registered = false;
    bool source_accounted = false;
    bool transaction_started = false;
    seL4_CPtr root_slots = 0;
    untyped_candidate_t block_source;
    memset(&block_source, 0, sizeof(block_source));

    if (hios_supervisor_transition(&block_state,
                                   HIOS_SUPERVISOR_STARTING) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR local_starting_transition");
        return -1;
    }

    seL4_CPtr excluded_caps[40] = {0};
    seL4_Word excluded_count = 0;
    for (seL4_Word i = 0; i < hios_used_untyped_count; ++i) {
        if (excluded_count >= 40u) {
            puts("HIOS_BLOCK_SERVICE_ERROR untyped_exclusion_inventory_full");
            return -1;
        }
        excluded_caps[excluded_count++] = hios_used_untyped_caps[i];
    }
    const seL4_CPtr reserved_sources[] = {
        endpoint_source_slot, cnode_source_slot, tcb_source_slot,
        frame_source_slot
    };
    for (size_t i = 0; i < sizeof(reserved_sources) / sizeof(reserved_sources[0]); ++i) {
        bool found = false;
        for (seL4_Word j = 0; j < excluded_count; ++j)
            if (excluded_caps[j] == reserved_sources[i]) found = true;
        if (!found) {
            if (excluded_count >= 40u) return -1;
            excluded_caps[excluded_count++] = reserved_sources[i];
        }
    }

    block_source = select_ram_untyped_inventory(
        bootinfo, 19u, excluded_caps, excluded_count);
    if (!block_source.found || block_source.descriptor.isDevice) {
        puts("HIOS_BLOCK_SERVICE_ERROR no_dedicated_non_device_untyped_source");
        return -1;
    }
    if (remember_untyped_source(block_source.cap) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR source_tracking_failed");
        return -1;
    }
    const seL4_UntypedDesc reserved_desc[] = {
        bootinfo->untypedList[endpoint_source_slot - bootinfo->untyped.start],
        bootinfo->untypedList[cnode_source_slot - bootinfo->untyped.start],
        bootinfo->untypedList[tcb_source_slot - bootinfo->untyped.start],
        bootinfo->untypedList[frame_source_slot - bootinfo->untyped.start]
    };
    for (size_t i = 0; i < sizeof(reserved_desc) / sizeof(reserved_desc[0]); ++i) {
        if (!untyped_ranges_disjoint(&block_source.descriptor,
                                     &reserved_desc[i])) {
            puts("HIOS_BLOCK_SERVICE_ERROR source_overlaps_bootstrap_pool");
            return -1;
        }
    }
    for (seL4_Word i = 0; i < hios_used_untyped_count; ++i) {
        const seL4_CPtr used_cap = hios_used_untyped_caps[i];
        if (used_cap == block_source.cap) continue;
        const seL4_UntypedDesc used_desc =
            bootinfo->untypedList[used_cap - bootinfo->untyped.start];
        if (!untyped_ranges_disjoint(&block_source.descriptor, &used_desc)) {
            puts("HIOS_BLOCK_SERVICE_ERROR source_overlaps_existing_service");
            return -1;
        }
    }
    if (hios_resource_account_source(HIOS_RESOURCE_BLOCK_ID,
                                    &block_source.descriptor) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR source_accounting_failed");
        return -1;
    }
    source_accounted = true;
    printf("HIOS_BLOCK_SERVICE_SOURCE slot=%" PRIuPTR
           " descriptor=%" PRIuPTR " size_bits=%u non_device=1 nonoverlap=1\n",
           (uintptr_t)block_source.cap,
           (uintptr_t)block_source.descriptor_index,
           (unsigned)block_source.descriptor.sizeBits);

    if (!find_empty_root_slot_range(bootinfo, BLOCK_ROOT_SLOT_COUNT,
                                    &root_slots)) {
        puts("HIOS_BLOCK_SERVICE_ERROR no_root_cspace_slot_range");
        goto block_fail;
    }
    for (seL4_Word i = 0; i < BLOCK_ROOT_SLOT_COUNT; ++i) {
        if (require_cap_tag(root_slots + i, HIOS_CAP_TAG_NULL,
                            "block_service_root_destination") != 0) {
            puts("HIOS_BLOCK_SERVICE_ERROR root_destination_not_empty");
            goto block_fail;
        }
    }

    block.cnode_slot = root_slots + BLOCK_ROOT_CNODE;
    block.tcb_slot = root_slots + BLOCK_ROOT_TCB;
    block.role = HIOS_SERVICE_BLOCK_ROLE;
    block.generation = generation;
    block.flags = 0u;
    block.slot_count = HIOS_SERVICE_SERVER_SLOT_COUNT;
    block.volume_created_mask = 0u;
    block.volume_mapped_mask = 0u;
    block.volume_unmap_token = 0u;
    block.volume_delete_token = 0u;
    block.server = false;
    for (seL4_Word i = 0; i < block.slot_count; ++i)
        block.slots[i] = root_slots + BLOCK_ROOT_VSPACE_BASE + i;

    if (service_transaction_begin(&block, block_source.cap) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR transaction_begin_failed");
        goto block_fail;
    }
    transaction_started = true;
    if (retype_service_object_accounted(
            block_source.cap, seL4_CapTableObject, HIOS_CHILD_CNODE_RADIX,
            block.cnode_slot, "block_service_cnode",
            HIOS_RESOURCE_BLOCK_ID, HIOS_RESOURCE_CSPACE_SLOTS,
            (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX) != 0 ||
        retype_service_object_accounted(
            block_source.cap, seL4_TCBObject, 0u, block.tcb_slot,
            "block_service_tcb", HIOS_RESOURCE_BLOCK_ID,
            HIOS_RESOURCE_TCB, 1u) != 0 ||
        service_retype_root_aux_object_accounted(
            &block, block_source.cap, seL4_EndpointObject, 0u,
            root_slots + BLOCK_ROOT_ENDPOINT, "block_service_receive_endpoint",
            HIOS_RESOURCE_ENDPOINTS, 1u) != 0 ||
        service_retype_root_aux_object_accounted(
            &block, block_source.cap, seL4_X86_4K, 0u,
            root_slots + BLOCK_ROOT_SHARED_OWNER, "block_service_shared_page",
            HIOS_RESOURCE_FRAMES, 1u) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR object_construction_failed");
        goto block_fail;
    }

    if (service_copy_cap(
            &block, root_slots + BLOCK_ROOT_SHARED_OWNER,
            root_slots + BLOCK_ROOT_SHARED_MAPPING,
            "block_service_parent_shared_mapping") != 0 ||
        service_zero_parent_staging_frame(
            &block, root_slots + BLOCK_ROOT_SHARED_MAPPING,
            HIOS_SERVICE_STAGING_VADDR, false, NULL) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR parent_shared_page_initialization_failed");
        goto block_fail;
    }

    const seL4_Error child_receive = seL4_CNode_Mint(
        block.cnode_slot, 1u, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, root_slots + BLOCK_ROOT_ENDPOINT,
        seL4_WordBits, seL4_CanRead, 0u);
    if (child_receive != seL4_NoError) {
        printf("HIOS_BLOCK_SERVICE_ERROR receive_endpoint_mint=%u\n",
               (unsigned)child_receive);
        goto block_fail;
    }
    block.child_slots_minted_mask |= 1u;
    if (service_add_root_aux_delete(
            &block, root_slots + BLOCK_ROOT_CLIENT_ENDPOINT) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR client_endpoint_rollback_reservation");
        goto block_fail;
    }
    const seL4_Error client_send = seL4_CNode_Mint(
        seL4_CapInitThreadCNode, root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
        seL4_WordBits, seL4_CapInitThreadCNode,
        root_slots + BLOCK_ROOT_ENDPOINT, seL4_WordBits,
        seL4_CapRights_new(1, 0, 0, 1),
        (seL4_Word)HIOS_BLOCK_TCB_CLIENT_BADGE);
    if (client_send != seL4_NoError) {
        printf("HIOS_BLOCK_SERVICE_ERROR client_endpoint_mint=%u\n",
               (unsigned)client_send);
        goto block_fail;
    }
    puts("HIOS_BLOCK_SERVICE_CLIENT_ENDPOINT rights=CanWrite+CanGrantReply badge=0xb10");

    if (service_add_root_aux_delete(
            &block, root_slots + BLOCK_ROOT_READ_CLIENT_ENDPOINT) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR readonly_client_endpoint_rollback_reservation");
        goto block_fail;
    }
    const seL4_Error readonly_client_send = seL4_CNode_Mint(
        seL4_CapInitThreadCNode, root_slots + BLOCK_ROOT_READ_CLIENT_ENDPOINT,
        seL4_WordBits, seL4_CapInitThreadCNode,
        root_slots + BLOCK_ROOT_ENDPOINT, seL4_WordBits,
        seL4_CapRights_new(1, 0, 0, 1),
        (seL4_Word)HIOS_BLOCK_TCB_READ_CLIENT_BADGE);
    if (readonly_client_send != seL4_NoError) {
        printf("HIOS_BLOCK_SERVICE_ERROR readonly_client_endpoint_mint=%u\n",
               (unsigned)readonly_client_send);
        goto block_fail;
    }
    puts("HIOS_BLOCK_SERVICE_READ_CLIENT_ENDPOINT rights=CanWrite+CanGrantReply badge=0xc10 session_rights=READ");

    if (service_add_root_aux_delete(
            &block, root_slots + BLOCK_ROOT_VFS_WRITE_CLIENT_ENDPOINT) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR vfs_write_endpoint_rollback_reservation");
        goto block_fail;
    }
    const seL4_Error vfs_write_client_send = seL4_CNode_Mint(
        seL4_CapInitThreadCNode,
        root_slots + BLOCK_ROOT_VFS_WRITE_CLIENT_ENDPOINT,
        seL4_WordBits, seL4_CapInitThreadCNode,
        root_slots + BLOCK_ROOT_ENDPOINT, seL4_WordBits,
        seL4_CapRights_new(1, 0, 0, 1),
        (seL4_Word)HIOS_BLOCK_TCB_VFS_WRITE_CLIENT_BADGE);
    if (vfs_write_client_send != seL4_NoError) {
        printf("HIOS_BLOCK_SERVICE_ERROR vfs_write_endpoint_mint=%u\n",
               (unsigned)vfs_write_client_send);
        goto block_fail;
    }
    puts("HIOS_BLOCK_SERVICE_VFS_WRITE_ENDPOINT rights=CanWrite+CanGrantReply badge=0xf40 session_rights=READ_WRITE_FLUSH");

    if (service_retype_block_volume_frames(
            &block, block_source.cap,
            root_slots + BLOCK_ROOT_VOLUME_FRAME_BASE) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR volume_frame_retype_failed");
        goto block_fail;
    }

    if (prepare_service_vspace(block_source.cap,
            root_slots + BLOCK_ROOT_SHARED_OWNER, &block) != 0 ||
        service_track_frame_map(
            &block, root_slots + BLOCK_ROOT_SHARED_MAPPING,
            seL4_CapInitThreadVSpace, HIOS_BLOCK_TCB_PARENT_SHARED_VADDR,
            seL4_ReadWrite, "block_service_parent_ipc", NULL) != 0 ||
        service_map_block_volume_frames(
            &block, block.slots[HIOS_SVC_PML4]) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR isolated_vspace_or_parent_ipc_mapping_failed");
        goto block_fail;
    }
    volatile hios_block_tcb_shared_page_t *shared =
        (volatile hios_block_tcb_shared_page_t *)(uintptr_t)
            HIOS_BLOCK_TCB_PARENT_SHARED_VADDR;
    puts("HIOS_BLOCK_SERVICE_TCB_CONFIGURED role=block generation=7 cspace_slots=16 separate_vspace=1 private_ipc=1 receive_only_endpoint=1 staging=bounded");

    if (hios_supervisor_runtime_register(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR supervisor_register_failed");
        goto block_fail;
    }
    registry_registered = true;
    if (hios_supervisor_publish_event(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
            HIOS_SUPERVISOR_EVENT_STARTING, HIOS_SUPERVISOR_STATE_STARTING,
            NULL) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR supervisor_starting_event_failed");
        goto block_fail;
    }

    const seL4_Error resume = seL4_TCB_Resume(block.tcb_slot);
    if (resume != seL4_NoError) {
        printf("HIOS_BLOCK_SERVICE_ERROR tcb_resume=%u\n", (unsigned)resume);
        goto block_fail;
    }
    block.tcb_running = true;
    const seL4_Error priority = seL4_TCB_SetPriority(
        block.tcb_slot, seL4_CapInitThreadTCB, HIOS_CHILD_PRIORITY);
    if (priority != seL4_NoError ||
        hios_supervisor_set_root_priority(HIOS_CHILD_PRIORITY) != 0) {
        printf("HIOS_BLOCK_SERVICE_ERROR scheduler_priority=%u\n",
               (unsigned)priority);
        goto block_fail;
    }

    const uint64_t start_ticks = hios_supervisor_read_tsc(NULL);
    bool ready = false;
    int32_t startup_status = 0;
    for (seL4_Word poll = 0; poll < HIOS_SUPERVISOR_IPC_MAX_POLLS; ++poll) {
        __asm__ volatile("mfence" ::: "memory");
        if (shared->marker == HIOS_BLOCK_TCB_FAILED_MARKER) {
            startup_status = (int32_t)shared->transport_status;
            break;
        }
        if (shared->marker == HIOS_BLOCK_TCB_READY_MARKER) {
            ready = true;
            break;
        }
        if ((uint64_t)(hios_supervisor_read_tsc(NULL) - start_ticks) >=
            HIOS_SUPERVISOR_IPC_TIMEOUT_TICKS) {
            startup_status = -1201;
            break;
        }
        seL4_Yield();
    }
    if (!ready || shared->magic != HIOS_BLOCK_TCB_PAGE_MAGIC ||
        shared->version != HIOS_BLOCK_TCB_PROTOCOL_VERSION ||
        shared->session == 0u || shared->read_session == 0u ||
        shared->vfs_read_session == 0u ||
        shared->vfs_recovery_session == 0u ||
        shared->vfs_write_session == 0u) {
        printf("HIOS_BLOCK_SERVICE_ERROR ready_barrier status=%d marker=0x%016" PRIx64 "\n",
               startup_status, (uint64_t)shared->marker);
        goto block_fail;
    }
    puts("HIOS_BLOCK_SERVICE_TCB_READY role=block generation=7 separate_cspace=1 separate_vspace=1 badge_bound=1 session_generation=1 image=ram_only");

    if (hios_supervisor_transition(&block_state,
                                   HIOS_SUPERVISOR_RUNNING) != 0 ||
        hios_supervisor_runtime_transition(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
            HIOS_SUPERVISOR_STATE_RUNNING) != 0 ||
        hios_supervisor_publish_event(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
            HIOS_SUPERVISOR_EVENT_RUNNING, HIOS_SUPERVISOR_STATE_RUNNING,
            NULL) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR supervisor_running_transition");
        goto block_fail;
    }

    hios_block_service_request_t request;
    hios_block_service_response_t response;
    hios_block_service_status_t status;
    uint8_t readback[HIOS_BLOCK_TCB_TEST_BLOCK_SIZE];
    uint8_t write_data[HIOS_BLOCK_TCB_TEST_BLOCK_SIZE];
    memset(write_data, 0xa5, sizeof(write_data));

    hios_block_tcb_request_init(&request, HIOS_BLOCK_SERVICE_OP_INFO,
        1u, shared->session, 0u, 0u, 0u);
    if (hios_block_tcb_call(root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
            shared, &request, NULL, 0u, NULL, 0u,
            &response, &status) != 0 ||
        status != HIOS_BLOCK_SERVICE_OK ||
        response.volume_id != UINT64_C(0x48494f53564f4c31) ||
        response.volume_block_count != HIOS_BLOCK_TCB_VOLUME_BLOCKS ||
        response.volume_generation != 1u ||
        response.block_size != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        response.max_transfer_blocks != 1u ||
        response.supported_rights !=
            (HIOS_BLOCK_SERVICE_RIGHT_INFO | HIOS_BLOCK_SERVICE_RIGHT_READ |
             HIOS_BLOCK_SERVICE_RIGHT_WRITE | HIOS_BLOCK_SERVICE_RIGHT_FLUSH)) {
        puts("HIOS_BLOCK_SERVICE_ERROR request_1_info_geometry");
        goto block_fail;
    }

    hios_block_tcb_request_init(&request, HIOS_BLOCK_SERVICE_OP_READ,
        2u, shared->session, 0u, 1u, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    if (hios_block_tcb_call(root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
            shared, &request, NULL, 0u, readback, sizeof(readback),
            &response, &status) != 0 ||
        status != HIOS_BLOCK_SERVICE_OK ||
        response.bytes_transferred != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        readback[0] != 0x31u) {
        puts("HIOS_BLOCK_SERVICE_ERROR request_2_read_initial");
        goto block_fail;
    }

    hios_block_tcb_request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE,
        3u, shared->session, 0u, 1u, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    if (hios_block_tcb_call(root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
            shared, &request, write_data, sizeof(write_data), NULL, 0u,
            &response, &status) != 0 ||
        status != HIOS_BLOCK_SERVICE_OK ||
        response.bytes_transferred != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        response.write_epoch != 1u || response.durable_epoch != 0u ||
        response.durable != 0u) {
        puts("HIOS_BLOCK_SERVICE_ERROR request_3_write_not_durable");
        goto block_fail;
    }

    hios_block_tcb_request_init(&request, HIOS_BLOCK_SERVICE_OP_READ,
        4u, shared->session, 0u, 1u, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    if (hios_block_tcb_call(root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
            shared, &request, NULL, 0u, readback, sizeof(readback),
            &response, &status) != 0 ||
        status != HIOS_BLOCK_SERVICE_OK || readback[0] != 0xa5u) {
        puts("HIOS_BLOCK_SERVICE_ERROR request_4_read_after_write");
        goto block_fail;
    }

    hios_block_tcb_request_init(&request, HIOS_BLOCK_SERVICE_OP_FLUSH,
        5u, shared->session, 0u, 0u, 0u);
    if (hios_block_tcb_call(root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
            shared, &request, NULL, 0u, NULL, 0u,
            &response, &status) != 0 ||
        status != HIOS_BLOCK_SERVICE_OK || response.durable != 1u ||
        response.write_epoch != 1u || response.durable_epoch != 1u) {
        puts("HIOS_BLOCK_SERVICE_ERROR request_5_flush_failed");
        goto block_fail;
    }

    hios_block_tcb_request_init(&request, HIOS_BLOCK_SERVICE_OP_READ,
        6u, shared->session, HIOS_BLOCK_TCB_VOLUME_BLOCKS, 1u, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    if (hios_block_tcb_call(root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
            shared, &request, NULL, 0u, readback, sizeof(readback),
            &response, &status) != 0 ||
        status != HIOS_BLOCK_SERVICE_OUT_OF_RANGE) {
        puts("HIOS_BLOCK_SERVICE_ERROR request_6_volume_boundary");
        goto block_fail;
    }

    hios_block_tcb_request_init(&request, HIOS_BLOCK_SERVICE_OP_READ,
        7u, shared->session, 0u, 1u, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    if (hios_block_tcb_call(root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
            shared, &request, NULL, 0u, readback, sizeof(readback),
            &response, &status) != 0 ||
        status != HIOS_BLOCK_SERVICE_OK || readback[0] != 0xa5u) {
        puts("HIOS_BLOCK_SERVICE_ERROR request_7_read_after_flush");
        goto block_fail;
    }
    hios_supervisor_service_t vfs_server_state = {
        .role = HIOS_SERVICE_SERVER_ROLE,
        .generation = 0u,
        .state = HIOS_SUPERVISOR_STOPPED
    };
    hios_supervisor_service_t vfs_client_state = {
        .role = HIOS_SERVICE_CLIENT_ROLE,
        .generation = 0u,
        .state = HIOS_SUPERVISOR_STOPPED
    };
    const hios_vfs_block_grant_t vfs_block_grant = {
        .read_endpoint_slot = root_slots + BLOCK_ROOT_ENDPOINT,
        .write_endpoint_slot = root_slots + BLOCK_ROOT_VFS_WRITE_CLIENT_ENDPOINT,
        .shared_frame_slot = root_slots + BLOCK_ROOT_SHARED_OWNER,
        .shared_frame_copy_slot = root_slots + BLOCK_ROOT_VFS_SHARED_COPY,
        .read_session = shared->vfs_read_session,
        .recovery_session = shared->vfs_recovery_session,
        .write_session = shared->vfs_write_session
    };
    if (run_two_service_ipc_experiment(
            bootinfo, endpoint_source_slot, cnode_source_slot,
            tcb_source_slot, frame_source_slot,
            supervisor_request_endpoint, supervisor_reply_endpoint,
            generation, false, &vfs_server_state, &vfs_client_state,
            &vfs_block_grant, &block) != 0 ||
        vfs_server_state.state != HIOS_SUPERVISOR_STOPPED ||
        vfs_client_state.state != HIOS_SUPERVISOR_STOPPED) {
        printf("HIOS_BLOCK_SERVICE_ERROR VFS_TCB_live_read_integration_failed request=%" PRIu64 " completed=%u max=%u status=%u\n",
               (uint64_t)shared->sequence, shared->reserved2,
               HIOS_BLOCK_TCB_VFS_READ_MAX_REQUESTS,
               shared->transport_status);
        goto block_fail;
    }
    if (shared->vfs_recovery_session != 0u ||
        shared->vfs_recovery_sealed != 1u ||
        shared->vfs_read_session == 0u) {
        puts("HIOS_BLOCK_SERVICE_ERROR VFS_recovery_capability_not_sealed");
        goto block_fail;
    }
    puts("HIOS_BLOCK_SERVICE_VFS_RECOVERY_SEAL_PASS temporary_write_flush_session_revoked=1 read_info_session_retained=1");
    puts("HIOS_BLOCK_SERVICE_VFS_TCB_LIVE_READ_PASS separate_vfs_cspace=1 read_only_badge=0xd20 block_tcb_resident=1");
    puts("HIOS_VFS_EXT4_RUNTIME_MOUNT_READ_PASS block_size=1024 fs_blocks=96 groups=1 lookup=hello.txt read_bytes=12 badge=0xd20 session_rights=READ_INFO");

    hios_block_tcb_client_transport_t readonly_transport = {
        .endpoint = root_slots + BLOCK_ROOT_READ_CLIENT_ENDPOINT,
        .shared = shared
    };
    hios_block_service_client_t readonly_client;
    hios_block_device_t readonly_device;
    uint8_t readonly_staging[HIOS_BLOCK_TCB_TEST_BLOCK_SIZE];
    uint8_t readonly_data[HIOS_BLOCK_TCB_TEST_BLOCK_SIZE];
    if (shared->read_session == 0u ||
        shared->read_session == shared->session ||
        hios_block_service_client_init(
            &readonly_client, hios_block_tcb_client_transport_call,
            &readonly_transport, HIOS_BLOCK_TCB_READ_CLIENT_BADGE,
            shared->read_session, HIOS_BLOCK_TCB_VOLUME_BLOCKS,
            HIOS_BLOCK_TCB_TEST_BLOCK_SIZE, 1u,
            readonly_staging, sizeof(readonly_staging)) != 0 ||
        hios_block_service_client_make_device(
            &readonly_client, &readonly_device) != 0 ||
        hios_block_read(
            &readonly_device, 0u, 1u, readonly_data,
            sizeof(readonly_data)) != HIOS_BLOCK_OK ||
        memcmp(readonly_data, write_data, sizeof(readonly_data)) != 0 ||
        readonly_client.next_sequence != 2u ||
        readonly_client.active == 0u) {
        puts("HIOS_BLOCK_SERVICE_ERROR readonly_adapter_seL4_call_failed");
        goto block_fail;
    }
    puts("HIOS_BLOCK_SERVICE_CLIENT_SEL4_TRANSPORT_PASS read=1 badge=0xc10 session_rights=READ endpoint_call=1 staging=private sequence=1");
    if (shared->sequence == 0u ||
        shared->sequence > HIOS_BLOCK_TCB_VFS_READ_MAX_REQUESTS) {
        puts("HIOS_BLOCK_SERVICE_ERROR invalid_vfs_read_request_total");
        goto block_fail;
    }
    puts("HIOS_BLOCK_SERVICE_RPC_PASS info=1 read=3 write=1 flush=1 volume_boundary=1 badge_bound=1 durable_epoch=1 read_only_adapter=1 vfs_read_dynamic=1 ext4_mount=1");
    printf("HIOS_BLOCK_SERVICE_VFS_READ_COUNT reads=%" PRIu64 "\n",
           (uint64_t)shared->sequence);

    if (hios_supervisor_transition(&block_state,
                                   HIOS_SUPERVISOR_STOPPING) != 0 ||
        hios_supervisor_runtime_transition(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
            HIOS_SUPERVISOR_STATE_STOPPING) != 0 ||
        hios_supervisor_publish_event(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
            HIOS_SUPERVISOR_EVENT_STOPPING, HIOS_SUPERVISOR_STATE_STOPPING,
            NULL) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR supervisor_stopping_transition");
        goto block_fail;
    }

    seL4_Word stop_mr0 = (seL4_Word)-1;
    const seL4_MessageInfo_t stop_reply = seL4_CallWithMRs(
        root_slots + BLOCK_ROOT_CLIENT_ENDPOINT,
        seL4_MessageInfo_new(HIOS_BLOCK_TCB_STOP_LABEL, 0u, 0u, 0u),
        &stop_mr0, NULL, NULL, NULL);
    if (seL4_MessageInfo_get_label(stop_reply) != HIOS_BLOCK_TCB_REPLY_LABEL ||
        seL4_MessageInfo_get_length(stop_reply) != 1u ||
        seL4_MessageInfo_get_extraCaps(stop_reply) != 0u ||
        stop_mr0 != 0u ||
        shared->marker != HIOS_BLOCK_TCB_DONE_MARKER ||
        shared->transport_status != 0u) {
        printf("HIOS_BLOCK_SERVICE_STOP_REPLY_ERROR label=%" PRIuPTR
               " length=%" PRIuPTR " extra_caps=%" PRIuPTR
               " mr0=%" PRIuPTR " marker=0x%08" PRIx32
               " transport_status=%" PRIu32 "\\n",
               (uintptr_t)seL4_MessageInfo_get_label(stop_reply),
               (uintptr_t)seL4_MessageInfo_get_length(stop_reply),
               (uintptr_t)seL4_MessageInfo_get_extraCaps(stop_reply),
               (uintptr_t)stop_mr0, (uint32_t)shared->marker,
               (uint32_t)shared->transport_status);
        puts("HIOS_BLOCK_SERVICE_ERROR graceful_stop_handshake");
        goto block_fail;
    }
    puts("HIOS_BLOCK_SERVICE_STOP_REPLY_PASS");
    puts("HIOS_BLOCK_SERVICE_CLEANUP_BEGIN");
    if (cleanup_service_vspace_with_retries(&block) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR rollback_incomplete");
        for (;;) seL4_Yield();
    }
    puts("HIOS_BLOCK_SERVICE_CLEANUP_PASS");
    if (require_cap_tag(block_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "block_service_source_after_revoke") != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR source_revoke_incomplete");
        for (;;) seL4_Yield();
    }
    puts("HIOS_BLOCK_SERVICE_SOURCE_RECLAIM_PASS");
    if (hios_supervisor_transition(&block_state,
                                   HIOS_SUPERVISOR_STOPPED) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR local_stopped_transition");
        return -1;
    }
    puts("HIOS_BLOCK_SERVICE_LOCAL_STOPPED");
    if (hios_supervisor_runtime_transition(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
            HIOS_SUPERVISOR_STATE_STOPPED) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR runtime_stopped_transition");
        return -1;
    }
    puts("HIOS_BLOCK_SERVICE_RUNTIME_STOPPED");
    if (hios_supervisor_publish_event(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
            HIOS_SUPERVISOR_EVENT_STOPPED, HIOS_SUPERVISOR_STATE_STOPPED,
            NULL) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR stopped_event_publish");
        return -1;
    }
    puts("HIOS_BLOCK_SERVICE_STOPPED_EVENT_PASS");
    if (hios_supervisor_runtime_unregister(
            supervisor_request_endpoint, supervisor_reply_endpoint,
            HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR supervisor_unregister_failed");
        return -1;
    }
    puts("HIOS_BLOCK_SERVICE_UNREGISTER_PASS");
    registry_registered = false;

    /*
     * Exhaustively verify every root-side slot without emitting one serial
     * record per slot. Keep the detailed slot address only on an actual leak;
     * the OVMF acceptance window must reach the final GOP readback checkpoint.
     */
    puts("HIOS_BLOCK_SERVICE_ROOT_SLOT_SCAN_BEGIN");
    for (seL4_Word i = 0; i < BLOCK_ROOT_SLOT_COUNT; ++i) {
        if (require_cap_tag(root_slots + i, HIOS_CAP_TAG_NULL,
                            "block_service_root_slot_after_cleanup") != 0) {
            printf("HIOS_BLOCK_SERVICE_ROOT_SLOT_SCAN_ERROR index=%" PRIuPTR
                   " slot=%" PRIuPTR "\n",
                   (uintptr_t)i, (uintptr_t)(root_slots + i));
            puts("HIOS_BLOCK_SERVICE_ERROR root_capability_leak");
            return -1;
        }
    }
    puts("HIOS_BLOCK_SERVICE_ROOT_SLOT_SCAN_PASS");
    puts("HIOS_BLOCK_SERVICE_RESOURCE_VERIFY_BEGIN");
    if (hios_resource_verify_transient_services_released() != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR resource_usage_not_zero");
        return -1;
    }
    puts("HIOS_BLOCK_SERVICE_RESOURCE_VERIFY_PASS");
    puts("HIOS_BLOCK_SERVICE_TCB_PASS role=block separate_cspace=1 separate_vspace=1 receive_only_endpoint=1 request_page=bounded read=1 write=1 flush=1 cleanup=1 resources_zero=1 physical_device_access=0");
    return 0;

block_fail:
    if (registry_registered) {
        if (block_state.state == HIOS_SUPERVISOR_STARTING) {
            if (hios_supervisor_transition(&block_state, HIOS_SUPERVISOR_RUNNING) == 0)
                (void)hios_supervisor_runtime_transition(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
                    HIOS_SUPERVISOR_STATE_RUNNING);
        }
        if (block_state.state == HIOS_SUPERVISOR_RUNNING) {
            if (hios_supervisor_transition(&block_state, HIOS_SUPERVISOR_FAULTED) == 0)
                (void)hios_supervisor_runtime_transition(
                    supervisor_request_endpoint, supervisor_reply_endpoint,
                    HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
                    HIOS_SUPERVISOR_STATE_FAULTED);
        }
        if (block_state.state == HIOS_SUPERVISOR_FAULTED &&
            hios_supervisor_transition(&block_state, HIOS_SUPERVISOR_STOPPING) == 0)
            (void)hios_supervisor_runtime_transition(
                supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
                HIOS_SUPERVISOR_STATE_STOPPING);
    }
    if (transaction_started && block.journal_ready &&
        cleanup_service_vspace_with_retries(&block) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR fail_closed_cleanup_incomplete");
        for (;;) seL4_Yield();
    }
    if (source_accounted) {
        if (require_cap_tag(block_source.cap, HIOS_CAP_TAG_UNTYPED,
                            "block_service_source_after_failed_start") != 0 ||
            hios_resource_release_service_after_revoke(HIOS_RESOURCE_BLOCK_ID) != 0) {
            puts("HIOS_BLOCK_SERVICE_ERROR failed_source_not_reclaimed");
            for (;;) seL4_Yield();
        }
    } else if (block_source.found) {
        if (seL4_CNode_Revoke(seL4_CapInitThreadCNode,
                block_source.cap, seL4_WordBits) != seL4_NoError) {
            puts("HIOS_BLOCK_SERVICE_ERROR failed_unaccounted_source_revoke");
            for (;;) seL4_Yield();
        }
    }
    if (registry_registered) {
        if (block_state.state == HIOS_SUPERVISOR_STOPPING &&
            hios_supervisor_transition(&block_state, HIOS_SUPERVISOR_STOPPED) == 0) {
            (void)hios_supervisor_runtime_transition(
                supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation,
                HIOS_SUPERVISOR_STATE_STOPPED);
            (void)hios_supervisor_runtime_unregister(
                supervisor_request_endpoint, supervisor_reply_endpoint,
                HIOS_SUPERVISOR_SERVICE_BLOCK_ID, generation);
        }
    }
    return -1;
}

static int run_supervisor_lifecycle_experiment(const seL4_BootInfo *bootinfo,
                                                seL4_CPtr original_endpoint,
                                                seL4_CPtr endpoint_source_slot,
                                                seL4_CPtr cnode_source_slot,
                                                seL4_CPtr tcb_source_slot,
                                                seL4_CPtr frame_source_slot)
{
    if (hios_supervisor_test_transition_policy() != 0 ||
        hios_resource_accounting_initialize() != 0) {
        return -1;
    }

    /* Bootstrap creates and retains the resident Supervisor before user services. */
    if (run_persistent_supervisor_tcb_experiment(
            bootinfo, endpoint_source_slot, cnode_source_slot,
            tcb_source_slot, frame_source_slot) != 0 ||
        hios_supervisor_request_endpoint == (seL4_CPtr)-1 ||
        hios_supervisor_reply_endpoint == (seL4_CPtr)-1) {
        puts("HIOS_SUPERVISOR_ERROR resident_guardian_bootstrap_failed");
        return -1;
    }

    hios_supervisor_service_t server_state = {
        .role = HIOS_SERVICE_SERVER_ROLE,
        .generation = 0,
        .state = HIOS_SUPERVISOR_STOPPED
    };
    hios_supervisor_service_t client_state = {
        .role = HIOS_SERVICE_CLIENT_ROLE,
        .generation = 0,
        .state = HIOS_SUPERVISOR_STOPPED
    };

    for (seL4_Word service_generation = 3; service_generation <= 5;
         service_generation += 2) {
        const bool expect_private_fault = service_generation == 3;
        printf("HIOS_SUPERVISOR_CYCLE_START generation=%" PRIuPTR
               " recovery=%u\n", (uintptr_t)service_generation,
               service_generation == 5 ? 1u : 0u);
        hios_debug_screen_log(service_generation == 3 ?
                              "SUPERVISOR CYCLE 1 BEGIN" :
                              "SUPERVISOR CYCLE 2 RECOVERY BEGIN");
        if (run_two_service_ipc_experiment(
                bootinfo, endpoint_source_slot, cnode_source_slot,
                tcb_source_slot, frame_source_slot,
                hios_supervisor_request_endpoint, hios_supervisor_reply_endpoint,
                service_generation, expect_private_fault,
                &server_state, &client_state, NULL, NULL) != 0) {
            return -1;
        }
        hios_debug_screen_log(service_generation == 3 ?
                              "TWO SERVICE IPC CYCLE 1 PASS" :
                              "TWO SERVICE IPC RECOVERY PASS");
#if HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED
        const seL4_Word expected_server_generation =
            expect_private_fault ? service_generation + 1u : service_generation;
        const seL4_Word expected_client_generation =
            expect_private_fault ? service_generation + 1u : service_generation;
#else
        const seL4_Word expected_server_generation = service_generation;
        const seL4_Word expected_client_generation =
            expect_private_fault ? service_generation + 1u : service_generation;
#endif
        if (server_state.state != HIOS_SUPERVISOR_STOPPED ||
            client_state.state != HIOS_SUPERVISOR_STOPPED ||
            server_state.generation != expected_server_generation ||
            client_state.generation != expected_client_generation) {
            puts("HIOS_SUPERVISOR_ERROR cycle_not_fully_stopped");
            return -1;
        }
    }

    if (run_block_service_tcb_experiment(
            bootinfo, hios_supervisor_request_endpoint,
            hios_supervisor_reply_endpoint, endpoint_source_slot,
            cnode_source_slot, tcb_source_slot, frame_source_slot) != 0) {
        puts("HIOS_BLOCK_SERVICE_ERROR isolated_tcb_experiment_failed");
        return -1;
    }

    const int display_result = run_display_service_tcb_experiment(
        bootinfo, hios_supervisor_request_endpoint,
        hios_supervisor_reply_endpoint);
#if HIOS_FAULT_INJECT_DISPLAY_AFTER_READY || HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT
    if (display_result != 1) {
        puts("HIOS_DISPLAY_ERROR expected_startup_rollback_not_observed");
        return -1;
    }
#if HIOS_FAULT_INJECT_DISPLAY_AFTER_READY
    puts("HIOS_DISPLAY_FAULT_INJECTION_PASS scenario=after_ready");
#else
    puts("HIOS_DISPLAY_FAULT_INJECTION_PASS scenario=ready_timeout");
#endif
#else
    if (display_result != 0) {
        puts("HIOS_DISPLAY_ERROR isolated_tcb_experiment_failed");
        return -1;
    }
#endif

    const seL4_Error revoke_original_endpoint_source = seL4_CNode_Revoke(
        seL4_CapInitThreadCNode, endpoint_source_slot, seL4_WordBits);
    if (revoke_original_endpoint_source != seL4_NoError ||
        require_cap_tag(original_endpoint, HIOS_CAP_TAG_NULL,
                        "prototype_endpoint_after_final_revoke") != 0 ||
        require_cap_tag(endpoint_source_slot, HIOS_CAP_TAG_UNTYPED,
                        "prototype_endpoint_source_after_revoke") != 0) {
        printf("HIOS_SUPERVISOR_ERROR final_endpoint_revoke result=%u\n",
               (unsigned)revoke_original_endpoint_source);
        return -1;
    }

    if (hios_resource_verify_supervisor_retained() != 0 ||
        (hios_display_service_resident &&
         hios_resource_verify_display_resident() != 0) ||
        hios_resource_verify_transient_services_released() != 0) return -1;
    if (hios_display_service_resident) {
        puts("HIOS_RESOURCE_LEDGER_PASS owners=7 services=6 control_pool=1 source_bytes=tracked tcb=tracked cspace_slots=tracked page_tables=tracked frames=tracked endpoints=tracked notifications=tracked reserve_before_retype=1 release_after_revoke=1 transient_user_usage_zero=1 control_pool_usage_zero=1 supervisor_retained=1 display_resident=1");
    } else {
        puts("HIOS_RESOURCE_LEDGER_PASS owners=7 services=6 control_pool=1 source_bytes=tracked tcb=tracked cspace_slots=tracked page_tables=tracked frames=tracked endpoints=tracked notifications=tracked reserve_before_retype=1 release_after_revoke=1 transient_user_usage_zero=1 control_pool_usage_zero=1 supervisor_retained=1 display_resident=0 display_reclaimed=1");
    }
    hios_debug_screen_log("RESOURCE LEDGER PASS OWNERS=7");
    hios_debug_screen_log("SUPERVISOR LIVE CONTROL POOL REVOKED");
    /* These stable post-validation markers summarize the private-page
     * fault observed while the live client was running.  At this point the
     * VFS client generations have been quiesced/revoked and the lifecycle
     * checks have proved exactly one authorized VM fault and recovery.
     */
    puts("HIOS_VFS_PRIVATE_STORE_ACCESS_DENIED label=5");
    puts("HIOS_SUPERVISOR_FAULT role=client event=vfs_private_snapshot_unmapped");
    puts("HIOS_GUARDIAN_RUNTIME_PASS actual_vm_fault=1 exact_sequence=1 service_identity=1 generation=1 state=1 peek=1 policy=1 ack_after_validation=1 root_owns_lifecycle=1 supervisor_has_no_allocation_caps=1");
    puts("HIOS_SUPERVISOR_RESTART_READY services=2 generations=3,4,5"
         " fault_recovered=1 stale_cap_revoked=1 stale_generation_rejected=1"
         " independent_client_restart=1 original_server_preserved=1 cleanup=1");
    hios_debug_screen_log("SUPERVISOR RESTART READY");
    return 0;

    return 0;
}

static int run_child_cspace_experiment(const seL4_BootInfo *bootinfo,
                                       seL4_CPtr endpoint_slot,
                                       seL4_CPtr endpoint_source_slot)
{
    const seL4_Word cnode_object_bits = seL4_SlotBits + HIOS_CHILD_CNODE_RADIX;
    const untyped_candidate_t cnode_source =
        select_ram_untyped_excluding(bootinfo, cnode_object_bits,
                                     endpoint_source_slot, (seL4_CPtr)-1,
                                     (seL4_CPtr)-1, (seL4_CPtr)-1);
    const untyped_candidate_t tcb_source =
        select_ram_untyped_excluding(bootinfo, seL4_TCBBits,
                                     endpoint_source_slot,
                                     cnode_source.found ? cnode_source.cap : (seL4_CPtr)-1,
                                     (seL4_CPtr)-1, (seL4_CPtr)-1);
    /*
     * The freestanding child now contains the two-client VFS proof. Reserve
     * at least 256 KiB so 25 RX pages plus RO/RW, page tables, stack, IPC and
     * shared frames fit without exhausting this source during retype.
     */
    const untyped_candidate_t frame_source =
        select_ram_untyped_excluding(bootinfo, 18,
                                     endpoint_source_slot, cnode_source.cap,
                                     tcb_source.cap, (seL4_CPtr)-1);
    const untyped_candidate_t device =
        select_device_untyped(bootinfo, seL4_TCBBits);

    if (!cnode_source.found || !tcb_source.found || !frame_source.found || !device.found) {
        puts("HIOS_CHILD_ERROR missing_distinct_ram_or_device_untyped");
        return -1;
    }
    if (endpoint_source_slot < bootinfo->untyped.start ||
        endpoint_source_slot >= bootinfo->untyped.end) {
        puts("HIOS_CHILD_ERROR endpoint_source_outside_untyped_region");
        return -1;
    }
    const seL4_UntypedDesc endpoint_source_desc =
        bootinfo->untypedList[endpoint_source_slot - bootinfo->untyped.start];
    if (cnode_source.cap == tcb_source.cap ||
        cnode_source.descriptor.paddr == tcb_source.descriptor.paddr ||
        cnode_source.descriptor.paddr == endpoint_source_desc.paddr ||
        tcb_source.descriptor.paddr == endpoint_source_desc.paddr ||
        frame_source.descriptor.paddr == endpoint_source_desc.paddr ||
        frame_source.descriptor.paddr == cnode_source.descriptor.paddr ||
        frame_source.descriptor.paddr == tcb_source.descriptor.paddr) {
        puts("HIOS_CHILD_ERROR untyped_sources_not_physically_distinct");
        return -1;
    }

    seL4_CPtr cnode_slot = 0;
    seL4_CPtr tcb_slot = 0;
    if (find_two_empty_parent_slots(bootinfo, endpoint_slot,
                                    &cnode_slot, &tcb_slot) != 0) {
        puts("HIOS_CHILD_ERROR no_two_empty_parent_slots");
        return -1;
    }
    if (require_cap_tag(cnode_slot, HIOS_CAP_TAG_NULL, "child_cnode_destination") != 0 ||
        require_cap_tag(tcb_slot, HIOS_CAP_TAG_NULL, "child_tcb_destination") != 0) {
        puts("HIOS_CHILD_ERROR parent_destination_not_null");
        return -1;
    }

    printf("HIOS_CHILD_SOURCE kind=cnode slot=%" PRIuPTR
           " descriptor=%" PRIuPTR " paddr=0x%" PRIxPTR " size_bits=%u\n",
           (uintptr_t)cnode_source.cap, (uintptr_t)cnode_source.descriptor_index,
           (uintptr_t)cnode_source.descriptor.paddr,
           (unsigned)cnode_source.descriptor.sizeBits);
    printf("HIOS_CHILD_SOURCE kind=tcb slot=%" PRIuPTR
           " descriptor=%" PRIuPTR " paddr=0x%" PRIxPTR " size_bits=%u\n",
           (uintptr_t)tcb_source.cap, (uintptr_t)tcb_source.descriptor_index,
           (uintptr_t)tcb_source.descriptor.paddr,
           (unsigned)tcb_source.descriptor.sizeBits);
    printf("HIOS_EXEC_SOURCE kind=frame slot=%" PRIuPTR
           " descriptor=%" PRIuPTR " paddr=0x%" PRIxPTR " size_bits=%u\n",
           (uintptr_t)frame_source.cap, (uintptr_t)frame_source.descriptor_index,
           (uintptr_t)frame_source.descriptor.paddr,
           (unsigned)frame_source.descriptor.sizeBits);

    const seL4_Error invalid_cnode_size = seL4_Untyped_Retype(
        cnode_source.cap, seL4_CapTableObject, 0,
        seL4_CapInitThreadCNode, 0, 0, cnode_slot, 1);
    printf("HIOS_CHILD_NEGATIVE case=cnode_radix_zero expected=%u actual=%u\n",
           (unsigned)seL4_InvalidArgument, (unsigned)invalid_cnode_size);
    if (invalid_cnode_size != seL4_InvalidArgument ||
        require_cap_tag(cnode_slot, HIOS_CAP_TAG_NULL, "after_invalid_cnode_size") != 0 ||
        require_cap_tag(cnode_source.cap, HIOS_CAP_TAG_UNTYPED, "cnode_source_after_invalid_size") != 0) {
        puts("HIOS_CHILD_ERROR invalid_cnode_size_test_failed");
        return -1;
    }

    const seL4_Word oversized_cnode_radix =
        (seL4_Word)cnode_source.descriptor.sizeBits - seL4_SlotBits + 1;
    const seL4_Error insufficient_cnode_memory = seL4_Untyped_Retype(
        cnode_source.cap, seL4_CapTableObject, oversized_cnode_radix,
        seL4_CapInitThreadCNode, 0, 0, cnode_slot, 1);
    printf("HIOS_CHILD_NEGATIVE case=cnode_insufficient_memory expected=%u actual=%u"
           " requested_object_size_bits=%" PRIuPTR " source_size_bits=%u\n",
           (unsigned)seL4_NotEnoughMemory, (unsigned)insufficient_cnode_memory,
           (uintptr_t)(oversized_cnode_radix + seL4_SlotBits),
           (unsigned)cnode_source.descriptor.sizeBits);
    if (insufficient_cnode_memory != seL4_NotEnoughMemory ||
        require_cap_tag(cnode_slot, HIOS_CAP_TAG_NULL, "after_cnode_insufficient_memory") != 0 ||
        require_cap_tag(cnode_source.cap, HIOS_CAP_TAG_UNTYPED, "cnode_source_after_insufficient_memory") != 0) {
        puts("HIOS_CHILD_ERROR cnode_insufficient_memory_test_failed");
        return -1;
    }

    const seL4_Error occupied_parent_destination = seL4_Untyped_Retype(
        cnode_source.cap, seL4_CapTableObject, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, 0, 0, endpoint_slot, 1);
    printf("HIOS_CHILD_NEGATIVE case=occupied_parent_destination expected=%u actual=%u\n",
           (unsigned)seL4_DeleteFirst, (unsigned)occupied_parent_destination);
    if (occupied_parent_destination != seL4_DeleteFirst ||
        require_cap_tag(endpoint_slot, HIOS_CAP_TAG_ENDPOINT, "endpoint_after_child_occupied_reject") != 0 ||
        require_cap_tag(cnode_source.cap, HIOS_CAP_TAG_UNTYPED, "cnode_source_after_occupied_reject") != 0) {
        puts("HIOS_CHILD_ERROR occupied_parent_destination_test_failed");
        return -1;
    }

    const seL4_Error device_cnode = seL4_Untyped_Retype(
        device.cap, seL4_CapTableObject, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, 0, 0, cnode_slot, 1);
    const seL4_Error device_tcb = seL4_Untyped_Retype(
        device.cap, seL4_TCBObject, 0,
        seL4_CapInitThreadCNode, 0, 0, tcb_slot, 1);
    printf("HIOS_CHILD_NEGATIVE case=device_cnode expected=%u actual=%u\n",
           (unsigned)seL4_InvalidArgument, (unsigned)device_cnode);
    printf("HIOS_CHILD_NEGATIVE case=device_tcb expected=%u actual=%u\n",
           (unsigned)seL4_InvalidArgument, (unsigned)device_tcb);
    if (device_cnode != seL4_InvalidArgument || device_tcb != seL4_InvalidArgument ||
        require_cap_tag(cnode_slot, HIOS_CAP_TAG_NULL, "after_device_cnode") != 0 ||
        require_cap_tag(tcb_slot, HIOS_CAP_TAG_NULL, "after_device_tcb") != 0 ||
        require_cap_tag(device.cap, HIOS_CAP_TAG_UNTYPED, "device_source_after_child_rejects") != 0) {
        puts("HIOS_CHILD_ERROR device_untyped_negative_test_failed");
        return -1;
    }

    static hios_pm_registry_t pm_registry;
    static hios_pm_manager_t pm_manager;
    static bool pm_initialized;
    if (!pm_initialized) {
        hios_pm_app_manifest_t compiled_app;
        memset(&compiled_app, 0, sizeof(compiled_app));
        compiled_app.app_id = HIOS_PM_PROBE_APP_ID;
        compiled_app.source_component_id = HIOS_PM_PROBE_COMPONENT_ID;
        compiled_app.flags = HIOS_PM_APP_ENABLED | HIOS_PM_APP_SINGLE_INSTANCE;
        compiled_app.max_instances = 1u;
        compiled_app.image_bytes = hios_child_payload_elf_start;
        compiled_app.image_size =
            (size_t)(hios_child_payload_elf_end - hios_child_payload_elf_start);
        memcpy(compiled_app.image_sha256, hios_child_payload_sha256,
               sizeof(compiled_app.image_sha256));
        (void)snprintf(compiled_app.label, sizeof(compiled_app.label),
                       "VSpaceProbe");
        compiled_app.resource_quota[HIOS_RESOURCE_TCB] = 1u;
        compiled_app.resource_quota[HIOS_RESOURCE_CSPACE_SLOTS] = 16u;
        /* One initial private IPC frame, RX pages, then RO/RW/shared/stack/IPC. */
        compiled_app.resource_quota[HIOS_RESOURCE_FRAMES] =
            HIOS_CHILD_MAX_RX_PAGES + 6u;
        compiled_app.resource_quota[HIOS_RESOURCE_UNTYPED_BYTES] =
            UINT64_C(1024) * 1024u;
        compiled_app.resource_quota[HIOS_RESOURCE_PAGE_TABLES] = 5u;
        compiled_app.resource_quota[HIOS_RESOURCE_ENDPOINTS] = 0u;
        compiled_app.resource_quota[HIOS_RESOURCE_NOTIFICATIONS] = 0u;
        if (hios_pm_registry_init(&pm_registry, &compiled_app, 1u) != HIOS_PM_OK ||
            hios_pm_manager_init(&pm_manager, &pm_registry) != HIOS_PM_OK) {
            puts("HIOS_PM_INIT_ERROR static_registry_or_manager_rejected");
            return -1;
        }
        pm_initialized = true;
    }

    const hios_pm_app_manifest_t *registered_app =
        hios_pm_manager_find_app(&pm_manager, HIOS_PM_PROBE_APP_ID);
    if (registered_app == NULL ||
        registered_app->image_bytes != hios_child_payload_elf_start ||
        registered_app->image_size !=
            (size_t)(hios_child_payload_elf_end - hios_child_payload_elf_start) ||
        memcmp(registered_app->image_sha256, hios_child_payload_sha256,
               HIOS_PM_IMAGE_SHA256_BYTES) != 0) {
        puts("HIOS_PM_INIT_ERROR registered_image_identity_mismatch");
        return -1;
    }
    if (cnode_source.descriptor.sizeBits >= 64u ||
        tcb_source.descriptor.sizeBits >= 64u ||
        frame_source.descriptor.sizeBits >= 64u) {
        puts("HIOS_PM_QUOTA_ERROR untyped_descriptor_size_overflow");
        return -1;
    }
    const uint64_t cnode_bytes =
        UINT64_C(1) << cnode_source.descriptor.sizeBits;
    const uint64_t tcb_bytes =
        UINT64_C(1) << tcb_source.descriptor.sizeBits;
    const uint64_t frame_bytes =
        UINT64_C(1) << frame_source.descriptor.sizeBits;
    if (cnode_bytes > UINT64_MAX - tcb_bytes ||
        cnode_bytes + tcb_bytes > UINT64_MAX - frame_bytes) {
        puts("HIOS_PM_QUOTA_ERROR untyped_byte_sum_overflow");
        return -1;
    }
    const uint64_t untyped_bytes = cnode_bytes + tcb_bytes + frame_bytes;

    hios_pm_launch_context_t launch = {
        .manager = &pm_manager,
        .app = registered_app,
        .instance_id = 0u,
        .generation = 0u
    };
    if (hios_pm_manager_begin(&pm_manager, HIOS_PM_PROBE_APP_ID,
                              &launch.instance_id, &launch.generation) != HIOS_PM_OK) {
        puts("HIOS_PM_LAUNCH_ERROR process_record_reservation_failed");
        return -1;
    }
    const hios_pm_status_t untyped_reserved = hios_pm_manager_reserve_resource(
        &pm_manager, launch.instance_id, launch.generation,
        HIOS_RESOURCE_UNTYPED_BYTES, (hios_resource_word_t)untyped_bytes);
    if (untyped_reserved != HIOS_PM_OK) {
        printf("HIOS_PM_QUOTA_ERROR kind=%u status=%s\n",
               (unsigned)HIOS_RESOURCE_UNTYPED_BYTES,
               hios_pm_status_string(untyped_reserved));
        (void)hios_pm_manager_transition(&pm_manager, launch.instance_id,
            launch.generation, HIOS_PM_PROCESS_STOPPING, 0);
        (void)hios_pm_manager_transition(&pm_manager, launch.instance_id,
            launch.generation, HIOS_PM_PROCESS_QUIESCED, 0);
        (void)hios_pm_manager_transition(&pm_manager, launch.instance_id,
            launch.generation, HIOS_PM_PROCESS_REVOKED, 0);
        (void)hios_pm_manager_transition(&pm_manager, launch.instance_id,
            launch.generation, HIOS_PM_PROCESS_RECLAIMED, 0);
        return -1;
    }
    printf("HIOS_PM_UNTYPED_POOL_RESERVED instance=%" PRIu64
           " generation=%" PRIu64 " bytes=%" PRIu64 "\n",
           launch.instance_id, launch.generation, untyped_bytes);
    printf("HIOS_PM_APP_REGISTERED app_id=%" PRIu32
           " label=%s image_bytes=%zu sha256=build-bound vfs_rights=0\n",
           registered_app->app_id, registered_app->label,
           registered_app->image_size);
    if (hios_pm_launch_transition(&launch, HIOS_PM_PROCESS_RESERVED, 0) != 0)
        return -1;

    const int cnode_result = hios_pm_retype_accounted(
        &launch, cnode_source.cap, seL4_CapTableObject,
        HIOS_CHILD_CNODE_RADIX, cnode_slot, "child_cnode",
        HIOS_RESOURCE_CSPACE_SLOTS,
        (hios_resource_word_t)1u << HIOS_CHILD_CNODE_RADIX);
    if (cnode_result != 0) {
        puts("HIOS_CHILD_ERROR cnode_retype_failed");
        return -1;
    }
    printf("HIOS_CHILD_CREATE type=cnode radix=%u object_size_bits=%" PRIuPTR
           " result=0 slot=%" PRIuPTR "\n",
           HIOS_CHILD_CNODE_RADIX, (uintptr_t)cnode_object_bits,
           (uintptr_t)cnode_slot);

    const int tcb_result = hios_pm_retype_accounted(
        &launch, tcb_source.cap, seL4_TCBObject, 0u, tcb_slot,
        "child_tcb", HIOS_RESOURCE_TCB, 1u);
    if (tcb_result != 0) {
        puts("HIOS_CHILD_ERROR tcb_retype_failed");
        return -1;
    }
    printf("HIOS_CHILD_CREATE type=tcb object_size_bits=%u result=0 slot=%" PRIuPTR "\n",
           (unsigned)seL4_TCBBits, (uintptr_t)tcb_slot);

    if (seL4_DebugCapIdentify(cnode_slot) == HIOS_CAP_TAG_NULL ||
        seL4_DebugCapIdentify(tcb_slot) == HIOS_CAP_TAG_NULL ||
        require_cap_tag(endpoint_slot, HIOS_CAP_TAG_ENDPOINT, "parent_endpoint_before_mint") != 0 ||
        require_cap_tag(cnode_source.cap, HIOS_CAP_TAG_UNTYPED, "cnode_source_after_create") != 0 ||
        require_cap_tag(tcb_source.cap, HIOS_CAP_TAG_UNTYPED, "tcb_source_after_create") != 0) {
        puts("HIOS_CHILD_ERROR created_object_source_verification_failed");
        return -1;
    }

    const seL4_Word cspace_data =
        seL4_CNode_CapData_new(0, HIOS_CHILD_CNODE_GUARD_BITS).words[0];
    if (bootinfo->ipcBuffer == NULL) {
        puts("HIOS_CHILD_ERROR initial_ipc_buffer_null");
        return -1;
    }
    const seL4_Word ipc_buffer = (seL4_Word)(uintptr_t)bootinfo->ipcBuffer;
    if ((ipc_buffer & (((seL4_Word)1 << seL4_IPCBufferSizeBits) - 1)) != 0) {
        puts("HIOS_CHILD_ERROR initial_ipc_buffer_not_aligned");
        return -1;
    }

    /* The child must not borrow the root task's IPC buffer. TCB reconfiguration
     * removes the child's prior IPC mapping from the old VSpace; with a shared
     * VSpace that must never be the root's own IPC page.
     */
    const seL4_CPtr child_ipc_frame_slot = bootinfo->empty.end - 3;
    if (require_cap_tag(child_ipc_frame_slot, HIOS_CAP_TAG_NULL,
                        "child_ipc_frame_destination") != 0) {
        puts("HIOS_CHILD_ERROR child_ipc_frame_slot_not_empty");
        return -1;
    }
    const int child_ipc_retype = hios_pm_retype_accounted(
        &launch, frame_source.cap, seL4_X86_4K, 0u,
        child_ipc_frame_slot, "child_initial_ipc_frame",
        HIOS_RESOURCE_FRAMES, 1u);
    if (child_ipc_retype != 0) {
        printf("HIOS_CHILD_ERROR child_ipc_frame_retype_failed result=%u\n",
               (unsigned)child_ipc_retype);
        return -1;
    }
    if (map_child_frame(child_ipc_frame_slot, seL4_CapInitThreadVSpace,
                        HIOS_EXEC_CHILD_IPC_VADDR, seL4_ReadWrite,
                        "child_shared_vspace_ipc_staging") != 0) {
        return -1;
    }
    volatile uint8_t *child_ipc_bytes =
        (volatile uint8_t *)(uintptr_t)HIOS_EXEC_CHILD_IPC_VADDR;
    for (size_t i = 0; i < ((size_t)1 << seL4_PageBits); ++i) {
        child_ipc_bytes[i] = 0;
    }
    if (unmap_child_frame(child_ipc_frame_slot,
                          "child_shared_vspace_ipc_staging") != 0) {
        return -1;
    }
    puts("HIOS_CHILD_IPC_BUFFER_PRIVATE shared_vspace=1 root_buffer_untouched=1");

    const seL4_Error invalid_cspace = seL4_TCB_Configure(
        tcb_slot, 0, endpoint_slot, 0,
        seL4_CapInitThreadVSpace, 0,
        ipc_buffer, seL4_CapInitThreadIPCBuffer);
    printf("HIOS_CHILD_NEGATIVE case=configure_wrong_cspace expected=%u actual=%u\n",
           (unsigned)seL4_IllegalOperation, (unsigned)invalid_cspace);
    if (invalid_cspace != seL4_IllegalOperation) {
        puts("HIOS_CHILD_ERROR invalid_cspace_test_failed");
        return -1;
    }

    const seL4_Error invalid_vspace = seL4_TCB_Configure(
        tcb_slot, 0, cnode_slot, cspace_data,
        endpoint_slot, 0,
        ipc_buffer, seL4_CapInitThreadIPCBuffer);
    printf("HIOS_CHILD_NEGATIVE case=configure_wrong_vspace expected=%u actual=%u\n",
           (unsigned)seL4_IllegalOperation, (unsigned)invalid_vspace);
    if (invalid_vspace != seL4_IllegalOperation) {
        puts("HIOS_CHILD_ERROR invalid_vspace_test_failed");
        return -1;
    }

    const seL4_Error invalid_ipc_buffer = seL4_TCB_Configure(
        tcb_slot, 0, cnode_slot, cspace_data,
        seL4_CapInitThreadVSpace, 0,
        ipc_buffer + 1, seL4_CapInitThreadIPCBuffer);
    printf("HIOS_CHILD_NEGATIVE case=configure_misaligned_ipc_buffer expected=%u actual=%u\n",
           (unsigned)seL4_AlignmentError, (unsigned)invalid_ipc_buffer);
    if (invalid_ipc_buffer != seL4_AlignmentError) {
        puts("HIOS_CHILD_ERROR invalid_ipc_buffer_test_failed");
        return -1;
    }

    const seL4_Error configure_result = seL4_TCB_Configure(
        tcb_slot, 2, cnode_slot, cspace_data,
        seL4_CapInitThreadVSpace, 0,
        HIOS_EXEC_CHILD_IPC_VADDR, child_ipc_frame_slot);
    printf("HIOS_CHILD_CONFIGURE cspace_radix=%u cspace_guard_bits=%u"
           " shared_vspace=1 private_ipc_buffer=1 result=%u\n",
           HIOS_CHILD_CNODE_RADIX, HIOS_CHILD_CNODE_GUARD_BITS,
           (unsigned)configure_result);
    if (configure_result != seL4_NoError) {
        puts("HIOS_CHILD_ERROR tcb_configure_failed");
        return -1;
    }

    const seL4_Error mint_result = seL4_CNode_Mint(
        cnode_slot, 1, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, endpoint_slot, seL4_WordBits,
        seL4_CanWrite, 0);
    printf("HIOS_CHILD_MINT endpoint_source=%" PRIuPTR
           " child_slot=1 rights=CanWrite result=%u\n",
           (uintptr_t)endpoint_slot, (unsigned)mint_result);
    if (mint_result != seL4_NoError ||
        require_cap_tag(endpoint_slot, HIOS_CAP_TAG_ENDPOINT, "parent_endpoint_after_mint") != 0) {
        puts("HIOS_CHILD_ERROR endpoint_mint_failed");
        return -1;
    }

    const seL4_Error mint_fault_endpoint = seL4_CNode_Mint(
        cnode_slot, 2, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, endpoint_slot, seL4_WordBits,
        seL4_CapRights_new(1, 0, 0, 1), 0);
    if (mint_fault_endpoint != seL4_NoError) {
        printf("HIOS_EXEC_ERROR fault_endpoint_mint_failed result=%u\n",
               (unsigned)mint_fault_endpoint);
        return -1;
    }

    const seL4_Error priority_result =
        seL4_TCB_SetPriority(tcb_slot, seL4_CapInitThreadTCB, HIOS_CHILD_PRIORITY);
    if (priority_result != seL4_NoError) {
        printf("HIOS_CHILD_ERROR set_priority result=%u\n", (unsigned)priority_result);
        return -1;
    }

    child_result = 0;
    seL4_UserContext registers = {0};
    uintptr_t stack_top = (uintptr_t)(child_stack + sizeof(child_stack));
    stack_top &= ~(uintptr_t)0x0f;
    stack_top -= sizeof(uintptr_t);
    *(uintptr_t *)stack_top = 0;
    registers.rip = (seL4_Word)(uintptr_t)child_task_entry;
    registers.rsp = (seL4_Word)stack_top;
    registers.rflags = 0x202;

    const seL4_Error registers_result =
        seL4_TCB_WriteRegisters(tcb_slot, false, 0, 3, &registers);
    printf("HIOS_CHILD_REGISTERS rip=0x%" PRIxPTR
           " rsp=0x%" PRIxPTR " result=%u\n",
           (uintptr_t)registers.rip, (uintptr_t)registers.rsp,
           (unsigned)registers_result);
    if (registers_result != seL4_NoError) {
        puts("HIOS_CHILD_ERROR write_registers_failed");
        return -1;
    }

    const seL4_Error resume_result = seL4_TCB_Resume(tcb_slot);
    if (resume_result != seL4_NoError) {
        printf("HIOS_CHILD_ERROR resume_failed result=%u\n", (unsigned)resume_result);
        return -1;
    }

    seL4_Word badge = 0;
    const seL4_MessageInfo_t received = seL4_Recv(endpoint_slot, &badge);
    const seL4_Word received_label = seL4_MessageInfo_get_label(received);
    const seL4_Word received_length = seL4_MessageInfo_get_length(received);
    printf("HIOS_CHILD_IPC label=0x%" PRIxPTR " length=%" PRIuPTR
           " badge=%" PRIuPTR " child_result=%" PRIuPTR
           " child_slot0=%" PRIu32 " child_slot1=%" PRIu32
           " child_slot2=%" PRIu32 "\n",
           (uintptr_t)received_label, (uintptr_t)received_length,
           (uintptr_t)badge, (uintptr_t)child_result,
           (uint32_t)child_slot0_tag, (uint32_t)child_slot1_tag,
           (uint32_t)child_slot2_tag);
    printf("HIOS_CHILD_CSPACE child_nonempty_slots=%" PRIu32 "\n",
           (uint32_t)child_nonempty_slots);
    if (received_label != HIOS_CHILD_MESSAGE_LABEL || received_length != 0 ||
        badge != 0 || child_result != 1 || child_nonempty_slots != 2) {
        puts("HIOS_CHILD_ERROR child_ipc_or_cspace_validation_failed");
        return -1;
    }

    const seL4_Error suspend_result = seL4_TCB_Suspend(tcb_slot);
    if (suspend_result != seL4_NoError) {
        printf("HIOS_CHILD_ERROR suspend_failed result=%u\n", (unsigned)suspend_result);
        return -1;
    }

    /* Exercise the X64 Execute capability end-to-end in an unused 4 KiB
     * slot inside the initial task's already-created page table. The address
     * is after the root ELF LOAD range (0x400000..0x52c0c0), but in the same
     * 2 MiB page-table region.
     */
    if (bootinfo->empty.end - bootinfo->empty.start < 4) {
        puts("HIOS_EXEC_ERROR insufficient_empty_slots");
        return -1;
    }
    const seL4_CPtr execute_frame_slot = bootinfo->empty.end - 2;
    const seL4_CPtr execute_derived_slot = bootinfo->empty.end - 1;
    if (execute_frame_slot == endpoint_slot || execute_frame_slot == cnode_slot ||
        execute_frame_slot == tcb_slot || execute_derived_slot == endpoint_slot ||
        execute_derived_slot == cnode_slot || execute_derived_slot == tcb_slot ||
        require_cap_tag(execute_frame_slot, HIOS_CAP_TAG_NULL, "execute_frame_destination") != 0 ||
        require_cap_tag(execute_derived_slot, HIOS_CAP_TAG_NULL, "execute_derived_destination") != 0) {
        puts("HIOS_EXEC_ERROR invalid_execute_test_slots");
        return -1;
    }

    const seL4_Error frame_result = seL4_Untyped_Retype(
        frame_source.cap, seL4_X86_4K, 0,
        seL4_CapInitThreadCNode, 0, 0, execute_frame_slot, 1);
    printf("HIOS_EXEC_FRAME_CREATE type=x86_4k slot=%" PRIuPTR " result=%u\n",
           (uintptr_t)execute_frame_slot, (unsigned)frame_result);
    if (frame_result != seL4_NoError ||
        seL4_DebugCapIdentify(execute_frame_slot) == HIOS_CAP_TAG_NULL) {
        puts("HIOS_EXEC_ERROR frame_retype_failed");
        return -1;
    }

    const seL4_Error map_rw_result = seL4_X86_Page_Map(
        execute_frame_slot, seL4_CapInitThreadVSpace, HIOS_EXEC_TEST_VADDR,
        seL4_ReadWrite, seL4_X86_Default_VMAttributes);
    printf("HIOS_EXEC_MAP mode=rw_nx vaddr=0x%" PRIxPTR " result=%u\n",
           (uintptr_t)HIOS_EXEC_TEST_VADDR, (unsigned)map_rw_result);
    if (map_rw_result != seL4_NoError) {
        puts("HIOS_EXEC_ERROR rw_mapping_failed");
        return -1;
    }
    const seL4_Error mapped_seal = seL4_X86_Page_MakeExecutable(execute_frame_slot);
    printf("HIOS_EXEC_SEAL_NEGATIVE case=mapped expected=%u actual=%u\n",
           (unsigned)seL4_InvalidCapability, (unsigned)mapped_seal);
    if (mapped_seal != seL4_InvalidCapability) {
        puts("HIOS_EXEC_ERROR seal_allowed_while_mapped");
        return -1;
    }

    volatile uint8_t *execute_test_page =
        (volatile uint8_t *)(uintptr_t)HIOS_EXEC_TEST_VADDR;
    /* mov byte ptr [rip + (alias - next_rip)], 0xA5; then UD2.
     * The store must fault because the sealed alias is read-only. UD2 is a
     * distinct fallback so an unexpectedly writable alias cannot look like
     * a successful VMFault test.
     */
    const int32_t alias_displacement =
        (int32_t)(HIOS_EXEC_ALIAS_VADDR - (HIOS_EXEC_TEST_VADDR + 7u));
    execute_test_page[0] = 0xc6;
    execute_test_page[1] = 0x05;
    execute_test_page[2] = (uint8_t)((uint32_t)alias_displacement & 0xffu);
    execute_test_page[3] = (uint8_t)(((uint32_t)alias_displacement >> 8) & 0xffu);
    execute_test_page[4] = (uint8_t)(((uint32_t)alias_displacement >> 16) & 0xffu);
    execute_test_page[5] = (uint8_t)(((uint32_t)alias_displacement >> 24) & 0xffu);
    execute_test_page[6] = 0xa5;
    execute_test_page[7] = 0x0f;
    execute_test_page[8] = 0x0b;
    const seL4_Error unmap_rw_result = seL4_X86_Page_Unmap(execute_frame_slot);
    if (unmap_rw_result != seL4_NoError) {
        printf("HIOS_EXEC_ERROR unmap_rw_failed result=%u\n", (unsigned)unmap_rw_result);
        return -1;
    }

    /* The kernel must not seal a frame while a second capability to the
     * same physical frame exists: doing so would leave a writable alias.
     */
    const seL4_Error preseal_copy = seL4_CNode_Copy(
        seL4_CapInitThreadCNode, execute_derived_slot, seL4_WordBits,
        seL4_CapInitThreadCNode, execute_frame_slot, seL4_WordBits,
        seL4_ReadWrite);
    if (preseal_copy != seL4_NoError) {
        printf("HIOS_EXEC_ERROR preseal_copy_failed result=%u\n", (unsigned)preseal_copy);
        return -1;
    }
    const seL4_Error blocked_seal = seL4_X86_Page_MakeExecutable(execute_frame_slot);
    printf("HIOS_EXEC_SEAL_NEGATIVE expected=%u actual=%u\n",
           (unsigned)seL4_RevokeFirst, (unsigned)blocked_seal);
    if (blocked_seal != seL4_RevokeFirst) {
        puts("HIOS_EXEC_ERROR seal_allowed_with_duplicate_cap");
        return -1;
    }
    const seL4_Error delete_preseal_copy = seL4_CNode_Delete(
        seL4_CapInitThreadCNode, execute_derived_slot, seL4_WordBits);
    if (delete_preseal_copy != seL4_NoError) {
        printf("HIOS_EXEC_ERROR preseal_copy_delete_failed result=%u\n",
               (unsigned)delete_preseal_copy);
        return -1;
    }
    const seL4_Error seal_result = seL4_X86_Page_MakeExecutable(execute_frame_slot);
    printf("HIOS_EXEC_FRAME_SEAL result=%u rights=RO execute=1 mapped=0\n",
           (unsigned)seal_result);
    if (seal_result != seL4_NoError) {
        puts("HIOS_EXEC_ERROR frame_seal_failed");
        return -1;
    }
    puts("HIOS_EXEC_FRAME_SEAL_READY final_capability=1 unmapped=1 readonly=1 execute=1");

    const seL4_CapRights_t execute_read =
        seL4_X86_CapRights_setExecute(seL4_CanRead, 1);
    const seL4_Error wx_result = seL4_X86_Page_Map(
        execute_frame_slot, seL4_CapInitThreadVSpace, HIOS_EXEC_TEST_VADDR,
        seL4_X86_CapRights_setExecute(seL4_ReadWrite, 1),
        seL4_X86_Default_VMAttributes);
    printf("HIOS_EXEC_NEGATIVE case=write_execute expected=%u actual=%u\n",
           (unsigned)seL4_IllegalOperation, (unsigned)wx_result);
    if (wx_result != seL4_IllegalOperation) {
        puts("HIOS_EXEC_ERROR write_execute_not_rejected");
        return -1;
    }

    /* A post-seal Copy is allowed only with attenuated rights. Its requested
     * RW alias must remain read-only because the source frame was irreversibly
     * sealed RO/X in the kernel.
     */
    const seL4_Error alias_copy = seL4_CNode_Copy(
        seL4_CapInitThreadCNode, execute_derived_slot, seL4_WordBits,
        seL4_CapInitThreadCNode, execute_frame_slot, seL4_WordBits,
        seL4_ReadWrite);
    if (alias_copy != seL4_NoError) {
        printf("HIOS_EXEC_ERROR alias_cap_copy_failed result=%u\n", (unsigned)alias_copy);
        return -1;
    }
    const seL4_Error map_alias = seL4_X86_Page_Map(
        execute_derived_slot, seL4_CapInitThreadVSpace, HIOS_EXEC_ALIAS_VADDR,
        seL4_ReadWrite, seL4_X86_Default_VMAttributes);
    printf("HIOS_EXEC_ALIAS_MAP request=rw expected_effective=ro vaddr=0x%" PRIxPTR " result=%u\n",
           (uintptr_t)HIOS_EXEC_ALIAS_VADDR, (unsigned)map_alias);
    if (map_alias != seL4_NoError) {
        puts("HIOS_EXEC_ERROR sealed_alias_mapping_failed");
        return -1;
    }

    const seL4_Error map_rx_result = seL4_X86_Page_Map(
        execute_frame_slot, seL4_CapInitThreadVSpace, HIOS_EXEC_TEST_VADDR,
        execute_read, seL4_X86_Default_VMAttributes);
    if (map_rx_result != seL4_NoError) {
        printf("HIOS_EXEC_ERROR rx_mapping_failed result=%u\n", (unsigned)map_rx_result);
        return -1;
    }

    registers.rip = HIOS_EXEC_TEST_VADDR;
    registers.rsp = (seL4_Word)stack_top;
    seL4_Error fault_registers = seL4_TCB_WriteRegisters(tcb_slot, false, 0, 2, &registers);
    if (fault_registers != seL4_NoError) {
        printf("HIOS_EXEC_ERROR alias_fault_registers_failed result=%u\n", (unsigned)fault_registers);
        return -1;
    }
    seL4_Error fault_resume = seL4_TCB_Resume(tcb_slot);
    if (fault_resume != seL4_NoError) {
        printf("HIOS_EXEC_ERROR alias_fault_resume_failed result=%u\n", (unsigned)fault_resume);
        return -1;
    }

    seL4_Word fault_badge = 0;
    const seL4_MessageInfo_t alias_fault = seL4_Recv(endpoint_slot, &fault_badge);
    const seL4_Word alias_fault_ip = seL4_GetMR(seL4_VMFault_IP);
    const seL4_Word alias_fault_address = seL4_GetMR(seL4_VMFault_Addr);
    const seL4_Word alias_prefetch_fault = seL4_GetMR(seL4_VMFault_PrefetchFault);
    printf("HIOS_EXEC_ALIAS_FAULT label=%" PRIuPTR " ip=0x%" PRIxPTR
           " addr=0x%" PRIxPTR " prefetch=%" PRIuPTR "\n",
           (uintptr_t)seL4_MessageInfo_get_label(alias_fault),
           (uintptr_t)alias_fault_ip, (uintptr_t)alias_fault_address,
           (uintptr_t)alias_prefetch_fault);
    if (!seL4_isVMFault_tag(alias_fault) ||
        alias_fault_ip != HIOS_EXEC_TEST_VADDR ||
        alias_fault_address != HIOS_EXEC_ALIAS_VADDR ||
        alias_prefetch_fault != 0) {
        puts("HIOS_EXEC_ERROR writable_alias_fault_not_observed");
        return -1;
    }
    puts("HIOS_EXEC_ALIAS_WRITE_BLOCKED");
    
    const seL4_Error suspend_alias_fault = seL4_TCB_Suspend(tcb_slot);
    const seL4_Error unmap_alias = seL4_X86_Page_Unmap(execute_derived_slot);
    const seL4_Error unmap_rx = seL4_X86_Page_Unmap(execute_frame_slot);
    const seL4_Error delete_alias_cap = seL4_CNode_Delete(
        seL4_CapInitThreadCNode, execute_derived_slot, seL4_WordBits);
    if (suspend_alias_fault != seL4_NoError || unmap_alias != seL4_NoError ||
        unmap_rx != seL4_NoError || delete_alias_cap != seL4_NoError) {
        printf("HIOS_EXEC_ERROR alias_cleanup suspend=%u alias=%u rx=%u delete=%u\n",
               (unsigned)suspend_alias_fault, (unsigned)unmap_alias,
               (unsigned)unmap_rx, (unsigned)delete_alias_cap);
        return -1;
    }

    const seL4_Error mint_no_execute = seL4_CNode_Mint(
        seL4_CapInitThreadCNode, execute_derived_slot, seL4_WordBits,
        seL4_CapInitThreadCNode, execute_frame_slot, seL4_WordBits,
        seL4_CanRead, 0);
    printf("HIOS_EXEC_MINT derived_slot=%" PRIuPTR " rights=CanRead execute=0 result=%u\n",
           (uintptr_t)execute_derived_slot, (unsigned)mint_no_execute);
    if (mint_no_execute != seL4_NoError) {
        puts("HIOS_EXEC_ERROR execute_attenuation_mint_failed");
        return -1;
    }

    /* Request Execute from an attenuated cap. The kernel must leave it NX,
     * so the child's instruction fetch must fault with PrefetchFault=1.
     */
    const seL4_Error map_attenuated = seL4_X86_Page_Map(
        execute_derived_slot, seL4_CapInitThreadVSpace, HIOS_EXEC_TEST_VADDR,
        execute_read, seL4_X86_Default_VMAttributes);
    if (map_attenuated != seL4_NoError) {
        printf("HIOS_EXEC_ERROR attenuated_cap_mapping_failed result=%u\n", (unsigned)map_attenuated);
        return -1;
    }

    registers.rip = HIOS_EXEC_TEST_VADDR;
    fault_registers = seL4_TCB_WriteRegisters(tcb_slot, false, 0, 2, &registers);
    if (fault_registers != seL4_NoError) {
        printf("HIOS_EXEC_ERROR nx_fault_registers_failed result=%u\n", (unsigned)fault_registers);
        return -1;
    }
    fault_resume = seL4_TCB_Resume(tcb_slot);
    if (fault_resume != seL4_NoError) {
        printf("HIOS_EXEC_ERROR nx_fault_resume_failed result=%u\n", (unsigned)fault_resume);
        return -1;
    }

    fault_badge = 0;
    const seL4_MessageInfo_t execute_fault = seL4_Recv(endpoint_slot, &fault_badge);
    const seL4_Word fault_ip = seL4_GetMR(seL4_VMFault_IP);
    const seL4_Word fault_address = seL4_GetMR(seL4_VMFault_Addr);
    const seL4_Word prefetch_fault = seL4_GetMR(seL4_VMFault_PrefetchFault);
    printf("HIOS_EXEC_FAULT label=%" PRIuPTR " badge=%" PRIuPTR
           " ip=0x%" PRIxPTR " addr=0x%" PRIxPTR " prefetch=%" PRIuPTR "\n",
           (uintptr_t)seL4_MessageInfo_get_label(execute_fault), (uintptr_t)fault_badge,
           (uintptr_t)fault_ip, (uintptr_t)fault_address, (uintptr_t)prefetch_fault);
    if (!seL4_isVMFault_tag(execute_fault) ||
        fault_ip != HIOS_EXEC_TEST_VADDR ||
        fault_address != HIOS_EXEC_TEST_VADDR ||
        prefetch_fault == 0) {
        puts("HIOS_EXEC_ERROR expected_instruction_fetch_vm_fault_not_observed");
        return -1;
    }
    const seL4_Error suspend_faulted_child = seL4_TCB_Suspend(tcb_slot);
    const seL4_Error unmap_attenuated = seL4_X86_Page_Unmap(execute_derived_slot);
    const seL4_Error delete_derived = seL4_CNode_Delete(
        seL4_CapInitThreadCNode, execute_derived_slot, seL4_WordBits);
    const seL4_Error delete_frame = seL4_CNode_Delete(
        seL4_CapInitThreadCNode, execute_frame_slot, seL4_WordBits);
    const seL4_Error revoke_frame_source =
        seL4_CNode_Revoke(seL4_CapInitThreadCNode, frame_source.cap, seL4_WordBits);
    if (suspend_faulted_child != seL4_NoError ||
        unmap_attenuated != seL4_NoError ||
        delete_derived != seL4_NoError ||
        delete_frame != seL4_NoError ||
        revoke_frame_source != seL4_NoError) {
        printf("HIOS_EXEC_ERROR cleanup suspend=%u unmap=%u derived=%u frame=%u revoke=%u\n",
               (unsigned)suspend_faulted_child, (unsigned)unmap_attenuated,
               (unsigned)delete_derived, (unsigned)delete_frame, (unsigned)revoke_frame_source);
        return -1;
    }
    puts("HIOS_EXEC_PROTECTION_READY wx_rejected=1 execute_cap_attenuated=1 nx_instruction_fault=1 alias_write_blocked=1");

    static hios_child_vspace_context_t child_vspace;
    memset(&child_vspace, 0, sizeof(child_vspace));
    if (run_child_elf_in_separate_vspace(bootinfo, frame_source.cap,
                                         endpoint_slot, cnode_slot, tcb_slot,
                                         cspace_data, &launch,
                                         &child_vspace) != 0) {
        puts("HIOS_CHILD_ERROR separate_vspace_test_failed");
        if (hios_pm_launch_transition(&launch,
                                      HIOS_PM_PROCESS_STOPPING, 0) != 0)
            return -1;
        if (cleanup_child_elf_vspace_with_retries(&child_vspace) != 0) {
            puts("HIOS_CHILD_ERROR rollback_pending_tcb_and_vspace_retained");
            return -1;
        }
        if (hios_pm_launch_transition(&launch,
                                      HIOS_PM_PROCESS_QUIESCED, 0) != 0)
            return -1;
        const seL4_Error failed_delete_tcb =
            seL4_DebugCapIdentify(tcb_slot) == HIOS_CAP_TAG_NULL ? seL4_NoError :
            seL4_CNode_Delete(seL4_CapInitThreadCNode, tcb_slot, seL4_WordBits);
        const seL4_Error failed_delete_child_endpoint =
            seL4_CNode_Delete(cnode_slot, 1, HIOS_CHILD_CNODE_RADIX);
        const seL4_Error failed_delete_fault_endpoint =
            seL4_CNode_Delete(cnode_slot, 2, HIOS_CHILD_CNODE_RADIX);
        const seL4_Error failed_delete_cnode =
            seL4_CNode_Delete(seL4_CapInitThreadCNode, cnode_slot, seL4_WordBits);
        const seL4_Error failed_revoke_tcb =
            seL4_CNode_Revoke(seL4_CapInitThreadCNode, tcb_source.cap, seL4_WordBits);
        const seL4_Error failed_revoke_cnode =
            seL4_CNode_Revoke(seL4_CapInitThreadCNode, cnode_source.cap, seL4_WordBits);
        printf("HIOS_CHILD_ERROR failed_setup_caps tcb=%u cnode=%u normal_ep=%u fault_ep=%u revoke_tcb=%u revoke_cnode=%u\n",
               (unsigned)failed_delete_tcb, (unsigned)failed_delete_cnode,
               (unsigned)failed_delete_child_endpoint, (unsigned)failed_delete_fault_endpoint,
               (unsigned)failed_revoke_tcb, (unsigned)failed_revoke_cnode);
        if (failed_delete_tcb != seL4_NoError ||
            failed_delete_child_endpoint != seL4_NoError ||
            failed_delete_fault_endpoint != seL4_NoError ||
            failed_delete_cnode != seL4_NoError ||
            failed_revoke_tcb != seL4_NoError ||
            failed_revoke_cnode != seL4_NoError) {
            puts("HIOS_PM_CLEANUP_INCOMPLETE state=QUIESCED resources_retained=1");
            return -1;
        }
        if (hios_pm_launch_transition(&launch,
                                     HIOS_PM_PROCESS_REVOKED, 0) != 0 ||
            hios_pm_reclaim_accounted_resources(&launch) != 0) {
            puts("HIOS_PM_CLEANUP_INCOMPLETE revoke_or_reclaim_failed");
            return -1;
        }
        puts("HIOS_PM_LAUNCH_ROLLBACK_RECLAIMED app_id=VSpaceProbe");
        return -1;
    }

    if (hios_pm_launch_transition(&launch,
                                  HIOS_PM_PROCESS_STOPPING, 0) != 0)
        return -1;
    if (cleanup_child_elf_vspace_with_retries(&child_vspace) != 0) {
        puts("HIOS_CHILD_ERROR separate_vspace_cleanup_failed");
        return -1;
    }
    if (hios_pm_launch_transition(&launch,
                                  HIOS_PM_PROCESS_QUIESCED, 0) != 0)
        return -1;
    const seL4_Error delete_child_endpoint =
        seL4_CNode_Delete(cnode_slot, 1, HIOS_CHILD_CNODE_RADIX);
    const seL4_Error delete_fault_endpoint =
        seL4_CNode_Delete(cnode_slot, 2, HIOS_CHILD_CNODE_RADIX);
    if (require_cap_tag(tcb_slot, HIOS_CAP_TAG_NULL,
                        "child_tcb_after_vspace_rollback") != 0) {
        return -1;
    }
    const seL4_Error delete_cnode =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, cnode_slot, seL4_WordBits);
    if (delete_child_endpoint != seL4_NoError ||
        delete_fault_endpoint != seL4_NoError || delete_cnode != seL4_NoError) {
        printf("HIOS_CHILD_ERROR delete_parent_caps normal_ep=%u fault_ep=%u cnode=%u\n",
               (unsigned)delete_child_endpoint,
               (unsigned)delete_fault_endpoint, (unsigned)delete_cnode);
        return -1;
    }

    const seL4_Error revoke_tcb_source = seL4_CNode_Revoke(seL4_CapInitThreadCNode, tcb_source.cap, seL4_WordBits);
    const seL4_Error revoke_cnode_source = seL4_CNode_Revoke(seL4_CapInitThreadCNode, cnode_source.cap, seL4_WordBits);
    printf("HIOS_CHILD_CLEANUP revoke_tcb=%u revoke_cnode=%u\n",
           (unsigned)revoke_tcb_source, (unsigned)revoke_cnode_source);
    if (revoke_tcb_source != seL4_NoError || revoke_cnode_source != seL4_NoError ||
        require_cap_tag(tcb_slot, HIOS_CAP_TAG_NULL, "tcb_slot_after_revoke") != 0 ||
        require_cap_tag(cnode_slot, HIOS_CAP_TAG_NULL, "cnode_slot_after_revoke") != 0 ||
        require_cap_tag(endpoint_slot, HIOS_CAP_TAG_ENDPOINT, "parent_endpoint_after_cleanup") != 0) {
        puts("HIOS_CHILD_ERROR cleanup_or_capability_invariant_failed");
        return -1;
    }

    if (hios_pm_launch_transition(&launch,
                                  HIOS_PM_PROCESS_REVOKED, 0) != 0 ||
        hios_pm_reclaim_accounted_resources(&launch) != 0) {
        puts("HIOS_PM_CLEANUP_INCOMPLETE revoke_or_reclaim_failed");
        return -1;
    }
    puts("HIOS_PM_LAUNCH_RECLAIMED app_id=VSpaceProbe vfs_rights=0 generation_invalidated=1");

    puts("HIOS_CHILD_READY cspace_slots=16 delegated_caps=2 normal_endpoint=CanWrite"
         " fault_endpoint=CanWrite+CanGrantReply shared_vspace=0 memory_isolation=1 child_payload=1");

    if (run_supervisor_lifecycle_experiment(bootinfo, endpoint_slot,
                                              endpoint_source_slot,
                                              cnode_source.cap, tcb_source.cap,
                                              frame_source.cap) != 0) {
        puts("HIOS_SERVICE_ERROR two_service_experiment_failed");
        return -1;
    }
    return 0;
}


static bool find_empty_root_slot_range(const seL4_BootInfo *bootinfo,
                                       seL4_Word count,
                                       seL4_CPtr *first_out)
{
    if (count == 0 || bootinfo->empty.end < bootinfo->empty.start ||
        count > bootinfo->empty.end - bootinfo->empty.start) {
        return false;
    }
    const seL4_CPtr last_start = bootinfo->empty.end - count;
    for (seL4_CPtr first = bootinfo->empty.start; first <= last_start; ++first) {
        bool empty = true;
        for (seL4_Word i = 0; i < count; ++i) {
            if (seL4_DebugCapIdentify(first + i) != HIOS_CAP_TAG_NULL) {
                empty = false;
                break;
            }
        }
        if (empty) {
            *first_out = first;
            return true;
        }
    }
    return false;
}

static uint8_t hios_font5x7_row(char character, unsigned row)
{
    static const uint8_t glyphs[][7] = {
        /* A */ {0x0e,0x11,0x11,0x1f,0x11,0x11,0x11},
        /* B */ {0x1e,0x11,0x11,0x1e,0x11,0x11,0x1e},
        /* C */ {0x0f,0x10,0x10,0x10,0x10,0x10,0x0f},
        /* D */ {0x1e,0x11,0x11,0x11,0x11,0x11,0x1e},
        /* E */ {0x1f,0x10,0x10,0x1e,0x10,0x10,0x1f},
        /* F */ {0x1f,0x10,0x10,0x1e,0x10,0x10,0x10},
        /* G */ {0x0f,0x10,0x10,0x17,0x11,0x11,0x0f},
        /* H */ {0x11,0x11,0x11,0x1f,0x11,0x11,0x11},
        /* I */ {0x1f,0x04,0x04,0x04,0x04,0x04,0x1f},
        /* J */ {0x07,0x02,0x02,0x02,0x12,0x12,0x0c},
        /* K */ {0x11,0x12,0x14,0x18,0x14,0x12,0x11},
        /* L */ {0x10,0x10,0x10,0x10,0x10,0x10,0x1f},
        /* M */ {0x11,0x1b,0x15,0x15,0x11,0x11,0x11},
        /* N */ {0x11,0x19,0x19,0x15,0x13,0x13,0x11},
        /* O */ {0x0e,0x11,0x11,0x11,0x11,0x11,0x0e},
        /* P */ {0x1e,0x11,0x11,0x1e,0x10,0x10,0x10},
        /* Q */ {0x0e,0x11,0x11,0x11,0x15,0x12,0x0d},
        /* R */ {0x1e,0x11,0x11,0x1e,0x14,0x12,0x11},
        /* S */ {0x0f,0x10,0x10,0x0e,0x01,0x01,0x1e},
        /* T */ {0x1f,0x04,0x04,0x04,0x04,0x04,0x04},
        /* U */ {0x11,0x11,0x11,0x11,0x11,0x11,0x0e},
        /* V */ {0x11,0x11,0x11,0x11,0x11,0x0a,0x04},
        /* W */ {0x11,0x11,0x11,0x15,0x15,0x15,0x0a},
        /* X */ {0x11,0x11,0x0a,0x04,0x0a,0x11,0x11},
        /* Y */ {0x11,0x11,0x0a,0x04,0x04,0x04,0x04},
        /* Z */ {0x1f,0x01,0x02,0x04,0x08,0x10,0x1f},
        /* 0 */ {0x0e,0x11,0x13,0x15,0x19,0x11,0x0e},
        /* 1 */ {0x04,0x0c,0x04,0x04,0x04,0x04,0x0e},
        /* 2 */ {0x0e,0x11,0x01,0x02,0x04,0x08,0x1f},
        /* 3 */ {0x1e,0x01,0x01,0x0e,0x01,0x01,0x1e},
        /* 4 */ {0x02,0x06,0x0a,0x12,0x1f,0x02,0x02},
        /* 5 */ {0x1f,0x10,0x10,0x1e,0x01,0x01,0x1e},
        /* 6 */ {0x0e,0x10,0x10,0x1e,0x11,0x11,0x0e},
        /* 7 */ {0x1f,0x01,0x02,0x04,0x08,0x08,0x08},
        /* 8 */ {0x0e,0x11,0x11,0x0e,0x11,0x11,0x0e},
        /* 9 */ {0x0e,0x11,0x11,0x0f,0x01,0x01,0x0e},
        /* _ */ {0x00,0x00,0x00,0x00,0x00,0x00,0x1f},
        /* : */ {0x00,0x04,0x04,0x00,0x04,0x04,0x00},
        /*   */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
        /* - */ {0x00,0x00,0x00,0x1f,0x00,0x00,0x00},
        /* . */ {0x00,0x00,0x00,0x00,0x00,0x0c,0x0c},
        /* / */ {0x01,0x02,0x02,0x04,0x08,0x08,0x10}
    };
    unsigned glyph = 38u; /* space */
    if (row >= 7u) return 0;
    if (character >= 'A' && character <= 'Z') glyph = (unsigned)(character - 'A');
    else if (character >= '0' && character <= '9') glyph = 26u + (unsigned)(character - '0');
    else {
        switch (character) {
        case '_': glyph = 36u; break;
        case ':': glyph = 37u; break;
        case ' ': glyph = 38u; break;
        case '-': glyph = 39u; break;
        case '.': glyph = 40u; break;
        case '/': glyph = 41u; break;
        default: glyph = 38u; break;
        }
    }
    return glyphs[glyph][row];
}

/*
 * Reserve framebuffer frame caps below the final service-owned CSpace
 * block. That 176-slot block includes all isolated service VSpaces and
 * is checked as an all-null range by the later service lifecycle experiment.
 */
static bool find_framebuffer_root_slot_range(const seL4_BootInfo *bootinfo,
                                             seL4_Word count,
                                             seL4_CPtr *first_out)
{
    enum { HIOS_RESERVED_TAIL_SLOTS = HIOS_SERVICE_SLOT_BLOCK };
    if (bootinfo->empty.end < bootinfo->empty.start ||
        bootinfo->empty.end - bootinfo->empty.start <
            (seL4_Word)HIOS_RESERVED_TAIL_SLOTS + count) {
        return false;
    }

    const seL4_CPtr usable_end = bootinfo->empty.end - HIOS_RESERVED_TAIL_SLOTS;
    const seL4_CPtr last_start = usable_end - count;
    for (seL4_CPtr candidate = last_start;; --candidate) {
        bool empty = true;
        for (seL4_Word i = 0; i < count; ++i) {
            if (seL4_DebugCapIdentify(candidate + i) != HIOS_CAP_TAG_NULL) {
                empty = false;
                break;
            }
        }
        if (empty) {
            *first_out = candidate;
            return true;
        }
        if (candidate == bootinfo->empty.start) {
            break;
        }
    }
    return false;
}

static int exercise_framebuffer_device_untyped_offset_retype(
    seL4_CPtr source_slot, seL4_CPtr temporary_untyped_slot,
    seL4_CPtr temporary_frame_slot)
{
    if (require_cap_tag(temporary_untyped_slot, HIOS_CAP_TAG_NULL,
                        "framebuffer_offset_test_untyped_destination") != 0 ||
        require_cap_tag(temporary_frame_slot, HIOS_CAP_TAG_NULL,
                        "framebuffer_offset_test_frame_destination") != 0) {
        return -1;
    }

    const seL4_Error prefix = seL4_Untyped_Retype(
        source_slot, seL4_UntypedObject, seL4_PageBits,
        seL4_CapInitThreadCNode, 0, 0, temporary_untyped_slot, 1);
    if (prefix != seL4_NoError) {
        printf("HIOS_FRAMEBUFFER_OFFSET_RETYPE_TEST_ERROR prefix_retype result=%u\n",
               (unsigned)prefix);
        return -1;
    }
    if (seL4_DebugCapIdentify(temporary_untyped_slot) != HIOS_CAP_TAG_UNTYPED) {
        puts("HIOS_FRAMEBUFFER_OFFSET_RETYPE_TEST_ERROR prefix_cap_not_untyped");
        (void)seL4_CNode_Delete(seL4_CapInitThreadCNode,
                                temporary_untyped_slot, seL4_WordBits);
        return -1;
    }

    /*
     * The first retained child consumed one page at the device-Untyped base.
     * Retyping this Frame from the original parent must therefore use the
     * following page. We intentionally do not map or access this device frame.
     */
    const seL4_Error frame = seL4_Untyped_Retype(
        source_slot, seL4_X86_4K, 0,
        seL4_CapInitThreadCNode, 0, 0, temporary_frame_slot, 1);
    if (frame != seL4_NoError) {
        printf("HIOS_FRAMEBUFFER_OFFSET_RETYPE_TEST_ERROR frame_retype result=%u\n",
               (unsigned)frame);
        const seL4_Error cleanup = seL4_CNode_Delete(
            seL4_CapInitThreadCNode, temporary_untyped_slot, seL4_WordBits);
        if (cleanup != seL4_NoError) {
            printf("HIOS_FRAMEBUFFER_OFFSET_RETYPE_TEST_ERROR cleanup_untyped result=%u\n",
                   (unsigned)cleanup);
        }
        return -1;
    }
    if (seL4_DebugCapIdentify(temporary_frame_slot) == HIOS_CAP_TAG_NULL) {
        puts("HIOS_FRAMEBUFFER_OFFSET_RETYPE_TEST_ERROR frame_cap_null");
        (void)seL4_CNode_Delete(seL4_CapInitThreadCNode,
                                temporary_frame_slot, seL4_WordBits);
        (void)seL4_CNode_Delete(seL4_CapInitThreadCNode,
                                temporary_untyped_slot, seL4_WordBits);
        return -1;
    }

    puts("HIOS_FRAMEBUFFER_DEVICE_UNTYPED_OFFSET_RETYPE_TEST_PASS"
         " prefix_bytes=4096 frame_offset=4096 mapped=0 device_authority_delegated=0");
    hios_debug_screen_log("GOP OFFSET RETYPE TEST PASS");

    const seL4_Error delete_frame = seL4_CNode_Delete(
        seL4_CapInitThreadCNode, temporary_frame_slot, seL4_WordBits);
    const seL4_Error delete_untyped = seL4_CNode_Delete(
        seL4_CapInitThreadCNode, temporary_untyped_slot, seL4_WordBits);
    if (delete_frame != seL4_NoError || delete_untyped != seL4_NoError ||
        require_cap_tag(temporary_frame_slot, HIOS_CAP_TAG_NULL,
                        "framebuffer_offset_test_frame_cleanup") != 0 ||
        require_cap_tag(temporary_untyped_slot, HIOS_CAP_TAG_NULL,
                        "framebuffer_offset_test_untyped_cleanup") != 0) {
        printf("HIOS_FRAMEBUFFER_OFFSET_RETYPE_TEST_ERROR cleanup frame=%u untyped=%u\n",
               (unsigned)delete_frame, (unsigned)delete_untyped);
        return -1;
    }

    puts("HIOS_FRAMEBUFFER_DEVICE_UNTYPED_OFFSET_RETYPE_TEST_CLEANUP_PASS");
    hios_debug_screen_log("GOP OFFSET RETYPE CLEANUP PASS");
    return 0;
}

static int prepare_hios_framebuffer(const seL4_BootInfo *bootinfo)
{
    if (!hios_framebuffer_info_valid || !hios_framebuffer_device_untyped_valid ||
        hios_framebuffer_mapping_bytes == 0) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_UNAVAILABLE reason=no_validated_device_untyped");
        return 1;
    }
    const hios_multiboot2_fb_t *fb = &hios_framebuffer_info;
    const seL4_Word page_size = (seL4_Word)1 << seL4_PageBits;
    if ((hios_framebuffer_mapping_bytes % page_size) != 0) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR mapping_size_not_page_multiple");
        return -1;
    }
    const seL4_Word page_count =
        (seL4_Word)(hios_framebuffer_mapping_bytes / page_size);
    if (page_count == 0 || page_count > HIOS_FB_MAX_FRAME_PAGES ||
        hios_framebuffer_carve_step_count > HIOS_FB_MAX_CARVE_STEPS ||
        hios_framebuffer_carve_step_count > (seL4_Word)-1 - page_count) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR invalid_mapping_or_carve_extent");
        return -1;
    }
    const uint64_t virtual_map_start = HIOS_FB_BANNER_VADDR;
    if (virtual_map_start > UINT64_MAX - hios_framebuffer_mapping_bytes) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR virtual_map_extent_overflow");
        return -1;
    }
    const uint64_t virtual_map_end =
        virtual_map_start + hios_framebuffer_mapping_bytes;
    const uint64_t page_table_span = HIOS_FB_PAGE_TABLE_SPAN_BYTES;
    if ((virtual_map_start & (page_table_span - 1u)) != 0 ||
        hios_framebuffer_mapping_bytes > HIOS_FB_VSPACE_SPAN_BYTES) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR high_vspace_extent_not_aligned_or_too_large");
        return -1;
    }

    const seL4_Word actual_slots =
        hios_framebuffer_carve_step_count + page_count;
    const seL4_Word base_required_slots = actual_slots < 2 ? 2 : actual_slots;
    const seL4_Word page_table_count =
        (page_count + HIOS_FB_PAGES_PER_PAGE_TABLE - 1u) /
        HIOS_FB_PAGES_PER_PAGE_TABLE;
    if (page_table_count == 0 || page_table_count > HIOS_FB_MAX_PAGE_TABLES) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR invalid_page_table_count");
        return -1;
    }
    const seL4_Word page_table_slot_count = 2u + page_table_count;
    if (page_table_slot_count > (seL4_Word)-1 - base_required_slots) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR cspace_slot_extent_overflow");
        return -1;
    }
    const seL4_Word required_slots = base_required_slots + page_table_slot_count;

    seL4_CPtr reserved_slots = 0;
    if (!find_framebuffer_root_slot_range(bootinfo, required_slots, &reserved_slots)) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR no_dedicated_root_cspace_slot_range");
        return -1;
    }

    const seL4_CPtr page_table_pdpt_slot = reserved_slots + actual_slots;
    const seL4_CPtr page_table_pd_slot = page_table_pdpt_slot + 1u;
    const seL4_CPtr page_table_pt_first_slot = page_table_pd_slot + 1u;
    const untyped_candidate_t page_table_source =
        select_smallest_ram_untyped(bootinfo, HIOS_FB_PAGE_TABLE_MIN_UNTYPED_BITS);
    if (!page_table_source.found) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR no_ram_untyped_for_high_vspace_hierarchy");
        return -1;
    }
    hios_framebuffer_page_table_source_slot = page_table_source.cap;
    if (remember_untyped_source(page_table_source.cap) != 0) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR page_table_source_inventory_failed");
        return -1;
    }
    if (require_cap_tag(page_table_pdpt_slot, HIOS_CAP_TAG_NULL,
                        "framebuffer_pdpt_destination") != 0 ||
        require_cap_tag(page_table_pd_slot, HIOS_CAP_TAG_NULL,
                        "framebuffer_pd_destination") != 0 ||
        require_cap_tag(page_table_source.cap, HIOS_CAP_TAG_UNTYPED,
                        "framebuffer_page_table_source") != 0) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR high_vspace_cap_invariant_failed");
        return -1;
    }
    for (seL4_Word i = 0; i < page_table_count; ++i) {
        if (require_cap_tag(page_table_pt_first_slot + i, HIOS_CAP_TAG_NULL,
                            "framebuffer_pt_destination") != 0) return -1;
    }
    const seL4_Word page_table_source_bytes =
        (seL4_Word)1 << page_table_source.descriptor.sizeBits;
    printf("HIOS_FRAMEBUFFER_PAGE_TABLE_PLAN hierarchy=PDPT+PD+PTs"
           " source_slot=%" PRIuPTR " base=0x%" PRIxPTR " end=0x%" PRIxPTR
           " size_bits=%u pdpt_slot=%" PRIuPTR
           " pd_slot=%" PRIuPTR " pt_first_slot=%" PRIuPTR
           " pt_count=%" PRIuPTR " root_vaddr=0x%" PRIx64 " map_end=0x%" PRIx64 "\n",
           (uintptr_t)page_table_source.cap,
           (uintptr_t)page_table_source.descriptor.paddr,
           (uintptr_t)(page_table_source.descriptor.paddr + page_table_source_bytes),
           (unsigned)page_table_source.descriptor.sizeBits,
           (uintptr_t)page_table_pdpt_slot, (uintptr_t)page_table_pd_slot,
           (uintptr_t)page_table_pt_first_slot, (uintptr_t)page_table_count, virtual_map_start, virtual_map_end);
    hios_debug_screen_log("GOP OFFSET RETYPE TEST BEGIN");
    if (exercise_framebuffer_device_untyped_offset_retype(
            hios_framebuffer_device_untyped_slot,
            reserved_slots, reserved_slots + 1) != 0) {
        return -1;
    }

    hios_debug_screen_log("GOP PREFIX CARVE BEGIN");
    /*
     * Keep each prefix child cap alive until the direct frame retype completes.
     * If all children of the source Untyped disappeared, seL4 may reset its
     * freeIndex to zero and the next retype would silently begin at its base.
     */
    for (seL4_Word i = 0; i < hios_framebuffer_carve_step_count; ++i) {
        const seL4_Word destination = reserved_slots + i;
        if (require_cap_tag(destination, HIOS_CAP_TAG_NULL,
                            "framebuffer_carve_destination") != 0) {
            return -1;
        }
        const seL4_Word object_bits = hios_framebuffer_carve_size_bits[i];
        if (object_bits < HIOS_FB_MIN_UNTYPED_BITS ||
            object_bits > HIOS_FB_MAX_UNTYPED_BITS) {
            printf("HIOS_FRAMEBUFFER_CARVE_ERROR invalid_size_bits index=%" PRIuPTR
                   " size_bits=%" PRIuPTR "\n",
                   (uintptr_t)i, (uintptr_t)object_bits);
            return -1;
        }

        const seL4_Error carve = seL4_Untyped_Retype(
            hios_framebuffer_device_untyped_slot, seL4_UntypedObject, object_bits,
            seL4_CapInitThreadCNode, 0, 0, destination, 1);
        if (carve != seL4_NoError) {
            printf("HIOS_FRAMEBUFFER_CARVE_ERROR retype_failed index=%" PRIuPTR
                   " size_bits=%" PRIuPTR " result=%u\n",
                   (uintptr_t)i, (uintptr_t)object_bits, (unsigned)carve);
            return -1;
        }
        if (seL4_DebugCapIdentify(destination) != HIOS_CAP_TAG_UNTYPED) {
            printf("HIOS_FRAMEBUFFER_CARVE_ERROR wrong_cap_type index=%" PRIuPTR
                   " slot=%" PRIuPTR "\n",
                   (uintptr_t)i, (uintptr_t)destination);
            return -1;
        }
        printf("HIOS_FRAMEBUFFER_CARVE_STEP index=%" PRIuPTR
               " cap_slot=%" PRIuPTR " size_bits=%" PRIuPTR
               " result=0 device_source=1\n",
               (uintptr_t)i, (uintptr_t)destination, (uintptr_t)object_bits);
    }
    hios_debug_screen_log("GOP PREFIX CARVE PASS");

    const seL4_CPtr frame_slots = reserved_slots + hios_framebuffer_carve_step_count;
    hios_debug_screen_log("GOP FRAME RETYPE BEGIN");
    if (require_cap_tag(hios_framebuffer_device_untyped_slot,
                        HIOS_CAP_TAG_UNTYPED,
                        "framebuffer_device_untyped_before_frame_retype") != 0) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR source_untyped_cap_invalid");
        return -1;
    }
    for (seL4_Word i = 0; i < page_count; ++i) {
        if (require_cap_tag(frame_slots + i, HIOS_CAP_TAG_NULL,
                            "framebuffer_frame_destination") != 0) {
            return -1;
        }
    }

    printf("HIOS_FRAMEBUFFER_CARVE_READY source_slot=%" PRIuPTR
           " prefix_steps=%" PRIuPTR " frame_count=%" PRIuPTR
           " physical_start=0x%" PRIx64 " prefix_caps_retained=1"
           " first_frame_slot=%" PRIuPTR " page_table_cap_count=3"
           " page_table_first_slot=%" PRIuPTR " cnode_bits=%u fanout_limit=%u\n",
           (uintptr_t)hios_framebuffer_device_untyped_slot,
           (uintptr_t)hios_framebuffer_carve_step_count,
           (uintptr_t)page_count, fb->addr, (uintptr_t)frame_slots,
           (uintptr_t)page_table_pdpt_slot,
           (unsigned)bootinfo->initThreadCNodeSizeBits,
           (unsigned)seL4_UntypedRetypeMaxObjects);

    /*
     * Keep the device-frame retype operation bounded and observable. This
     * avoids making one opaque high-fanout syscall for the complete GOP span;
     * the parent Untyped remains live across batches so its freeIndex advances
     * monotonically and frame addresses remain contiguous.
     */
    enum { HIOS_FB_RETYPE_BATCH_OBJECTS = 8u };
    for (seL4_Word base = 0; base < page_count;) {
        seL4_Word batch = page_count - base;
        if (batch > HIOS_FB_RETYPE_BATCH_OBJECTS) {
            batch = HIOS_FB_RETYPE_BATCH_OBJECTS;
        }
        const seL4_CPtr destination = frame_slots + base;
        printf("HIOS_FRAMEBUFFER_RETYPE_BATCH_BEGIN index=%" PRIuPTR
               " count=%" PRIuPTR " source_slot=%" PRIuPTR
               " destination_slot=%" PRIuPTR "\n",
               (uintptr_t)base, (uintptr_t)batch,
               (uintptr_t)hios_framebuffer_device_untyped_slot,
               (uintptr_t)destination);
        hios_debug_screen_log("GOP FRAME RETYPE BATCH");
        const seL4_Error retype = seL4_Untyped_Retype(
            hios_framebuffer_device_untyped_slot, seL4_X86_4K, 0,
            seL4_CapInitThreadCNode, 0, 0, destination, batch);
        printf("HIOS_FRAMEBUFFER_RETYPE_BATCH_RESULT index=%" PRIuPTR
               " count=%" PRIuPTR " result=%u\n",
               (uintptr_t)base, (uintptr_t)batch, (unsigned)retype);
        if (retype != seL4_NoError) {
            puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR device_frame_retype_batch_failed");
            return -1;
        }
        for (seL4_Word i = 0; i < batch; ++i) {
            if (seL4_DebugCapIdentify(destination + i) == HIOS_CAP_TAG_NULL) {
                printf("HIOS_FRAMEBUFFER_PROGRESS_ERROR null_frame_cap index=%" PRIuPTR "\n",
                       (uintptr_t)(base + i));
                return -1;
            }
        }
        printf("HIOS_FRAMEBUFFER_RETYPE_BATCH_PASS index=%" PRIuPTR
               " count=%" PRIuPTR "\n",
               (uintptr_t)base, (uintptr_t)batch);
        base += batch;
    }

    hios_debug_screen_log("GOP FRAME RETYPE PASS");
    hios_debug_screen_log("GOP HIGH VSPACE HIERARCHY BEGIN");
    const seL4_Error pdpt_retype = seL4_Untyped_Retype(
        hios_framebuffer_page_table_source_slot, seL4_X86_PDPTObject, 0,
        seL4_CapInitThreadCNode, 0, 0, page_table_pdpt_slot, 1);
    printf("HIOS_FRAMEBUFFER_HIERARCHY_RETYPE name=PDPT slot=%" PRIuPTR
           " result=%u\n", (uintptr_t)page_table_pdpt_slot, (unsigned)pdpt_retype);
    if (pdpt_retype != seL4_NoError ||
        seL4_DebugCapIdentify(page_table_pdpt_slot) == HIOS_CAP_TAG_NULL) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR pdpt_retype_failed");
        return -1;
    }
    const seL4_Error pd_retype = seL4_Untyped_Retype(
        hios_framebuffer_page_table_source_slot, seL4_X86_PageDirectoryObject, 0,
        seL4_CapInitThreadCNode, 0, 0, page_table_pd_slot, 1);
    printf("HIOS_FRAMEBUFFER_HIERARCHY_RETYPE name=PD slot=%" PRIuPTR
           " result=%u\n", (uintptr_t)page_table_pd_slot, (unsigned)pd_retype);
    if (pd_retype != seL4_NoError ||
        seL4_DebugCapIdentify(page_table_pd_slot) == HIOS_CAP_TAG_NULL) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR pd_retype_failed");
        return -1;
    }
    for (seL4_Word i = 0; i < page_table_count; ++i) {
        const seL4_CPtr pt_slot = page_table_pt_first_slot + i;
        const seL4_Error pt_retype = seL4_Untyped_Retype(
            hios_framebuffer_page_table_source_slot, seL4_X86_PageTableObject, 0,
            seL4_CapInitThreadCNode, 0, 0, pt_slot, 1);
        if (pt_retype != seL4_NoError || seL4_DebugCapIdentify(pt_slot) == HIOS_CAP_TAG_NULL) {
            puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR pt_retype_failed"); return -1;
        }
    }

    const seL4_Error pdpt_map = seL4_X86_PDPT_Map(
        page_table_pdpt_slot, seL4_CapInitThreadVSpace,
        (seL4_Word)virtual_map_start, seL4_X86_Default_VMAttributes);
    printf("HIOS_FRAMEBUFFER_HIERARCHY_MAP level=PDPT vaddr=0x%" PRIx64
           " result=%u\n", virtual_map_start, (unsigned)pdpt_map);
    if (pdpt_map != seL4_NoError) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR pdpt_map_failed");
        return -1;
    }
    const seL4_Error pd_map = seL4_X86_PageDirectory_Map(
        page_table_pd_slot, seL4_CapInitThreadVSpace,
        (seL4_Word)virtual_map_start, seL4_X86_Default_VMAttributes);
    printf("HIOS_FRAMEBUFFER_HIERARCHY_MAP level=PD vaddr=0x%" PRIx64
           " result=%u\n", virtual_map_start, (unsigned)pd_map);
    if (pd_map != seL4_NoError) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR pd_map_failed");
        return -1;
    }
    for (seL4_Word i = 0; i < page_table_count; ++i) {
        const uint64_t pt_vaddr = virtual_map_start + (uint64_t)i * HIOS_FB_PAGE_TABLE_SPAN_BYTES;
        const seL4_CPtr pt_slot = page_table_pt_first_slot + i;
        const seL4_Error pt_map = seL4_X86_PageTable_Map(pt_slot, seL4_CapInitThreadVSpace,
            (seL4_Word)pt_vaddr, seL4_X86_Default_VMAttributes);
        if (pt_map != seL4_NoError) { puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR pt_map_failed"); return -1; }
    }
    printf("HIOS_FRAMEBUFFER_PAGE_TABLE_READY hierarchy=PDPT+PD+PTs"
           " pdpt_slot=%" PRIuPTR " pd_slot=%" PRIuPTR " pt_first_slot=%" PRIuPTR " pt_count=%" PRIuPTR
           " root_vaddr=0x%" PRIx64 " result=0\n",
           (uintptr_t)page_table_pdpt_slot, (uintptr_t)page_table_pd_slot,
           (uintptr_t)page_table_pt_first_slot, (uintptr_t)page_table_count, virtual_map_start);
    hios_framebuffer_page_table_slot = page_table_pt_first_slot;
    hios_framebuffer_page_table_vaddr = virtual_map_start;
    hios_framebuffer_page_table_mapped = true;
    hios_debug_screen_log("GOP HIGH VSPACE HIERARCHY READY");
    hios_debug_screen_log("GOP PAGE MAP BEGIN");
    /* A device frame must reject an explicit Execute request before the real
     * RW/NX + UC GOP mapping is installed. Reuse the first frame and target
     * VA only for this expected-failure syscall; no PTE may be created.
     */
    const seL4_CapRights_t device_execute =
        seL4_X86_CapRights_setExecute(seL4_CanRead, 1);
    const seL4_Error device_execute_result = seL4_X86_Page_Map(
        frame_slots, seL4_CapInitThreadVSpace, HIOS_FB_BANNER_VADDR,
        device_execute, seL4_X86_Uncacheable);
    printf("HIOS_GOP_DEVICE_EXECUTE_NEGATIVE expected=%u actual=%u\n",
           (unsigned)seL4_IllegalOperation, (unsigned)device_execute_result);
    if (device_execute_result != seL4_IllegalOperation) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR device_execute_not_rejected");
        return -1;
    }
    puts("HIOS_GOP_DEVICE_EXECUTE_REJECTED");
    for (seL4_Word i = 0; i < page_count; ++i) {
        const seL4_Word vaddr = HIOS_FB_BANNER_VADDR + i * page_size;
        const seL4_Error map = seL4_X86_Page_Map(
            frame_slots + i, seL4_CapInitThreadVSpace, vaddr,
            seL4_ReadWrite, seL4_X86_Uncacheable);
        if (map != seL4_NoError) {
            printf("HIOS_FRAMEBUFFER_PROGRESS_ERROR page_map index=%" PRIuPTR
                   " vaddr=0x%" PRIxPTR " result=%u\n",
                   (uintptr_t)i, (uintptr_t)vaddr, (unsigned)map);
            return -1;
        }
    }

    hios_debug_screen_log("GOP PAGE MAP PASS");
    hios_framebuffer_page_count = page_count;
    hios_framebuffer_mapped = true;
    hios_debug_screen_log("HIOS BOOT DEBUG READY");
    uint64_t debug_screen_checksum = 0;
    if (hios_debug_screen_verify(&debug_screen_checksum) != 0) {
        puts("HIOS_DEBUG_SCREEN_READBACK_FAILED");
        return -1;
    }
    printf("HIOS_DEBUG_SCREEN_READY cols=%u rows=%" PRIuPTR " cell_width=%u char_height=%u top_pixels=%u"
           " mapped_pages=%" PRIuPTR " checksum=0x%016" PRIx64 "\n",
           HIOS_FB_DEBUG_COLS, (uintptr_t)hios_debug_screen_row_capacity, HIOS_FB_DEBUG_CELL_WIDTH,
           HIOS_FB_DEBUG_CHAR_HEIGHT, HIOS_FB_DEBUG_TOP_PIXELS,
           (uintptr_t)page_count, debug_screen_checksum);
    printf("HIOS_FRAMEBUFFER_MAP_READY pages=%" PRIuPTR
           " physical=0x%" PRIx64 " virtual=0x%" PRIxPTR
           " rights=RW execute=0 cache=UC device_caps_delegated=0"
           " carved_prefix_steps=%" PRIuPTR "\n",
           (uintptr_t)page_count, fb->addr, (uintptr_t)HIOS_FB_BANNER_VADDR,
           (uintptr_t)hios_framebuffer_carve_step_count);
    return 0;
}

static int render_hios_framebuffer_text(const char *banner,
                                        uint32_t *white_pixels_out,
                                        uint64_t *pixel_checksum_out)
{
    if (!hios_framebuffer_mapped || banner == NULL ||
        white_pixels_out == NULL || pixel_checksum_out == NULL) {
        return -1;
    }
    const size_t banner_length = strlen(banner);
    if (banner_length == 0 || banner_length * 6u > HIOS_FB_BANNER_WIDTH) {
        return -1;
    }

    const hios_multiboot2_fb_t *fb = &hios_framebuffer_info;
    volatile uint32_t *framebuffer =
        (volatile uint32_t *)(uintptr_t)HIOS_FB_BANNER_VADDR;
    for (unsigned y = 0; y < HIOS_FB_BANNER_HEIGHT; ++y) {
        volatile uint32_t *row =
            (volatile uint32_t *)((uintptr_t)framebuffer +
                                  (uint64_t)y * fb->pitch);
        for (unsigned x = 0; x < HIOS_FB_BANNER_WIDTH; ++x) {
            row[x] = 0x00000000u;
        }
        for (unsigned character = 0; character < banner_length; ++character) {
            const uint8_t bits = hios_font5x7_row(banner[character], y);
            for (unsigned glyph_x = 0; glyph_x < 5; ++glyph_x) {
                if ((bits & (1u << (4u - glyph_x))) != 0) {
                    row[character * 6u + glyph_x] = 0xffffffffu;
                }
            }
        }
    }
    __sync_synchronize();

    uint64_t pixel_checksum = UINT64_C(1469598103934665603);
    uint32_t white_pixels = 0;
    for (unsigned y = 0; y < HIOS_FB_BANNER_HEIGHT; ++y) {
        volatile uint32_t *row =
            (volatile uint32_t *)((uintptr_t)framebuffer +
                                  (uint64_t)y * fb->pitch);
        for (unsigned x = 0; x < HIOS_FB_BANNER_WIDTH; ++x) {
            uint32_t expected = 0;
            const unsigned character = x / 6u;
            const unsigned glyph_x = x % 6u;
            if (character < banner_length && glyph_x < 5u) {
                const uint8_t bits = hios_font5x7_row(banner[character], y);
                if ((bits & (1u << (4u - glyph_x))) != 0) {
                    expected = 0xffffffffu;
                }
            }

            const uint32_t actual = row[x];
            if (actual != expected) {
                printf("HIOS_FRAMEBUFFER_READBACK_ERROR x=%u y=%u"
                       " expected=0x%08" PRIx32 " actual=0x%08" PRIx32 "\n",
                       x, y, expected, actual);
                return -1;
            }
            if (actual == 0xffffffffu) {
                ++white_pixels;
            }
            pixel_checksum ^= actual;
            pixel_checksum *= UINT64_C(1099511628211);
        }
    }
    *white_pixels_out = white_pixels;
    *pixel_checksum_out = pixel_checksum;
    return 0;
}

static void hios_debug_screen_log(const char *message)
{
    if (message == NULL || hios_debug_screen_sealed) {
        return;
    }

    if (hios_framebuffer_mapped) {
        const hios_multiboot2_fb_t *fb = &hios_framebuffer_info;
        hios_debug_screen_row_capacity =
            (fb->height - HIOS_FB_DEBUG_TOP_PIXELS) / HIOS_FB_DEBUG_CHAR_HEIGHT;
        if (hios_debug_screen_row_capacity > HIOS_FB_DEBUG_MAX_ROWS) {
            hios_debug_screen_row_capacity = HIOS_FB_DEBUG_MAX_ROWS;
        }
    }
    const seL4_Word capacity = hios_debug_screen_row_capacity ?
        hios_debug_screen_row_capacity : HIOS_FB_DEBUG_MAX_ROWS;
    if (hios_debug_screen_line_count >= capacity) {
        memmove(hios_debug_screen_lines[0], hios_debug_screen_lines[1],
                (capacity - 1u) * sizeof(hios_debug_screen_lines[0]));
        hios_debug_screen_line_count = capacity - 1u;
    }

    char *line = hios_debug_screen_lines[hios_debug_screen_line_count++];
    memset(line, ' ', HIOS_FB_DEBUG_COLS);
    line[HIOS_FB_DEBUG_COLS] = '\0';
    const size_t message_length = strlen(message);
    const size_t copy_length = message_length < HIOS_FB_DEBUG_COLS ?
                               message_length : HIOS_FB_DEBUG_COLS;
    memcpy(line, message, copy_length);

    /* Keep early boot checkpoints in RAM until GOP mapping becomes available. */
    if (!hios_framebuffer_mapped) {
        return;
    }

    const hios_multiboot2_fb_t *fb = &hios_framebuffer_info;
    volatile uint32_t *framebuffer =
        (volatile uint32_t *)(uintptr_t)HIOS_FB_BANNER_VADDR;

    for (unsigned y = 0; y < hios_debug_screen_row_capacity *
                              HIOS_FB_DEBUG_CHAR_HEIGHT; ++y) {
        volatile uint32_t *row =
            (volatile uint32_t *)((uintptr_t)framebuffer +
                                  (uint64_t)(HIOS_FB_DEBUG_TOP_PIXELS + y) * fb->pitch);
        for (unsigned x = 0; x < HIOS_FB_DEBUG_WIDTH_PIXELS; ++x) {
            row[x] = 0x00000000u;
        }
        const unsigned text_row = y / HIOS_FB_DEBUG_CHAR_HEIGHT;
        const unsigned glyph_row =
            (y % HIOS_FB_DEBUG_CHAR_HEIGHT) / HIOS_FB_DEBUG_GLYPH_SCALE;
        if (glyph_row >= 7u || text_row >= hios_debug_screen_line_count) {
            continue;
        }
        const char *text_line = hios_debug_screen_lines[text_row];
        for (unsigned character = 0; character < HIOS_FB_DEBUG_COLS; ++character) {
            const uint8_t bits = hios_font5x7_row(text_line[character], glyph_row);
            for (unsigned glyph_x = 0; glyph_x < 5u; ++glyph_x) {
                if ((bits & (1u << (4u - glyph_x))) != 0) {
                    for (unsigned scale_x = 0;
                         scale_x < HIOS_FB_DEBUG_GLYPH_SCALE; ++scale_x) {
                        row[character * HIOS_FB_DEBUG_CELL_WIDTH +
                            glyph_x * HIOS_FB_DEBUG_GLYPH_SCALE + scale_x] =
                            0xffffffffu;
                    }
                }
            }
        }
    }
    __sync_synchronize();
}


static int hios_debug_screen_verify(uint64_t *checksum_out)
{
    if (!hios_framebuffer_mapped || checksum_out == NULL) {
        return -1;
    }

    const hios_multiboot2_fb_t *fb = &hios_framebuffer_info;
    volatile uint32_t *framebuffer =
        (volatile uint32_t *)(uintptr_t)HIOS_FB_BANNER_VADDR;
    uint64_t checksum = UINT64_C(1469598103934665603);

    for (unsigned y = 0; y < hios_debug_screen_row_capacity * HIOS_FB_DEBUG_CHAR_HEIGHT; ++y) {
        volatile uint32_t *row =
            (volatile uint32_t *)((uintptr_t)framebuffer +
                                  (uint64_t)(HIOS_FB_DEBUG_TOP_PIXELS + y) * fb->pitch);
        const unsigned text_row = y / HIOS_FB_DEBUG_CHAR_HEIGHT;
        const unsigned glyph_row =
            (y % HIOS_FB_DEBUG_CHAR_HEIGHT) / HIOS_FB_DEBUG_GLYPH_SCALE;
        for (unsigned x = 0; x < HIOS_FB_DEBUG_WIDTH_PIXELS; ++x) {
            uint32_t expected = 0;
            if (text_row < hios_debug_screen_line_count && glyph_row < 7u) {
                const unsigned character = x / HIOS_FB_DEBUG_CELL_WIDTH;
                const unsigned glyph_x =
                    (x % HIOS_FB_DEBUG_CELL_WIDTH) / HIOS_FB_DEBUG_GLYPH_SCALE;
                if (character < HIOS_FB_DEBUG_COLS && glyph_x < 5u) {
                    const uint8_t bits =
                        hios_font5x7_row(hios_debug_screen_lines[text_row][character],
                                         glyph_row);
                    if ((bits & (1u << (4u - glyph_x))) != 0) {
                        expected = 0xffffffffu;
                    }
                }
            }
            const uint32_t actual = row[x];
            if (actual != expected) {
                printf("HIOS_DEBUG_SCREEN_READBACK_ERROR x=%u y=%u"
                       " expected=0x%08" PRIx32 " actual=0x%08" PRIx32 "\n",
                       x, y, expected, actual);
                return -1;
            }
            checksum ^= actual;
            checksum *= UINT64_C(1099511628211);
        }
    }

    *checksum_out = checksum;
    printf("HIOS_DEBUG_SCREEN_READBACK_PASS cols=%u rows=%" PRIuPTR " cell_width=%u char_height=%u top_pixels=%u"
           " checksum=0x%016" PRIx64 "\n",
           HIOS_FB_DEBUG_COLS, (uintptr_t)hios_debug_screen_row_capacity, HIOS_FB_DEBUG_CELL_WIDTH,
           HIOS_FB_DEBUG_CHAR_HEIGHT, HIOS_FB_DEBUG_TOP_PIXELS, checksum);
    return 0;
}

static int render_hios_root_task_marker(void)
{
    uint32_t white_pixels = 0;
    uint64_t pixel_checksum = 0;
    if (render_hios_framebuffer_text("HIOS_ROOT_TASK",
                                     &white_pixels, &pixel_checksum) != 0) {
        puts("HIOS_FRAMEBUFFER_PROGRESS_ERROR early_marker_render_failed");
        return -1;
    }
    printf("HIOS_ROOT_TASK_ENTERED display=gop stage=before_runtime_experiments"
           " width=%u height=%u white_pixels=%" PRIu32
           " checksum=0x%" PRIx64 "\n",
           HIOS_FB_BANNER_WIDTH, HIOS_FB_BANNER_HEIGHT,
           white_pixels, pixel_checksum);
    return 0;
}

/* Final acceptance marker remains after all runtime/supervisor checks. */
static int render_hios_boot_banner(const seL4_BootInfo *bootinfo)
{
    (void)bootinfo;
    if (!hios_framebuffer_mapped) {
        puts("HIOS_FRAMEBUFFER_RENDER_SKIPPED reason=no_early_validated_mapping");
        return 0;
    }

    uint32_t white_pixels = 0;
    uint64_t pixel_checksum = 0;
    if (render_hios_framebuffer_text("HIOS_PC_BOOTED",
                                     &white_pixels, &pixel_checksum) != 0)
        return -1;

    const hios_multiboot2_fb_t *fb = &hios_framebuffer_info;
    printf("HIOS_FRAMEBUFFER_PIXELS_READY width=%u height=%u"
           " white_pixels=%" PRIu32 " checksum=0x%" PRIx64 "\n",
           HIOS_FB_BANNER_WIDTH, HIOS_FB_BANNER_HEIGHT,
           white_pixels, pixel_checksum);
    printf("HIOS_FRAMEBUFFER_BANNER_READY display=gop resolution=%ux%u"
           " bpp=%u pages=%" PRIuPTR " write=UC_RW_NX readback=verified\n",
           (unsigned)fb->width, (unsigned)fb->height, (unsigned)fb->bpp,
           (uintptr_t)hios_framebuffer_page_count);
    return 0;
}

static uint32_t hios_gop_display_pixel_format(
    const hios_multiboot2_fb_t *fb)
{
    if (fb == NULL || fb->type != 1u || fb->bpp != 32u ||
        fb->reserved != 0u ||
        fb->red_mask_size != 8u || fb->green_mask_size != 8u ||
        fb->blue_mask_size != 8u)
        return 0u;

    /* The three 8-bit channels must occupy distinct, byte-aligned fields. */
    if (fb->red_field_position == 16u &&
        fb->green_field_position == 8u &&
        fb->blue_field_position == 0u)
        return HIOS_DISPLAY_PIXEL_BGRX8888;
    if (fb->red_field_position == 0u &&
        fb->green_field_position == 8u &&
        fb->blue_field_position == 16u)
        return HIOS_DISPLAY_PIXEL_RGBX8888;
    return 0u;
}

static int render_hios_desktop_stage1(void)
{
    if (!hios_framebuffer_mapped || !hios_framebuffer_scanout_capable) {
        puts("HIOS_DESKTOP_STAGE1_SKIPPED reason=unsupported_or_unmapped_gop");
        return 1;
    }

    const hios_multiboot2_fb_t *fb = &hios_framebuffer_info;
    if (fb->height != 0u &&
        (uint64_t)fb->pitch > UINT64_MAX / (uint64_t)fb->height) {
        puts("HIOS_DESKTOP_STAGE1_ERROR framebuffer_extent_overflow");
        return -1;
    }
    const uint32_t pixel_format = hios_gop_display_pixel_format(fb);
    if (pixel_format == 0u) {
        puts("HIOS_DESKTOP_STAGE1_SKIPPED reason=unsupported_gop_channel_masks");
        return 1;
    }

    const hios_display_mode_t mode = {
        .physical_base = fb->addr,
        .framebuffer_bytes = (uint64_t)fb->pitch * fb->height,
        .width = fb->width,
        .height = fb->height,
        .stride_bytes = fb->pitch,
        .pixel_format = pixel_format
    };
    uint64_t readback_checksum = 0u;
    uint32_t readback_samples = 0u;
    if (hios_desktop_boot_render(
            &mode, (void *)(uintptr_t)HIOS_FB_BANNER_VADDR,
            (size_t)hios_framebuffer_mapping_bytes,
            &readback_checksum, &readback_samples) != 0) {
        puts("HIOS_DESKTOP_STAGE1_ERROR render_or_scanout_readback_failed");
        return -1;
    }

    printf("HIOS_DESKTOP_STAGE1_READY composition=wallpaper+window+menubar+dock"
           " color=full channel_masks=validated input=initializing"
           " pixel_format=%s readback_samples=%" PRIu32 " checksum=0x%016" PRIx64 "\n",
           pixel_format == HIOS_DISPLAY_PIXEL_BGRX8888 ? "BGRX8888" : "RGBX8888",
           readback_samples, readback_checksum);
    printf("HIOS_PC_BOOTED display=gop resolution=%ux%u bpp=%u"
           " banner=HIOS_PC_BOOTED desktop=HIOS_STAGE1 pages=%" PRIuPTR
           " write=UC_RW_NX readback=verified\n",
           (unsigned)fb->width, (unsigned)fb->height, (unsigned)fb->bpp,
           (uintptr_t)hios_framebuffer_page_count);
    return 0;
}

static void report_tsc_frequency_final(void)
{
    char message[HIOS_FB_DEBUG_COLS + 1u];

    switch (hios_tsc_diag_status) {
    case HIOS_TSC_DIAG_STATUS_READY:
        (void)snprintf(message, sizeof(message),
                       "HIOS_TSC_FINAL READY mhz=%" PRIu32
                       " src=sel4_bootinfo_integer_mhz",
                       hios_tsc_diag_frequency_mhz);
        break;
    case HIOS_TSC_DIAG_STATUS_UNAVAILABLE:
        (void)snprintf(message, sizeof(message),
                       "HIOS_TSC_FINAL UNAVAILABLE src=sel4_bootinfo");
        break;
    case HIOS_TSC_DIAG_STATUS_INVALID:
        (void)snprintf(message, sizeof(message),
                       "HIOS_TSC_FINAL INVALID src=sel4_bootinfo");
        break;
    case HIOS_TSC_DIAG_STATUS_UNRECORDED:
    default:
        (void)snprintf(message, sizeof(message),
                       "HIOS_TSC_FINAL UNRECORDED");
        break;
    }

    /* Keep the final serial record independent of GOP framebuffer writes. */
    puts(message);
    fflush(stdout);
}

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    /*
     * Serial checkpoints are deliberately independent of GOP availability.
     * The physical target may boot the root task while its display path is
     * unavailable; do not make root-task evidence conditional on framebuffer
     * mapping or pixel readback.
     */
    hios_debug_screen_log("HIOS ROOT TASK ENTRY");
    puts("HIOS_DIAG_ROOT_TASK_ENTRY");
    fflush(stdout);

    const seL4_BootInfo *bootinfo = sel4runtime_bootinfo();
    if (bootinfo == NULL) {
        puts("HIOS_DIAG_FATAL stage=bootinfo_lookup reason=null");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }

    if (validate_root_mapping_layout() != 0) {
        puts("HIOS_DIAG_FATAL stage=root_vspace_layout");
        fflush(stdout);
        for (;;) seL4_Yield();
    }

    puts("HIOS_DIAG_STAGE bootinfo_validation_begin");
    hios_debug_screen_log("BOOTINFO VALIDATION BEGIN");
    fflush(stdout);
    if (validate_bootinfo(bootinfo) != 0) {
        puts("HIOS_DIAG_FATAL stage=bootinfo_validation");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }
    puts("HIOS_DIAG_STAGE bootinfo_validation_pass");
    hios_debug_screen_log("BOOTINFO VALIDATION PASS");
    fflush(stdout);

    puts("HIOS_DIAG_STAGE framebuffer_metadata_parse_begin");
    hios_debug_screen_log("GOP METADATA PARSE BEGIN");
    fflush(stdout);
    if (validate_framebuffer_bootinfo(bootinfo) != 0) {
        puts("HIOS_DIAG_FATAL stage=framebuffer_metadata_parse");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }
    puts("HIOS_DIAG_STAGE framebuffer_metadata_parse_pass");
    hios_debug_screen_log("GOP METADATA PARSE PASS");
    if (!hios_framebuffer_info_valid) {
        puts("HIOS_DIAG_DISPLAY_PATH unavailable=framebuffer_info_absent");
        hios_debug_screen_log("GOP INFO NOT PRESENT");
    } else if (!hios_framebuffer_device_untyped_valid) {
        puts("HIOS_DIAG_DISPLAY_PATH unavailable=device_untyped_not_found");
        hios_debug_screen_log("GOP DEVICE UNTYPED MISSING");
    } else {
        puts("HIOS_DIAG_DISPLAY_PATH candidate=validated_gop_and_device_untyped");
        hios_debug_screen_log("GOP INFO AND DEVICE CAP READY");
    }
    fflush(stdout);

    /*
     * Render an early visual checkpoint before the disposable runtime tests.
     * The serial checkpoint above is emitted even when display setup is
     * unavailable. Framebuffer caps occupy a dedicated range below the final
     * 12 CNode slots reserved by the child execute/VSpace experiments.
     */
    puts("HIOS_DIAG_STAGE framebuffer_prepare_begin");
    hios_debug_screen_log("FRAMEBUFFER MAP BEGIN");
    fflush(stdout);
    const int framebuffer_setup = prepare_hios_framebuffer(bootinfo);
    if (framebuffer_setup < 0) {
        puts("HIOS_DIAG_FATAL stage=framebuffer_prepare");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }
    if (framebuffer_setup == 1) {
        puts("HIOS_DIAG_STAGE framebuffer_prepare_skipped_nonfatal");
    } else {
        puts("HIOS_DIAG_STAGE framebuffer_prepare_pass");
        hios_debug_screen_log("FRAMEBUFFER MAP PASS");
        if (render_hios_root_task_marker() != 0) {
            hios_debug_screen_log("FATAL EARLY FRAMEBUFFER MARKER");
            puts("HIOS_DIAG_FATAL stage=early_framebuffer_marker");
            fflush(stdout);
            for (;;) {
                seL4_Yield();
            }
        }
        hios_debug_screen_log("ROOT TASK DISPLAY PASS");
    }
    fflush(stdout);

    /*
     * Bring up the root-owned Stage 1 surface and bounded PS/2 input before
     * PM-4's isolated child is started. Its VFS application can then remain
     * live while Bootstrap dispatches user input; scanout never leaves root.
     */
    int early_desktop_status = 1;
    bool early_boot_banner_rendered = false;
    if (framebuffer_setup == 0) {
        /*
         * Verify the final boot-banner glyphs before Stage 1 takes scanout.
         * Once the desktop owns GOP, runtime diagnostics must not repaint
         * either the banner or the complete desktop over UC framebuffer memory.
         */
        if (render_hios_boot_banner(bootinfo) != 0) {
            puts("HIOS_DIAG_FATAL stage=early_boot_banner");
            fflush(stdout);
            for (;;) seL4_Yield();
        }
        early_boot_banner_rendered = true;
        early_desktop_status = render_hios_desktop_stage1();
        if (early_desktop_status < 0) {
            puts("HIOS_DIAG_FATAL stage=early_desktop_stage1");
            fflush(stdout);
            for (;;) seL4_Yield();
        }
        if (early_desktop_status == 0) {
            hios_input_i8042_setup_attempted = true;
            const int input_setup_status = hios_input_i8042_setup(bootinfo);
            hios_desktop_interactive_ready = input_setup_status == 0;
            if (hios_desktop_boot_set_input_status(
                    hios_input_i8042_ready,
                    hios_input_i8042_ready && hios_input_mouse_available) != 0) {
                puts("HIOS_DESKTOP_INPUT_STATUS_RENDER_WARNING redraw_failed=1");
            }
            puts(hios_desktop_interactive_ready
                ? "HIOS_DESKTOP_INTERACTIVE_READY before_pm4=1"
                : "HIOS_DESKTOP_INTERACTIVE_UNAVAILABLE pm4_auto_exit=1");
            fflush(stdout);

            /*
             * Stage 1 now owns the GOP scanout. Stop repainting the full
             * monochrome diagnostic console before the PM/runtime tests:
             * on UC framebuffer memory that repaint is expensive and would
             * overwrite the live desktop. Later diagnostics remain serial-only.
             */
            hios_debug_screen_sealed = true;
            puts("HIOS_DEBUG_SCREEN_SEALED reason=desktop_scanout_owned");
            fflush(stdout);
        }
    }

    /*
     * Defer validation of the embedded child ELF until after the first
     * framebuffer checkpoint. A malformed payload must not hide evidence
     * that the initial root task itself was entered.
     */
    puts("HIOS_DIAG_STAGE child_elf_validation_begin");
    hios_debug_screen_log("CHILD ELF VALIDATION BEGIN");
    fflush(stdout);
    if (validate_embedded_child_elf() != 0) {
        hios_debug_screen_log("FATAL CHILD ELF VALIDATION");
        puts("HIOS_DIAG_FATAL stage=child_elf_validation");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }
    puts("HIOS_DIAG_STAGE child_elf_validation_pass");
    hios_debug_screen_log("CHILD ELF VALIDATION PASS");
    fflush(stdout);

    seL4_CPtr endpoint_slot = 0;
    seL4_CPtr endpoint_source_slot = 0;
    puts("HIOS_DIAG_STAGE retype_experiment_begin");
    hios_debug_screen_log("UNTYPED RETYPE EXPERIMENT BEGIN");
    fflush(stdout);
    if (run_retype_experiment(bootinfo, &endpoint_slot, &endpoint_source_slot) != 0) {
        hios_debug_screen_log("FATAL RETYPE EXPERIMENT");
        puts("HIOS_BOOTSTRAP_ERROR retype_experiment_failed");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }
    puts("HIOS_DIAG_STAGE retype_experiment_pass");
    hios_debug_screen_log("UNTYPED RETYPE EXPERIMENT PASS");
    fflush(stdout);

    puts("HIOS_DIAG_STAGE child_cspace_experiment_begin");
    hios_debug_screen_log("CHILD CSPACE EXPERIMENT BEGIN");
    fflush(stdout);
    if (run_child_cspace_experiment(bootinfo, endpoint_slot, endpoint_source_slot) != 0) {
        hios_debug_screen_log("FATAL CHILD CSPACE EXPERIMENT");
        puts("HIOS_BOOTSTRAP_ERROR child_cspace_experiment_failed");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }
    puts("HIOS_DIAG_STAGE child_cspace_experiment_pass");
    hios_debug_screen_log("SUPERVISOR EXPERIMENT PASS");
    fflush(stdout);

    hios_debug_screen_log("HIOS BOOTSTRAP READY");
#if HIOS_FAULT_INJECT_DISPLAY_AFTER_READY || HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT
    puts("HIOS_BOOTSTRAP_READY prototype=11 authority=root-bootstrap-guardian"
         " vspace=separate-asid memory_isolation=1 services=2"
         " supervisor=resident-ipc display=rollback-tested generations=3,4,5"
         " notification=async source-domains=4 guardian=exact-sequence-generation-policy"
         " event-stream=peek-ack resource-accounting=allocation-coupled"
         " independent-client-restart=1 display-startup-rollback=verified");
#else
    puts("HIOS_BOOTSTRAP_READY prototype=11 authority=root-bootstrap-guardian"
         " vspace=separate-asid memory_isolation=1 services=3"
         " supervisor=resident-ipc display=resident-tcb-no-gop generations=3,4,5"
         " notification=async source-domains=4 guardian=exact-sequence-generation-policy"
         " event-stream=peek-ack resource-accounting=allocation-coupled"
         " independent-client-restart=1 display-ipc=resident-bounded display-revoke=0");
#endif
    fflush(stdout);


    if (!early_boot_banner_rendered) {
        if (render_hios_boot_banner(bootinfo) != 0) {
            hios_debug_screen_log("FATAL FINAL BOOT BANNER");
            puts("HIOS_FRAMEBUFFER_RENDER_ERROR banner_render_failed");
            fflush(stdout);
            for (;;) {
                seL4_Yield();
            }
        }
    } else {
        puts("HIOS_FRAMEBUFFER_BANNER_RETAINED early_readback=verified desktop_owns_scanout=1 repaint=0");
    }

    int desktop_status = early_desktop_status;
    if (desktop_status == 0) {
        /* The early Stage 1 surface is still authoritative; do not redraw it. */
        puts("HIOS_DESKTOP_STAGE1_RETAINED after_runtime=1 repaint=0 scanout_owner=root");
    } else {
        desktop_status = render_hios_desktop_stage1();
    }
    if (desktop_status < 0) {
        puts("HIOS_DIAG_FATAL stage=desktop_stage1");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }
    if (desktop_status == 0 && !hios_debug_screen_sealed) {
        hios_debug_screen_sealed = true;
        puts("HIOS_DEBUG_SCREEN_SEALED reason=desktop_scanout_owned");
        fflush(stdout);
    }
    if (desktop_status > 0 && hios_framebuffer_mapped) {
        const hios_multiboot2_fb_t *fb = &hios_framebuffer_info;
        printf("HIOS_PC_BOOTED display=gop resolution=%ux%u bpp=%u"
               " banner=HIOS_PC_BOOTED desktop=diagnostic_only"
               " pages=%" PRIuPTR " write=UC_RW_NX readback=verified\n",
               (unsigned)fb->width, (unsigned)fb->height,
               (unsigned)fb->bpp, (uintptr_t)hios_framebuffer_page_count);
    }
    if (hios_display_service_resident) {
        const seL4_Word resident_ping =
            (seL4_Word)0x48494f5352455349ULL;
        if (hios_display_command(
                hios_display_response_notification_slot,
                hios_display_ipc_area, hios_display_generation,
                hios_display_next_sequence, hios_display_generation,
                HIOS_DISPLAY_IPC_OP_PING, resident_ping,
                HIOS_DISPLAY_IPC_STATUS_OK,
                resident_ping ^ HIOS_DISPLAY_IPC_RESULT_XOR) != 0) {
            puts("HIOS_DISPLAY_ERROR resident_healthcheck_failed");
            fflush(stdout);
            for (;;) seL4_Yield();
        }
        ++hios_display_next_sequence;
        puts("HIOS_DISPLAY_SERVICE_RESIDENT_HEALTH_PASS sequence=4 response=valid supervisor_state=running gop_frames=0");
    }

    if (desktop_status == 0 && early_desktop_status != 0) {
        if (!hios_input_i8042_setup_attempted) {
            hios_input_i8042_setup_attempted = true;
            (void)hios_input_i8042_setup(bootinfo);
        }
        const int desktop_input_status = hios_desktop_boot_set_input_status(
            hios_input_i8042_ready,
            hios_input_i8042_ready && hios_input_mouse_available);
        if (desktop_input_status != 0) {
            puts("HIOS_DESKTOP_INPUT_STATUS_RENDER_WARNING redraw_failed=1");
            fflush(stdout);
        }
    }
    report_tsc_frequency_final();
    puts("HIOS_DIAG_STAGE final_idle_loop");
    fflush(stdout);
    for (;;) {
        hios_input_i8042_poll_once();
        seL4_Yield();
    }
}
