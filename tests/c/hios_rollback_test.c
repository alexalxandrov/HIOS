/*
 * Host tests for the fixed-capacity rollback journal.
 * SPDX-License-Identifier: MIT
 */
#include "hios_rollback.h"

#include <stdio.h>
#include <string.h>

unsigned checks;
unsigned failures;


#define CHECK(condition) do { \
    checks++; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #condition); \
        failures++; \
    } \
} while (0)

typedef struct {
    uintptr_t events[HIOS_ROLLBACK_MAX_ACTIONS * 4u];
    size_t event_count;
    uintptr_t fail_resource;
    unsigned failures_left;
} fake_context_t;

static int fake_rollback(void *opaque, uintptr_t resource)
{
    fake_context_t *context = opaque;
    if (context == NULL || context->event_count >=
        sizeof(context->events) / sizeof(context->events[0])) {
        return -1;
    }
    context->events[context->event_count++] = resource;
    if (resource == context->fail_resource && context->failures_left != 0) {
        context->failures_left--;
        return -1;
    }
    return 0;
}

static void test_reverse_order(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t token = 0;
    hios_rollback_init(&journal);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 1, 0, &token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 2, 0, &token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 3, 0, &token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 3);
    CHECK(context.events[0] == 3 && context.events[1] == 2 && context.events[2] == 1);
    CHECK(hios_rollback_pending_count(&journal) == 0);
    CHECK(hios_rollback_clear(&journal) == HIOS_ROLLBACK_OK);
    CHECK(journal.count == 0);
}

static void test_dependency_failure_and_retry(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t delete_token = 0, unmap_token = 0, independent_token = 0;
    hios_rollback_init(&journal);

    /* Register delete first, but make it depend on a later unmap action. */
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 10,
        HIOS_ROLLBACK_DEPENDENCY(2) | HIOS_ROLLBACK_DEPENDENCY(3), &delete_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 20, 0, &unmap_token) == HIOS_ROLLBACK_OK);
    CHECK(unmap_token == 2);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 30, 0, &independent_token) == HIOS_ROLLBACK_OK);

    context.fail_resource = 20;
    context.failures_left = 1;
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_INCOMPLETE);
    CHECK(context.event_count == 2);
    CHECK(context.events[0] == 30 && context.events[1] == 20);
    CHECK(hios_rollback_pending_count(&journal) == 2);
    CHECK(hios_rollback_clear(&journal) == HIOS_ROLLBACK_INCOMPLETE);

    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 4);
    CHECK(context.events[2] == 20 && context.events[3] == 10);
    CHECK(hios_rollback_pending_count(&journal) == 0);
}


static void test_mark_complete_for_direct_inverse(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t token = 0;
    hios_rollback_init(&journal);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 77, 0, &token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_mark_complete(&journal, token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 0);
    CHECK(hios_rollback_pending_count(&journal) == 0);
}


static void test_mark_complete_requires_dependencies(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t delete_token = 0, unmap_token = 0;
    hios_rollback_init(&journal);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 10,
        HIOS_ROLLBACK_DEPENDENCY(2), &delete_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 20, 0, &unmap_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_mark_complete(&journal, delete_token) == HIOS_ROLLBACK_INCOMPLETE);
    CHECK(hios_rollback_mark_complete(&journal, unmap_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_mark_complete(&journal, delete_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_pending_count(&journal) == 0);
}

static void test_invalid_dependency_is_non_destructive(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t token = 0;
    hios_rollback_init(&journal);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 1, 99, &token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_BAD_DEPENDENCY);
    CHECK(context.event_count == 0);
    CHECK(hios_rollback_pending_count(&journal) == 1);
}


static void test_dependency_cycle_is_rejected(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t first_token = 0, second_token = 0;
    hios_rollback_init(&journal);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 1,
        HIOS_ROLLBACK_DEPENDENCY(2), &first_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 2,
        HIOS_ROLLBACK_DEPENDENCY(1), &second_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_BAD_DEPENDENCY);
    CHECK(context.event_count == 0);
    CHECK(hios_rollback_pending_count(&journal) == 2);
}


static void test_set_dependencies_after_registration(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t first_token = 0, second_token = 0;
    hios_rollback_init(&journal);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 1, 0, &first_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 2, 0, &second_token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_set_dependencies(&journal, first_token,
        HIOS_ROLLBACK_DEPENDENCY(second_token)) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_set_dependencies(&journal, 99, 0) == HIOS_ROLLBACK_BAD_ARGUMENT);
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 2 && context.events[0] == 2 && context.events[1] == 1);
    CHECK(hios_rollback_set_dependencies(&journal, first_token, 0) == HIOS_ROLLBACK_BAD_ARGUMENT);
}


static void test_tcb_gated_vspace_unwind(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t revoke = 0, delete_vspace = 0, unmap_table = 0;
    uint16_t unmap_frame = 0, delete_tcb = 0, suspend_tcb = 0;
    hios_rollback_init(&journal);

    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 1,
        HIOS_ROLLBACK_DEPENDENCY(2), &revoke) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 2,
        HIOS_ROLLBACK_DEPENDENCY(3) | HIOS_ROLLBACK_DEPENDENCY(4) |
        HIOS_ROLLBACK_DEPENDENCY(5) | HIOS_ROLLBACK_DEPENDENCY(6),
        &delete_vspace) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 3,
        HIOS_ROLLBACK_DEPENDENCY(4) | HIOS_ROLLBACK_DEPENDENCY(5) |
        HIOS_ROLLBACK_DEPENDENCY(6), &unmap_table) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 4,
        HIOS_ROLLBACK_DEPENDENCY(5) | HIOS_ROLLBACK_DEPENDENCY(6),
        &unmap_frame) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 5,
        HIOS_ROLLBACK_DEPENDENCY(6), &delete_tcb) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 6, 0,
        &suspend_tcb) == HIOS_ROLLBACK_OK);

    context.fail_resource = 6;
    context.failures_left = 1;
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_INCOMPLETE);
    CHECK(context.event_count == 1 && context.events[0] == 6);
    CHECK(hios_rollback_pending_count(&journal) == 6);

    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 7);
    CHECK(context.events[1] == 6);
    CHECK(context.events[2] == 5);
    CHECK(context.events[3] == 4);
    CHECK(context.events[4] == 3);
    CHECK(context.events[5] == 2);
    CHECK(context.events[6] == 1);
    CHECK(hios_rollback_pending_count(&journal) == 0);
}

static void test_service_transaction_unwind(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t tcb_delete = 0, child_slot_delete = 0, cnode_delete = 0;
    uint16_t source_revoke = 0, vspace_delete = 0, table_unmap = 0;
    uint16_t frame_unmap = 0, suspend_tcb = 0;
    hios_rollback_init(&journal);

    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 1,
        HIOS_ROLLBACK_DEPENDENCY(8), &tcb_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 2,
        HIOS_ROLLBACK_DEPENDENCY(1), &child_slot_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 3,
        HIOS_ROLLBACK_DEPENDENCY(1) | HIOS_ROLLBACK_DEPENDENCY(2),
        &cnode_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 4,
        HIOS_ROLLBACK_DEPENDENCY(1) | HIOS_ROLLBACK_DEPENDENCY(2) |
        HIOS_ROLLBACK_DEPENDENCY(3) | HIOS_ROLLBACK_DEPENDENCY(5),
        &source_revoke) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 5,
        HIOS_ROLLBACK_DEPENDENCY(1) | HIOS_ROLLBACK_DEPENDENCY(6) |
        HIOS_ROLLBACK_DEPENDENCY(7), &vspace_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 6,
        HIOS_ROLLBACK_DEPENDENCY(1) | HIOS_ROLLBACK_DEPENDENCY(7),
        &table_unmap) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 7,
        HIOS_ROLLBACK_DEPENDENCY(1) | HIOS_ROLLBACK_DEPENDENCY(8),
        &frame_unmap) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 8, 0,
        &suspend_tcb) == HIOS_ROLLBACK_OK);

    context.fail_resource = 8;
    context.failures_left = 1;
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_INCOMPLETE);
    CHECK(context.event_count == 1 && context.events[0] == 8);
    CHECK(hios_rollback_pending_count(&journal) == 8);

    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 9);
    CHECK(context.events[1] == 8);
    CHECK(context.events[2] == 1);
    CHECK(context.events[3] == 7);
    CHECK(context.events[4] == 6);
    CHECK(context.events[5] == 5);
    CHECK(context.events[6] == 2);
    CHECK(context.events[7] == 3);
    CHECK(context.events[8] == 4);
    CHECK(hios_rollback_pending_count(&journal) == 0);
}

static void test_supervisor_startup_unwind(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t tcb_delete = 0, child_request_delete = 0;
    uint16_t child_reply_delete = 0, cnode_delete = 0;
    uint16_t frame_unmap = 0, vspace_delete = 0;
    uint16_t root_request_delete = 0, root_reply_delete = 0;
    uint16_t shared_owner_delete = 0, source_revoke = 0;
    uint16_t suspend_tcb = 0;
    hios_rollback_init(&journal);

    /*
     * Model the resident Supervisor's root capabilities and VSpace. Root
     * endpoints/shared-owner frame must outlive their derived or mapped caps;
     * source Untyped is revoked only after every owned cap is gone.
     */
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 1,
        HIOS_ROLLBACK_DEPENDENCY(11), &tcb_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 2,
        HIOS_ROLLBACK_DEPENDENCY(1), &child_request_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 3,
        HIOS_ROLLBACK_DEPENDENCY(1), &child_reply_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 4,
        HIOS_ROLLBACK_DEPENDENCY(1) |
        HIOS_ROLLBACK_DEPENDENCY(2) |
        HIOS_ROLLBACK_DEPENDENCY(3) |
        HIOS_ROLLBACK_DEPENDENCY(6) |
        HIOS_ROLLBACK_DEPENDENCY(7) |
        HIOS_ROLLBACK_DEPENDENCY(8) |
        HIOS_ROLLBACK_DEPENDENCY(9), &cnode_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 5,
        HIOS_ROLLBACK_DEPENDENCY(1) |
        HIOS_ROLLBACK_DEPENDENCY(11), &frame_unmap) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 6,
        HIOS_ROLLBACK_DEPENDENCY(1) |
        HIOS_ROLLBACK_DEPENDENCY(5), &vspace_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 7,
        HIOS_ROLLBACK_DEPENDENCY(1) |
        HIOS_ROLLBACK_DEPENDENCY(2), &root_request_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 8,
        HIOS_ROLLBACK_DEPENDENCY(1) |
        HIOS_ROLLBACK_DEPENDENCY(3), &root_reply_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 9,
        HIOS_ROLLBACK_DEPENDENCY(1) |
        HIOS_ROLLBACK_DEPENDENCY(2) |
        HIOS_ROLLBACK_DEPENDENCY(3) |
        HIOS_ROLLBACK_DEPENDENCY(5) |
        HIOS_ROLLBACK_DEPENDENCY(6), &shared_owner_delete) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 10,
        HIOS_ROLLBACK_DEPENDENCY(1) |
        HIOS_ROLLBACK_DEPENDENCY(2) |
        HIOS_ROLLBACK_DEPENDENCY(3) |
        HIOS_ROLLBACK_DEPENDENCY(4) |
        HIOS_ROLLBACK_DEPENDENCY(5) |
        HIOS_ROLLBACK_DEPENDENCY(6) |
        HIOS_ROLLBACK_DEPENDENCY(7) |
        HIOS_ROLLBACK_DEPENDENCY(8) |
        HIOS_ROLLBACK_DEPENDENCY(9), &source_revoke) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 11, 0,
        &suspend_tcb) == HIOS_ROLLBACK_OK);

    context.fail_resource = 11;
    context.failures_left = 1;
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_INCOMPLETE);
    CHECK(context.event_count == 1 && context.events[0] == 11);
    CHECK(hios_rollback_pending_count(&journal) == 11);

    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_pending_count(&journal) == 0);
    CHECK(context.event_count == 12); /* failed suspend attempt + 11 actions */

    size_t position[12] = {0};
    for (size_t i = 0; i < context.event_count; ++i) {
        const uintptr_t event = context.events[i];
        if (event <= 11) {
            position[event] = i;
        }
    }
    CHECK(position[11] < position[1]); /* suspend before TCB deletion */
    CHECK(position[1] < position[2] && position[1] < position[3]);
    CHECK(position[2] < position[4] && position[3] < position[4]);
    CHECK(position[1] < position[5] && position[11] < position[5]);
    CHECK(position[5] < position[6]); /* unmap before VSpace cap deletion */
    CHECK(position[2] < position[7] && position[3] < position[8]);
    CHECK(position[6] < position[9]); /* copied frame gone before owner cap */
    CHECK(position[6] < position[4] && position[7] < position[4] &&
          position[8] < position[4] && position[9] < position[4]);
    CHECK(position[4] < position[10] && position[6] < position[10]);
    CHECK(position[7] < position[10] && position[8] < position[10]);
    CHECK(position[9] < position[10]); /* source revoke is last */
    CHECK(context.events[context.event_count - 1u] == 10);
}

static void test_rearm_reusable_action(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t token = 0;
    hios_rollback_init(&journal);

    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 11, 0,
        &token) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 1 && context.events[0] == 11);
    CHECK(hios_rollback_pending_count(&journal) == 0);

    CHECK(hios_rollback_rearm(&journal, token, 22) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_pending_count(&journal) == 1);
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 2 && context.events[1] == 22);

    CHECK(hios_rollback_rearm(&journal, token, 33) == HIOS_ROLLBACK_OK);
    CHECK(hios_rollback_rearm(&journal, token, 44) == HIOS_ROLLBACK_INCOMPLETE);
    CHECK(hios_rollback_execute(&journal) == HIOS_ROLLBACK_OK);
    CHECK(context.event_count == 3 && context.events[2] == 33);
}

static void test_argument_and_capacity_checks(void)
{
    hios_rollback_journal_t journal;
    fake_context_t context = {0};
    uint16_t token = 0;
    hios_rollback_init(&journal);
    CHECK(hios_rollback_push(NULL, fake_rollback, &context, 1, 0, &token) == HIOS_ROLLBACK_BAD_ARGUMENT);
    CHECK(hios_rollback_push(&journal, NULL, &context, 1, 0, &token) == HIOS_ROLLBACK_BAD_ARGUMENT);
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 1, 0, NULL) == HIOS_ROLLBACK_BAD_ARGUMENT);
    for (uintptr_t i = 0; i < HIOS_ROLLBACK_MAX_ACTIONS; ++i) {
        CHECK(hios_rollback_push(&journal, fake_rollback, &context, i, 0, &token) == HIOS_ROLLBACK_OK);
    }
    CHECK(hios_rollback_push(&journal, fake_rollback, &context, 99, 0, &token) == HIOS_ROLLBACK_FULL);
    CHECK(journal.count == HIOS_ROLLBACK_MAX_ACTIONS);
}

int main(void)
{
    test_reverse_order();
    test_dependency_failure_and_retry();
    test_invalid_dependency_is_non_destructive();
    test_mark_complete_for_direct_inverse();
    test_mark_complete_requires_dependencies();
    test_dependency_cycle_is_rejected();
    test_set_dependencies_after_registration();
    test_tcb_gated_vspace_unwind();
    test_service_transaction_unwind();
    test_supervisor_startup_unwind();
    test_rearm_reusable_action();
    test_argument_and_capacity_checks();
    printf("HIOS_ROLLBACK_TEST checks=%u failures=%u\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

