/* SPDX-License-Identifier: MIT */
#include "hios_tsc_clock.h"
#include "hios_tsc_frequency.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        (void)fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

typedef struct {
    uint64_t ticks;
    hios_clock_status_t status;
} fake_counter_t;

static hios_clock_status_t fake_counter_read(void *context, uint64_t *ticks)
{
    fake_counter_t *counter = context;
    if (counter == NULL || ticks == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    if (counter->status != HIOS_CLOCK_STATUS_OK) {
        return counter->status;
    }
    *ticks = counter->ticks;
    return HIOS_CLOCK_STATUS_OK;
}

int main(void)
{
    hios_clock_source_t source = {0};
    hios_tsc_clock_t clock = {0};
    fake_counter_t counter = {
        .ticks = 1000u,
        .status = HIOS_CLOCK_STATUS_OK
    };
    uint64_t now = UINT64_C(0xfeedface);

    CHECK(hios_tsc_clock_source_init(NULL, &clock, fake_counter_read,
                                     &counter, 2400u) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_tsc_clock_source_init(&source, NULL, fake_counter_read,
                                     &counter, 2400u) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_tsc_clock_source_init(&source, &clock, NULL, &counter,
                                     2400u) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_tsc_clock_source_init(&source, &clock, fake_counter_read,
                                     &counter, 0u) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);

    counter.status = HIOS_CLOCK_STATUS_SOURCE_ERROR;
    CHECK(hios_tsc_clock_source_init(&source, &clock, fake_counter_read,
                                     &counter, 2400u) ==
          HIOS_CLOCK_STATUS_SOURCE_ERROR);
    counter.status = HIOS_CLOCK_STATUS_OK;
    counter.ticks = 1000u;
    CHECK(hios_tsc_clock_source_init(&source, &clock, fake_counter_read,
                                     &counter, 2400u) ==
          HIOS_CLOCK_STATUS_OK);

    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 0u);

    counter.ticks = 1002u;
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 0u); /* Two 2.4-GHz ticks are less than one whole ns. */

    counter.ticks = 1003u;
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 1u);

    counter.ticks = 3400u;
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 1000u);

    counter.ticks = 3399u;
    now = UINT64_C(0xfeedface);
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_REGRESSION);
    CHECK(now == UINT64_C(0xfeedface));

    counter.ticks = 5800u;
    counter.status = HIOS_CLOCK_STATUS_SOURCE_ERROR;
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_SOURCE_ERROR);
    counter.status = HIOS_CLOCK_STATUS_OK;
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 2000u);

    /* A 1-MHz counter with a maximal delta must fail conversion safely. */
    counter.ticks = 0u;
    CHECK(hios_tsc_clock_source_init(&source, &clock, fake_counter_read,
                                     &counter, 1u) == HIOS_CLOCK_STATUS_OK);
    counter.ticks = UINT64_MAX;
    now = UINT64_C(0xfeedface);
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_OVERFLOW);
    CHECK(now == UINT64_C(0xfeedface));

    /* Feed the exact integer-MHz value through the seL4 BootInfo parser. */
    {
        uint8_t bootinfo[HIOS_X86_BOOTINFO_HEADER_SIZE +
                         HIOS_X86_TSC_FREQ_PAYLOAD_SIZE] = {0};
        const uint64_t chunk_id = HIOS_X86_TSC_FREQ_BOOTINFO_ID;
        const uint64_t chunk_length = sizeof(bootinfo);
        const uint32_t supplied_mhz = 2400u;
        uint32_t bootinfo_frequency_mhz = 0u;

        memcpy(bootinfo, &chunk_id, sizeof(chunk_id));
        memcpy(bootinfo + sizeof(chunk_id), &chunk_length,
               sizeof(chunk_length));
        memcpy(bootinfo + HIOS_X86_BOOTINFO_HEADER_SIZE, &supplied_mhz,
               sizeof(supplied_mhz));
        CHECK(hios_tsc_frequency_parse_extra(
                  bootinfo, sizeof(bootinfo), &bootinfo_frequency_mhz) ==
              HIOS_TSC_FREQ_STATUS_OK);
        CHECK(bootinfo_frequency_mhz == supplied_mhz);
        counter.ticks = 50u;
        CHECK(hios_tsc_clock_source_init(&source, &clock, fake_counter_read,
                                         &counter, bootinfo_frequency_mhz) ==
              HIOS_CLOCK_STATUS_OK);
        counter.ticks = 2450u;
        CHECK(hios_clock_source_read_ns(&source, &now) ==
              HIOS_CLOCK_STATUS_OK);
        CHECK(now == 1000u);
    }

    (void)printf("HIOS TSC clock conversion: %u checks passed\n", checks);
    return 0;
}
