/*
 * HIOS isolated-child payload — freestanding ELF build artifact.
 *
 * This image is built independently from the root task. It is not mapped or
 * executed by the current prototype yet. Runtime page permissions must be
 * validated against the pinned seL4 X64 implementation before use.
 *
 * SPDX-License-Identifier: MIT
 */
#include <sel4/sel4.h>

#define HIOS_CHILD_SHARED_VADDR ((seL4_Word)0x00720000u)
#define HIOS_CHILD_MESSAGE_LABEL ((seL4_Word)0x48494f53u)
#define HIOS_CHILD_SHARED_MAGIC 0x48494f5356535041ULL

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
                     &message_word, NULL, NULL, NULL);

    for (;;) {
        seL4_Yield();
    }
}
