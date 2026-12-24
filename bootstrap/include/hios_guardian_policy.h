/* Guardian fault-event validation policy; metadata only. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GUARDIAN_POLICY_H
#define HIOS_GUARDIAN_POLICY_H
#include "hios_supervisor_state.h"
#define HIOS_GUARDIAN_DECISION_REJECT 0u
#define HIOS_GUARDIAN_DECISION_RESTART_INTENT 1u
#define HIOS_GUARDIAN_REASON_NONE 0u
#define HIOS_GUARDIAN_REASON_BAD_SERVICE 1u
#define HIOS_GUARDIAN_REASON_STALE_GENERATION 2u
#define HIOS_GUARDIAN_REASON_NOT_FAULTED 3u
#define HIOS_GUARDIAN_REASON_BAD_EVENT 4u
typedef struct { hios_word_t sequence, service_id, generation, type; } hios_guardian_event_t;
typedef struct { hios_word_t decision, reason; } hios_guardian_result_t;
/* Validates against bootstrap-owned facts; it neither mutates ledger nor performs TCB operations. */
hios_guardian_result_t hios_guardian_validate_fault_event(
    hios_word_t expected_service_id, hios_word_t expected_generation,
    hios_word_t observed_state, const hios_guardian_event_t *event);
#endif
