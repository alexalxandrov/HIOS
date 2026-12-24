/* SPDX-License-Identifier: MIT */
#ifndef HIOS_TSC_FREQUENCY_H
#define HIOS_TSC_FREQUENCY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_X86_TSC_FREQ_BOOTINFO_ID 5u
#define HIOS_X86_TSC_FREQ_PAYLOAD_SIZE 4u
#define HIOS_X86_BOOTINFO_HEADER_SIZE 16u

typedef enum {
    HIOS_TSC_FREQ_STATUS_OK = 0,
    HIOS_TSC_FREQ_STATUS_BAD_ARGUMENT,
    HIOS_TSC_FREQ_STATUS_TRUNCATED_HEADER,
    HIOS_TSC_FREQ_STATUS_INVALID_CHUNK_LENGTH,
    HIOS_TSC_FREQ_STATUS_DUPLICATE,
    HIOS_TSC_FREQ_STATUS_ZERO_FREQUENCY,
    HIOS_TSC_FREQ_STATUS_NOT_FOUND
} hios_tsc_freq_status_t;

/*
 * Parse the x86 seL4 extra-BootInfo stream.
 *
 * The x86_64 wire header consists of two 64-bit seL4_Word fields (id, len).
 * Unknown chunks are skipped after their bounds are validated. The frequency
 * payload is returned unchanged in integer MHz; this function does not
 * qualify the clock, infer a rate, or read the TSC.
 *
 * On failure, frequency_mhz_out is left unchanged.
 */
hios_tsc_freq_status_t hios_tsc_frequency_parse_extra(
    const uint8_t *extra_data,
    size_t extra_length,
    uint32_t *frequency_mhz_out);

#ifdef __cplusplus
}
#endif

#endif
