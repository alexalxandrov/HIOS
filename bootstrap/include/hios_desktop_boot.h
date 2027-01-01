/* HIOS Stage 1 GOP desktop preview and input bridge. SPDX-License-Identifier: MIT. */
#ifndef HIOS_DESKTOP_BOOT_H
#define HIOS_DESKTOP_BOOT_H

#include <stddef.h>
#include <stdint.h>

#include "hios_display_service.h"
#include "hios_input.h"
#include "hios_file_manager_snapshot.h"

/*
 * Render a HIOS Stage 1 desktop into the validated, caller-owned GOP mapping.
 * The root bootstrap is the sole scanout owner in this prototype.
 * Returns zero only after sampled scanout readback succeeds.
 */
int hios_desktop_boot_render(
    const hios_display_mode_t *mode,
    void *mapped_framebuffer,
    size_t mapped_bytes,
    uint64_t *readback_checksum_out,
    uint32_t *readback_samples_out);

typedef struct {
    uint32_t full_frame_redraws;
    uint32_t partial_dock_redraws;
    uint32_t partial_window_redraws;
} hios_desktop_boot_render_stats_t;

/* Read-only counters used by host regression tests and boot diagnostics. */
void hios_desktop_boot_get_render_stats(hios_desktop_boot_render_stats_t *stats_out);

/* Publish a validated VFS File Manager listing through the root-owned scanout renderer. */
int hios_desktop_boot_set_file_manager_snapshot(
    const hios_file_manager_snapshot_t *snapshot);

/* Render a bounded read-only preview returned by the app's own VFS session. */
int hios_desktop_boot_set_file_manager_preview(
    const uint8_t *data, size_t length);

typedef enum {
    HIOS_DESKTOP_FILE_MANAGER_ACTION_NONE = 0,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_REFRESH = 1,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_ENTER = 2,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_PARENT = 3,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_READ = 4,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_EXIT = 5,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_CREATE = 6,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_WRITE = 7,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_RENAME = 8,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_DELETE = 9,
    HIOS_DESKTOP_FILE_MANAGER_ACTION_MKDIR = 10
} hios_desktop_file_manager_action_opcode_t;

#define HIOS_DESKTOP_FILE_MANAGER_ACTION_PAYLOAD_BYTES 128u

typedef struct {
    uint32_t opcode;
    uint32_t selected_index;
    uint32_t payload_length;
    uint8_t payload[HIOS_DESKTOP_FILE_MANAGER_ACTION_PAYLOAD_BYTES];
} hios_desktop_file_manager_action_t;

/* Retrieve one keyboard/mouse action for Bootstrap to forward to the app. */
int hios_desktop_boot_take_file_manager_action(
    hios_desktop_file_manager_action_t *action_out);


/* Dispatch one normalized input event to the Stage 1 shell. */
int hios_desktop_boot_dispatch_input(const hios_input_event_t *event);

/* Refresh the visible input-status line after hardware setup. */
int hios_desktop_boot_set_input_status(int keyboard_ready, int pointer_ready);

#endif
