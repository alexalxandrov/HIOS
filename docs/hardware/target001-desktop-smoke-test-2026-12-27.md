# Target 001 desktop smoke test — 2026-12-27

## Test source

Manual report from the user running the current HIOS UEFI image on the target machine. This is hardware smoke-test evidence, not a CI/QEMU result.

## Observed working

- Physical mouse is detected and moves the desktop pointer.
- Physical keyboard is detected and produces working keyboard input.
- Window dragging works.

## Observed not working

- On the latest UEFI image, the display briefly shows color during the initial render, then a subsequent redraw replaces the desktop with monochrome/grayscale. The observed failure is therefore specifically a post-initial-render regression, not merely an unvalidated GOP format.
- Window control buttons do not respond.
- The desktop menu does not respond.

## Current qualification

| Area | Result | Evidence |
|---|---|---|
| Keyboard input | PASS (user-reported) | Physical keyboard works on target |
| Mouse input | PASS (user-reported) | Physical mouse works on target |
| Window dragging | PASS (user-reported) | Dragging a window works |
| Color framebuffer | FAIL / post-render regression | Initial color appears briefly; later redraw becomes monochrome (latest user report) |
| Window controls | FAIL | Buttons do not respond |
| Desktop menu | FAIL | Menu does not respond |

## Follow-up engineering work

1. Trace every framebuffer writer after desktop ownership, especially the monochrome boot diagnostic console and the input-status redraw. Preserve the validated GOP channel format and prevent boot diagnostics from overwriting the live desktop.
2. Add color-content assertions after input-status redraw and every interactive full redraw; compare chromatic pixel counts, not only framebuffer checksums.
3. Trace window-control hit testing and event dispatch. Verify pointer coordinates, window/client coordinate transforms, z-order, button bounds, and release/click semantics.
4. Trace menu hit testing and menu state transitions using the same event path.
5. Rebuild the UEFI image and ask for a repeat physical smoke test.

## Evidence boundary

The observations above are user-reported and have not been independently reproduced by CI. The prior QEMU/OVMF PS/2 checks remain separate evidence. No claim is made that the physical menu, window controls, or color mode work.
