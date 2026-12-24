/* SPDX-License-Identifier: MIT */
/*
 * Read-only x86 CPUID inventory for HIOS clock-source research.
 *
 * This utility executes CPUID only. It does not execute RDTSC/RDTSCP, read or
 * write MSRs, access ACPI tables, touch I/O ports/MMIO, or modify system state.
 */
#if !defined(__x86_64__)
#error "This inventory utility is intended for x86_64 Linux"
#endif

#include <cpuid.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int query_leaf(uint32_t leaf, uint32_t subleaf,
                      uint32_t *eax, uint32_t *ebx,
                      uint32_t *ecx, uint32_t *edx)
{
    unsigned int a = 0u;
    unsigned int b = 0u;
    unsigned int c = 0u;
    unsigned int d = 0u;

    if (__get_cpuid_count((unsigned int)leaf, (unsigned int)subleaf,
                          &a, &b, &c, &d) == 0) {
        return 0;
    }

    *eax = (uint32_t)a;
    *ebx = (uint32_t)b;
    *ecx = (uint32_t)c;
    *edx = (uint32_t)d;
    return 1;
}

static void print_raw_leaf(const char *name, uint32_t leaf,
                           uint32_t subleaf)
{
    uint32_t eax = 0u;
    uint32_t ebx = 0u;
    uint32_t ecx = 0u;
    uint32_t edx = 0u;

    if (query_leaf(leaf, subleaf, &eax, &ebx, &ecx, &edx) != 0) {
        (void)printf("%s eax=0x%08" PRIx32 " ebx=0x%08" PRIx32
                     " ecx=0x%08" PRIx32 " edx=0x%08" PRIx32 "\n",
                     name, eax, ebx, ecx, edx);
    } else {
        (void)printf("%s unavailable\n", name);
    }
}

int main(void)
{
    unsigned int max_basic;
    unsigned int max_extended;
    unsigned int signature = 0u;
    uint32_t eax = 0u;
    uint32_t ebx = 0u;
    uint32_t ecx = 0u;
    uint32_t edx = 0u;
    char vendor[13] = {0};

    max_basic = __get_cpuid_max(0u, &signature);
    (void)printf("HIOS_CPUID_VENDOR_SIGNATURE 0x%08x\n", signature);

    if (query_leaf(0u, 0u, &eax, &ebx, &ecx, &edx) != 0) {
        (void)memcpy(vendor, &ebx, sizeof(ebx));
        (void)memcpy(vendor + 4, &edx, sizeof(edx));
        (void)memcpy(vendor + 8, &ecx, sizeof(ecx));
        (void)printf("HIOS_CPUID_VENDOR %s\n", vendor);
    }
    (void)printf("HIOS_CPUID_MAX_BASIC 0x%08x\n", max_basic);

    max_extended = __get_cpuid_max(0x80000000u, NULL);
    (void)printf("HIOS_CPUID_MAX_EXTENDED 0x%08x\n", max_extended);

    if (max_extended >= 0x80000000u) {
        print_raw_leaf("HIOS_CPUID_LEAF_80000000", 0x80000000u, 0u);
    }

    if (max_basic >= 1u &&
        query_leaf(1u, 0u, &eax, &ebx, &ecx, &edx) != 0) {
        const uint32_t base_family = (eax >> 8u) & 0x0fu;
        const uint32_t base_model = (eax >> 4u) & 0x0fu;
        const uint32_t ext_family = (eax >> 20u) & 0xffu;
        const uint32_t ext_model = (eax >> 16u) & 0x0fu;
        const uint32_t family = base_family == 0x0fu
                                    ? base_family + ext_family
                                    : base_family;
        const uint32_t model =
            (base_family == 0x06u || base_family == 0x0fu)
                ? base_model | (ext_model << 4u)
                : base_model;

        (void)printf("HIOS_CPUID_FAMILY_MODEL family=%" PRIu32
                     " model=%" PRIu32 " stepping=%" PRIu32 "\n",
                     family, model, eax & 0x0fu);
        (void)printf("HIOS_CPUID_TSC_PRESENT %u\n",
                     (edx & (1u << 4u)) != 0u ? 1u : 0u);
        (void)printf("HIOS_CPUID_TSC_DEADLINE %u\n",
                     (ecx & (1u << 24u)) != 0u ? 1u : 0u);
        (void)printf("HIOS_CPUID_HYPERVISOR_PRESENT %u\n",
                     (ecx & (1u << 31u)) != 0u ? 1u : 0u);
        print_raw_leaf("HIOS_CPUID_LEAF_1", 1u, 0u);
    } else {
        (void)printf("HIOS_CPUID_LEAF_1 unavailable\n");
    }

    if (max_extended >= 0x80000001u &&
        query_leaf(0x80000001u, 0u, &eax, &ebx, &ecx, &edx) != 0) {
        (void)printf("HIOS_CPUID_RDTSCP %u\n",
                     (edx & (1u << 27u)) != 0u ? 1u : 0u);
        print_raw_leaf("HIOS_CPUID_LEAF_80000001", 0x80000001u, 0u);
    } else {
        (void)printf("HIOS_CPUID_RDTSCP unavailable\n");
    }

    if (max_extended >= 0x80000007u &&
        query_leaf(0x80000007u, 0u, &eax, &ebx, &ecx, &edx) != 0) {
        (void)printf("HIOS_CPUID_INVARIANT_TSC %u\n",
                     (edx & (1u << 8u)) != 0u ? 1u : 0u);
        print_raw_leaf("HIOS_CPUID_LEAF_80000007", 0x80000007u, 0u);
    } else {
        (void)printf("HIOS_CPUID_INVARIANT_TSC unavailable\n");
    }

    if (max_basic >= 0x15u &&
        query_leaf(0x15u, 0u, &eax, &ebx, &ecx, &edx) != 0) {
        print_raw_leaf("HIOS_CPUID_LEAF_15", 0x15u, 0u);
        if (eax != 0u && ebx != 0u && ecx != 0u) {
            const uint64_t numerator = (uint64_t)ecx * (uint64_t)ebx;
            const uint64_t tsc_hz = numerator / (uint64_t)eax;
            (void)printf("HIOS_CPUID_LEAF_15_TSC_HZ %" PRIu64 "\n",
                         tsc_hz);
        } else {
            (void)printf("HIOS_CPUID_LEAF_15_TSC_HZ unavailable_zero_field\n");
        }
    } else {
        (void)printf("HIOS_CPUID_LEAF_15 unavailable\n");
    }

    if (max_basic >= 0x16u &&
        query_leaf(0x16u, 0u, &eax, &ebx, &ecx, &edx) != 0) {
        print_raw_leaf("HIOS_CPUID_LEAF_16", 0x16u, 0u);
        (void)printf("HIOS_CPUID_LEAF_16_BASE_MHZ %" PRIu32 "\n",
                     eax & 0xffffu);
        (void)printf("HIOS_CPUID_LEAF_16_MAX_MHZ %" PRIu32 "\n",
                     ebx & 0xffffu);
        (void)printf("HIOS_CPUID_LEAF_16_BUS_MHZ %" PRIu32 "\n",
                     ecx & 0xffffu);
        (void)printf("HIOS_CPUID_LEAF_16_NOTE_NOT_TSC_FREQUENCY\n");
    } else {
        (void)printf("HIOS_CPUID_LEAF_16 unavailable\n");
    }

    (void)printf("HIOS_CPUID_COLLECTION_COMPLETE read_only=1\n");
    return 0;
}
