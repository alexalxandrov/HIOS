/* HIOS private VFS recovery snapshot store tests. SPDX-License-Identifier: MIT. */
#include "hios_vfs_recovery_store.h"
#include "hios_vfs_recovery_capture.h"
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(e) do { ++checks; if (!(e)) { \
 fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#e); return 1; \
} } while (0)
static int test_capture_alias_rejection_is_non_mutating(void)
{
 hios_vfs_recovery_store_t store;
 hios_vfs_recovery_binding_t binding;
 hios_ext4_journal_reader_t reader;
 hios_jbd2_plan_entry_t candidate[1],verified[1];
 hios_ext4_recovery_snapshot_t summary;
 uint8_t scan_workspace[4096];
 uint8_t before[sizeof(store)];
 memset(&store,0xa5,sizeof(store));
 memcpy(before,&store,sizeof(store));
 memset(&binding,0,sizeof(binding)); /* invalid binding fails early */
 memset(&reader,0,sizeof(reader));
 memset(verified,0x5a,sizeof(verified));
 memset(&summary,0x6b,sizeof(summary));
 CHECK(hios_vfs_recovery_capture_from_reader(
     &store,sizeof(store),&binding,&reader,1u,scan_workspace,
     sizeof(scan_workspace),(hios_jbd2_plan_entry_t *)(void *)&store,1u,
     verified,1u,&summary)==HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT);
 CHECK(memcmp(&store,before,sizeof(store))==0);
 CHECK(((const uint8_t *)verified)[0]==0x5au);
 CHECK(((const uint8_t *)&summary)[0]==0x6bu);

 /* The store must not double as the reader's private scratch workspace. */
 memset(&store,0,sizeof(store));
 CHECK(hios_vfs_recovery_store_init(&store,sizeof(store))==
       HIOS_VFS_RECOVERY_STORE_OK);
 memset(&binding,0,sizeof(binding));
 binding.volume_id=1u;
 binding.partition_block_count=64u;
 binding.mount_generation=1u;
 binding.volume_generation=1u;
 memset(&reader,0,sizeof(reader));
 hios_block_device_t device;
 memset(&device,0,sizeof(device));
 reader.magic=UINT32_C(0x484a5231);
 reader.workspace=&store;
 reader.workspace_bytes=sizeof(store);
 reader.volume.magic=UINT32_C(0x48344556);
 reader.volume.device=&device;
 reader.volume.block_size=1024u;
 reader.volume.filesystem_block_count=64u;
 reader.volume.partition_block_count=64u;
 reader.volume.partition_start_lba=0u;
 binding.partition_start_lba=0u;
 memset(verified,0,sizeof(verified));
 memset(&summary,0,sizeof(summary));
 CHECK(hios_vfs_recovery_capture_from_reader(
     &store,sizeof(store),&binding,&reader,1u,scan_workspace,
     sizeof(scan_workspace),candidate,1u,verified,1u,&summary)==
     HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT);
 CHECK(hios_vfs_recovery_store_validate(&store,sizeof(store))==
       HIOS_VFS_RECOVERY_STORE_EMPTY);
 return 0;
}

int main(void)
{
 hios_vfs_recovery_store_t s,saved,fresh;
 hios_ext4_recovery_snapshot_t sum,out;
 hios_vfs_recovery_binding_t binding,binding_out,invalid_binding,expected_binding;
 hios_jbd2_plan_entry_t e[2],got;
 CHECK(sizeof(s)<=4096u);
 memset(&s,0xa5,sizeof(s));
 CHECK(hios_vfs_recovery_store_init(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(hios_vfs_recovery_store_init(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_BAD_STATE);
 CHECK(s.generation==1u&&s.state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY);
 CHECK(hios_vfs_recovery_store_validate(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_EMPTY);
 CHECK(hios_vfs_recovery_store_read_summary(&s,sizeof(s),&out)==HIOS_VFS_RECOVERY_STORE_EMPTY);
 memset(&sum,0,sizeof(sum));
 sum.magic=HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC;
 sum.version=HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION;
 memset(&binding,0,sizeof(binding));
 binding.volume_id=UINT64_C(0x1005);
 binding.partition_start_lba=2048u;
 binding.partition_block_count=96u;
 binding.mount_generation=7u;
 binding.volume_generation=1u;
 sum.entry_count=2u;sum.transactions_committed=2u;
 sum.journal_blocks_scanned=9u;sum.last_committed_sequence=12u;
 sum.filesystem_uuid[0]=0x11u;sum.journal_uuid[15]=0x22u;
 memset(e,0,sizeof(e));
 e[0].sequence=11u;e[0].target_block=40u;e[0].journal_block=3u;
 e[0].tag_flags=8u;e[0].kind=HIOS_JBD2_PLAN_DATA;
 e[0].disposition=HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
 e[1].sequence=12u;e[1].target_block=41u;e[1].journal_block=5u;
 e[1].kind=HIOS_JBD2_PLAN_REVOKE;
 e[1].disposition=HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
 /* Duplicate same-kind operations with one target/TID are rejected. */
 e[1].target_block=e[0].target_block;e[1].sequence=e[0].sequence;
 e[1].kind=HIOS_JBD2_PLAN_DATA;
 invalid_binding=binding;invalid_binding.volume_id=0u;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&invalid_binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_INVALID_BINDING);
 invalid_binding=binding;invalid_binding.reserved=1u;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&invalid_binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_INVALID_BINDING);
 invalid_binding=binding;invalid_binding.volume_generation=0u;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&invalid_binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_INVALID_BINDING);
 invalid_binding=binding;invalid_binding.mount_generation=0u;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&invalid_binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_INVALID_BINDING);
 invalid_binding=binding;
 invalid_binding.partition_start_lba=UINT64_MAX-10u;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&invalid_binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_INVALID_BINDING);
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT);
 CHECK(s.state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY);
 /* DATA plus REVOKE for one target/TID remains a valid JBD2 pair. */
 e[1].kind=HIOS_JBD2_PLAN_REVOKE;
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(s.state==HIOS_VFS_RECOVERY_STORE_STATE_SEALED);
 CHECK(hios_vfs_recovery_store_validate(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(hios_vfs_recovery_store_read_binding(&s,sizeof(s),&binding_out)==
       HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(binding_out.volume_id==UINT64_C(0x1005));
 CHECK(binding_out.volume_generation==1u);
 CHECK(binding_out.partition_start_lba==2048u&&
       binding_out.partition_block_count==96u&&binding_out.mount_generation==7u);
 expected_binding=binding_out;
 CHECK(hios_vfs_recovery_store_match_binding(&s,sizeof(s),&expected_binding)==
       HIOS_VFS_RECOVERY_STORE_OK);
 expected_binding.mount_generation++;
 CHECK(hios_vfs_recovery_store_match_binding(&s,sizeof(s),&expected_binding)==
       HIOS_VFS_RECOVERY_STORE_PROVENANCE_MISMATCH);
 expected_binding=binding_out;expected_binding.volume_id++;
 CHECK(hios_vfs_recovery_store_match_binding(&s,sizeof(s),&expected_binding)==
       HIOS_VFS_RECOVERY_STORE_PROVENANCE_MISMATCH);
 expected_binding=binding_out;expected_binding.volume_generation++;
 CHECK(hios_vfs_recovery_store_match_binding(&s,sizeof(s),&expected_binding)==
       HIOS_VFS_RECOVERY_STORE_PROVENANCE_MISMATCH);
 expected_binding=binding_out;expected_binding.partition_start_lba++;
 CHECK(hios_vfs_recovery_store_match_binding(&s,sizeof(s),&expected_binding)==
       HIOS_VFS_RECOVERY_STORE_PROVENANCE_MISMATCH);
 expected_binding=binding_out;expected_binding.partition_block_count--;
 CHECK(hios_vfs_recovery_store_match_binding(&s,sizeof(s),&expected_binding)==
       HIOS_VFS_RECOVERY_STORE_PROVENANCE_MISMATCH);
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_BAD_STATE);
 CHECK(hios_vfs_recovery_store_init(&s,sizeof(s))==
       HIOS_VFS_RECOVERY_STORE_BAD_STATE);
 /* Caller mutation cannot modify the sealed copy. */
 e[0].target_block=999u;sum.filesystem_uuid[0]=0xffu;
 binding.volume_id=UINT64_C(0x9999);
 binding.partition_start_lba=99u;
 CHECK(hios_vfs_recovery_store_read_summary(&s,sizeof(s),&out)==
       HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(out.entry_count==2u&&out.last_committed_sequence==12u);
 CHECK(out.filesystem_uuid[0]==0x11u&&out.journal_uuid[15]==0x22u);
 CHECK(hios_vfs_recovery_store_read_binding(&s,sizeof(s),&binding_out)==
       HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(binding_out.volume_id==UINT64_C(0x1005)&&
       binding_out.partition_start_lba==2048u&&binding_out.mount_generation==7u);
 CHECK(hios_vfs_recovery_store_read_binding(&s,sizeof(s),&binding_out)==
       HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(binding_out.partition_start_lba==2048u&&binding_out.mount_generation==7u);
 CHECK(hios_vfs_recovery_store_read_entry(&s,sizeof(s),0u,&got)==
       HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(got.target_block==40u&&got.kind==HIOS_JBD2_PLAN_DATA);
 CHECK(hios_vfs_recovery_store_read_entry(&s,sizeof(s),1u,&got)==
       HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(got.target_block==40u&&got.kind==HIOS_JBD2_PLAN_REVOKE);
 CHECK(hios_vfs_recovery_store_read_entry(&s,sizeof(s),2u,&got)==
       HIOS_VFS_RECOVERY_STORE_OUT_OF_RANGE);
 /* Summary and entry corruption is detected before read-out. */
 memcpy(&saved,&s,sizeof(s));
 s.binding.volume_id^=1u;
 CHECK(hios_vfs_recovery_store_validate(&s,sizeof(s))==
       HIOS_VFS_RECOVERY_STORE_INTEGRITY_ERROR);
 CHECK(hios_vfs_recovery_store_read_binding(&s,sizeof(s),&binding_out)==
       HIOS_VFS_RECOVERY_STORE_INTEGRITY_ERROR);
 memcpy(&s,&saved,sizeof(s));
 s.summary.transactions_committed^=1u;
 CHECK(hios_vfs_recovery_store_validate(&s,sizeof(s))==
       HIOS_VFS_RECOVERY_STORE_INTEGRITY_ERROR);
 CHECK(hios_vfs_recovery_store_read_summary(&s,sizeof(s),&out)==
       HIOS_VFS_RECOVERY_STORE_INTEGRITY_ERROR);
 memcpy(&s,&saved,sizeof(s));
 s.entries[0].target_block^=1u;
 CHECK(hios_vfs_recovery_store_validate(&s,sizeof(s))==
       HIOS_VFS_RECOVERY_STORE_INTEGRITY_ERROR);
 CHECK(hios_vfs_recovery_store_read_entry(&s,sizeof(s),0u,&got)==
       HIOS_VFS_RECOVERY_STORE_INTEGRITY_ERROR);
 memcpy(&s,&saved,sizeof(s));
 CHECK(hios_vfs_recovery_store_validate(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_OK);
 /* Clear scrubs the payload and permanently retires this generation. */
 CHECK(hios_vfs_recovery_store_clear(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_OK);
 CHECK(s.generation==2u&&s.state==HIOS_VFS_RECOVERY_STORE_STATE_RETIRED);
 CHECK(s.seal_crc32c==0u&&s.summary.magic==0u);
 for(size_t i=0;i<sizeof(s.binding);i++)CHECK(((const uint8_t *)&s.binding)[i]==0u);
 for(size_t i=0;i<sizeof(s.summary);i++)CHECK(((const uint8_t *)&s.summary)[i]==0u);
 for(size_t i=0;i<sizeof(s.entries);i++)CHECK(((const uint8_t *)s.entries)[i]==0u);
 CHECK(hios_vfs_recovery_store_validate(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_RETIRED);
 CHECK(hios_vfs_recovery_store_read_summary(&s,sizeof(s),&out)==
       HIOS_VFS_RECOVERY_STORE_RETIRED);
 CHECK(hios_vfs_recovery_store_commit(&s,sizeof(s),&binding,&sum,e,2u)==
       HIOS_VFS_RECOVERY_STORE_RETIRED);
 CHECK(hios_vfs_recovery_store_clear(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_RETIRED);
 CHECK(hios_vfs_recovery_store_init(&s,sizeof(s))==HIOS_VFS_RECOVERY_STORE_RETIRED);
 /* Entries cannot be sealed unless a committed prefix is recorded. */
 memset(&fresh,0xa5,sizeof(fresh));
 CHECK(hios_vfs_recovery_store_init(&fresh,sizeof(fresh))==HIOS_VFS_RECOVERY_STORE_OK);
 memset(e,0,sizeof(e));e[0].sequence=4u;e[0].target_block=9u;
 e[0].kind=HIOS_JBD2_PLAN_DATA;
 e[0].disposition=HIOS_JBD2_PLAN_DISPOSITION_ACTIVE;
 sum.transactions_committed=0u;sum.entry_count=1u;sum.empty=0u;
 CHECK(hios_vfs_recovery_store_commit(&fresh,sizeof(fresh),&binding,&sum,e,1u)==
       HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT);
 CHECK(fresh.state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY);
 sum.entry_count=HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES+1u;
 CHECK(hios_vfs_recovery_store_commit(&fresh,sizeof(fresh),&binding,&sum,e,
       HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES+1u)==HIOS_VFS_RECOVERY_STORE_CAPACITY);
 CHECK(fresh.state==HIOS_VFS_RECOVERY_STORE_STATE_EMPTY);
 CHECK(test_capture_alias_rejection_is_non_mutating()==0);
 printf("HIOS_VFS_RECOVERY_STORE_TEST_PASS checks=%u bytes=%lu capacity=%u\n",
        checks,(unsigned long)sizeof(s),
        (unsigned)HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES);
 return 0;
}
