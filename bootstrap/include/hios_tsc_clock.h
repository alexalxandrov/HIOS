/* SPDX-License-Identifier: MIT */
#ifndef HIOS_TSC_CLOCK_H
#define HIOS_TSC_CLOCK_H

#include "hios_clock_source.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Injected counter reader. A real x86 implementation is deliberately not
 * provided here: access policy and Target 001 qualification are separate.
 */
typedef hios_clock_status_t (*hios_tsc_counter_read_fn)(
    void *context, uint64_t *ticks);

typedef struct {
    hios_tsc_counter_read_fn read_ticks;
    void *counter_context;
    uint64_t base_ticks;
    uint32_t frequency_mhz;
    uint8_t initialized;
} hios_tsc_clock_t;

/*
 * Initialize a TSC-to-nanoseconds provider from a trusted integer-MHz rate.
 * The callback is sampled once to establish the epoch. No counter instruction
 * is executed by this module. The frequency is not inferred or calibrated.
 *
 * The frequency must come from separately validated platform evidence,
 * e.g. the seL4 BootInfo metadata parser. Zero is rejected.
 */
hios_clock_status_t hios_tsc_clock_source_init(
    hios_clock_source_t *source,
    hios_tsc_clock_t *clock,
    hios_tsc_counter_read_fn read_ticks,
    void *counter_context,
    uint32_t frequency_mhz);

#ifdef __cplusplus
}
#endif
#endif
