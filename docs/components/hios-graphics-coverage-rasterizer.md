# HIOS Coverage Rasterizer

Status: Stage 2 foundation, first implementation increment.

## Scope

The coverage rasterizer adds deterministic 4x4 subpixel coverage for rounded
rectangles to the existing CPU/off-screen graphics core. It is intended to
replace visibly aliased rounded panel, capsule, and control geometry as the
desktop shell is migrated incrementally.

The API accepts a caller-owned graphics surface, signed surface-relative
coordinates, positive dimensions, a corner radius, and a premultiplied ARGB
color. Drawing is clipped to the destination surface. Coverage is composited
source-over using integer arithmetic.

## Invariants

- No heap allocation, global mutable state, floating-point dependency, or
  physical framebuffer access.
- The destination remains caller-owned; validated dimensions, stride, format,
  and buffer length bound every write.
- Input color must satisfy premultiplied-alpha channel constraints.
- Invalid geometry, unsupported surfaces, and invalid colors are rejected
  before any pixel is modified.
- The maximum radius is half the smaller rectangle dimension.
- Supersampling is fixed at 4x4 (16 samples per output pixel), making results
  deterministic across supported CPUs and host tests.

## Current limitations

This increment is a coverage primitive, not yet a general vector path engine.
It does not implement Bézier paths, arbitrary clipping paths, gradients,
stroke joins/caps, font coverage, or GPU acceleration. Those remain separate
Stage 2 work items and must not be represented as complete.

## Validation

The coverage regression test exercises interior coverage, partially covered
rounded corners, clipping, zero-radius rectangles, translucent source-over
compositing, invalid geometry, premultiplied-color rejection, and no-write-
on-error behavior. The component is built into the graphics core and
exercised by the graphics host CMake/CTest workflow.
