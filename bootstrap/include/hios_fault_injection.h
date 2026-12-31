/*
 * Deterministic one-shot operation fault injection.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_FAULT_INJECTION_H
#define HIOS_FAULT_INJECTION_H

#include <stdint.h>

#define HIOS_FAULT_INJECTION_DISABLED 0u

typedef enum {
    HIOS_FAULT_OP_NONE = 0,
    HIOS_FAULT_OP_RETYPE = 1,
    HIOS_FAULT_OP_MINT = 2,
    HIOS_FAULT_OP_FRAME_MAP = 3,
    HIOS_FAULT_OP_TABLE_MAP = 4,
    HIOS_FAULT_OP_TCB_CONFIGURE = 5,
    HIOS_FAULT_OP_TCB_SET_PRIORITY = 6,
    HIOS_FAULT_OP_TCB_WRITE_REGISTERS = 7,
    HIOS_FAULT_OP_TCB_RESUME = 8,
    HIOS_FAULT_OP_TCB_SUSPEND = 9,
    HIOS_FAULT_OP_FRAME_UNMAP = 10,
    HIOS_FAULT_OP_TABLE_UNMAP = 11,
    HIOS_FAULT_OP_CAP_DELETE = 12,
    HIOS_FAULT_OP_CHILD_CAP_DELETE = 13,
    HIOS_FAULT_OP_SOURCE_REVOKE = 14,
    HIOS_FAULT_OP_NOTIFICATION_POLL = 15,
    HIOS_FAULT_OP_PM_VFS_ENDPOINT_MINT = 16,
    HIOS_FAULT_OP_PM_VFS_PAGE_COPY = 17,
    HIOS_FAULT_OP_PM_VFS_PAGE_MAP = 18,
    HIOS_FAULT_OP_PM_VFS_JOIN = 19,
    HIOS_FAULT_OP_PM_VFS_SESSION_ACTIVATE = 20
} hios_fault_operation_t;

typedef struct {
    uint32_t operation;
    uint32_t fail_on_occurrence;
    uint32_t matching_calls;
    uint32_t triggered;
} hios_fault_injector_t;

void hios_fault_injector_init(
    hios_fault_injector_t *injector,
    uint32_t operation,
    uint32_t fail_on_occurrence);

/* Returns 1 exactly once at the configured operation occurrence; else 0. */
int hios_fault_injector_should_fail(
    hios_fault_injector_t *injector,
    hios_fault_operation_t operation);

int hios_fault_injector_triggered(const hios_fault_injector_t *injector);
const char *hios_fault_operation_name(hios_fault_operation_t operation);

#endif