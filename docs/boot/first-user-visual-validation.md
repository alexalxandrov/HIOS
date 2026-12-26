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
- An extra Close (X) control appears on the right edge and should be removed or repositioned.

## Next visual/input tasks

1. Inspect the Stage 1 boot composition and trace the unexpected right-edge Close control to its source.
2. Correct the layout so Close is attached to the intended window titlebar/chrome, not an unrelated screen edge.
3. Improve raster scale/resolution and text/icon sharpness.
4. Refine spacing, materials, wallpaper and Dock/menu-bar proportions toward the HIOS Tahoe-inspired design.
5. Wire keyboard and mouse input into the boot profile and verify end-to-end interaction.

## Evidence boundaries

This note records the user's reported visual result and qualitative feedback. It does not claim that physical input works, that the UI is pixel-identical to macOS, or that the visual defects are already fixed.
