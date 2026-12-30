#define _POSIX_C_SOURCE 200809L
/* HIOS offline ext4 checker/recovery utility. SPDX-License-Identifier: MIT. */
#include "hios_block.h"
#include "hios_ext4.h"
#include "hios_vfs_recovery_replay.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define OFFLINE_SECTOR_SIZE 512u
#define OFFLINE_FS_BLOCK_SIZE 1024u
#define OFFLINE_PLAN_CAPACITY HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES

typedef struct {
    int fd;
    uint64_t bytes;
    uint64_t block_count;
    uint32_t sector_size;
    uint32_t fs_block_size;
    uint64_t fs_block_count;
} offline_image_t;

static int pread_full(int fd, void *buffer, size_t bytes, uint64_t offset)
{
    uint8_t *out = buffer;
    size_t done = 0u;
    while (done < bytes) {
        if (offset > (uint64_t)INT64_MAX - done) return -1;
        const ssize_t n = pread(fd, out + done, bytes - done,
                                (off_t)(offset + done));
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static int pwrite_full(int fd, const void *buffer, size_t bytes, uint64_t offset)
{
    const uint8_t *in = buffer;
    size_t done = 0u;
    while (done < bytes) {
        if (offset > (uint64_t)INT64_MAX - done) return -1;
        const ssize_t n = pwrite(fd, in + done, bytes - done,
                                 (off_t)(offset + done));
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static int offline_read_blocks(void *context, uint64_t lba, uint32_t count,
                               void *destination, size_t bytes)
{
    offline_image_t *image = context;
    if (image == NULL || destination == NULL || count == 0u ||
        image->sector_size == 0u ||
        bytes != (size_t)count * image->sector_size ||
        lba > image->block_count || count > image->block_count - lba)
        return -1;
    if (lba > UINT64_MAX / image->sector_size) return -1;
    return pread_full(image->fd, destination, bytes,
                      lba * image->sector_size);
}

static int offline_write_fs_block(void *context, uint32_t block,
                                  const void *bytes, size_t block_size)
{
    offline_image_t *image = context;
    if (image == NULL || bytes == NULL ||
        block_size != image->fs_block_size ||
        block >= image->fs_block_count ||
        block > UINT64_MAX / image->fs_block_size)
        return -1;
    return pwrite_full(image->fd, bytes, block_size,
                       (uint64_t)block * image->fs_block_size);
}

static int offline_flush(void *context)
{
    offline_image_t *image = context;
    if (image == NULL) return -1;
    int status;
    do {
        status = fdatasync(image->fd);
    } while (status != 0 && errno == EINTR);
    return status;
}

static uint64_t recovery_volume_id(const uint8_t uuid[16],
                                   uint64_t partition_blocks)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0u; i < 16u; ++i) {
        hash ^= uuid[i];
        hash *= UINT64_C(1099511628211);
    }
    for (size_t i = 0u; i < sizeof(partition_blocks); ++i) {
        hash ^= (uint8_t)(partition_blocks >> (i * 8u));
        hash *= UINT64_C(1099511628211);
    }
    return hash == 0u ? UINT64_C(1) : hash;
}

static int open_image(const char *path, int writable, offline_image_t *image)
{
    struct stat st;
    const int flags = (writable ? O_RDWR : O_RDONLY) | O_CLOEXEC | O_NOFOLLOW;
    const int fd = open(path, flags);
    if (fd < 0) {
        fprintf(stderr, "open %s: %s\n", path, strerror(errno));
        return -1;
    }
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        ((uint64_t)st.st_size % OFFLINE_FS_BLOCK_SIZE) != 0u) {
        fprintf(stderr, "refusing non-regular or unaligned image: %s\n", path);
        (void)close(fd);
        return -1;
    }
    image->fd = fd;
    image->bytes = (uint64_t)st.st_size;
    image->sector_size = OFFLINE_SECTOR_SIZE;
    image->block_count = image->bytes / OFFLINE_SECTOR_SIZE;
    image->fs_block_size = OFFLINE_FS_BLOCK_SIZE;
    image->fs_block_count = image->bytes / OFFLINE_FS_BLOCK_SIZE;
    return 0;
}


#define OFFLINE_NAMESPACE_MAX_ROOT_ENTRIES 256u
#define OFFLINE_MODE_TYPE UINT16_C(0xf000)
#define OFFLINE_MODE_DIRECTORY UINT16_C(0x4000)
#define OFFLINE_MODE_REGULAR UINT16_C(0x8000)

typedef struct {
    uint32_t inode;
    uint16_t references;
    uint16_t mode;
} offline_inode_reference_t;

static int dirent_name_is(const hios_ext4_dirent_t *entry, const char *name)
{
    const size_t length = strlen(name);
    return entry->name_length == length &&
           memcmp(entry->name, name, length) == 0;
}

/*
 * Validate the namespace shape implemented by the bounded HIOS writer:
 * root-level regular files and empty, root-child directories only.
 * Unsupported namespace shapes fail closed rather than being partially
 * interpreted as a clean HIOS volume.
 */

#define OFFLINE_NAMESPACE_MAX_BLOCKS 2048u
#define OFFLINE_PROFILE_MAX_FILE_BLOCKS 4u

typedef struct {
    uint32_t physical_block;
    uint32_t owner_inode;
} offline_block_owner_t;

static int offline_check_inode_blocks(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    const hios_ext4_inode_t *inode,
    void *workspace,
    size_t workspace_bytes,
    offline_block_owner_t *owners,
    uint32_t *owner_count)
{
    if (volume == NULL || inode == NULL || owners == NULL ||
        owner_count == NULL || volume->block_size < 512u ||
        (volume->block_size % 512u) != 0u)
        return -1;

    const uint64_t blocks = inode->size / volume->block_size +
        ((inode->size % volume->block_size) != 0u ? 1u : 0u);
    const uint16_t type = inode->mode & OFFLINE_MODE_TYPE;
    const uint64_t limit = type == OFFLINE_MODE_DIRECTORY ? 1u :
                           OFFLINE_PROFILE_MAX_FILE_BLOCKS;
    if (blocks > limit ||
        blocks * (volume->block_size / 512u) != inode->blocks_512)
        return -1;

    for (uint32_t logical = 0u; logical < (uint32_t)blocks; ++logical) {
        uint32_t physical = 0u;
        int is_hole = 1;
        if (hios_ext4_inode_map_block(
                volume, inode_number, logical, workspace, workspace_bytes,
                &physical, &is_hole) != HIOS_EXT4_OK ||
            is_hole != 0 || physical == 0u ||
            *owner_count >= OFFLINE_NAMESPACE_MAX_BLOCKS)
            return -1;

        for (uint32_t i = 0u; i < *owner_count; ++i) {
            if (owners[i].physical_block == physical) {
                fprintf(stderr,
                        "namespace check: physical block alias block=%u "
                        "owners=%u,%u\n",
                        physical, owners[i].owner_inode, inode_number);
                return -1;
            }
        }
        owners[*owner_count].physical_block = physical;
        owners[*owner_count].owner_inode = inode_number;
        ++*owner_count;
    }
    return 0;
}

static int offline_check_namespace(
    const hios_ext4_volume_t *volume,
    void *workspace,
    size_t workspace_bytes)
{
    hios_ext4_inode_t root;
    if (hios_ext4_inode_read(volume, HIOS_EXT4_ROOT_INODE, workspace,
                             workspace_bytes, &root) != HIOS_EXT4_OK ||
        (root.mode & OFFLINE_MODE_TYPE) != OFFLINE_MODE_DIRECTORY) {
        fprintf(stderr, "namespace check: invalid root inode\n");
        return -1;
    }

    offline_inode_reference_t references[OFFLINE_NAMESPACE_MAX_ROOT_ENTRIES];
    offline_block_owner_t block_owners[OFFLINE_NAMESPACE_MAX_BLOCKS];
    char names[OFFLINE_NAMESPACE_MAX_ROOT_ENTRIES][HIOS_EXT4_MAX_NAME];
    uint16_t name_lengths[OFFLINE_NAMESPACE_MAX_ROOT_ENTRIES];
    memset(references, 0, sizeof(references));
    memset(block_owners, 0, sizeof(block_owners));
    memset(name_lengths, 0, sizeof(name_lengths));

    uint32_t item_count = 0u;
    uint32_t name_count = 0u;
    uint32_t block_owner_count = 0u;
    uint32_t child_directories = 0u;
    uint32_t root_dot = 0u;
    uint32_t root_dotdot = 0u;
    uint64_t cursor = 0u;
    if (root.size != volume->block_size ||
        offline_check_inode_blocks(volume, HIOS_EXT4_ROOT_INODE, &root,
            workspace, workspace_bytes, block_owners,
            &block_owner_count) != 0) {
        fprintf(stderr, "namespace check: root block map/counter mismatch\\n");
        return -1;
    }

    for (;;) {
        hios_ext4_dirent_t entry;
        uint64_t next = cursor;
        const hios_ext4_status_t status = hios_ext4_readdir(
            volume, HIOS_EXT4_ROOT_INODE, cursor, &entry, &next,
            workspace, workspace_bytes);
        if (status == HIOS_EXT4_END_OF_DIRECTORY) break;
        if (status != HIOS_EXT4_OK || next <= cursor ||
            entry.name_length == 0u ||
            entry.name_length > HIOS_EXT4_MAX_NAME) {
            fprintf(stderr, "namespace check: invalid root directory stream\n");
            return -1;
        }
        cursor = next;

        if (dirent_name_is(&entry, ".")) {
            if (entry.inode != HIOS_EXT4_ROOT_INODE || ++root_dot != 1u)
                return -1;
            continue;
        }
        if (dirent_name_is(&entry, "..")) {
            if (entry.inode != HIOS_EXT4_ROOT_INODE || ++root_dotdot != 1u)
                return -1;
            continue;
        }
        if (entry.inode == 0u || name_count >= OFFLINE_NAMESPACE_MAX_ROOT_ENTRIES)
            return -1;

        for (uint32_t i = 0u; i < name_count; ++i) {
            if (name_lengths[i] == entry.name_length &&
                memcmp(names[i], entry.name, entry.name_length) == 0) {
                fprintf(stderr, "namespace check: duplicate root name\n");
                return -1;
            }
        }
        memcpy(names[name_count], entry.name, entry.name_length);
        name_lengths[name_count] = entry.name_length;
        ++name_count;

        hios_ext4_inode_t inode;
        if (hios_ext4_inode_read(volume, entry.inode, workspace,
                                 workspace_bytes, &inode) != HIOS_EXT4_OK)
            return -1;
        const uint16_t type = inode.mode & OFFLINE_MODE_TYPE;
        if (type != OFFLINE_MODE_REGULAR && type != OFFLINE_MODE_DIRECTORY)
            return -1;
        if (entry.file_type != 0u &&
            ((type == OFFLINE_MODE_REGULAR && entry.file_type != 1u) ||
             (type == OFFLINE_MODE_DIRECTORY && entry.file_type != 2u)))
            return -1;

        uint32_t ref_index = 0u;
        while (ref_index < item_count &&
               references[ref_index].inode != entry.inode)
            ++ref_index;
        const int new_inode = ref_index == item_count;
        if (new_inode) {
            references[ref_index].inode = entry.inode;
            references[ref_index].mode = type;
            references[ref_index].references = 0u;
            ++item_count;
            if (offline_check_inode_blocks(volume, entry.inode, &inode,
                    workspace, workspace_bytes, block_owners,
                    &block_owner_count) != 0) {
                fprintf(stderr, "namespace check: inode block map/counter mismatch inode=%u\\n",
                        entry.inode);
                return -1;
            }
        } else if (references[ref_index].mode != type) {
            return -1;
        }
        if (references[ref_index].references == UINT16_MAX) return -1;
        ++references[ref_index].references;

        if (type == OFFLINE_MODE_DIRECTORY) {
            /* Directory hard links and nested directory trees are not in
             * the accepted first writer profile. */
            if (references[ref_index].references != 1u ||
                inode.links_count != 2u)
                return -1;

            uint64_t child_cursor = 0u;
            uint32_t child_dot = 0u;
            uint32_t child_dotdot = 0u;
            for (;;) {
                hios_ext4_dirent_t child;
                uint64_t child_next = child_cursor;
                const hios_ext4_status_t child_status = hios_ext4_readdir(
                    volume, entry.inode, child_cursor, &child, &child_next,
                    workspace, workspace_bytes);
                if (child_status == HIOS_EXT4_END_OF_DIRECTORY) break;
                if (child_status != HIOS_EXT4_OK ||
                    child_next <= child_cursor)
                    return -1;
                child_cursor = child_next;
                if (dirent_name_is(&child, ".")) {
                    if (child.inode != entry.inode || ++child_dot != 1u)
                        return -1;
                } else if (dirent_name_is(&child, "..")) {
                    if (child.inode != HIOS_EXT4_ROOT_INODE ||
                        ++child_dotdot != 1u)
                        return -1;
                } else {
                    fprintf(stderr,
                            "namespace check: nested directory entry unsupported\n");
                    return -1;
                }
            }
            if (child_dot != 1u || child_dotdot != 1u) return -1;
            ++child_directories;
        }
    }

    if (root_dot != 1u || root_dotdot != 1u ||
        root.links_count != (uint16_t)(2u + child_directories)) {
        fprintf(stderr, "namespace check: root dot entries/link count mismatch\n");
        return -1;
    }

    for (uint32_t i = 0u; i < item_count; ++i) {
        if (references[i].mode == OFFLINE_MODE_REGULAR) {
            hios_ext4_inode_t inode;
            if (hios_ext4_inode_read(volume, references[i].inode, workspace,
                                     workspace_bytes, &inode) != HIOS_EXT4_OK ||
                inode.links_count != references[i].references ||
                inode.links_count == 0u) {
                fprintf(stderr,
                        "namespace check: regular-file link count mismatch inode=%u\n",
                        references[i].inode);
                return -1;
            }
        }
    }

    printf("HIOS_EXT4_OFFLINE_NAMESPACE_PASS root_entries=%u "
           "root_directories=%u inode_links=verified namespace_profile=bounded\n",
           name_count, child_directories);
    return 0;
}

static int run_check(offline_image_t *image)
{
    hios_block_device_t device = {
        .context = image,
        .block_count = image->block_count,
        .block_size = image->sector_size,
        .max_transfer_blocks = 16u,
        .read = offline_read_blocks
    };
    uint8_t workspace[4u * HIOS_EXT4_MAX_BLOCK_SIZE];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    hios_ext4_journal_reader_t reader;
    hios_ext4_volume_t volume;
    hios_ext4_audit_result_t audit;
    const hios_ext4_status_t status = hios_ext4_check_clean(
        &device, 0u, image->block_count,
        workspace, sizeof(workspace),
        journal_super, sizeof(journal_super),
        &reader, &volume, &audit);
    if (status != HIOS_EXT4_OK) {
        fprintf(stderr, "ext4 clean-check failed: status=%d\n", (int)status);
        return -1;
    }
    if (offline_check_namespace(&volume, workspace, sizeof(workspace)) != 0)
        return -1;
    printf("HIOS_EXT4_OFFLINE_CHECK_PASS blocks=%" PRIu64
           " block_size=%u groups=%u free_blocks=%" PRIu64
           " free_inodes=%" PRIu64 "\n",
           volume.filesystem_block_count, volume.block_size,
           volume.group_count, audit.free_blocks_count,
           audit.free_inodes_count);
    return 0;
}

static int run_recover(offline_image_t *image)
{
    hios_block_device_t device = {
        .context = image,
        .block_count = image->block_count,
        .block_size = image->sector_size,
        .max_transfer_blocks = 16u,
        .read = offline_read_blocks
    };
    uint8_t reader_workspace[2u * HIOS_EXT4_MAX_BLOCK_SIZE];
    uint8_t scan_workspace[2u * HIOS_EXT4_MAX_BLOCK_SIZE];
    uint8_t io_workspace[HIOS_EXT4_MAX_BLOCK_SIZE];
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    hios_ext4_journal_reader_t reader;
    const hios_ext4_status_t open_status = hios_ext4_journal_reader_open(
        &device, 0u, image->block_count,
        journal_super, sizeof(journal_super),
        reader_workspace, sizeof(reader_workspace), &reader);
    if (open_status != HIOS_EXT4_OK) {
        fprintf(stderr, "journal reader open failed: status=%d\n",
                (int)open_status);
        return -1;
    }

    if (reader.volume.recovery_required == 0u) {
        fprintf(stderr, "image does not require journal recovery; use check\n");
        memset(&reader, 0, sizeof(reader));
        return -1;
    }

    hios_vfs_recovery_store_t store;
    hios_jbd2_plan_entry_t candidate[OFFLINE_PLAN_CAPACITY];
    hios_jbd2_plan_entry_t verified[OFFLINE_PLAN_CAPACITY];
    hios_vfs_recovery_binding_t binding;
    hios_ext4_recovery_snapshot_t summary;
    hios_vfs_recovery_replay_result_t replay_result;
    hios_jbd2_superblock_info_t journal_info;
    uint32_t max_scan_blocks = 0u;
    memset(&store, 0, sizeof(store));
    memset(&binding, 0, sizeof(binding));
    memset(&summary, 0, sizeof(summary));
    memset(&replay_result, 0, sizeof(replay_result));

    if (hios_ext4_journal_reader_read_block(
            &reader, 0u, scan_workspace, reader.volume.block_size) != 0 ||
        hios_jbd2_parse_superblock(
            scan_workspace, reader.volume.block_size, reader.volume.block_size,
            reader.info.file_bytes, reader.info.filesystem_uuid,
            &journal_info) != HIOS_JBD2_OK) {
        fprintf(stderr, "cannot parse the internal JBD2 superblock\n");
        return -1;
    }
    if (journal_info.max_length_blocks <= journal_info.first_log_block) {
        fprintf(stderr, "invalid JBD2 ring geometry\n");
        return -1;
    }
    max_scan_blocks = journal_info.max_length_blocks -
                      journal_info.first_log_block;
    if (max_scan_blocks > HIOS_JBD2_MAX_SCAN_BLOCKS) {
        fprintf(stderr, "JBD2 ring exceeds the supported scan limit\n");
        return -1;
    }

    binding.volume_id = recovery_volume_id(
        reader.volume.uuid, image->block_count);
    binding.partition_start_lba = 0u;
    binding.partition_block_count = image->block_count;
    binding.mount_generation = 1u;
    binding.volume_generation = 1u;

    hios_vfs_recovery_store_status_t store_status =
        hios_vfs_recovery_store_init(&store, sizeof(store));
    if (store_status != HIOS_VFS_RECOVERY_STORE_OK) {
        fprintf(stderr, "recovery store init failed: status=%d\n",
                (int)store_status);
        return -1;
    }

    if (hios_ext4_journal_reader_read_block(
            &reader, 0u, scan_workspace, reader.volume.block_size) != 0) {
        fprintf(stderr, "offline journal superblock read failed\n");
        return -1;
    }
    hios_jbd2_superblock_info_t scan_super;
    const hios_jbd2_status_t scan_parse = hios_jbd2_parse_superblock(
        scan_workspace, reader.volume.block_size, reader.volume.block_size,
        reader.info.file_bytes, reader.info.filesystem_uuid, &scan_super);
    if (scan_parse != HIOS_JBD2_OK) {
        fprintf(stderr, "offline journal superblock parse failed: status=%d\n",
                (int)scan_parse);
        return -1;
    }
    hios_jbd2_scan_request_t scan_request;
    memset(&scan_request, 0, sizeof(scan_request));
    scan_request.superblock = &scan_super;
    scan_request.filesystem_block_count =
        (uint32_t)reader.volume.filesystem_block_count;
    scan_request.max_scan_blocks = max_scan_blocks;
    scan_request.context = &reader;
    scan_request.read_block = hios_ext4_journal_reader_read_block;
    scan_request.validate_data_target =
        hios_ext4_journal_reader_validate_data_target;
    scan_request.workspace = scan_workspace;
    scan_request.workspace_bytes = sizeof(scan_workspace);
    scan_request.plan_entries = candidate;
    scan_request.plan_capacity = OFFLINE_PLAN_CAPACITY;
    hios_jbd2_scan_result_t scan_result;
    const hios_jbd2_status_t scan_status =
        hios_jbd2_scan_log(&scan_request, &scan_result);
    if (scan_status != HIOS_JBD2_OK) {
        fprintf(stderr, "offline journal scan failed: status=%d\n",
                (int)scan_status);
        return -1;
    }
    fprintf(stderr, "offline scan diagnostics: entries=%u committed=%u reached_end=%u incomplete=%u limit=%u\n",
        scan_result.plan_entry_count, scan_result.transactions_committed,
        scan_result.reached_end, scan_result.incomplete_tail,
        scan_result.scan_limit_reached);

    store_status = hios_vfs_recovery_capture_from_reader(
        &store, sizeof(store), &binding, &reader,
        max_scan_blocks,
        scan_workspace, sizeof(scan_workspace),
        candidate, OFFLINE_PLAN_CAPACITY,
        verified, OFFLINE_PLAN_CAPACITY, &summary);
    if (store_status != HIOS_VFS_RECOVERY_STORE_OK) {
        fprintf(stderr, "journal capture failed: status=%d\n",
                (int)store_status);
        return -1;
    }

    hios_ext4_recovery_snapshot_t stored_summary;
    hios_ext4_recovery_snapshot_t fresh_summary;
    memset(&stored_summary, 0, sizeof(stored_summary));
    memset(&fresh_summary, 0, sizeof(fresh_summary));
    store_status = hios_vfs_recovery_store_read_summary(
        &store, sizeof(store), &stored_summary);
    if (store_status != HIOS_VFS_RECOVERY_STORE_OK) {
        fprintf(stderr, "offline stored-summary read failed: status=%d\n",
                (int)store_status);
        return -1;
    }
    for (uint32_t i = 0u; i < stored_summary.entry_count; ++i) {
        store_status = hios_vfs_recovery_store_read_entry(
            &store, sizeof(store), i, &candidate[i]);
        if (store_status != HIOS_VFS_RECOVERY_STORE_OK) return -1;
    }
    const hios_ext4_status_t verify_status =
        hios_ext4_journal_reader_build_recovery_snapshot(
            &reader, max_scan_blocks,
            scan_workspace, sizeof(scan_workspace),
            candidate, stored_summary.entry_count,
            verified, OFFLINE_PLAN_CAPACITY, &fresh_summary);
    fprintf(stderr, "offline replay preflight: verify=%d stored_entries=%u fresh_entries=%u stored_tx=%u fresh_tx=%u stored_scan=%u fresh_scan=%u stored_seq=%u fresh_seq=%u stored_empty=%u fresh_empty=%u\n",
        (int)verify_status, stored_summary.entry_count, fresh_summary.entry_count,
        stored_summary.transactions_committed, fresh_summary.transactions_committed,
        stored_summary.journal_blocks_scanned, fresh_summary.journal_blocks_scanned,
        stored_summary.last_committed_sequence, fresh_summary.last_committed_sequence,
        stored_summary.empty, fresh_summary.empty);

    store_status = hios_vfs_recovery_replay_from_store(
        &store, sizeof(store), &binding, &reader,
        max_scan_blocks,
        scan_workspace, sizeof(scan_workspace),
        candidate, OFFLINE_PLAN_CAPACITY,
        verified, OFFLINE_PLAN_CAPACITY,
        io_workspace, sizeof(io_workspace),
        offline_write_fs_block, offline_flush, image, &replay_result);
    if (store_status != HIOS_VFS_RECOVERY_STORE_OK) {
        fprintf(stderr, "journal replay failed: status=%d\n",
                (int)store_status);
        return -1;
    }

    if (hios_vfs_recovery_store_validate(&store, sizeof(store)) !=
        HIOS_VFS_RECOVERY_STORE_RETIRED) {
        fprintf(stderr, "recovery store was not retired after replay\n");
        return -1;
    }
    memset(&reader, 0, sizeof(reader));
    if (run_check(image) != 0) return -1;

    printf("HIOS_EXT4_OFFLINE_RECOVERY_PASS transactions=%u replayed_blocks=%u"
           " last_sequence=%u recovered_flag_cleared=%u\n",
           replay_result.transactions_replayed,
           replay_result.data_blocks_replayed,
           replay_result.last_committed_sequence,
           replay_result.ext4_recovery_flag_cleared);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3 ||
        (strcmp(argv[1], "check") != 0 &&
         strcmp(argv[1], "recover") != 0)) {
        fprintf(stderr, "usage: %s check|recover REGULAR_FILE_IMAGE\n",
                argc > 0 ? argv[0] : "hios-ext4-offline");
        return 2;
    }

    const int writable = strcmp(argv[1], "recover") == 0;
    offline_image_t image;
    memset(&image, 0, sizeof(image));
    image.fd = -1;
    if (open_image(argv[2], writable, &image) != 0) return 2;

    const int status = writable ? run_recover(&image) : run_check(&image);
    if (close(image.fd) != 0) {
        fprintf(stderr, "close image: %s\n", strerror(errno));
        return 1;
    }
    return status == 0 ? 0 : 1;
}
