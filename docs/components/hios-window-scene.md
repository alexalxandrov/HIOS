# HIOS window scene model

**Status:** host-testable, fixed-capacity window/layer state model built on the CPU compositor and damage tracker. This is not yet a desktop shell, input manager, compositor service, or physical display driver.

## Model

- Up to 16 generation-tagged windows, each backed by a caller-owned ARGB8888 premultiplied surface.
- Stable compositor layer IDs, signed screen coordinates, explicit z-order, visibility and focusability flags.
- Bounded UTF-8-compatible title byte strings (63 bytes maximum); rendering decorations and text remain the responsibility of later UI components.
- Move, z-order, hide/show and destroy operations invalidate the old and/or new screen rectangles.
- Per-window local invalidation is translated to screen coordinates and accumulated by the fixed-capacity damage tracker.
- Z-aware hit testing walks visible compositor layers from top to bottom and returns the generation-tagged window under a screen point. Focus is tracked as scene state; keyboard routing and focus-ring rendering are not implemented here.
- Stale window generations are rejected. Surface buffers, compositor, and damage tracker are borrowed, never allocated or freed by the scene.

## Composition boundary

The scene updates the software compositor's layer geometry and z-order, then asks the existing damage compositor to recompose only the pending regions. The caller presents the resulting off-screen target and clears the damage batch only after successful presentation. The scene has no framebuffer mapping, GPU, DMA, IRQ, or device authority.

## Next increments

Window decorations and hit-testing can be layered above this state model, followed by input routing and a dedicated display service. Physical scanout remains a separate milestone requiring controlled hardware qualification.
