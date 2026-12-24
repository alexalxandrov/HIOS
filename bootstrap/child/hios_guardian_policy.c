/* Guardian fault-event validation policy; metadata only. SPDX-License-Identifier: MIT. */
#include "hios_guardian_policy.h"
static hios_guardian_result_t reject(hios_word_t reason) {
    hios_guardian_result_t r = { HIOS_GUARDIAN_DECISION_REJECT, reason }; return r;
}
hios_guardian_result_t hios_guardian_validate_fault_event(
    hios_word_t expected_sequence, hios_word_t expected_service_id,
    hios_word_t expected_generation, hios_word_t observed_state,
    const hios_guardian_event_t *event)
{
    if (!event || expected_sequence == 0 || expected_service_id == 0 ||
        expected_generation == 0 || event->sequence == 0)
        return reject(HIOS_GUARDIAN_REASON_BAD_EVENT);
    if (event->sequence != expected_sequence)
        return reject(HIOS_GUARDIAN_REASON_STALE_SEQUENCE);
    if (event->service_id != expected_service_id)
        return reject(HIOS_GUARDIAN_REASON_BAD_SERVICE);
    if (event->generation != expected_generation)
        return reject(HIOS_GUARDIAN_REASON_STALE_GENERATION);
    if (event->type != HIOS_SUPERVISOR_EVENT_FAULTED)
        return reject(HIOS_GUARDIAN_REASON_BAD_EVENT);
    if (observed_state != HIOS_SUPERVISOR_STATE_FAULTED)
        return reject(HIOS_GUARDIAN_REASON_NOT_FAULTED);
    hios_guardian_result_t r = { HIOS_GUARDIAN_DECISION_RESTART_INTENT, HIOS_GUARDIAN_REASON_NONE };
    return r;
}
