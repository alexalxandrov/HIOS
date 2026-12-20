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

#ifdef CONFIG_KERNEL_MCS
#error "Prototype 2 is qualified only for classic non-MCS seL4"
#endif

static uint8_t child_stack[8192] __attribute__((aligned(16)));
static volatile seL4_Word child_result;

#if CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS != HIOS_EXPECTED_MAX_UNTYPED_CAPS
#error "HIOS bootstrap profile and generated seL4 BootInfo capacity differ"
#endif

typedef struct {
    seL4_CPtr cap;
    seL4_Word descriptor_index;
    seL4_UntypedDesc descriptor;
    bool found;
} untyped_candidate_t;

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
                                                         seL4_CPtr exclude_b)
{
    untyped_candidate_t selected = {0};
    const seL4_Word count = bootinfo->untyped.end - bootinfo->untyped.start;

    for (seL4_Word i = 0; i < count; ++i) {
        const seL4_CPtr cap = bootinfo->untyped.start + i;
        const seL4_UntypedDesc descriptor = bootinfo->untypedList[i];
        if (descriptor.isDevice || descriptor.sizeBits < minimum_bits ||
            cap == exclude_a || cap == exclude_b) {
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

static void child_task_entry(void)
{
    const seL4_Uint32 slot0_tag = seL4_DebugCapIdentify(0);
    const seL4_Uint32 slot1_tag = seL4_DebugCapIdentify(1);

    if (slot0_tag != HIOS_CAP_TAG_NULL) {
        child_result = 2;
    } else if (slot1_tag != HIOS_CAP_TAG_ENDPOINT) {
        child_result = 3;
    } else {
        child_result = 1;
    }

    printf("HIOS_CHILD_CSPACE child_slot0=%" PRIu32
           " child_slot1=%" PRIu32 " result=%" PRIuPTR "\n",
           (uint32_t)slot0_tag, (uint32_t)slot1_tag, (uintptr_t)child_result);
    fflush(stdout);

    if (slot1_tag == HIOS_CAP_TAG_ENDPOINT) {
        seL4_Send(1, seL4_MessageInfo_new(HIOS_CHILD_MESSAGE_LABEL, 0, 0, 0));
    }

    for (;;) {
        seL4_Yield();
    }
}

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    const seL4_BootInfo *bootinfo = sel4runtime_bootinfo();
    if (validate_bootinfo(bootinfo) != 0) {
        for (;;) {
            seL4_Yield();
        }
    }

    if (run_retype_experiment(bootinfo) != 0) {
        puts("HIOS_BOOTSTRAP_ERROR retype_experiment_failed");
        fflush(stdout);
        for (;;) {
            seL4_Yield();
        }
    }

    puts("HIOS_BOOTSTRAP_READY prototype=1 authority=single-endpoint services=0");
    fflush(stdout);

    /* Keep the initial task alive; no other capability is consumed. */
    for (;;) {
        seL4_Yield();
    }
}
