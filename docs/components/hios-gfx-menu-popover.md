# HIOS application-menu popover

**Status:** Initial dark glass menu dropdown with fixed item model, checked/disabled/separator states, placement, rendering and hit testing.
**License:** HIOS-owned MIT implementation; no Apple menu assets or proprietary source used.

## Visual model

- A bounded rounded glass panel anchored below its menu-bar item, clamped to the display edges.
- Rows support checked, disabled and keyboard-shortcut label treatments.
- Separators are model entries with no action identifier.
- An optional highlighted row receives a restrained rounded selection surface.
- If the panel cannot fit below the anchor, it is placed above the anchor when the screen allows it; otherwise layout fails without changing the caller's output structure.

## Interaction boundary

The component exposes open state, highlighted item and checked state, and reports either an actionable row or a disabled row by ID. It does not invoke commands, manage keyboard focus, dismiss on outside clicks or open nested submenus. Those remain input/menu-controller responsibilities.

## Rendering and resource contract

Fixed capacity is 16 rows. Labels and optional shortcut labels use caller-owned font/codepoint data. Rendering targets a caller-owned off-screen surface and caller-owned aligned blur workspace. Item IDs, separator placement, flags, glyph coverage, layout, workspace bounds and aliasing are validated before drawing. No raw framebuffer, GPU, DMA, MMIO, IRQ or device authority is added.
