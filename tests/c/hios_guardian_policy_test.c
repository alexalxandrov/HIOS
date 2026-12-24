/* Host matrix for Guardian fault-event identity/generation/sequence checks. SPDX-License-Identifier: MIT. */
#include "hios_guardian_policy.h"
#include <stdio.h>
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "FAIL line=%d: %s\\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    hios_guardian_event_t e={9,1,4,HIOS_SUPERVISOR_EVENT_FAULTED};
    hios_guardian_result_t r=hios_guardian_validate_fault_event(9,1,4,HIOS_SUPERVISOR_STATE_FAULTED,&e);
    CHECK(r.decision==HIOS_GUARDIAN_DECISION_RESTART_INTENT && r.reason==HIOS_GUARDIAN_REASON_NONE);
    r=hios_guardian_validate_fault_event(8,1,4,HIOS_SUPERVISOR_STATE_FAULTED,&e);
    CHECK(r.decision==HIOS_GUARDIAN_DECISION_REJECT && r.reason==HIOS_GUARDIAN_REASON_STALE_SEQUENCE);
    r=hios_guardian_validate_fault_event(9,2,4,HIOS_SUPERVISOR_STATE_FAULTED,&e);
    CHECK(r.decision==HIOS_GUARDIAN_DECISION_REJECT && r.reason==HIOS_GUARDIAN_REASON_BAD_SERVICE);
    r=hios_guardian_validate_fault_event(9,1,5,HIOS_SUPERVISOR_STATE_FAULTED,&e);
    CHECK(r.decision==HIOS_GUARDIAN_DECISION_REJECT && r.reason==HIOS_GUARDIAN_REASON_STALE_GENERATION);
    r=hios_guardian_validate_fault_event(9,1,4,HIOS_SUPERVISOR_STATE_RUNNING,&e);
    CHECK(r.decision==HIOS_GUARDIAN_DECISION_REJECT && r.reason==HIOS_GUARDIAN_REASON_NOT_FAULTED);
    e.type=HIOS_SUPERVISOR_EVENT_HEALTHY;
    r=hios_guardian_validate_fault_event(9,1,4,HIOS_SUPERVISOR_STATE_FAULTED,&e);
    CHECK(r.decision==HIOS_GUARDIAN_DECISION_REJECT && r.reason==HIOS_GUARDIAN_REASON_BAD_EVENT);
    e.type=HIOS_SUPERVISOR_EVENT_FAULTED; e.sequence=0;
    r=hios_guardian_validate_fault_event(9,1,4,HIOS_SUPERVISOR_STATE_FAULTED,&e);
    CHECK(r.decision==HIOS_GUARDIAN_DECISION_REJECT && r.reason==HIOS_GUARDIAN_REASON_BAD_EVENT);
    CHECK(hios_guardian_validate_fault_event(0,1,4,3,&e).decision==HIOS_GUARDIAN_DECISION_REJECT);
    CHECK(hios_guardian_validate_fault_event(9,0,4,3,&e).decision==HIOS_GUARDIAN_DECISION_REJECT);
    CHECK(hios_guardian_validate_fault_event(9,1,0,3,&e).decision==HIOS_GUARDIAN_DECISION_REJECT);
    CHECK(hios_guardian_validate_fault_event(9,1,4,3,0).decision==HIOS_GUARDIAN_DECISION_REJECT);
    printf("HIOS_GUARDIAN_POLICY_TEST_PASS checks=%u\\n",checks); return 0;
}
