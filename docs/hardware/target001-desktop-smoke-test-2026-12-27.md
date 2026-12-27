# Target 001 desktop smoke test — 2026-12-27

## Test source

Manual report from the user running the current HIOS UEFI image on the target machine. This is hardware smoke-test evidence, not a CI/QEMU result.

## Observed working

- Physical mouse is detected and moves the desktop pointer.
- Physical keyboard is detected and produces working keyboard input.
- Window dragging works.

## Observed not working

- The graphics path appears to attempt to enable color, but the desktop remains monochrome/grayscale.
- Window control buttons do not respond.
- The desktop menu does not respond.

## Current qualification

| Area | Result | Evidence |
|---|---|---|
| Keyboard input | PASS (user-reported) | Physical keyboard works on target |
| Mouse input | PASS (user-reported) | Physical mouse works on target |
| Window dragging | PASS (user-reported) | Dragging a window works |
| Color framebuffer | FAIL / unresolved | Color activation is attempted; output remains monochrome |
| Window controls | FAIL | Buttons do not respond |
| Desktop menu | FAIL | Menu does not respond |

## Follow-up engineering work

1. Trace GOP pixel format handling end-to-end: GOP PixelFormat, PixelInformation channel masks, framebuffer handoff, and HIOS pixel pack/unpack. Preserve the actual firmware-reported format; do not guess RGB/BGR masks.
2. Trace window-control hit testing and event dispatch. Verify pointer coordinates, window/client coordinate transforms, z-order, button bounds, and release/click semantics.
3. Trace menu hit testing and menu state transitions using the same event path.
4. Add host regression tests for color-format conversion, window-control clicks, and menu open/selection before claiming these paths fixed.
5. Rebuild the UEFI image and ask for a repeat physical smoke test.

## Evidence boundary

The observations above are user-reported and have not been independently reproduced by CI. The prior QEMU/OVMF PS/2 checks remain separate evidence. No claim is made that the physical menu, window controls, or color mode work.
