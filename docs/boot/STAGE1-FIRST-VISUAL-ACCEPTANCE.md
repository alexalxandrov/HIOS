# Stage 1 Boot Graphics — First Visual Acceptance

Date: 2026-12-26
Branch: `feature/tahoe-dark-design-tokens-20261225`
PR: [#96](https://github.com/alexalxandrov/HIOS/pull/96)

## User-confirmed result

The user successfully booted the image and confirmed that the graphics are visible:

> ГРАФИКА ЗАВЕЛАСЬ!

This is the first recorded visual confirmation on the user's machine. Treat this as a milestone, not as full desktop acceptance.

## Observed defects / incomplete areas

- **No input yet:** keyboard and mouse are not connected to the boot graphics path; currently the desktop is a non-interactive visual.
- **Pixelated output:** rendered UI appears pixelated; investigate GOP resolution, scaling/filtering, surface dimensions and font rasterization.
- **Visual fidelity:** the current composition does not yet strongly resemble the intended Tahoe-inspired desktop; refine spacing, materials, typography, iconography and overall composition using a user-provided screenshot as reference.
- **Right-edge X root cause identified and corrected in the current PR branch:** it was not a second window-close control. The Menu Bar's Control Center status icon was a literal 7×7 diagonal-X placeholder. It is now a three-slider glyph; the Menu Bar renderer test checks all 49 glyph cells to prevent regression. The three real window controls remain in their intended left-side titlebar positions. Physical visual retest is still required.
- **Color output:** boot path is currently grayscale; implement/validate GOP channel masks and pixel format before enabling color.

## Prioritized follow-up

1. Remove the unintended extra X; add a regression test for control placement/count.
2. Correct pixelation by confirming actual GOP geometry and scaling behavior.
3. Restore validated color framebuffer output.
4. Wire input service to logical pointer/key APIs; only then test interaction.
5. Refine Tahoe-inspired visuals against a reference screenshot.

## Follow-up correction — 2026-12-26

- Root cause: `services/graphics/src/hios_gfx_menubar.c` used the pattern `{0x41, 0x22, 0x14, 0x08, 0x14, 0x22, 0x41}` for `HIOS_GFX_MENUBAR_ICON_CONTROL_CENTER`, which explicitly renders a diagonal X at the right side of the Menu Bar.
- Correction: replaced that placeholder with a three-horizontal-slider glyph. This is a Control Center status affordance, not a window-close control.
- Regression coverage: `tests/c/hios_gfx_menubar_test.c` now checks the rendered 7×7 cell matrix, including the full horizontal rails and the offset slider handles.
- Validation status: code and test changes are committed to the PR branch. Exact-head GitHub Actions is running; physical Target 001 visual confirmation remains pending.

## Automated validation — 2026-12-26

Corrected source/test tree: `ce4002fdfb22d208760d213594c34cef8b5b562e`.

- Graphics Host Core passed strict GCC regression tests, ASan/UBSan, and CMake/CTest (**15/15**). The Menu Bar renderer reported **88 checks**, including all 49 cells of the replacement Control Center slider glyph.
- Host-side Python tests passed.
- Native bootstrap/QEMU passed **10/10** independent cold boots and all four Supervisor timeout/rollback fault-injection scenarios.
- UEFI/GRUB2/OVMF passed **10/10** independent cold boots from the removable GPT/FAT32 image. Each boot reached the Stage 1 desktop marker and verified **588 GOP banner pixels**; the desktop scanout readback reported **9 samples**, checksum `0x80f680cb20342c11`.
- Exact CI runs: [Graphics Host Core](https://github.com/alexalxandrov/HIOS/actions/runs/51926805401), [QEMU/bootstrap](https://github.com/alexalxandrov/HIOS/actions/runs/51926805362), [UEFI/OVMF](https://github.com/alexalxandrov/HIOS/actions/runs/51926805383), [Python tests](https://github.com/alexalxandrov/HIOS/actions/runs/51926805353).

These are host/emulator validation results. They do **not** replace the physical visual retest of the corrected glyph, and they do not establish physical keyboard/mouse support, color GOP output, hardware acceleration, or complete desktop functionality.

## Scope boundary

This document records observed state and work items. It does not claim that input, color, visual fidelity or complete OS functionality are implemented.
