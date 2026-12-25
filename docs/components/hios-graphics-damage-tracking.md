# HIOS bounded graphics damage tracking

**Status:** host-testable rendering primitive. It is not a display server, frame scheduler, window manager or physical scanout implementation.

## Purpose

The damage accumulator records regions that need repainting. The software compositor can now recompose only those clipped regions instead of clearing and blending the entire off-screen target. Both pieces are fixed-capacity, allocation-free and independent of physical framebuffer authority.

## Contract

- Surface dimensions are nonzero and bounded by the graphics core's 4096-pixel maximum.
- Rectangles use signed origins and positive dimensions; accepted rectangles are clipped to the configured surface.
- Overlapping and edge-adjacent rectangles are coalesced transitively into bounding rectangles.
- The accumulator holds at most 32 rectangles. If another disjoint rectangle would exceed that limit, it degrades safely to one full-surface damage rectangle.
- Snapshot is non-destructive. A too-small destination reports the required count and leaves the destination untouched. The consumer clears the batch only after successful presentation.
- Access is serialized by the caller. No heap, locks, timer, display mapping, physical address or device capability is used.

## Validation

The dedicated host test covers initialization bounds, clipping, empty/outside rectangles, overlap and adjacency coalescing, snapshot capacity behavior, clear semantics, invalid state, full-surface fallback at capacity, and a partial-composition check proving pixels outside the damage rectangle remain unchanged. CI compiles with strict warnings, runs the test normally and under ASan/UBSan, and includes it in CMake/CTest.

## Next integration boundary

The next graphics increment should add a bounded frame-boundary policy and window/layer lifecycle, then define a display-service-owned scanout capability and lifecycle. It must not expose physical framebuffer addresses to clients. Display service isolation and actual GOP scanout remain separate milestones.
