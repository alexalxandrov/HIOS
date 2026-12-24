/* SPDX-License-Identifier: MIT */
#include "hios_tsc_clock.h"

#include <stddef.h>

static hios_clock_status_t ticks_to_nanoseconds(
    uint64_t delta_ticks, uint32_t frequency_mhz, uint64_t *nanoseconds_out)
{
    uint64_t whole_mhz;
    uint64_t remainder;
    uint64_t whole_ns;
    uint64_t fractional_ns;

    if (frequency_mhz == 0u || nanoseconds_out == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }

    /*
     * frequency_mhz is ticks per millisecond scale:
     *   ns = ticks * 1000 / MHz
     *
     * Split quotient and remainder before multiplication. Since remainder
     * is strictly below a uint32_t MHz value, remainder * 1000 fits uint64_t.
     */
    whole_mhz = delta_ticks / (uint64_t)frequency_mhz;
    remainder = delta_ticks % (uint64_t)frequency_mhz;

    if (whole_mhz > UINT64_MAX / UINT64_C(1000)) {
        return HIOS_CLOCK_STATUS_OVERFLOW;
    }
    whole_ns = whole_mhz * UINT64_C(1000);
    fractional_ns =
        (remainder * UINT64_C(1000)) / (uint64_t)frequency_mhz;

    if (fractional_ns > UINT64_MAX - whole_ns) {
        return HIOS_CLOCK_STATUS_OVERFLOW;
    }

    *nanoseconds_out = whole_ns + fractional_ns;
    return HIOS_CLOCK_STATUS_OK;
}

static hios_clock_status_t tsc_read_ns(void *context, uint64_t *now_ns)
{
    hios_tsc_clock_t *clock = context;
    uint64_t ticks = 0u;
    uint64_t elapsed_ns = 0u;
    hios_clock_status_t status;

    if (clock == NULL || now_ns == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    if (clock->initialized == 0u || clock->read_ticks == NULL ||
        clock->frequency_mhz == 0u) {
        return HIOS_CLOCK_STATUS_NOT_INITIALIZED;
    }

    status = clock->read_ticks(clock->counter_context, &ticks);
    if (status != HIOS_CLOCK_STATUS_OK) {
        return status;
    }
    if (ticks < clock->base_ticks) {
        return HIOS_CLOCK_STATUS_REGRESSION;
    }

    status = ticks_to_nanoseconds(ticks - clock->base_ticks,
                                  clock->frequency_mhz, &elapsed_ns);
    if (status != HIOS_CLOCK_STATUS_OK) {
        return status;
    }

    *now_ns = elapsed_ns;
    return HIOS_CLOCK_STATUS_OK;
}

static const hios_clock_source_ops_t tsc_ops = {
    .read_ns = tsc_read_ns
};

hios_clock_status_t hios_tsc_clock_source_init(
    hios_clock_source_t *source,
    hios_tsc_clock_t *clock,
    hios_tsc_counter_read_fn read_ticks,
    void *counter_context,
    uint32_t frequency_mhz)
{
    uint64_t base_ticks = 0u;
    hios_clock_status_t status;

    if (source == NULL || clock == NULL || read_ticks == NULL ||
        frequency_mhz == 0u) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }

    status = read_ticks(counter_context, &base_ticks);
    if (status != HIOS_CLOCK_STATUS_OK) {
        return status;
    }

    clock->read_ticks = read_ticks;
    clock->counter_context = counter_context;
    clock->base_ticks = base_ticks;
    clock->frequency_mhz = frequency_mhz;
    clock->initialized = 1u;

    return hios_clock_source_init(source, &tsc_ops, clock);
}
