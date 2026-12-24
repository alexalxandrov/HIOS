/* Host tests for the same state-ledger source linked into the child ELF. SPDX-License-Identifier: MIT. */
#include "hios_supervisor_state.h"
#include <stdio.h>
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); return 1; } } while (0)
static int call(hios_supervisor_registry_t *r, hios_word_t op, hios_word_t sid, hios_word_t gen, hios_word_t value, hios_word_t status, hios_word_t outgen, hios_word_t state, hios_word_t action) {
    hios_supervisor_request_t q = { HIOS_SUPERVISOR_PROTOCOL_VERSION, op, checks + 1, sid, gen, value }; hios_supervisor_response_t p = {0};
    if (hios_supervisor_registry_handle(r, 1, &q, &p) != 0) return 1;
    CHECK(p.version == HIOS_SUPERVISOR_PROTOCOL_VERSION); CHECK(p.opcode == op); CHECK(p.request_id == q.request_id);
    CHECK(p.service_id == sid); CHECK(p.status == status); CHECK(p.generation == outgen); CHECK(p.state == state); CHECK(p.action == action); return 0;
}
int main(void) {
    hios_supervisor_registry_t r; hios_supervisor_registry_init(&r);
    CHECK(!hios_ledger_transition_allowed(0, 2)); CHECK(hios_ledger_transition_allowed(0, 1)); CHECK(hios_ledger_transition_allowed(1, 2)); CHECK(!hios_ledger_transition_allowed(2, 0));
    CHECK(call(&r,1,0,0,0,2,0,0,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,1,0,1,0,0,1,0,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,2,1,1,1,0,1,1,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,2,1,1,1,4,1,1,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,3,1,1,0,7,1,1,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,3,1,1,2,0,1,2,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,3,1,0,3,2,1,2,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,4,1,0,0,0,1,2,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,4,1,2,0,2,1,2,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,3,1,1,99,6,1,2,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,3,1,1,3,0,1,3,HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN)==0); CHECK(call(&r,3,1,1,4,0,1,4,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,3,1,1,0,0,1,0,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,5,1,1,0,0,1,0,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,4,1,0,0,8,1,0,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,2,1,1,1,2,1,0,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,2,1,2,1,0,2,1,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,3,1,2,2,0,2,2,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,2,2,1,1,0,1,1,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,3,2,1,2,0,1,2,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,5,2,1,0,6,1,2,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,3,2,1,4,0,1,4,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,3,2,1,0,0,1,0,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,5,2,1,0,0,1,0,HIOS_SUPERVISOR_ACTION_NONE)==0);
    CHECK(call(&r,2,99,1,1,5,1,0,HIOS_SUPERVISOR_ACTION_NONE)==0); CHECK(call(&r,0xffff,1,2,0,3,2,2,HIOS_SUPERVISOR_ACTION_NONE)==0);
    hios_supervisor_request_t bad={99,1,1,0,1,0}; hios_supervisor_response_t out={0};
    CHECK(hios_supervisor_registry_handle(&r,1,&bad,&out)==0); CHECK(out.status==HIOS_SUPERVISOR_STATUS_BAD_MESSAGE); CHECK(out.action==HIOS_SUPERVISOR_ACTION_NONE);
    CHECK(hios_supervisor_registry_handle(0,1,&bad,&out)==-1); CHECK(hios_supervisor_registry_handle(&r,1,0,&out)==-1); CHECK(hios_supervisor_registry_handle(&r,1,&bad,0)==-1);
    printf("HIOS_SUPERVISOR_STATE_TEST_PASS checks=%u\n",checks); return 0;
}
