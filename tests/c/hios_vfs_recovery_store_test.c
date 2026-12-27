/* HIOS private VFS recovery snapshot store tests. SPDX-License-Identifier: MIT. */
#include "hios_vfs_recovery_store.h"
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(e) do{++checks;if(!(e)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#e);return 1;}}while(0)
int main(void){
 hios_vfs_recovery_store_t s;hios_ext4_recovery_snapshot_t sum,out;
 hios_jbd2_plan_entry_t e[2],got;
 CHECK(sizeof(s)<=4096u);memset(&s,0xa5,sizeof(s));
 CHECK(hios_vfs_recovery_store_init(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(s.generation==1u&&s.state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY);
 CHECK(hios_vfs_recovery_store_read_summary(&s,sizeof(s),&out)==HIOS_VFS_RECOVERY_STORE_EMPTY);
 memset(&sum,0,sizeof(sum));sum.magic=HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC;
 sum.version=HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION;sum.entry_count=2u;
 sum.transactions_committed=2u;sum.journal_blocks_scanned=9u;sum.last_committed_sequence=12u;
 sum.filesystem_uuid[0]=0x11u;sum.journal_uuid[15]=0x22u;memset(e,0,sizeof(e));
 e[0].sequence=11u;e[0].target_block=40u;e[0].journal_block=3u;
 e[0].tag_flags=8u;e[0].kind=HIOS_JBD2_PLAN_DATA;
 e[0].disposition=HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
 e[1].sequence=12u;e[1].target_block=41u;e[1].journal_block=5u;
 e[1].kind=HIOS_JBD2_PLAN_REVOKE;e[1].disposition=HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&sum,e,2u)==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(s.state==HIOS_VFS_RECOVERY_STORE_STATE_READY);
 e[0].target_block=999u;sum.filesystem_uuid[0]=0xffu;
 CHECK(hios_vfs_recovery_store_read_summary(&s,sizeof(s),&out)==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(out.entry_count==2u&&out.last_committed_sequence==12u);
 CHECK(out.filesystem_uuid[0]==0x11u&&out.journal_uuid[15]==0x22u);
 CHECK(hios_vfs_recovery_store_read_entry(&s,sizeof(s),0u,&got)==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(got.target_block==40u&&got.kind==HIOS_JBD2_PLAN_DATA);
 CHECK(hios_vfs_recovery_store_read_entry(&s,sizeof(s),1u,&got)==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(got.target_block==41u&&got.kind==HIOS_JBD2_PLAN_REVOKE);
 CHECK(hios_vfs_recovery_store_read_entry(&s,sizeof(s),2u,&got)==HIOS_VFS_RECOVERY_STORE_OUT_OF_RANGE);
 CHECK(hios_vfs_recovery_store_clear(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(s.generation==2u&&s.state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY);
 CHECK(s.summary.magic==0u&&s.entries[0].kind==0u&&s.entries[1].kind==0u);
 /* Duplicate same-kind operations at one target/TID are rejected. */
 e[0].target_block=50u;e[0].sequence=20u;e[1].target_block=50u;e[1].sequence=20u;
 e[1].kind=HIOS_JBD2_PLAN_DATA;sum.filesystem_uuid[0]=0x11u;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&sum,e,2u)==HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT);
 CHECK(s.state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY);
 /* DATA and REVOKE for the same target/TID are a valid JBD2 pair. */
 e[1].kind=HIOS_JBD2_PLAN_REVOKE;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&sum,e,2u)==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(hios_vfs_recovery_store_clear(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_OK);
 sum.entry_count=HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES+1u;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&sum,e,HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES+1u)==HIOS_VFS_RECOVERY_STORE_CAPACITY);
 CHECK(s.state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY);
 printf("HIOS_VFS_RECOVERY_STORE_TEST_PASS checks=%u bytes=%lu capacity=%u\n",
        checks,(unsigned long)sizeof(s),(unsigned)HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES);
 return 0;
}
