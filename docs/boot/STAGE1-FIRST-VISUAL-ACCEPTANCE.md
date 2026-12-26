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
- **Unintended Close control:** an extra Close (X) control appears at the far right; inspect boot composition/window chrome ownership and remove the duplicate/misplaced control.
- **Color output:** boot path is currently grayscale; implement/validate GOP channel masks and pixel format before enabling color.

## Prioritized follow-up

1. Remove the unintended extra X; add a regression test for control placement/count.
2. Correct pixelation by confirming actual GOP geometry and scaling behavior.
3. Restore validated color framebuffer output.
4. Wire input service to logical pointer/key APIs; only then test interaction.
5. Refine Tahoe-inspired visuals against a reference screenshot.

## Scope boundary

This document records observed state and work items. It does not claim that input, color, visual fidelity or complete OS functionality are implemented.
