# HIOS window scene model

**Status:** host-testable, fixed-capacity window/layer state model built on the CPU compositor and damage tracker. This is not yet a desktop shell, input manager, compositor service, or physical display driver.

## Model

- Up to 16 generation-tagged windows, each backed by a caller-owned ARGB8888 premultiplied surface.
- Stable compositor layer IDs, signed screen coordinates, explicit z-order, visibility and focusability flags.
- Strictly validated UTF-8 title strings (63 bytes maximum), decoded to Unicode scalar values for the existing glyph renderer.
- `hios_gfx_scene_render_chrome` renders each visible window with an active or inactive dark titlebar style selected from the generation-tagged `focused_window`; it preflights visible titles, font storage and blur workspace before drawing.
- Focus transitions invalidate the old and new window rectangles before publishing the new focus state, so both titlebars are repainted consistently.
- Hiding or destroying the focused window clears the focus token; keyboard event routing and focus-ring rendering are not implemented here.
- Move, z-order, hide/show and destroy operations invalidate the old and/or new screen rectangles.
- Per-window local invalidation is translated to screen coordinates and accumulated by the fixed-capacity damage tracker.
- Z-aware hit testing walks visible compositor layers from top to bottom and returns the generation-tagged window under a screen point. A caller can convert that screen point to window-local coordinates and use `hios_gfx_window_chrome_hit_test` to classify a titlebar control/drag target.
- Focus is tracked as scene state; keyboard routing, control-action dispatch and focus-ring rendering are not implemented here.
- Stale window generations are rejected. Surface buffers, compositor, and damage tracker are borrowed, never allocated or freed by the scene.

## Composition boundary

The scene updates the software compositor's layer geometry and z-order, then asks the existing damage compositor to recompose only the pending regions. The caller presents the resulting off-screen target and clears the damage batch only after successful presentation. The scene has no framebuffer mapping, GPU, DMA, IRQ, or device authority.

## Next increments

The dark Liquid Glass titlebar is now integrated with the scene model. Input routing and a dedicated display service remain separate milestones. Physical scanout remains a separate milestone requiring controlled hardware qualification.
