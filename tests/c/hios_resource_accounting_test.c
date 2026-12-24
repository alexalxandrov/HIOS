/* Host tests for fixed-size resource accounting. SPDX-License-Identifier: MIT. */
#include "hios_resource_accounting.h"
#include <stdio.h>
#include <limits.h>
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    hios_resource_ledger_t l; hios_resource_word_t q, u, a;
    hios_resource_ledger_init(&l); hios_resource_ledger_init(0);
    CHECK(hios_resource_set_quota(&l,1,HIOS_RESOURCE_TCB,3)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(&l,1,HIOS_RESOURCE_TCB,2)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(&l,1,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(&l,1,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);
    CHECK(hios_resource_release(&l,1,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_release(&l,1,HIOS_RESOURCE_TCB,3)==HIOS_RESOURCE_STATUS_UNDERFLOW);
    CHECK(hios_resource_set_quota(&l,1,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);
    CHECK(hios_resource_query(&l,1,HIOS_RESOURCE_TCB,&q,&u,&a)==HIOS_RESOURCE_STATUS_OK && q==3 && u==2 && a==1);
    CHECK(hios_resource_set_quota(&l,1,HIOS_RESOURCE_FRAMES,512)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(&l,1,HIOS_RESOURCE_FRAMES,512)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(&l,1,HIOS_RESOURCE_FRAMES,1)==HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);
    CHECK(hios_resource_release(&l,1,HIOS_RESOURCE_FRAMES,512)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_set_quota(&l,2,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(&l,2,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_query(&l,2,HIOS_RESOURCE_TCB,&q,&u,&a)==HIOS_RESOURCE_STATUS_OK && q==1 && u==1 && a==0);
    CHECK(hios_resource_reserve(&l,99,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_reserve(&l,1,HIOS_RESOURCE_KIND_COUNT,1)==HIOS_RESOURCE_STATUS_BAD_KIND);
    CHECK(hios_resource_set_quota(&l,1,HIOS_RESOURCE_TCB,ULONG_MAX)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_release(&l,1,HIOS_RESOURCE_TCB,2)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(&l,1,HIOS_RESOURCE_TCB,ULONG_MAX)==HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(&l,1,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_OVERFLOW);
    CHECK(hios_resource_query(&l,1,HIOS_RESOURCE_TCB,0,&u,&a)==HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(hios_resource_reserve(0,1,HIOS_RESOURCE_TCB,1)==HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    printf("HIOS_RESOURCE_ACCOUNTING_TEST_PASS checks=%u\n",checks); return 0;
}
