# HIOS Control Center panel

**Status:** Initial CPU/off-screen Control Center overlay model with toggle tiles, value sliders, glass rendering and hit testing.
**License:** HIOS-owned MIT implementation; all glyph patterns and visual tokens are authored in HIOS.

## Visual model

- A right-anchored dark glass panel, positioned below the top menu bar with fixed side/top spacing.
- Two-column toggle tiles for Wi-Fi, Bluetooth, Focus and Airplane-style controls.
- Value sliders with a bounded track, filled region and thumb.
- Dark glass surfaces, restrained borders and explicit active/inactive state.

## Interaction boundary

The component stores local UI state and reports a toggle ID or slider percentage from hit testing. It does not call radio, display, audio or battery services. Its boolean/percentage values are local UI model state only, not authoritative device state. A state change is only a UI-model change until a separately reviewed system service supplies the real operation and reports authoritative state. It does not implement popover dismissal, pointer capture, keyboard navigation or accessibility actions yet.

## Rendering and resource contract

The model has fixed capacities (8 toggles and 4 sliders), caller-provided font, codepoint labels, off-screen surface and blur workspace. It validates IDs, labels, values, colors, geometry and buffer aliasing; short/overlapping workspaces fail before any surface write. No framebuffer, GPU, DMA, MMIO, IRQ or device authority is added.
