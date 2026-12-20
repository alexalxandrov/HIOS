/*
 * HIOS bootstrap — initial root task, prototype 0.
 *
 * This validates the seL4 runtime handoff and reports bounded BootInfo
 * metadata. It does not allocate kernel objects or delegate capabilities.
 *
 * SPDX-License-Identifier: MIT
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

#include <sel4/config.h>
#include <sel4/sel4.h>
#include <sel4runtime.h>

/* Keep this prototype profile aligned with KernelMaxNumBootinfoUntypedCaps;
 * the compile-time assertion and CI evidence step verify the generated value.
 */
#define HIOS_EXPECTED_MAX_UNTYPED_CAPS 230u
#if CONFIG_MAX_NUM_BOOTINFO_UNTYPED_CAPS != HIOS_EXPECTED_MAX_UNTYPED_CAPS
#error "HIOS bootstrap profile and generated seL4 BootInfo capacity differ"
#endif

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
           " extra_bytes=%" PRIuPTR "\n",
           (uintptr_t)bootinfo->nodeID,
           (uintptr_t)bootinfo->numNodes,
           (uintptr_t)bootinfo->initThreadCNodeSizeBits,
           (uintptr_t)untyped_count,
           (uintptr_t)bootinfo->extraLen);
    return 0;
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

    puts("HIOS_BOOTSTRAP_READY prototype=0 authority=unchanged services=0");
    fflush(stdout);

    /* Keep the initial task alive without consuming any initial capability. */
    for (;;) {
        seL4_Yield();
    }
}
