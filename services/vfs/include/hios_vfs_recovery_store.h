/* HIOS private VFS recovery snapshot store. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RECOVERY_STORE_H
#define HIOS_VFS_RECOVERY_STORE_H
#include <stddef.h>
#include <stdint.h>
#include "hios_ext4.h"
#define HIOS_VFS_RECOVERY_STORE_MAGIC UINT32_C(0x48565253)
#define HIOS_VFS_RECOVERY_STORE_VERSION UINT32_C(4)
#define HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES 192u
typedef enum {
 HIOS_VFS_RECOVERY_STORE_OK=0,
 HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT=-1,
 HIOS_VFS_RECOVERY_STORE_BAD_STATE=-2,
 HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT=-3,
 HIOS_VFS_RECOVERY_STORE_CAPACITY=-4,
 HIOS_VFS_RECOVERY_STORE_EMPTY=-5,
 HIOS_VFS_RECOVERY_STORE_OUT_OF_RANGE=-6,
 HIOS_VFS_RECOVERY_STORE_RETIRED=-7,
 HIOS_VFS_RECOVERY_STORE_INTEGRITY_ERROR=-8,
 HIOS_VFS_RECOVERY_STORE_INVALID_BINDING=-9,
 HIOS_VFS_RECOVERY_STORE_PROVENANCE_MISMATCH=-10,
 HIOS_VFS_RECOVERY_STORE_SCAN_ERROR=-11,
 HIOS_VFS_RECOVERY_STORE_NEEDS_RECOVERY=-12,
 HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR=-13
} hios_vfs_recovery_store_status_t;
typedef enum {
 HIOS_VFS_RECOVERY_STORE_STATE_EMPTY=0,
 HIOS_VFS_RECOVERY_STORE_STATE_SEALED=1,
 HIOS_VFS_RECOVERY_STORE_STATE_RETIRED=2
} hios_vfs_recovery_store_state_t;

typedef struct {
 uint64_t volume_id;
 uint64_t partition_start_lba;
 uint64_t partition_block_count;
 uint64_t mount_generation;
 uint32_t volume_generation;
 uint32_t reserved;
} hios_vfs_recovery_binding_t;
/*
 * One-generation snapshot in a VFS-service-private frame. Commit copies and
 * seals the complete payload and binds it to one partition and service generation.
 * CRC32C detects accidental mutation, not forgery.
 * Authority derives from private-frame isolation and trusted VFS code.
 * Lifecycle: EMPTY -> SEALED -> RETIRED. A retired instance cannot be reused.
 */
typedef struct {
 uint32_t magic, version, generation, state;
 hios_vfs_recovery_binding_t binding;
 uint32_t seal_crc32c;
 hios_ext4_recovery_snapshot_t summary;
 hios_jbd2_plan_entry_t entries[HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES];
} hios_vfs_recovery_store_t;
_Static_assert(sizeof(hios_vfs_recovery_store_t)<=4096u,
 "recovery snapshot store must fit one private 4 KiB frame");
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_init(
 hios_vfs_recovery_store_t *store,size_t store_bytes);
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_commit(
 hios_vfs_recovery_store_t *store,size_t store_bytes,
 const hios_vfs_recovery_binding_t *binding,
 const hios_ext4_recovery_snapshot_t *summary,
 const hios_jbd2_plan_entry_t *entries,uint32_t entry_count);
/* Validate lifecycle and, for SEALED, schema plus the complete CRC32C seal. */
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_validate(
 const hios_vfs_recovery_store_t *store,size_t store_bytes);
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_read_binding(
 const hios_vfs_recovery_store_t *store,size_t store_bytes,
 hios_vfs_recovery_binding_t *binding_out);
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_match_binding(
 const hios_vfs_recovery_store_t *store,size_t store_bytes,
 const hios_vfs_recovery_binding_t *expected_binding);
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_read_summary(
 const hios_vfs_recovery_store_t *store,size_t store_bytes,
 hios_ext4_recovery_snapshot_t *summary_out);
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_read_entry(
 const hios_vfs_recovery_store_t *store,size_t store_bytes,
 uint32_t index,hios_jbd2_plan_entry_t *entry_out);
/* Scrub an EMPTY/SEALED payload and permanently retire the current generation. */
hios_vfs_recovery_store_status_t hios_vfs_recovery_store_clear(
 hios_vfs_recovery_store_t *store,size_t store_bytes);
#endif
