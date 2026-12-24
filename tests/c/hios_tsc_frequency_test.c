/* SPDX-License-Identifier: MIT */
#include "hios_tsc_frequency.h"

#include <stdio.h>
#include <string.h>

static unsigned int checks;

static int expect(int condition, const char *name)
{
    ++checks;
    if (!condition) {
        (void)fprintf(stderr, "FAIL: %s\n", name);
        return 0;
    }
    return 1;
}

static size_t append_chunk(uint8_t *buffer, size_t offset,
                           uint64_t id, const void *payload,
                           size_t payload_length)
{
    const uint64_t length =
        (uint64_t)HIOS_X86_BOOTINFO_HEADER_SIZE + (uint64_t)payload_length;
    const uint64_t header_id = id;
    memcpy(buffer + offset, &header_id, sizeof(header_id));
    memcpy(buffer + offset + sizeof(header_id), &length, sizeof(length));
    if (payload_length != 0u) {
        memcpy(buffer + offset + HIOS_X86_BOOTINFO_HEADER_SIZE,
               payload, payload_length);
    }
    return offset + (size_t)length;
}

int main(void)
{
    uint8_t data[128] = {0};
    uint8_t unaligned_data[129] = {0};
    uint32_t frequency = 0xdeadbeefu;
    uint32_t mhz = 2400u;
    uint32_t zero = 0u;
    uint64_t bad_length = UINT64_MAX;
    size_t length = 0u;

    length = append_chunk(data, length, 99u, NULL, 0u);
    length = append_chunk(data, length, HIOS_X86_TSC_FREQ_BOOTINFO_ID,
                          &mhz, sizeof(mhz));

    if (!expect(hios_tsc_frequency_parse_extra(data, length, &frequency) ==
                HIOS_TSC_FREQ_STATUS_OK, "valid frequency chunk accepted") ||
        !expect(frequency == mhz, "frequency returned in MHz unchanged")) {
        return 1;
    }

    memcpy(unaligned_data + 1u, data, length);
    frequency = 0xdeadbeefu;
    if (!expect(hios_tsc_frequency_parse_extra(unaligned_data + 1u,
                length, &frequency) == HIOS_TSC_FREQ_STATUS_OK,
                "unaligned chunk stream parsed safely") ||
        !expect(frequency == mhz, "unaligned frequency payload preserved")) {
        return 1;
    }

    frequency = 0xdeadbeefu;
    if (!expect(hios_tsc_frequency_parse_extra(NULL, 0u, &frequency) ==
                HIOS_TSC_FREQ_STATUS_NOT_FOUND, "empty stream has no frequency") ||
        !expect(frequency == 0xdeadbeefu, "not-found leaves output unchanged")) {
        return 1;
    }

    if (!expect(hios_tsc_frequency_parse_extra(NULL, 1u, &frequency) ==
                HIOS_TSC_FREQ_STATUS_BAD_ARGUMENT, "null non-empty stream rejected") ||
        !expect(hios_tsc_frequency_parse_extra(data, length, NULL) ==
                HIOS_TSC_FREQ_STATUS_BAD_ARGUMENT, "null output rejected") ||
        !expect(hios_tsc_frequency_parse_extra(data, 1u, &frequency) ==
                HIOS_TSC_FREQ_STATUS_TRUNCATED_HEADER, "truncated header rejected")) {
        return 1;
    }

    memset(data, 0, sizeof(data));
    memcpy(data + sizeof(uint64_t), &bad_length, sizeof(bad_length));
    if (!expect(hios_tsc_frequency_parse_extra(data,
                HIOS_X86_BOOTINFO_HEADER_SIZE, &frequency) ==
                HIOS_TSC_FREQ_STATUS_INVALID_CHUNK_LENGTH,
                "oversized chunk length rejected")) {
        return 1;
    }

    memset(data, 0, sizeof(data));
    length = append_chunk(data, 0u, HIOS_X86_TSC_FREQ_BOOTINFO_ID,
                          &zero, sizeof(zero));
    if (!expect(hios_tsc_frequency_parse_extra(data, length, &frequency) ==
                HIOS_TSC_FREQ_STATUS_ZERO_FREQUENCY,
                "zero frequency rejected") ||
        !expect(frequency == 0xdeadbeefu, "invalid frequency leaves output unchanged")) {
        return 1;
    }

    memset(data, 0, sizeof(data));
    length = append_chunk(data, 0u, HIOS_X86_TSC_FREQ_BOOTINFO_ID,
                          &mhz, sizeof(mhz));
    length = append_chunk(data, length, HIOS_X86_TSC_FREQ_BOOTINFO_ID,
                          &mhz, sizeof(mhz));
    if (!expect(hios_tsc_frequency_parse_extra(data, length, &frequency) ==
                HIOS_TSC_FREQ_STATUS_DUPLICATE, "duplicate frequency rejected")) {
        return 1;
    }

    memset(data, 0, sizeof(data));
    {
        const uint64_t id = HIOS_X86_TSC_FREQ_BOOTINFO_ID;
        const uint64_t short_length = HIOS_X86_BOOTINFO_HEADER_SIZE + 1u;
        memcpy(data, &id, sizeof(id));
        memcpy(data + sizeof(id), &short_length, sizeof(short_length));
    }
    if (!expect(hios_tsc_frequency_parse_extra(data,
                HIOS_X86_BOOTINFO_HEADER_SIZE + 1u, &frequency) ==
                HIOS_TSC_FREQ_STATUS_INVALID_CHUNK_LENGTH,
                "wrong frequency payload length rejected")) {
        return 1;
    }

    memset(data, 0, sizeof(data));
    length = append_chunk(data, 0u, 77u, NULL, 0u);
    length = append_chunk(data, length, HIOS_X86_TSC_FREQ_BOOTINFO_ID,
                          &mhz, sizeof(mhz));
    data[length - 1u] = 0u;
    if (!expect(hios_tsc_frequency_parse_extra(data, length - 1u, &frequency) ==
                HIOS_TSC_FREQ_STATUS_INVALID_CHUNK_LENGTH,
                "truncated frequency payload rejected")) {
        return 1;
    }

    (void)printf("HIOS TSC BootInfo parser: %u checks passed\n", checks);
    return 0;
}
