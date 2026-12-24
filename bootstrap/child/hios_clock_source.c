/* SPDX-License-Identifier: MIT */
#include "hios_clock_source.h"

#include <stddef.h>

static hios_clock_status_t software_read_ns(void *context, uint64_t *now_ns)
{
    const hios_software_clock_t *clock = context;

    if (clock == NULL || now_ns == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    if (clock->initialized == 0u) {
        return HIOS_CLOCK_STATUS_NOT_INITIALIZED;
    }
    *now_ns = clock->now_ns;
    return HIOS_CLOCK_STATUS_OK;
}

static const hios_clock_source_ops_t software_ops = {
    .read_ns = software_read_ns
};

hios_clock_status_t hios_clock_source_init(
    hios_clock_source_t *source,
    const hios_clock_source_ops_t *ops,
    void *context)
{
    if (source == NULL || ops == NULL || ops->read_ns == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }

    source->ops = ops;
    source->context = context;
    source->last_ns = 0u;
    source->initialized = 1u;
    source->has_last = 0u;
    return HIOS_CLOCK_STATUS_OK;
}

hios_clock_status_t hios_clock_source_read_ns(
    hios_clock_source_t *source, uint64_t *now_ns)
{
    uint64_t value = 0u;
    hios_clock_status_t status;

    if (source == NULL || now_ns == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    if (source->initialized == 0u || source->ops == NULL ||
        source->ops->read_ns == NULL) {
        return HIOS_CLOCK_STATUS_NOT_INITIALIZED;
    }

    status = source->ops->read_ns(source->context, &value);
    if (status != HIOS_CLOCK_STATUS_OK) {
        return status;
    }
    if (source->has_last != 0u && value < source->last_ns) {
        return HIOS_CLOCK_STATUS_REGRESSION;
    }

    source->last_ns = value;
    source->has_last = 1u;
    *now_ns = value;
    return HIOS_CLOCK_STATUS_OK;
}

int hios_clock_source_now(void *context, uint64_t *now_ns)
{
    return hios_clock_source_read_ns((hios_clock_source_t *)context,
                                     now_ns) == HIOS_CLOCK_STATUS_OK
               ? 0
               : -1;
}

hios_clock_status_t hios_software_clock_init(
    hios_software_clock_t *clock, uint64_t initial_ns)
{
    if (clock == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    clock->now_ns = initial_ns;
    clock->initialized = 1u;
    return HIOS_CLOCK_STATUS_OK;
}

hios_clock_status_t hios_software_clock_advance(
    hios_software_clock_t *clock, uint64_t delta_ns)
{
    if (clock == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    if (clock->initialized == 0u) {
        return HIOS_CLOCK_STATUS_NOT_INITIALIZED;
    }
    if (delta_ns > UINT64_MAX - clock->now_ns) {
        return HIOS_CLOCK_STATUS_OVERFLOW;
    }
    clock->now_ns += delta_ns;
    return HIOS_CLOCK_STATUS_OK;
}

hios_clock_status_t hios_software_clock_source_init(
    hios_clock_source_t *source,
    hios_software_clock_t *clock,
    uint64_t initial_ns)
{
    hios_clock_status_t status;

    if (source == NULL || clock == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    status = hios_software_clock_init(clock, initial_ns);
    if (status != HIOS_CLOCK_STATUS_OK) {
        return status;
    }
    return hios_clock_source_init(source, &software_ops, clock);
}
