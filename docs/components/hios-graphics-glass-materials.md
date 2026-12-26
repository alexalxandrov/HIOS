# HIOS dark glass materials

**Status:** host-side rendering primitive with deterministic 4x4 antialiased rounded silhouettes; not yet integrated into a physical display service.

## Product contract

HIOS has one appearance: dark-only. This component deliberately exports one dark material token set and no light palette, automatic appearance switching or theme toggle. The material is an independent HIOS implementation inspired by macOS Tahoe 26 Liquid Glass; no Apple source, icon, font or artwork is imported.

## Implemented

- Bounded separable box blur over a clipped rectangle, with caller-owned workspace and surrounding-pixel sampling.
- Premultiplied-ARGB validation and blending.
- Rounded panel clipping with deterministic 4x4 subpixel coverage on the outer silhouette.
- Dark tint overlay, thin edge treatment and a restrained top reflection.
- Zero-blur/opaque-tint path for low-resource rendering and contrast-sensitive surfaces.

## Bounds and non-goals

- Blur radius is capped at 16 pixels.
- Surface dimensions and memory bounds inherit the existing graphics core limits.
- Workspace must be large enough for the horizontal intermediate image, 4-byte aligned and must not alias the source surface.
- No heap allocation, physical framebuffer mapping, GPU use, window manager, animations, shadows, live compositor backdrop capture or device authority.
- Caller serializes access to surfaces and workspace. This is a software-only utility layer.
- The blur is a box approximation, not a claim of pixel-identical Apple Liquid Glass.

## Validation

Host regression tests cover workspace sizing, out-of-bounds clipping, alias rejection, blur output, rounded-corner clipping, border/tint/reflection composition and style validation. ASan/UBSan and CMake/CTest are required on the PR head.
