/*
 * HIOS bootstrap — bounded child CSpace experiment, prototype 2.
 *
 * Disposable single-core QEMU only. It creates one Endpoint, one 16-slot
 * child CNode and one child TCB from three distinct non-device untypeds.
 * The child receives only a send-only minted Endpoint capability. Parent and
 * child intentionally share the initial VSpace and IPC-buffer mapping; this
 * is not memory isolation, a sandbox, a service manager or an allocator.
 *
 * SPDX-License-Identifier: MIT
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <sel4/config.h>
#include <sel4/sel4.h>
#include <sel4runtime.h>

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
#define HIOS_CHILD_MESSAGE_LABEL 0x48494f53u
#define HIOS_CHILD_PRIORITY 100u
#define HIOS_EXEC_TEST_VADDR 0x00580000u

#ifdef CONFIG_KERNEL_MCS
#error "Prototype 2 is qualified only for classic non-MCS seL4"
#endif

static uint8_t child_stack[8192] __attribute__((aligned(16)));
static volatile seL4_Word child_result;
static volatile seL4_Uint32 child_slot0_tag;
static volatile seL4_Uint32 child_slot1_tag;
static volatile seL4_Uint32 child_nonempty_slots;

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

static int validate_embedded_child_elf(void)
{
    const size_t blob_size =
        (size_t)(hios_child_payload_elf_end - hios_child_payload_elf_start);
    if (blob_size < sizeof(hios_elf64_ehdr_t)) {
        puts("HIOS_CHILD_ELF_ERROR truncated_header");
        return -1;
    }

    const hios_elf64_ehdr_t *header =
        (const hios_elf64_ehdr_t *)hios_child_payload_elf_start;
    if (header->ident[0] != 0x7f || header->ident[1] != 'E' ||
        header->ident[2] != 'L' || header->ident[3] != 'F' ||
        header->ident[4] != 2 || header->ident[5] != 1 ||
        header->ident[6] != 1 || header->type != 2 ||
        header->machine != 62 || header->version != 1 ||
        header->ehsize != sizeof(hios_elf64_ehdr_t) ||
        header->phentsize != sizeof(hios_elf64_phdr_t) ||
        header->phnum == 0 || header->phnum > 16 ||
        header->phoff > blob_size ||
        header->phnum > (blob_size - (size_t)header->phoff) / sizeof(hios_elf64_phdr_t)) {
        puts("HIOS_CHILD_ELF_ERROR invalid_elf64_header");
        return -1;
    }

    const hios_elf64_phdr_t *program_headers =
        (const hios_elf64_phdr_t *)(hios_child_payload_elf_start + header->phoff);
    seL4_Word load_segments = 0;
    seL4_Word rx_segments = 0;
    seL4_Word r_segments = 0;
    seL4_Word rw_segments = 0;
    bool entry_is_executable = false;

    for (seL4_Word i = 0; i < header->phnum; i++) {
        const hios_elf64_phdr_t *ph = &program_headers[i];
        if (ph->type == HIOS_ELF_PT_DYNAMIC || ph->type == HIOS_ELF_PT_INTERP ||
            ph->type == HIOS_ELF_PT_TLS) {
            puts("HIOS_CHILD_ELF_ERROR unsupported_program_header");
            return -1;
        }
        if (ph->type == HIOS_ELF_PT_GNU_STACK && (ph->flags & HIOS_ELF_PF_X) != 0) {
            puts("HIOS_CHILD_ELF_ERROR executable_stack");
            return -1;
        }
        if (ph->type != HIOS_ELF_PT_LOAD) {
            continue;
        }

        if (ph->filesz > ph->memsz || ph->memsz == 0 ||
            ph->memsz > ((seL4_Word)1 << seL4_PageBits) ||
            ph->vaddr < 0x00600000u || ph->vaddr >= 0x00610000u ||
            (ph->vaddr & (((seL4_Word)1 << seL4_PageBits) - 1)) != 0 ||
            ph->align != ((seL4_Word)1 << seL4_PageBits) ||
            ph->offset > blob_size || ph->filesz > blob_size - (size_t)ph->offset ||
            (ph->flags & (HIOS_ELF_PF_W | HIOS_ELF_PF_X)) ==
            (HIOS_ELF_PF_W | HIOS_ELF_PF_X)) {
            puts("HIOS_CHILD_ELF_ERROR unsafe_or_out_of_range_load_segment");
            return -1;
        }

        if (ph->flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_X)) {
            rx_segments++;
            if (header->entry >= ph->vaddr && header->entry < ph->vaddr + ph->memsz) {
                entry_is_executable = true;
            }
        } else if (ph->flags == HIOS_ELF_PF_R) {
            r_segments++;
        } else if (ph->flags == (HIOS_ELF_PF_R | HIOS_ELF_PF_W)) {
            rw_segments++;
        } else {
            puts("HIOS_CHILD_ELF_ERROR unsupported_load_permissions");
            return -1;
        }
        load_segments++;
    }

    if (load_segments != 3 || rx_segments != 1 || r_segments != 1 ||
        rw_segments != 1 || !entry_is_executable || header->entry != 0x00600000u) {
        puts("HIOS_CHILD_ELF_ERROR load_segment_layout_mismatch");
        return -1;
    }

    printf("HIOS_CHILD_ELF_EMBEDDED size=%" PRIuPTR
           " entry=0x%" PRIxPTR " load_segments=%" PRIuPTR "\n",
           (uintptr_t)blob_size, (uintptr_t)header->entry, (uintptr_t)load_segments);
    return 0;
}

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

static untyped_candidate_t select_smallest_ram_untyped(const seL4_BootInfo *bootinfo,
                                                        seL4_Word minimum_bits)
{
    untyped_candidate_t selected = {0};
    const seL4_Word count = bootinfo->untyped.end - bootinfo->untyped.start;

    for (seL4_Word i = 0; i < count; ++i) {
        const seL4_UntypedDesc descriptor = bootinfo->untypedList[i];
        if (descriptor.isDevice || descriptor.sizeBits < minimum_bits) {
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
    printf("HIOS_CAP_TAG label=%s slot=%" PRIuPTR " expected=%" PRIu32
           " actual=%" PRIu32 "\n",
           label, (uintptr_t)slot, (uint32_t)expected, (uint32_t)actual);
    return actual == expected ? 0 : -1;
}

static int run_retype_experiment(const seL4_BootInfo *bootinfo, seL4_CPtr *endpoint_out, seL4_CPtr *endpoint_source_out)
{
    if (bootinfo->empty.start >= bootinfo->empty.end) {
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

    const seL4_CPtr destination = bootinfo->empty.start;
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
                                                         seL4_CPtr exclude_c)
{
    untyped_candidate_t selected = {0};
    const seL4_Word count = bootinfo->untyped.end - bootinfo->untyped.start;

    for (seL4_Word i = 0; i < count; ++i) {
        const seL4_CPtr cap = bootinfo->untyped.start + i;
        const seL4_UntypedDesc descriptor = bootinfo->untypedList[i];
        if (descriptor.isDevice || descriptor.sizeBits < minimum_bits ||
            cap == exclude_a || cap == exclude_b || cap == exclude_c) {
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
    child_nonempty_slots = 0;
    child_result = 1;

    for (seL4_CPtr slot = 0; slot < (1u << HIOS_CHILD_CNODE_RADIX); ++slot) {
        const seL4_Uint32 tag = seL4_DebugCapIdentify(slot);
        if (tag != HIOS_CAP_TAG_NULL) {
            ++child_nonempty_slots;
        }
        if ((slot == 1 && tag != HIOS_CAP_TAG_ENDPOINT) ||
            (slot != 1 && tag != HIOS_CAP_TAG_NULL)) {
            child_result = 4;
        }
    }
    if (child_slot0_tag != HIOS_CAP_TAG_NULL) {
        child_result = 2;
    } else if (child_slot1_tag != HIOS_CAP_TAG_ENDPOINT) {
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


static int run_child_cspace_experiment(const seL4_BootInfo *bootinfo,
                                       seL4_CPtr endpoint_slot,
                                       seL4_CPtr endpoint_source_slot)
{
    const seL4_Word cnode_object_bits = seL4_SlotBits + HIOS_CHILD_CNODE_RADIX;
    const untyped_candidate_t cnode_source =
        select_ram_untyped_excluding(bootinfo, cnode_object_bits,
                                     endpoint_source_slot, (seL4_CPtr)-1, (seL4_CPtr)-1);
    const untyped_candidate_t tcb_source =
        select_ram_untyped_excluding(bootinfo, seL4_TCBBits,
                                     endpoint_source_slot,
                                     cnode_source.found ? cnode_source.cap : (seL4_CPtr)-1,
                                     (seL4_CPtr)-1);
    const untyped_candidate_t frame_source =
        select_ram_untyped_excluding(bootinfo, seL4_PageBits,
                                     endpoint_source_slot, cnode_source.cap, tcb_source.cap);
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

    const seL4_Error cnode_result = seL4_Untyped_Retype(
        cnode_source.cap, seL4_CapTableObject, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, 0, 0, cnode_slot, 1);
    printf("HIOS_CHILD_CREATE type=cnode radix=%u object_size_bits=%" PRIuPTR
           " result=%u slot=%" PRIuPTR "\n",
           HIOS_CHILD_CNODE_RADIX, (uintptr_t)cnode_object_bits,
           (unsigned)cnode_result, (uintptr_t)cnode_slot);
    if (cnode_result != seL4_NoError) {
        puts("HIOS_CHILD_ERROR cnode_retype_failed");
        return -1;
    }

    const seL4_Error tcb_result = seL4_Untyped_Retype(
        tcb_source.cap, seL4_TCBObject, 0,
        seL4_CapInitThreadCNode, 0, 0, tcb_slot, 1);
    printf("HIOS_CHILD_CREATE type=tcb object_size_bits=%u result=%u slot=%" PRIuPTR "\n",
           (unsigned)seL4_TCBBits, (unsigned)tcb_result, (uintptr_t)tcb_slot);
    if (tcb_result != seL4_NoError) {
        puts("HIOS_CHILD_ERROR tcb_retype_failed");
        return -1;
    }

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
        tcb_slot, 0, cnode_slot, cspace_data,
        seL4_CapInitThreadVSpace, 0,
        ipc_buffer, seL4_CapInitThreadIPCBuffer);
    printf("HIOS_CHILD_CONFIGURE cspace_radix=%u cspace_guard_bits=%u"
           " shared_vspace=1 shared_ipc_buffer=1 result=%u\n",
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
           " child_slot0=%" PRIu32 " child_slot1=%" PRIu32 "\n",
           (uintptr_t)received_label, (uintptr_t)received_length,
           (uintptr_t)badge, (uintptr_t)child_result,
           (uint32_t)child_slot0_tag, (uint32_t)child_slot1_tag);
    printf("HIOS_CHILD_CSPACE child_nonempty_slots=%" PRIu32 "\n",
           (uint32_t)child_nonempty_slots);
    if (received_label != HIOS_CHILD_MESSAGE_LABEL || received_length != 0 ||
        badge != 0 || child_result != 1) {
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
    volatile uint8_t *execute_test_page =
        (volatile uint8_t *)(uintptr_t)HIOS_EXEC_TEST_VADDR;
    execute_test_page[0] = 0x0f; /* UD2: must not execute through an NX mapping. */
    execute_test_page[1] = 0x0b;
    const seL4_Error unmap_rw_result = seL4_X86_Page_Unmap(execute_frame_slot);
    if (unmap_rw_result != seL4_NoError) {
        printf("HIOS_EXEC_ERROR unmap_rw_failed result=%u\n", (unsigned)unmap_rw_result);
        return -1;
    }

    const seL4_CapRights_t execute_read =
        seL4_X86_CapRights_setExecute(seL4_CanRead, 1);
    const seL4_Error map_rx_result = seL4_X86_Page_Map(
        execute_frame_slot, seL4_CapInitThreadVSpace, HIOS_EXEC_TEST_VADDR,
        execute_read, seL4_X86_Default_VMAttributes);
    printf("HIOS_EXEC_MAP mode=rx vaddr=0x%" PRIxPTR " result=%u\n",
           (uintptr_t)HIOS_EXEC_TEST_VADDR, (unsigned)map_rx_result);
    if (map_rx_result != seL4_NoError) {
        puts("HIOS_EXEC_ERROR rx_mapping_failed");
        return -1;
    }
    const seL4_Error unmap_rx_result = seL4_X86_Page_Unmap(execute_frame_slot);
    if (unmap_rx_result != seL4_NoError) {
        printf("HIOS_EXEC_ERROR unmap_rx_failed result=%u\n", (unsigned)unmap_rx_result);
        return -1;
    }

    const seL4_CapRights_t write_execute =
        seL4_X86_CapRights_setExecute(seL4_ReadWrite, 1);
    const seL4_Error wx_result = seL4_X86_Page_Map(
        execute_frame_slot, seL4_CapInitThreadVSpace, HIOS_EXEC_TEST_VADDR,
        write_execute, seL4_X86_Default_VMAttributes);
    printf("HIOS_EXEC_NEGATIVE case=write_execute expected=%u actual=%u\n",
           (unsigned)seL4_IllegalOperation, (unsigned)wx_result);
    if (wx_result != seL4_IllegalOperation) {
        puts("HIOS_EXEC_ERROR write_execute_not_rejected");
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

    /* Request Execute from a cap whose Execute authority was attenuated away.
     * The kernel must map it NX; the child's instruction fetch must fault as a
     * VMFault with PrefetchFault=1 rather than executing the UD2 instruction.
     */
    const seL4_Error map_attenuated = seL4_X86_Page_Map(
        execute_derived_slot, seL4_CapInitThreadVSpace, HIOS_EXEC_TEST_VADDR,
        execute_read, seL4_X86_Default_VMAttributes);
    printf("HIOS_EXEC_MAP mode=request_rx_cap_no_execute vaddr=0x%" PRIxPTR " result=%u\n",
           (uintptr_t)HIOS_EXEC_TEST_VADDR, (unsigned)map_attenuated);
    if (map_attenuated != seL4_NoError) {
        puts("HIOS_EXEC_ERROR attenuated_cap_mapping_failed");
        return -1;
    }

    /* Fault delivery needs GrantReply as the kernel attaches a reply cap. Keep
     * the ordinary child endpoint send-only in slot 1; add a dedicated fault
     * endpoint cap in slot 2 with CanWrite+CanGrantReply.
     */
    const seL4_Error mint_fault_endpoint = seL4_CNode_Mint(
        cnode_slot, 2, HIOS_CHILD_CNODE_RADIX,
        seL4_CapInitThreadCNode, endpoint_slot, seL4_WordBits,
        seL4_CapRights_new(1, 0, 0, 1), 0);
    if (mint_fault_endpoint != seL4_NoError) {
        printf("HIOS_EXEC_ERROR fault_endpoint_mint_failed result=%u\n", (unsigned)mint_fault_endpoint);
        return -1;
    }

    const seL4_Error fault_config = seL4_TCB_Configure(
        tcb_slot, 2, cnode_slot, cspace_data,
        seL4_CapInitThreadVSpace, 0,
        ipc_buffer, seL4_CapInitThreadIPCBuffer);
    if (fault_config != seL4_NoError) {
        printf("HIOS_EXEC_ERROR fault_endpoint_configure_failed result=%u\n", (unsigned)fault_config);
        return -1;
    }

    registers.rip = HIOS_EXEC_TEST_VADDR;
    registers.rsp = (seL4_Word)stack_top;
    registers.rflags = 0x202;
    const seL4_Error fault_registers =
        seL4_TCB_WriteRegisters(tcb_slot, false, 0, 3, &registers);
    if (fault_registers != seL4_NoError) {
        printf("HIOS_EXEC_ERROR fault_registers_failed result=%u\n", (unsigned)fault_registers);
        return -1;
    }
    const seL4_Error fault_resume = seL4_TCB_Resume(tcb_slot);
    if (fault_resume != seL4_NoError) {
        printf("HIOS_EXEC_ERROR fault_resume_failed result=%u\n", (unsigned)fault_resume);
        return -1;
    }

    seL4_Word fault_badge = 0;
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
    puts("HIOS_EXEC_PROTECTION_READY wx_rejected=1 execute_cap_attenuated=1 nx_instruction_fault=1");

    const seL4_Error delete_child_endpoint =
        seL4_CNode_Delete(cnode_slot, 1, HIOS_CHILD_CNODE_RADIX);
    const seL4_Error delete_fault_endpoint =
        seL4_CNode_Delete(cnode_slot, 2, HIOS_CHILD_CNODE_RADIX);
    if (delete_child_endpoint != seL4_NoError || delete_fault_endpoint != seL4_NoError) {
        printf("HIOS_CHILD_ERROR delete_child_endpoints normal=%u fault=%u\n",
               (unsigned)delete_child_endpoint, (unsigned)delete_fault_endpoint);
        return -1;
    }
    const seL4_Error delete_tcb =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, tcb_slot, seL4_WordBits);
    const seL4_Error delete_cnode =
        seL4_CNode_Delete(seL4_CapInitThreadCNode, cnode_slot, seL4_WordBits);
    if (delete_tcb != seL4_NoError || delete_cnode != seL4_NoError) {
        printf("HIOS_CHILD_ERROR delete_parent_caps tcb=%u cnode=%u\n",
               (unsigned)delete_tcb, (unsigned)delete_cnode);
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

    puts("HIOS_CHILD_READY cspace_slots=16 delegated_caps=2 normal_endpoint=CanWrite"
         " fault_endpoint=CanWrite+CanGrantReply shared_vspace=1 memory_isolation=0 services=0");
    return 0;
}


int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    if (validate_embedded_child_elf() != 0) {
        for (;;) {
            seL4_Yield();
        }
    }

    const seL4_BootInfo *bootinfo = sel4runtime_bootinfo();
    if (validate_bootinfo(bootinfo) != 0) {
        for (;;) {
            seL4_Yield();
        }
    }

    seL4_CPtr endpoint_slot = 0;
    seL4_CPtr endpoint_source_slot = 0;
    if (run_retype_experiment(bootinfo, &endpoint_slot, &endpoint_source_slot) != 0) {
        puts("HIOS_BOOTSTRAP_ERROR retype_experiment_failed");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }

    if (run_child_cspace_experiment(bootinfo, endpoint_slot, endpoint_source_slot) != 0) {
        puts("HIOS_BOOTSTRAP_ERROR child_cspace_experiment_failed");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }

    puts("HIOS_BOOTSTRAP_READY prototype=2 authority=child-cspace-send-only-fault-reply services=0");
    fflush(stdout);

    for (;;) {
        seL4_Yield();
    }
}
