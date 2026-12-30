/*
 * Fixed-capacity rollback journal for partially constructed HIOS resources.
 * SPDX-License-Identifier: MIT
 */
#include "hios_rollback.h"

#include <stdbool.h>

static int find_token(const hios_rollback_journal_t *journal,
                      uint16_t token, size_t *index_out)
{
    if (journal == NULL || token == 0 || index_out == NULL) {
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
        journal->actions[i].dependencies = HIOS_ROLLBACK_NO_DEPENDENCIES;
        journal->actions[i].token = 0;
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
    uint64_t dependencies,
    uint16_t *token_out)
{
    if (journal == NULL || rollback == NULL || token_out == NULL) {
        return HIOS_ROLLBACK_BAD_ARGUMENT;
    }
    if (journal->count >= HIOS_ROLLBACK_MAX_ACTIONS) {
        return HIOS_ROLLBACK_FULL;
    }
    if (journal->next_token == 0) {
        return HIOS_ROLLBACK_TOKEN_EXHAUSTED;
    }

    const uint16_t token = journal->next_token;
    hios_rollback_action_t *action = &journal->actions[journal->count];
    action->rollback = rollback;
    action->context = context;
    action->resource = resource;
    action->dependencies = dependencies;
    action->token = token;
    action->pending = 1;
    journal->count++;
    journal->next_token = (uint16_t)(token + 1u);
    *token_out = token;
    return HIOS_ROLLBACK_OK;
}

hios_rollback_status_t hios_rollback_set_dependencies(
    hios_rollback_journal_t *journal, uint16_t token, uint64_t dependencies)
{
    size_t index = 0;
    if (!find_token(journal, token, &index)) {
        return HIOS_ROLLBACK_BAD_ARGUMENT;
    }
    if (journal->actions[index].pending == 0) {
        return HIOS_ROLLBACK_BAD_ARGUMENT;
    }
    journal->actions[index].dependencies = dependencies;
    return HIOS_ROLLBACK_OK;
}

hios_rollback_status_t hios_rollback_rearm(
    hios_rollback_journal_t *journal, uint16_t token, uintptr_t resource)
{
    size_t index = 0;
    if (!find_token(journal, token, &index)) {
        return HIOS_ROLLBACK_BAD_ARGUMENT;
    }
    hios_rollback_action_t *action = &journal->actions[index];
    if (action->pending != 0) {
        return HIOS_ROLLBACK_INCOMPLETE;
    }
    action->resource = resource;
    action->pending = 1;
    return HIOS_ROLLBACK_OK;
}

hios_rollback_status_t hios_rollback_mark_complete(
    hios_rollback_journal_t *journal, uint16_t token)
{
    size_t index = 0;
    if (!find_token(journal, token, &index)) {
        return HIOS_ROLLBACK_BAD_ARGUMENT;
    }
    const uint64_t valid_mask = journal->count == HIOS_ROLLBACK_MAX_ACTIONS
        ? UINT64_MAX : ((UINT64_C(1) << journal->count) - 1u);
    if ((journal->actions[index].dependencies & ~valid_mask) != 0) {
        return HIOS_ROLLBACK_BAD_DEPENDENCY;
    }
    for (size_t dependency = 0; dependency < journal->count; ++dependency) {
        const uint64_t bit = UINT64_C(1) << dependency;
        if ((journal->actions[index].dependencies & bit) != 0 &&
            journal->actions[dependency].pending != 0) {
            return HIOS_ROLLBACK_INCOMPLETE;
        }
    }
    journal->actions[index].pending = 0;
    return HIOS_ROLLBACK_OK;
}

static hios_rollback_status_t validate_dependencies(
    const hios_rollback_journal_t *journal)
{
    const uint64_t valid_mask = journal->count == HIOS_ROLLBACK_MAX_ACTIONS
        ? UINT64_MAX : ((UINT64_C(1) << journal->count) - 1u);
    uint64_t resolved = 0;

    for (size_t i = 0; i < journal->count; ++i) {
        const uint64_t own_bit = UINT64_C(1) << i;
        const uint64_t dependencies = journal->actions[i].dependencies;
        if ((dependencies & ~valid_mask) != 0 ||
            (dependencies & own_bit) != 0) {
            return HIOS_ROLLBACK_BAD_DEPENDENCY;
        }
    }

    while (resolved != valid_mask) {
        bool progress = false;
        for (size_t i = 0; i < journal->count; ++i) {
            const uint64_t bit = UINT64_C(1) << i;
            if ((resolved & bit) != 0) {
                continue;
            }
            if ((journal->actions[i].dependencies & ~resolved) == 0) {
                resolved |= bit;
                progress = true;
            }
        }
        if (!progress) {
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

    uint64_t attempted = 0;
    bool progress;
    do {
        progress = false;
        for (size_t cursor = journal->count; cursor > 0; --cursor) {
            const size_t index = cursor - 1u;
            hios_rollback_action_t *action = &journal->actions[index];
            const uint64_t bit = UINT64_C(1) << index;
            if (action->pending == 0 || (attempted & bit) != 0) {
                continue;
            }

            bool ready = true;
            for (size_t dependency = 0; dependency < journal->count; ++dependency) {
                const uint64_t dependency_bit = UINT64_C(1) << dependency;
                if ((action->dependencies & dependency_bit) != 0 &&
                    journal->actions[dependency].pending != 0) {
                    ready = false;
                    break;
                }
            }
            if (!ready) {
                continue;
            }

            attempted |= bit;
            if (action->rollback(action->context, action->resource) == 0) {
                action->pending = 0;
                progress = true;
            }
        }
    } while (progress);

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
