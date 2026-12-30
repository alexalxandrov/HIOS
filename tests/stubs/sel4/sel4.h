/* Minimal seL4 ABI shim for host-only transport tests. SPDX-License-Identifier: MIT. */
#ifndef HIOS_TEST_SEL4_H
#define HIOS_TEST_SEL4_H
#include <stdint.h>
typedef uintptr_t seL4_CPtr;
typedef uintptr_t seL4_Word;
typedef struct {
    seL4_Word label;
    seL4_Word length;
    seL4_Word extra_caps;
} seL4_MessageInfo_t;
static inline seL4_MessageInfo_t seL4_MessageInfo_new(
    seL4_Word label, seL4_Word caps_unwrapped,
    seL4_Word extra_caps, seL4_Word length)
{
    (void)caps_unwrapped;
    return (seL4_MessageInfo_t){label, length, extra_caps};
}
static inline seL4_Word seL4_MessageInfo_get_label(seL4_MessageInfo_t info)
{ return info.label; }
static inline seL4_Word seL4_MessageInfo_get_length(seL4_MessageInfo_t info)
{ return info.length; }
static inline seL4_Word seL4_MessageInfo_get_extraCaps(seL4_MessageInfo_t info)
{ return info.extra_caps; }
#define seL4_Null ((seL4_Word *)0)
seL4_MessageInfo_t seL4_CallWithMRs(
    seL4_CPtr endpoint, seL4_MessageInfo_t request,
    seL4_Word *mr0, seL4_Word *mr1,
    seL4_Word *mr2, seL4_Word *mr3);
#endif
