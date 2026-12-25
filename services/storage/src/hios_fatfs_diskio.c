/* HIOS read-only FatFs drive binding. SPDX-License-Identifier: MIT. */
#include "hios_fatfs_internal.h"
#include "diskio.h"

DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv != 0u || hios_fatfs_active_volume == NULL ||
        !hios_fatfs_active_volume->mounted ||
        hios_block_device_validate(&hios_fatfs_active_volume->device) != HIOS_BLOCK_OK)
        return STA_NOINIT;
    return 0u;
}

DSTATUS disk_status(BYTE pdrv)
{
    if (pdrv != 0u || hios_fatfs_active_volume == NULL ||
        !hios_fatfs_active_volume->mounted)
        return STA_NOINIT;
    return 0u;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    hios_fatfs_volume_t *volume = hios_fatfs_active_volume;
    if (pdrv != 0u || volume == NULL || !volume->mounted ||
        buff == NULL || count == 0u)
        return RES_PARERR;
    if ((uint64_t)sector >= volume->partition_blocks ||
        (uint64_t)count > volume->partition_blocks - (uint64_t)sector)
        return RES_PARERR;

    uint32_t remaining = (uint32_t)count;
    uint64_t current = (uint64_t)sector;
    BYTE *destination = buff;
    while (remaining != 0u) {
        uint32_t chunk = remaining;
        if (chunk > volume->device.max_transfer_blocks)
            chunk = volume->device.max_transfer_blocks;
        if (chunk == 0u ||
            (size_t)chunk > SIZE_MAX / volume->device.block_size ||
            current > UINT64_MAX - volume->first_lba)
            return RES_PARERR;
        const size_t bytes = (size_t)chunk * volume->device.block_size;
        const hios_block_status_t status = hios_block_read(
            &volume->device, volume->first_lba + current,
            chunk, destination, bytes);
        if (status != HIOS_BLOCK_OK)
            return status == HIOS_BLOCK_OUT_OF_RANGE ||
                   status == HIOS_BLOCK_REQUEST_TOO_LARGE ?
                   RES_PARERR : RES_ERROR;
        current += chunk;
        remaining -= chunk;
        destination += bytes;
    }
    return RES_OK;
}

/* The write hook is present for the FatFs disk interface but fails closed. */
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv; (void)buff; (void)sector; (void)count;
    return RES_WRPRT;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    hios_fatfs_volume_t *volume = hios_fatfs_active_volume;
    if (pdrv != 0u || volume == NULL || !volume->mounted || buff == NULL)
        return RES_PARERR;
    switch (cmd) {
    case GET_SECTOR_SIZE:
        if (volume->device.block_size > UINT16_MAX) return RES_PARERR;
        *(WORD *)buff = (WORD)volume->device.block_size;
        return RES_OK;
    case GET_SECTOR_COUNT:
        if (volume->partition_blocks > UINT32_MAX) return RES_PARERR;
        *(LBA_t *)buff = (LBA_t)volume->partition_blocks;
        return RES_OK;
    case CTRL_SYNC:
        /* Read-only: there are no pending writes to flush. */
        return RES_OK;
    default:
        return RES_PARERR;
    }
}
