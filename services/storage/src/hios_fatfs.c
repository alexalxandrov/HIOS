/* HIOS GPT-to-FatFs read-only mount and file API. SPDX-License-Identifier: MIT. */
#include "hios_fatfs_internal.h"

#include <limits.h>
#include <string.h>

#include "diskio.h"

hios_fatfs_volume_t *hios_fatfs_active_volume;

static int ranges_overlap(const void *a_ptr, size_t a_bytes,
                          const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr, b = (uintptr_t)b_ptr;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static hios_fatfs_status_t map_result(FRESULT result)
{
    switch (result) {
    case FR_OK: return HIOS_FATFS_OK;
    case FR_NO_FILE:
    case FR_NO_PATH: return HIOS_FATFS_NOT_FOUND;
    case FR_INVALID_NAME: return HIOS_FATFS_BAD_PATH;
    case FR_NO_FILESYSTEM: return HIOS_FATFS_NO_FILESYSTEM;
    case FR_NOT_READY: return HIOS_FATFS_NOT_MOUNTED;
    case FR_DISK_ERR: return HIOS_FATFS_IO_ERROR;
    case FR_INT_ERR: return HIOS_FATFS_CORRUPT;
    case FR_NOT_ENOUGH_CORE: return HIOS_FATFS_BUFFER_TOO_SMALL;
    case FR_INVALID_OBJECT: return HIOS_FATFS_NOT_MOUNTED;
    case FR_WRITE_PROTECTED:
    case FR_DENIED: return HIOS_FATFS_READ_ONLY;
    default: return HIOS_FATFS_UNSUPPORTED;
    }
}

/* Strict absolute path policy. The first integration uses FAT short names. */
static hios_fatfs_status_t make_fat_path(const char *path, size_t length,
                                         char output[HIOS_FATFS_MAX_PATH_BYTES + 3u],
                                         int allow_root)
{
    if (path == NULL || output == NULL) return HIOS_FATFS_BAD_ARGUMENT;
    if (length == 0u || path[0] != '/' ||
        length > HIOS_FATFS_MAX_PATH_BYTES)
        return HIOS_FATFS_BAD_PATH;
    if (!allow_root && length == 1u) return HIOS_FATFS_BAD_PATH;

    size_t component_start = 1u;
    for (size_t i = 0u; i < length; ++i) {
        const unsigned char c = (unsigned char)path[i];
        if (c == 0u || c == '\\' || c == ':' || c < 0x20u)
            return HIOS_FATFS_BAD_PATH;
        if (c == '/') {
            if (i == 0u) {
                component_start = 1u;
                continue;
            }
            if (i == component_start)
                return HIOS_FATFS_BAD_PATH;
            const size_t component_length = i - component_start;
            if ((component_length == 1u && path[component_start] == '.') ||
                (component_length == 2u && path[component_start] == '.' &&
                 path[component_start + 1u] == '.'))
                return HIOS_FATFS_BAD_PATH;
            if (component_length > FF_SFN_BUF) return HIOS_FATFS_BAD_PATH;
            component_start = i + 1u;
        }
    }
    if (component_start < length) {
        const size_t component_length = length - component_start;
        if ((component_length == 1u && path[component_start] == '.') ||
            (component_length == 2u && path[component_start] == '.' &&
             path[component_start + 1u] == '.'))
            return HIOS_FATFS_BAD_PATH;
        if (component_length > FF_SFN_BUF) return HIOS_FATFS_BAD_PATH;
    } else if (!allow_root) {
        return HIOS_FATFS_BAD_PATH;
    }
    output[0] = '0';
    output[1] = ':';
    memcpy(output + 2u, path, length);
    output[length + 2u] = '\0';
    return HIOS_FATFS_OK;
}

int hios_fatfs_is_mounted(const hios_fatfs_volume_t *volume)
{
    return volume != NULL && volume->mounted != 0u &&
           hios_fatfs_active_volume == volume;
}

hios_fatfs_status_t hios_fatfs_mount_gpt(
    hios_fatfs_volume_t *volume, const hios_block_device_t *device,
    uint32_t partition_ordinal, void *workspace, size_t workspace_bytes)
{
    if (volume == NULL || device == NULL || workspace == NULL)
        return HIOS_FATFS_BAD_ARGUMENT;
    if (hios_fatfs_active_volume != NULL) return HIOS_FATFS_BUSY;
    if (workspace_bytes < HIOS_FATFS_GPT_WORKSPACE_BYTES)
        return HIOS_FATFS_BUFFER_TOO_SMALL;
    if (ranges_overlap(volume, sizeof(*volume), workspace, workspace_bytes) ||
        ranges_overlap(volume, sizeof(*volume), device, sizeof(*device)) ||
        ranges_overlap(workspace, workspace_bytes, device, sizeof(*device)))
        return HIOS_FATFS_BAD_ARGUMENT;
    if (hios_block_device_validate(device) != HIOS_BLOCK_OK)
        return HIOS_FATFS_BAD_ARGUMENT;
    if (device->block_size != 512u && device->block_size != 4096u)
        return HIOS_FATFS_UNSUPPORTED;

    hios_gpt_info_t info;
    if (hios_gpt_validate(device, workspace, workspace_bytes, &info) != HIOS_GPT_OK)
        return HIOS_FATFS_GPT_ERROR;
    hios_gpt_partition_t partition;
    if (hios_gpt_get_partition(device, workspace, workspace_bytes,
                               partition_ordinal, &partition) != HIOS_GPT_OK)
        return HIOS_FATFS_GPT_ERROR;
    if (partition.first_lba > partition.last_lba ||
        partition.last_lba >= device->block_count)
        return HIOS_FATFS_GPT_ERROR;

    memset(volume, 0, sizeof(*volume));
    volume->device = *device;
    volume->first_lba = partition.first_lba;
    volume->partition_blocks = partition.last_lba - partition.first_lba + 1u;
    volume->generation = 1u;
    volume->mounted = 1u;
    hios_fatfs_active_volume = volume;

    const FRESULT result = f_mount(&volume->fs, "0:", 1u);
    if (result != FR_OK) {
        (void)f_mount(NULL, "0:", 0u);
        hios_fatfs_active_volume = NULL;
        volume->mounted = 0u;
        return map_result(result);
    }
    return HIOS_FATFS_OK;
}

hios_fatfs_status_t hios_fatfs_unmount(hios_fatfs_volume_t *volume)
{
    if (!hios_fatfs_is_mounted(volume)) return HIOS_FATFS_NOT_MOUNTED;
    const FRESULT result = f_mount(NULL, "0:", 0u);
    hios_fatfs_active_volume = NULL;
    volume->mounted = 0u;
    ++volume->generation;
    return map_result(result);
}

hios_fatfs_status_t hios_fatfs_stat(
    hios_fatfs_volume_t *volume, const char *path, size_t path_length,
    hios_fatfs_stat_t *result)
{
    if (!hios_fatfs_is_mounted(volume)) return HIOS_FATFS_NOT_MOUNTED;
    if (result == NULL ||
        ranges_overlap(result, sizeof(*result), volume, sizeof(*volume)))
        return HIOS_FATFS_BAD_ARGUMENT;
    char fat_path[HIOS_FATFS_MAX_PATH_BYTES + 3u];
    hios_fatfs_status_t status = make_fat_path(path, path_length, fat_path, 1);
    if (status != HIOS_FATFS_OK) return status;
    if (path_length == 1u && path[0] == '/') {
        DIR root_directory;
        memset(&root_directory, 0, sizeof(root_directory));
        FRESULT fr = f_opendir(&root_directory, fat_path);
        if (fr != FR_OK) return map_result(fr);
        fr = f_closedir(&root_directory);
        if (fr != FR_OK) return map_result(fr);
        result->size = 0u;
        result->attributes = AM_DIR;
        result->date = 0u;
        result->time = 0u;
        return HIOS_FATFS_OK;
    }
    FILINFO info;
    memset(&info, 0, sizeof(info));
    const FRESULT fr = f_stat(fat_path, &info);
    if (fr != FR_OK) return map_result(fr);
    result->size = (uint32_t)info.fsize;
    result->attributes = info.fattrib;
    result->date = info.fdate;
    result->time = info.ftime;
    return HIOS_FATFS_OK;
}

hios_fatfs_status_t hios_fatfs_read_file(
    hios_fatfs_volume_t *volume, const char *path, size_t path_length,
    uint64_t offset, void *destination, size_t length, size_t *bytes_read)
{
    if (!hios_fatfs_is_mounted(volume)) return HIOS_FATFS_NOT_MOUNTED;
    if (bytes_read == NULL || (destination == NULL && length != 0u))
        return HIOS_FATFS_BAD_ARGUMENT;
    if (ranges_overlap(bytes_read, sizeof(*bytes_read), volume, sizeof(*volume)) ||
        ranges_overlap(destination, length, volume, sizeof(*volume)) ||
        ranges_overlap(bytes_read, sizeof(*bytes_read), destination, length) ||
        ranges_overlap(bytes_read, sizeof(*bytes_read), path, path_length) ||
        ranges_overlap(destination, length, path, path_length))
        return HIOS_FATFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    if (length == 0u) return HIOS_FATFS_OK;
    if (offset > UINT32_MAX) return HIOS_FATFS_UNSUPPORTED;
    char fat_path[HIOS_FATFS_MAX_PATH_BYTES + 3u];
    hios_fatfs_status_t status = make_fat_path(path, path_length, fat_path, 0);
    if (status != HIOS_FATFS_OK) return status;

    FIL file;
    memset(&file, 0, sizeof(file));
    FRESULT fr = f_open(&file, fat_path, FA_READ);
    if (fr != FR_OK) return map_result(fr);
    fr = f_lseek(&file, (FSIZE_t)offset);
    if (fr == FR_OK) {
        size_t total = 0u;
        while (total < length && total < UINT32_MAX) {
            size_t remaining = length - total;
            if (remaining > UINT_MAX) remaining = UINT_MAX;
            UINT transferred = 0u;
            fr = f_read(&file, (BYTE *)destination + total,
                        (UINT)remaining, &transferred);
            total += transferred;
            if (fr != FR_OK || transferred < remaining) break;
        }
        *bytes_read = total;
    }
    const FRESULT close_result = f_close(&file);
    if (fr != FR_OK) return map_result(fr);
    if (close_result != FR_OK) return map_result(close_result);
    return HIOS_FATFS_OK;
}

hios_fatfs_status_t hios_fatfs_dir_open(
    hios_fatfs_volume_t *volume, const char *path, size_t path_length,
    hios_fatfs_dir_t *directory)
{
    if (!hios_fatfs_is_mounted(volume)) return HIOS_FATFS_NOT_MOUNTED;
    if (directory == NULL ||
        ranges_overlap(directory, sizeof(*directory), volume, sizeof(*volume)))
        return HIOS_FATFS_BAD_ARGUMENT;
    char fat_path[HIOS_FATFS_MAX_PATH_BYTES + 3u];
    hios_fatfs_status_t status = make_fat_path(path, path_length, fat_path, 1);
    if (status != HIOS_FATFS_OK) return status;
    memset(directory, 0, sizeof(*directory));
    const FRESULT fr = f_opendir(&directory->handle, fat_path);
    if (fr != FR_OK) return map_result(fr);
    directory->volume = volume;
    directory->generation = volume->generation;
    directory->open = 1u;
    return HIOS_FATFS_OK;
}

hios_fatfs_status_t hios_fatfs_dir_next(
    hios_fatfs_dir_t *directory, hios_fatfs_dirent_t *entry,
    int *has_entry)
{
    if (directory == NULL || entry == NULL || has_entry == NULL)
        return HIOS_FATFS_BAD_ARGUMENT;
    if (hios_fatfs_active_volume != NULL &&
        ranges_overlap(directory, sizeof(*directory),
                       hios_fatfs_active_volume, sizeof(*hios_fatfs_active_volume)))
        return HIOS_FATFS_BAD_ARGUMENT;
    if (ranges_overlap(entry, sizeof(*entry), directory, sizeof(*directory)) ||
        ranges_overlap(has_entry, sizeof(*has_entry), directory, sizeof(*directory)) ||
        ranges_overlap(entry, sizeof(*entry), has_entry, sizeof(*has_entry)))
        return HIOS_FATFS_BAD_ARGUMENT;
    if (directory->open == 0u || directory->volume == NULL ||
        !hios_fatfs_is_mounted(directory->volume) ||
        directory->generation != directory->volume->generation)
        return HIOS_FATFS_NOT_MOUNTED;
    if (ranges_overlap(entry, sizeof(*entry), directory->volume, sizeof(*directory->volume)) ||
        ranges_overlap(has_entry, sizeof(*has_entry), directory->volume, sizeof(*directory->volume)))
        return HIOS_FATFS_BAD_ARGUMENT;
    memset(&directory->info, 0, sizeof(directory->info));
    const FRESULT fr = f_readdir(&directory->handle, &directory->info);
    if (fr != FR_OK) return map_result(fr);
    *has_entry = directory->info.fname[0] != '\0';
    if (!*has_entry) {
        memset(entry, 0, sizeof(*entry));
        return HIOS_FATFS_OK;
    }
    size_t length = 0u;
    while (length < FF_SFN_BUF &&
           directory->info.fname[length] != '\0') ++length;
    if (length >= HIOS_FATFS_NAME_BYTES) return HIOS_FATFS_CORRUPT;
    memcpy(entry->name, directory->info.fname, length);
    entry->name[length] = '\0';
    entry->size = (uint32_t)directory->info.fsize;
    entry->attributes = directory->info.fattrib;
    entry->date = directory->info.fdate;
    entry->time = directory->info.ftime;
    return HIOS_FATFS_OK;
}

hios_fatfs_status_t hios_fatfs_dir_close(hios_fatfs_dir_t *directory)
{
    if (directory == NULL) return HIOS_FATFS_BAD_ARGUMENT;
    if (hios_fatfs_active_volume != NULL &&
        ranges_overlap(directory, sizeof(*directory),
                       hios_fatfs_active_volume, sizeof(*hios_fatfs_active_volume)))
        return HIOS_FATFS_BAD_ARGUMENT;
    if (directory->open == 0u ||
        directory->volume == NULL ||
        !hios_fatfs_is_mounted(directory->volume) ||
        directory->generation != directory->volume->generation)
        return HIOS_FATFS_NOT_MOUNTED;
    const FRESULT fr = f_closedir(&directory->handle);
    directory->open = 0u;
    directory->volume = NULL;
    return map_result(fr);
}
