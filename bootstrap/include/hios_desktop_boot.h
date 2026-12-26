/* HIOS Stage 1 GOP desktop preview. SPDX-License-Identifier: MIT. */
#ifndef HIOS_DESKTOP_BOOT_H
#define HIOS_DESKTOP_BOOT_H

#include <stddef.h>
#include <stdint.h>

#include "hios_display_service.h"

/*
 * Render a static HIOS Stage 1 desktop into the validated, caller-owned GOP
 * mapping. The root bootstrap is the sole scanout owner in this prototype.
 * Returns zero only after sampled scanout readback succeeds.
 */
int hios_desktop_boot_render(
    const hios_display_mode_t *mode,
    void *mapped_framebuffer,
    size_t mapped_bytes,
    uint64_t *readback_checksum_out,
    uint32_t *readback_samples_out);

#endif
