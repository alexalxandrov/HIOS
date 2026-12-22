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

#define HIOS_CHILD_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_CHILD_MESSAGE_LABEL ((seL4_Word)0x48494f53u)
#define HIOS_CHILD_SHARED_MAGIC 0x48494f5356535041ULL
#define HIOS_CHILD_PARENT_PROBE_VADDR ((seL4_Word)0x00400000u)
#define HIOS_CHILD_PARENT_READ_MARKER 0x504152454e545f52ULL

__attribute__((used, section(".rodata")))
const seL4_Word hios_child_rodata_cookie = 0x4348494c44524f31ULL;

__attribute__((used, section(".data")))
volatile seL4_Word hios_child_private_state = 0x5052495641544531ULL;

__attribute__((noreturn, no_stack_protector, section(".text.entry")))
void hios_child_entry(void)
{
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
