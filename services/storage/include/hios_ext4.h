/* HIOS bounded ext4 profile probe. SPDX-License-Identifier: MIT. */
#ifndef HIOS_EXT4_H
#define HIOS_EXT4_H

#include <stddef.h>
#include <stdint.h>

#include "hios_block.h"

#define HIOS_EXT4_SUPERBLOCK_BYTES 1024u
#define HIOS_EXT4_SUPERBLOCK_OFFSET 1024u

typedef enum {
    HIOS_EXT4_OK = 0,
    HIOS_EXT4_BAD_ARGUMENT = -1,
    HIOS_EXT4_BLOCK_ERROR = -2,
    HIOS_EXT4_BAD_SUPERBLOCK = -3,
    HIOS_EXT4_UNSUPPORTED = -4,
    HIOS_EXT4_NEEDS_RECOVERY = -5,
    HIOS_EXT4_BAD_GEOMETRY = -6,
    HIOS_EXT4_CORRUPT_METADATA = -7,
    HIOS_EXT4_BUFFER_TOO_SMALL = -8
} hios_ext4_status_t;

/*
 * This is probe metadata, not a mounted or writable filesystem handle.
 * Profile v0 recognises only the strict feature subset documented in
 * docs/components/hios-ext4-profile-probe.md.
 */
typedef struct {
    uint64_t partition_start_lba;
    uint64_t partition_block_count;
    uint64_t filesystem_block_count;
    uint32_t block_size;
    uint32_t inode_count;
    uint32_t free_inode_count;
    uint32_t first_data_block;
    uint32_t blocks_per_group;
    uint32_t inodes_per_group;
    uint32_t inode_size;
    uint32_t group_count;
    uint32_t feature_compat;
    uint32_t feature_incompat;
    uint32_t feature_ro_compat;
    uint8_t uuid[16];
} hios_ext4_probe_result_t;

/*
 * Read and validate the primary ext4 superblock.
 *
 * The block device is read-only by contract. The function performs no
 * writes, journal replay, mount, repair, or feature negotiation beyond the
 * strict profile-v0 allow-list. partition_* values use device logical blocks.
 *
 * Workspace: 1024 bytes for a 512-byte device block, 4096 bytes for a
 * 4096-byte device block. The output is zeroed on every failure.
 */
hios_ext4_status_t hios_ext4_probe(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_probe_result_t *result);

#endif
