/*
 * Deterministic one-shot operation fault injection.
 * SPDX-License-Identifier: MIT
 */
#include "hios_fault_injection.h"

void hios_fault_injector_init(
    hios_fault_injector_t *injector,
    uint32_t operation,
    uint32_t fail_on_occurrence)
{
    if (injector == 0) {
        return;
    }
    injector->operation = operation;
    injector->fail_on_occurrence = fail_on_occurrence;
    injector->matching_calls = 0;
    injector->triggered = 0;
}

int hios_fault_injector_should_fail(
    hios_fault_injector_t *injector,
    hios_fault_operation_t operation)
{
    if (injector == 0 || injector->operation == HIOS_FAULT_INJECTION_DISABLED ||
        injector->fail_on_occurrence == 0 || injector->triggered != 0 ||
        injector->operation != (uint32_t)operation) {
        return 0;
    }
    if (injector->matching_calls != UINT32_MAX) {
        ++injector->matching_calls;
    }
    if (injector->matching_calls == injector->fail_on_occurrence) {
        injector->triggered = 1;
        return 1;
    }
    return 0;
}

int hios_fault_injector_triggered(const hios_fault_injector_t *injector)
{
    return injector != 0 && injector->triggered != 0;
}

const char *hios_fault_operation_name(hios_fault_operation_t operation)
{
    switch (operation) {
    case HIOS_FAULT_OP_NONE: return "none";
    case HIOS_FAULT_OP_RETYPE: return "retype";
    case HIOS_FAULT_OP_MINT: return "mint";
    case HIOS_FAULT_OP_FRAME_MAP: return "frame_map";
    case HIOS_FAULT_OP_TABLE_MAP: return "table_map";
    case HIOS_FAULT_OP_TCB_CONFIGURE: return "tcb_configure";
    case HIOS_FAULT_OP_TCB_SET_PRIORITY: return "tcb_set_priority";
    case HIOS_FAULT_OP_TCB_WRITE_REGISTERS: return "tcb_write_registers";
    case HIOS_FAULT_OP_TCB_RESUME: return "tcb_resume";
    case HIOS_FAULT_OP_TCB_SUSPEND: return "tcb_suspend";
    case HIOS_FAULT_OP_FRAME_UNMAP: return "frame_unmap";
    case HIOS_FAULT_OP_TABLE_UNMAP: return "table_unmap";
    case HIOS_FAULT_OP_CAP_DELETE: return "cap_delete";
    case HIOS_FAULT_OP_CHILD_CAP_DELETE: return "child_cap_delete";
    case HIOS_FAULT_OP_SOURCE_REVOKE: return "source_revoke";
    case HIOS_FAULT_OP_NOTIFICATION_POLL: return "notification_poll";
    case HIOS_FAULT_OP_PM_VFS_ENDPOINT_MINT: return "pm_vfs_endpoint_mint";
    case HIOS_FAULT_OP_PM_VFS_PAGE_COPY: return "pm_vfs_page_copy";
    case HIOS_FAULT_OP_PM_VFS_PAGE_MAP: return "pm_vfs_page_map";
    case HIOS_FAULT_OP_PM_VFS_JOIN: return "pm_vfs_join";
    case HIOS_FAULT_OP_PM_VFS_SESSION_ACTIVATE: return "pm_vfs_session_activate";
    }
    return "invalid";
}