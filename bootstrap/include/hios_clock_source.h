/* SPDX-License-Identifier: MIT */
#ifndef HIOS_CLOCK_SOURCE_H
#define HIOS_CLOCK_SOURCE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HIOS_CLOCK_STATUS_OK = 0,
    HIOS_CLOCK_STATUS_BAD_ARGUMENT,
    HIOS_CLOCK_STATUS_NOT_INITIALIZED,
    HIOS_CLOCK_STATUS_SOURCE_ERROR,
    HIOS_CLOCK_STATUS_REGRESSION,
    HIOS_CLOCK_STATUS_OVERFLOW
} hios_clock_status_t;

/*
 * A provider returns monotonic nanoseconds in one stable time domain.
 * Providers and the wrapper are single-threaded/non-reentrant unless a
 * future implementation explicitly supplies synchronization.
 */
typedef hios_clock_status_t (*hios_clock_read_fn)(
    void *context, uint64_t *now_ns);

typedef struct {
    hios_clock_read_fn read_ns;
} hios_clock_source_ops_t;

typedef struct {
    const hios_clock_source_ops_t *ops;
    void *context;
    uint64_t last_ns;
    uint8_t initialized;
    uint8_t has_last;
} hios_clock_source_t;

/* Initialize a generic source wrapper. The ops table must outlive the source. */
hios_clock_status_t hios_clock_source_init(
    hios_clock_source_t *source,
    const hios_clock_source_ops_t *ops,
    void *context);

/* Read and enforce nondecreasing values at the wrapper boundary. */
hios_clock_status_t hios_clock_source_read_ns(
    hios_clock_source_t *source, uint64_t *now_ns);

/* Adapter for hios_clock_now_fn used by HIOS Time Manager: 0 on success. */
int hios_clock_source_now(void *context, uint64_t *now_ns);

/*
 * Deterministic software clock for tests and pre-hardware development.
 * It advances only forward; no wall-clock, CPU counter, interrupt, or device
 * access is performed. Calls must be externally serialized.
 */
typedef struct {
    uint64_t now_ns;
    uint8_t initialized;
} hios_software_clock_t;

hios_clock_status_t hios_software_clock_init(
    hios_software_clock_t *clock, uint64_t initial_ns);

hios_clock_status_t hios_software_clock_advance(
    hios_software_clock_t *clock, uint64_t delta_ns);

hios_clock_status_t hios_software_clock_source_init(
    hios_clock_source_t *source,
    hios_software_clock_t *clock,
    uint64_t initial_ns);

#ifdef __cplusplus
}
#endif
#endif
