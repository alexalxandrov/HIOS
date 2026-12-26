/* Host validation for the exact GOP geometry code used by the root task. SPDX-License-Identifier: MIT. */
#include "hios_framebuffer.h"
#include <stdio.h>
#include <stdint.h>

static unsigned checks;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static hios_framebuffer_descriptor_t mode(uint32_t width, uint32_t height,
                                          uint32_t pitch)
{
    hios_framebuffer_descriptor_t fb = {
        .address = UINT64_C(0x80000000),
        .pitch = pitch,
        .width = width,
        .height = height,
        .bpp = 32,
        .type = 1
    };
    return fb;
}

int main(void)
{
    hios_framebuffer_mapping_plan_t plan;
    hios_framebuffer_descriptor_t fb = mode(1280, 800, 5120);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) == HIOS_FB_PLAN_OK);
    CHECK(plan.framebuffer_bytes == UINT64_C(4096000));
    CHECK(plan.required_bytes == UINT64_C(4094720));
    CHECK(plan.mapped_bytes == UINT64_C(4096000));
    CHECK(plan.page_count == 1000u);

    fb = mode(1920, 1080, 7680);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) == HIOS_FB_PLAN_OK);
    CHECK(plan.framebuffer_bytes == UINT64_C(8294400));
    CHECK(plan.required_bytes == UINT64_C(8290560));
    CHECK(plan.mapped_bytes == UINT64_C(8294400));
    CHECK(plan.page_count == 2025u);
    CHECK(plan.mapped_bytes <= HIOS_FB_VSPACE_SPAN_BYTES);
    CHECK(plan.page_count <= HIOS_FB_MAX_FRAME_PAGES);

    fb = mode(1600, 900, 6400);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) == HIOS_FB_PLAN_OK);
    CHECK(plan.page_count == 1406u);

    fb = mode(2560, 1440, 10240);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) == HIOS_FB_PLAN_OK);
    CHECK(plan.page_count == 3599u);

    fb = mode(3840, 2160, 15360);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_EXCEEDS_MAPPING_LIMIT);

    fb = mode(1920, 1080, 7676);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) == HIOS_FB_PLAN_BAD_PITCH);
    fb = mode(1920, 1080, 7679);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) == HIOS_FB_PLAN_BAD_PITCH);

    fb = mode(1920, 1080, 7680);
    fb.width = HIOS_FB_DEBUG_WIDTH_PIXELS - 1u;
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);
    fb.width = 1920;
    fb.height = HIOS_FB_DEBUG_MIN_HEIGHT_PIXELS - 1u;
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);
    fb.height = 1080;
    fb.bpp = 24;
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);
    fb.bpp = 32;
    fb.type = 2;
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);

    fb = mode(1920, 1080, 7680);
    fb.address++;
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNALIGNED_BASE);
    fb.address = UINT64_MAX & ~((uint64_t)HIOS_FB_PAGE_SIZE - 1u);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_ARITHMETIC_OVERFLOW);

    CHECK(hios_framebuffer_plan_debug_mapping(0, &plan) == HIOS_FB_PLAN_BAD_ARGUMENT);
    CHECK(hios_framebuffer_plan_debug_mapping(&fb, 0) == HIOS_FB_PLAN_BAD_ARGUMENT);

    /* Stage 1 maps the complete display, not only the diagnostic text rows. */
    fb = mode(640u, 480u, 2560u);
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);

    fb = mode(1280u, 800u, 5120u);
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) == HIOS_FB_PLAN_OK);
    CHECK(plan.framebuffer_bytes == UINT64_C(4096000));
    CHECK(plan.required_bytes == UINT64_C(4096000));
    CHECK(plan.mapped_bytes == UINT64_C(4096000));
    CHECK(plan.page_count == 1000u);

    fb = mode(1920u, 1080u, 7680u);
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) == HIOS_FB_PLAN_OK);
    CHECK(plan.framebuffer_bytes == UINT64_C(8294400));
    CHECK(plan.required_bytes == UINT64_C(8294400));
    CHECK(plan.mapped_bytes == UINT64_C(8294400));
    CHECK(plan.page_count == 2025u);

    fb = mode(HIOS_FB_SCANOUT_MAX_WIDTH + 1u, 1080u,
              (HIOS_FB_SCANOUT_MAX_WIDTH + 1u) * 4u);
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);
    fb = mode(1920u, HIOS_FB_SCANOUT_MAX_HEIGHT + 1u, 7680u);
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);
    fb = mode(1280u, 800u, 5116u);
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_BAD_PITCH);
    fb = mode(1280u, 800u, 5120u);
    fb.bpp = 24u;
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);
    fb.bpp = 32u;
    fb.type = 2u;
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_UNSUPPORTED_MODE);
    fb = mode(1280u, 800u, 5120u);
    fb.address = UINT64_MAX & ~((uint64_t)HIOS_FB_PAGE_SIZE - 1u);
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, &plan) ==
          HIOS_FB_PLAN_ARITHMETIC_OVERFLOW);
    CHECK(hios_framebuffer_plan_scanout_mapping(NULL, &plan) ==
          HIOS_FB_PLAN_BAD_ARGUMENT);
    CHECK(hios_framebuffer_plan_scanout_mapping(&fb, NULL) ==
          HIOS_FB_PLAN_BAD_ARGUMENT);
    printf("HIOS_FRAMEBUFFER_GEOMETRY_TEST_PASS checks=%u\n", checks);
    return 0;
}
