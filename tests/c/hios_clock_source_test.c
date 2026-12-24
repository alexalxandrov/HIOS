/* Host tests for HIOS clock source API. SPDX-License-Identifier: MIT. */
#include "hios_clock_source.h"

#include <stdio.h>

static unsigned checks;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        (void)fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

typedef struct {
    uint64_t value;
    hios_clock_status_t status;
} scripted_clock_t;

static hios_clock_status_t scripted_read(void *context, uint64_t *now_ns)
{
    scripted_clock_t *clock = context;
    if (clock == NULL || now_ns == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    if (clock->status != HIOS_CLOCK_STATUS_OK) {
        return clock->status;
    }
    *now_ns = clock->value;
    return HIOS_CLOCK_STATUS_OK;
}

int main(void)
{
    hios_clock_source_t source = {0};
    hios_software_clock_t software = {0};
    uint64_t now = UINT64_C(0xfeedface);
    scripted_clock_t scripted = {
        .value = 100u,
        .status = HIOS_CLOCK_STATUS_OK
    };
    const hios_clock_source_ops_t scripted_ops = {
        .read_ns = scripted_read
    };

    CHECK(hios_clock_source_init(NULL, &scripted_ops, &scripted) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_clock_source_init(&source, NULL, &scripted) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_NOT_INITIALIZED);
    CHECK(hios_clock_source_init(&source, &scripted_ops, &scripted) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 100u);
    CHECK(hios_clock_source_now(&source, &now) == 0);
    CHECK(now == 100u);

    scripted.value = 99u;
    now = UINT64_C(0xfeedface);
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_REGRESSION);
    CHECK(now == UINT64_C(0xfeedface));
    scripted.value = 101u;
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 101u);
    scripted.status = HIOS_CLOCK_STATUS_SOURCE_ERROR;
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_SOURCE_ERROR);

    CHECK(hios_software_clock_init(NULL, 0u) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_software_clock_advance(&software, 1u) ==
          HIOS_CLOCK_STATUS_NOT_INITIALIZED);
    CHECK(hios_software_clock_source_init(&source, &software, 500u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 500u);
    CHECK(hios_software_clock_advance(&software, 25u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 525u);
    CHECK(hios_software_clock_advance(&software, UINT64_MAX) ==
          HIOS_CLOCK_STATUS_OVERFLOW);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 525u);
    CHECK(hios_software_clock_advance(&software, UINT64_MAX - 525u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == UINT64_MAX);
    CHECK(hios_software_clock_advance(&software, 1u) ==
          HIOS_CLOCK_STATUS_OVERFLOW);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == UINT64_MAX);

    CHECK(hios_clock_source_now(NULL, &now) != 0);
    CHECK(hios_clock_source_now(&source, NULL) != 0);
    (void)printf("HIOS clock source: %u checks passed\n", checks);
    return 0;
}
