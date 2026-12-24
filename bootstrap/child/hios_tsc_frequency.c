/* SPDX-License-Identifier: MIT */
#include "hios_tsc_frequency.h"

#include <string.h>

hios_tsc_freq_status_t hios_tsc_frequency_parse_extra(
    const uint8_t *extra_data,
    size_t extra_length,
    uint32_t *frequency_mhz_out)
{
    size_t offset = 0;
    uint32_t parsed_frequency = 0;
    int found = 0;

    if (frequency_mhz_out == NULL ||
        (extra_data == NULL && extra_length != 0u)) {
        return HIOS_TSC_FREQ_STATUS_BAD_ARGUMENT;
    }

    while (offset < extra_length) {
        uint64_t chunk_id;
        uint64_t chunk_length_wire;
        size_t remaining = extra_length - offset;
        size_t chunk_length;

        if (remaining < HIOS_X86_BOOTINFO_HEADER_SIZE) {
            return HIOS_TSC_FREQ_STATUS_TRUNCATED_HEADER;
        }

        memcpy(&chunk_id, extra_data + offset, sizeof(chunk_id));
        memcpy(&chunk_length_wire,
               extra_data + offset + sizeof(chunk_id),
               sizeof(chunk_length_wire));

        if (chunk_length_wire < HIOS_X86_BOOTINFO_HEADER_SIZE ||
            chunk_length_wire > (uint64_t)remaining) {
            return HIOS_TSC_FREQ_STATUS_INVALID_CHUNK_LENGTH;
        }

        chunk_length = (size_t)chunk_length_wire;

        if (chunk_id == HIOS_X86_TSC_FREQ_BOOTINFO_ID) {
            uint32_t frequency_mhz;

            if (found != 0) {
                return HIOS_TSC_FREQ_STATUS_DUPLICATE;
            }
            if (chunk_length != HIOS_X86_BOOTINFO_HEADER_SIZE +
                               HIOS_X86_TSC_FREQ_PAYLOAD_SIZE) {
                return HIOS_TSC_FREQ_STATUS_INVALID_CHUNK_LENGTH;
            }

            memcpy(&frequency_mhz,
                   extra_data + offset + HIOS_X86_BOOTINFO_HEADER_SIZE,
                   sizeof(frequency_mhz));
            if (frequency_mhz == 0u) {
                return HIOS_TSC_FREQ_STATUS_ZERO_FREQUENCY;
            }

            parsed_frequency = frequency_mhz;
            found = 1;
        }

        offset += chunk_length;
    }

    if (found == 0) {
        return HIOS_TSC_FREQ_STATUS_NOT_FOUND;
    }

    *frequency_mhz_out = parsed_frequency;
    return HIOS_TSC_FREQ_STATUS_OK;
}
