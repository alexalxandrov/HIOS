# First user visual boot — Stage 1

Date: 2026-12-26

## User-confirmed observation

The user reported that HIOS boot graphics successfully started and were visible on their test system.

> «ГРАФИКА ЗАВЕЛАСЬ!»

This is a user visual confirmation, separate from CI/QEMU test evidence.

## Known limitations from the same observation

- Physical keyboard input is not wired into this boot profile yet.
- Mouse input is not wired into this boot profile yet.
- The rendered picture currently looks pixelated.
- The appearance is not yet close enough to the macOS Tahoe-inspired target.
- The right-edge X was traced to the Control Center status icon, whose placeholder bitmap drew a literal diagonal cross. The PR branch now replaces it with a three-slider glyph and tests its rendered 7×7 matrix. The three actual window controls remain in the left titlebar. A fresh physical visual retest is still needed.

## Next visual/input tasks

1. Reboot the corrected PR image and confirm that the right-edge X is gone and the Control Center slider glyph is visible.
2. Improve raster scale/resolution and text/icon sharpness.
3. Refine spacing, materials, wallpaper and Dock/menu-bar proportions toward the HIOS Tahoe-inspired design.
4. Wire keyboard and mouse input into the boot profile and verify end-to-end interaction.

## Corrected render and automated acceptance — 2026-12-26

- The right-edge X was not a second window-close button. It was the placeholder Control Center glyph in the Menu Bar. The branch now renders a three-slider glyph; a 49-cell regression check prevents the diagonal-X bitmap from returning.
- Corrected tree `ce4002fdfb22d208760d213594c34cef8b5b562e` passed Graphics Host Core (ASan/UBSan and CTest 15/15), Python tests, QEMU (10/10 cold boots plus four rollback fault scenarios), and UEFI/OVMF (10/10 cold boots with Stage 1 scanout readback).
- This confirms the code path in host/emulator testing. The user must still visually retest the corrected image on the physical target; the original visual report remains the only physical observation recorded here.

## Evidence boundaries

This note records the user's reported visual result and qualitative feedback. It does not claim that physical input works, that the UI is pixel-identical to macOS, or that the corrected right-edge glyph has already been visually retested on physical hardware.
