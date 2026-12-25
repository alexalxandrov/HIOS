# HIOS window scene model

**Status:** host-testable, fixed-capacity window/layer state model built on the CPU compositor and damage tracker. This is not yet a desktop shell, input manager, compositor service, or physical display driver.

## Model

- Up to 16 generation-tagged windows, each backed by a caller-owned ARGB8888 premultiplied surface.
- Stable compositor layer IDs, signed screen coordinates, explicit z-order, visibility and focusability flags.
- Strictly validated UTF-8 title strings (63 bytes maximum), decoded to Unicode scalar values for the existing glyph renderer.
- `hios_gfx_scene_render_chrome` renders titlebars directly into visible window surfaces using the shared dark Liquid Glass style and caller-owned blur workspace. It preflights all visible titles and font storage before drawing, then marks each affected window for composition.
- Move, z-order, hide/show and destroy operations invalidate the old and/or new screen rectangles.
- Per-window local invalidation is translated to screen coordinates and accumulated by the fixed-capacity damage tracker.
- Z-aware hit testing walks visible compositor layers from top to bottom and returns the generation-tagged window under a screen point. Focus is tracked as scene state; keyboard routing and focus-ring rendering are not implemented here.
- Stale window generations are rejected. Surface buffers, compositor, and damage tracker are borrowed, never allocated or freed by the scene.

## Composition boundary

The scene updates the software compositor's layer geometry and z-order, then asks the existing damage compositor to recompose only the pending regions. The caller presents the resulting off-screen target and clears the damage batch only after successful presentation. The scene has no framebuffer mapping, GPU, DMA, IRQ, or device authority.

## Next increments

The dark Liquid Glass titlebar is now integrated with the scene model. Input routing and a dedicated display service remain separate milestones. Physical scanout remains a separate milestone requiring controlled hardware qualification.
