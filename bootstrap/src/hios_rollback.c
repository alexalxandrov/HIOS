/*
 * Fixed-capacity rollback journal for partially constructed HIOS resources.
 * SPDX-License-Identifier: MIT
 */
#include "hios_rollback.h"

static int find_token(const hios_rollback_journal_t *journal,
                      uint16_t token, size_t *index_out)
{
    if (journal == NULL || token == HIOS_ROLLBACK_NO_DEPENDENCY ||
        index_out == NULL) {
        return 0;
    }
    for (size_t i = 0; i < journal->count; ++i) {
        if (journal->actions[i].token == token) {
            *index_out = i;
            return 1;
        }
    }
    return 0;
}

void hios_rollback_init(hios_rollback_journal_t *journal)
{
    if (journal == NULL) {
        return;
    }
    for (size_t i = 0; i < HIOS_ROLLBACK_MAX_ACTIONS; ++i) {
        journal->actions[i].rollback = NULL;
        journal->actions[i].context = NULL;
        journal->actions[i].resource = 0;
        journal->actions[i].token = 0;
        journal->actions[i].depends_on = HIOS_ROLLBACK_NO_DEPENDENCY;
        journal->actions[i].pending = 0;
    }
    journal->count = 0;
    journal->next_token = 1;
}

hios_rollback_status_t hios_rollback_push(
    hios_rollback_journal_t *journal,
    hios_rollback_fn rollback,
    void *context,
    uintptr_t resource,
    uint16_t depends_on,
    uint16_t *token_out)
{
    if (journal == NULL || rollback == NULL || token_out == NULL) {
        return HIOS_ROLLBACK_BAD_ARGUMENT;
    }
    if (journal->count >= HIOS_ROLLBACK_MAX_ACTIONS) {
        return HIOS_ROLLBACK_FULL;
    }
    if (journal->next_token == HIOS_ROLLBACK_NO_DEPENDENCY) {
        return HIOS_ROLLBACK_TOKEN_EXHAUSTED;
    }

    const uint16_t token = journal->next_token;
    hios_rollback_action_t *action = &journal->actions[journal->count];
    action->rollback = rollback;
    action->context = context;
    action->resource = resource;
    action->token = token;
    action->depends_on = depends_on;
    action->pending = 1;
    journal->count++;
    journal->next_token = (uint16_t)(token + 1u);
    *token_out = token;
    return HIOS_ROLLBACK_OK;
}

static hios_rollback_status_t validate_dependencies(
    const hios_rollback_journal_t *journal)
{
    for (size_t i = 0; i < journal->count; ++i) {
        const uint16_t dependency = journal->actions[i].depends_on;
        if (dependency == HIOS_ROLLBACK_NO_DEPENDENCY) {
            continue;
        }
        size_t dependency_index = 0;
        if (!find_token(journal, dependency, &dependency_index) ||
            dependency_index <= i) {
            return HIOS_ROLLBACK_BAD_DEPENDENCY;
        }
    }
    return HIOS_ROLLBACK_OK;
}

hios_rollback_status_t hios_rollback_execute(hios_rollback_journal_t *journal)
{
    if (journal == NULL) {
        return HIOS_ROLLBACK_BAD_ARGUMENT;
    }
    const hios_rollback_status_t validation = validate_dependencies(journal);
    if (validation != HIOS_ROLLBACK_OK) {
        return validation;
    }

    for (size_t cursor = journal->count; cursor > 0; --cursor) {
        hios_rollback_action_t *action = &journal->actions[cursor - 1u];
        if (action->pending == 0) {
            continue;
        }

        if (action->depends_on != HIOS_ROLLBACK_NO_DEPENDENCY) {
            size_t dependency_index = 0;
            (void)find_token(journal, action->depends_on, &dependency_index);
            if (journal->actions[dependency_index].pending != 0) {
                continue;
            }
        }

        if (action->rollback(action->context, action->resource) == 0) {
            action->pending = 0;
        }
    }

    return hios_rollback_pending_count(journal) == 0
        ? HIOS_ROLLBACK_OK : HIOS_ROLLBACK_INCOMPLETE;
}

size_t hios_rollback_pending_count(const hios_rollback_journal_t *journal)
{
    if (journal == NULL) {
        return 0;
    }
    size_t pending = 0;
    for (size_t i = 0; i < journal->count; ++i) {
        pending += journal->actions[i].pending != 0;
    }
    return pending;
}

hios_rollback_status_t hios_rollback_clear(hios_rollback_journal_t *journal)
{
    if (journal == NULL) {
        return HIOS_ROLLBACK_BAD_ARGUMENT;
    }
    if (hios_rollback_pending_count(journal) != 0) {
        return HIOS_ROLLBACK_INCOMPLETE;
    }
    hios_rollback_init(journal);
    return HIOS_ROLLBACK_OK;
}
