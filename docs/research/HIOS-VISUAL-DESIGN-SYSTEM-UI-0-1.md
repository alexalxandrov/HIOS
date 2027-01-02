# HIOS visual design system — UI-0 / UI-1 working contract

- Status: **ACTIVE IMPLEMENTATION CONTRACT**
- Date: 2027-01-02
- Product direction: owner-approved dark-only, Tahoe-inspired HIOS desktop
- Scope: visual language and software-rendered desktop surfaces; not a compositor or hardware authorization

## Product identity

HIOS uses the spatial grammar and material hierarchy of a modern desktop with Liquid Glass influence, but it must remain recognizably HIOS. Its visual identity is built around deep midnight blue, graphite, cool cyan/blue light, restrained violet accents, soft atmospheric geometry and quiet high-contrast controls. Avoid copying Apple's proprietary assets, SF font files, iconography, wallpaper artwork, sounds or private APIs.

There is one appearance: dark. No light palette, automatic appearance switching or light-mode control is part of the product.

## Surface and material matrix

| Surface | Visual role | HIOS treatment | Fallback |
|---|---|---|---|
| Desktop | Persistent visual foundation | Original deep-navy atmospheric wallpaper; broad soft light fields and curved ribbons | Opaque CPU-rendered gradient |
| Menu bar | Global navigation/status | Low-opacity dark backing, fine lower edge, compact foreground labels | Opaque dark strip with the same geometry |
| Dock | Primary app navigation | Floating bottom capsule, separated app tiles, restrained reflection and running markers | Tinted opaque capsule |
| Window | Application content | Content-first dark surface, rounded outer geometry, thin title separator | Opaque dark body |
| Window titlebar | Window identity/actions | Compact title, left-aligned controls, subtle glass material and distinct inactive state | Opaque title strip |
| Menus/popovers | Short command lists | Compact, high-legibility, near-opaque dark panel; selected row uses a cool accent | Opaque dark panel |
| Control Center | System controls | Floating grouped panel with stronger glass/tint than menus | Opaque grouped panel |
| Launcher | Search and app discovery | Centered floating panel; prominent search field; quiet row hierarchy | Opaque panel |

Glass is selective, not universal. Use stronger translucency on floating system surfaces, restrained translucency on navigation, and keep application content visually dominant. Blur must never be required for text contrast.

## HIOS visual grammar

- **Palette:** ink/navy foundations; cool cyan and blue for ambient light and focus; muted violet for secondary depth; neutral graphite for structural surfaces. Reserve saturated colors for semantic state and the three window controls.
- **Depth:** wallpaper first, application windows second, global navigation third, transient panels fourth, pointer/feedback last. Shadows and highlights should clarify elevation rather than decorate every edge.
- **Geometry:** use a consistent family of rounded rectangles and capsules. Window corners, panel corners, icon tiles and nested controls should feel related but not identical.
- **Typography:** use a properly licensed sans-serif font pack in a dedicated follow-up. The current boot-only 5×7 glyph renderer is a diagnostic fallback, not the target type system. Do not redistribute Apple San Francisco files.
- **Icons:** HIOS-authored vector or raster glyphs with consistent optical weight, silhouette and internal padding. Do not use text characters as permanent substitutes for app icons.
- **Motion:** future transitions must be short, bounded, interruptible and state-driven; reduced-motion behavior is required. No animation may delay input handling or make a control's state ambiguous.
- **Accessibility:** preserve readable contrast, keyboard focus visibility and stable hit targets. Blur, color and motion are never the sole carriers of state.

## Wallpaper rendering contract

The wallpaper is a first-party HIOS visual asset generated procedurally by the CPU renderer. Its structure is:

1. A deep navy-to-ink vertical gradient.
2. Asymmetric cool-toned diffuse light fields, with a restrained violet counterweight.
3. Two broad, layered curved ribbons and a fine specular ridge.
4. Smooth radial and ribbon falloff, avoiding hard polygonal or banded edges.

The renderer must remain deterministic, resolution-adaptive, opaque ARGB8888, caller-buffer-only and bounded by the graphics surface limits. Region redraw must produce exactly the same pixels as the corresponding area of a full render. No heap allocation, downloaded bitmap, GPU, device mapping or new authority is introduced.

## Current implementation gaps

| Area | Current state | Next visual work |
|---|---|---|
| Wallpaper | Original procedural gradient/glow/ribbons | Refine light falloff and visual balance; capture reference output at supported resolutions |
| Glass | Rounded clipping, tint, border, reflection and bounded CPU blur exist | Integrate selectively in the boot preview within its fixed workspace ceiling |
| Dock | Layout, tiles, hit testing and running indicators exist | Original polished icon set, hover/magnification and motion policy |
| Windows | Rounded chrome, controls and active/inactive title styles exist | Better title typography, window body materials and consistent content padding |
| Typography | A8 and codepoint layout primitives exist; boot preview uses 5×7 glyphs | Select and license a redistributable font; implement a bounded boot font pack |
| Shell | Menu bar, popovers, launcher and Control Center components exist | Bring surface hierarchy and spacing into one coherent desktop composition |

## Validation gates

For each visual increment:
- compile with strict C11 warnings;
- run the relevant CTest target and ASan/UBSan;
- test clipping, stride, bounds, aliasing and region/full-frame equivalence;
- compare output at 1280×800, 1600×900 and 1920×1080 where the test harness permits;
- record exact source SHA and workflow evidence;
- distinguish host tests and disposable emulator checks from physical Target 001 qualification.

This contract does not declare UI-0, UI-1 or UI-2 complete. It does not authorize GPU, PCI, DMA, MMIO, IRQ, physical hardware, firmware, disk or EFI work.
