/*
 * Fixed-capacity rollback journal for partially constructed HIOS resources.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_ROLLBACK_H
#define HIOS_ROLLBACK_H

#include <stddef.h>
#include <stdint.h>

#define HIOS_ROLLBACK_MAX_ACTIONS 64u
#define HIOS_ROLLBACK_NO_DEPENDENCIES UINT64_C(0)
#define HIOS_ROLLBACK_DEPENDENCY(token) (UINT64_C(1) << ((token) - 1u))

typedef int (*hios_rollback_fn)(void *context, uintptr_t resource);

typedef struct {
    hios_rollback_fn rollback;
    void *context;
    uintptr_t resource;
    uint64_t dependencies;
    uint16_t token;
    uint8_t pending;
} hios_rollback_action_t;

typedef struct {
    hios_rollback_action_t actions[HIOS_ROLLBACK_MAX_ACTIONS];
    uint16_t count;
    uint16_t next_token;
} hios_rollback_journal_t;

typedef enum {
    HIOS_ROLLBACK_OK = 0,
    HIOS_ROLLBACK_INCOMPLETE = 1,
    HIOS_ROLLBACK_BAD_ARGUMENT = -1,
    HIOS_ROLLBACK_FULL = -2,
    HIOS_ROLLBACK_BAD_DEPENDENCY = -3,
    HIOS_ROLLBACK_TOKEN_EXHAUSTED = -4
} hios_rollback_status_t;

void hios_rollback_init(hios_rollback_journal_t *journal);

/*
 * Register the inverse operation after the forward operation succeeds.
 * dependencies is a bitset of action tokens that must complete first.
 * Dependencies may refer to actions registered before or after this action.
 * The journal validates the complete dependency graph before executing it.
 */
hios_rollback_status_t hios_rollback_push(
    hios_rollback_journal_t *journal,
    hios_rollback_fn rollback,
    void *context,
    uintptr_t resource,
    uint64_t dependencies,
    uint16_t *token_out);

/* Replace an action's dependency bitset after all related actions are known. */
hios_rollback_status_t hios_rollback_set_dependencies(
    hios_rollback_journal_t *journal, uint16_t token, uint64_t dependencies);

/*
 * Mark an action complete when its inverse operation was performed directly
 * by the caller (for example, an immediately-unmapped temporary staging map).
 */
hios_rollback_status_t hios_rollback_mark_complete(
    hios_rollback_journal_t *journal, uint16_t token);

/*
 * Run ready pending actions in reverse registration order. Each callback is
 * attempted at most once per call. Failed actions remain pending; dependent
 * actions are skipped, while independent cleanup continues. A later call
 * retries only pending actions.
 */
hios_rollback_status_t hios_rollback_execute(hios_rollback_journal_t *journal);

size_t hios_rollback_pending_count(const hios_rollback_journal_t *journal);

/* Clear a fully completed journal. Refuses to discard pending rollback work. */
hios_rollback_status_t hios_rollback_clear(hios_rollback_journal_t *journal);

#endif
