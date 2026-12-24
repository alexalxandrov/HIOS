/*
 * Fixed-capacity rollback journal for partially constructed HIOS resources.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_ROLLBACK_H
#define HIOS_ROLLBACK_H

#include <stddef.h>
#include <stdint.h>

#define HIOS_ROLLBACK_MAX_ACTIONS 64u
#define HIOS_ROLLBACK_NO_DEPENDENCY ((uint16_t)0u)

typedef int (*hios_rollback_fn)(void *context, uintptr_t resource);

typedef struct {
    hios_rollback_fn rollback;
    void *context;
    uintptr_t resource;
    uint16_t token;
    uint16_t depends_on;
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
 * depends_on names a later-registered rollback action that must complete
 * before this action is safe to run. This encodes teardown dependencies:
 * for example, deleting a mapped frame depends on its unmap action.
 *
 * Dependencies may refer to a token registered later, but execution rejects
 * missing tokens and dependency cycles/orderings that cannot be satisfied.
 */
hios_rollback_status_t hios_rollback_push(
    hios_rollback_journal_t *journal,
    hios_rollback_fn rollback,
    void *context,
    uintptr_t resource,
    uint16_t depends_on,
    uint16_t *token_out);

/*
 * Run pending actions in reverse registration order. A failed action remains
 * pending; its dependents are skipped, while independent actions are still
 * attempted. A later call retries only pending actions.
 */
hios_rollback_status_t hios_rollback_execute(hios_rollback_journal_t *journal);

size_t hios_rollback_pending_count(const hios_rollback_journal_t *journal);

/* Clear a fully completed journal. Refuses to discard pending rollback work. */
hios_rollback_status_t hios_rollback_clear(hios_rollback_journal_t *journal);

#endif
