/*
 * Host tests for one-shot HIOS operation fault injection.
 * SPDX-License-Identifier: MIT
 */
#include "hios_fault_injection.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
static unsigned failures;

#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static const hios_fault_operation_t operations[] = {
    HIOS_FAULT_OP_RETYPE,
    HIOS_FAULT_OP_MINT,
    HIOS_FAULT_OP_FRAME_MAP,
    HIOS_FAULT_OP_TABLE_MAP,
    HIOS_FAULT_OP_TCB_CONFIGURE,
    HIOS_FAULT_OP_TCB_SET_PRIORITY,
    HIOS_FAULT_OP_TCB_WRITE_REGISTERS,
    HIOS_FAULT_OP_TCB_RESUME,
    HIOS_FAULT_OP_TCB_SUSPEND,
    HIOS_FAULT_OP_FRAME_UNMAP,
    HIOS_FAULT_OP_TABLE_UNMAP,
    HIOS_FAULT_OP_CAP_DELETE,
    HIOS_FAULT_OP_CHILD_CAP_DELETE,
    HIOS_FAULT_OP_SOURCE_REVOKE,
    HIOS_FAULT_OP_NOTIFICATION_POLL,
    HIOS_FAULT_OP_PM_VFS_ENDPOINT_MINT,
    HIOS_FAULT_OP_PM_VFS_PAGE_COPY,
    HIOS_FAULT_OP_PM_VFS_PAGE_MAP,
    HIOS_FAULT_OP_PM_VFS_JOIN,
    HIOS_FAULT_OP_PM_VFS_SESSION_ACTIVATE
};

static void test_every_operation_occurrence(void)
{
    for (size_t i = 0; i < sizeof(operations) / sizeof(operations[0]); ++i) {
        for (uint32_t fail_at = 1; fail_at <= 3; ++fail_at) {
            hios_fault_injector_t injector;
            hios_fault_injector_init(&injector, (uint32_t)operations[i], fail_at);
            uint32_t failures_seen = 0;
            for (uint32_t call = 1; call <= 5; ++call) {
                const hios_fault_operation_t unrelated =
                    operations[i] == HIOS_FAULT_OP_RETYPE
                        ? HIOS_FAULT_OP_MINT : HIOS_FAULT_OP_RETYPE;
                CHECK(hios_fault_injector_should_fail(
                    &injector, unrelated) == 0);
                const int fail = hios_fault_injector_should_fail(
                    &injector, operations[i]);
                if (fail) {
                    ++failures_seen;
                    CHECK(call == fail_at);
                }
            }
            CHECK(failures_seen == 1);
            CHECK(hios_fault_injector_triggered(&injector) == 1);
            CHECK(injector.matching_calls == fail_at);
            CHECK(hios_fault_operation_name(operations[i])[0] != '\0');
        }
    }
}

static void test_disabled_and_invalid_controller(void)
{
    hios_fault_injector_t injector;
    hios_fault_injector_init(&injector, HIOS_FAULT_INJECTION_DISABLED, 1);
    CHECK(hios_fault_injector_should_fail(&injector, HIOS_FAULT_OP_RETYPE) == 0);
    CHECK(hios_fault_injector_triggered(&injector) == 0);
    CHECK(hios_fault_injector_should_fail(NULL, HIOS_FAULT_OP_RETYPE) == 0);
    hios_fault_injector_init(NULL, HIOS_FAULT_OP_RETYPE, 1);
    CHECK(hios_fault_injector_triggered(NULL) == 0);

    hios_fault_injector_init(&injector, HIOS_FAULT_OP_RETYPE, 0);
    CHECK(hios_fault_injector_should_fail(&injector, HIOS_FAULT_OP_RETYPE) == 0);
    CHECK(hios_fault_injector_triggered(&injector) == 0);
}

static void test_operation_name_mapping(void)
{
    CHECK(hios_fault_operation_name(HIOS_FAULT_OP_NONE)[0] == 'n');
    CHECK(hios_fault_operation_name(HIOS_FAULT_OP_SOURCE_REVOKE)[0] == 's');
    CHECK(strcmp(hios_fault_operation_name(HIOS_FAULT_OP_PM_VFS_ENDPOINT_MINT),
                 "pm_vfs_endpoint_mint") == 0);
    CHECK(strcmp(hios_fault_operation_name(HIOS_FAULT_OP_PM_VFS_PAGE_COPY),
                 "pm_vfs_page_copy") == 0);
    CHECK(strcmp(hios_fault_operation_name(HIOS_FAULT_OP_PM_VFS_PAGE_MAP),
                 "pm_vfs_page_map") == 0);
    CHECK(strcmp(hios_fault_operation_name(HIOS_FAULT_OP_PM_VFS_JOIN),
                 "pm_vfs_join") == 0);
    CHECK(strcmp(hios_fault_operation_name(HIOS_FAULT_OP_PM_VFS_SESSION_ACTIVATE),
                 "pm_vfs_session_activate") == 0);
    CHECK(hios_fault_operation_name((hios_fault_operation_t)999)[0] == 'i');
}

int main(void)
{
    test_every_operation_occurrence();
    test_disabled_and_invalid_controller();
    test_operation_name_mapping();
    printf("HIOS_FAULT_INJECTION_TEST checks=%u failures=%u\n",
           checks, failures);
    return failures == 0 ? 0 : 1;
}