# HIOS macOS fidelity requirement

- Status: **OWNER-DIRECTED PRODUCT REQUIREMENT**
- Date: 2027-01-02
- Reference: **macOS Tahoe 26**, including its dark appearance and the corresponding system UI/interaction states
- Target platform: HIOS Target 001 (HP EliteBook x360 1030 G4, Intel x86_64)
- Supersedes: the softer wording in this document's earlier revision that described macOS primarily as a visual-language, aesthetic or inspiration reference.

## 1. Product objective — fidelity, not inspiration

The objective is for the HIOS desktop experience to be **visually and interactively indistinguishable from the corresponding macOS Tahoe 26 experience**, within the explicitly selected dark-appearance target and the HIOS-specific system/security boundaries below.

This is a replication/fidelity target, not a request to create a merely attractive desktop that happens to use translucent panels, rounded corners, blur, gradients or similar design cues. "macOS-inspired", "Apple-like", "Liquid-Glass aesthetic", "in the spirit of macOS", or a designer's subjective impression are **not acceptance criteria** and must not be used as substitutes for fidelity.

For every reference surface and interaction, HIOS should match the observable result: geometry, placement, dimensions, spacing, typography metrics, icon scale and alignment, colors, opacity, blur, shadows, highlights, materials, animation timing/curves, hover/focus/pressed/disabled states, transitions, input behavior and state changes. The target is the actual reference system, not a generalized interpretation of it.

The goal is the closest practical externally observable match. It does not mean HIOS becomes macOS, runs Apple's private services, shares Apple's kernel/ABI, or makes a compatibility claim.

## 2. Reference baseline and comparison discipline

- Use macOS Tahoe 26 as the pinned reference generation until the owner explicitly changes the target.
- Capture the reference on a real macOS system. Record exact macOS version/build, device/display, resolution, scaling, appearance, wallpaper, accessibility settings and relevant system settings with every reference set.
- Capture HIOS at the same effective resolution, scale, appearance and UI state. Do not compare unrelated states or differently scaled screenshots.
- Maintain an annotated reference matrix for every surface, component, state and interaction. Each item must have a stable identifier and links to its reference captures.
- Keep reference screenshots, HIOS screenshots, aligned overlays and difference images as CI artifacts for each visual milestone/PR where applicable.
- Evaluate geometry and pixel appearance using repeatable image comparison, not memory or subjective approval alone. Report image dimensions, alignment method, pixel-difference statistics and a perceptual metric such as SSIM. Metrics supplement inspection; they do not excuse obvious mismatches.
- Where a reference cannot be captured or measured, mark the item **NOT MEASURED**. Do not silently replace missing evidence with a design guess.

## 3. Scope of fidelity

The reference matrix must cover the complete desktop experience, not just the wallpaper or one hero screenshot:

1. Desktop composition, wallpaper, desktop icons, menu bar, status items and system clock. The menu bar is fully transparent: the desktop image continues unchanged behind its content, with no full-width strip, tint, blur, reflection or bottom divider. Selected menu popovers remain independent floating surfaces. This requirement follows Apple's public macOS Tahoe 26 description of a completely transparent menu bar ([Apple Newsroom](https://www.apple.com/newsroom/2025/06/macos-tahoe-26-makes-the-mac-more-capable-productive-and-intelligent-than-ever/)).
2. Dock geometry, magnification, separators, app icons, running indicators, hover/pressed states, context menus and show/hide behavior.
3. Window frames, title bars, traffic-light controls, shadows, borders, corner radii, resize regions, drag behavior, focus/raise order, minimize/zoom/close and animations.
4. Menus, menu-bar dropdowns, contextual menus, popovers, sheets, dialogs, tooltips and notification surfaces.
5. Control Center and every represented control, including open/close, toggles, sliders, selected states and feedback.
6. Launcher/search experience, search field, keyboard navigation, result layout, selection, launch and dismissal.
7. File Manager/Files experience, including navigation, sidebar, view modes as implemented, selection, previews, metadata, dialogs and file-operation feedback.
8. System Settings and other first-party applications as they are implemented.
9. Pointer, keyboard, focus, shortcuts, scrolling, drag-and-drop, accessibility states and reduced-motion behavior.
10. Loading, empty, error, disabled, permission, confirmation and other non-happy-path states.

A surface is not complete because its initial static screenshot looks similar. Its meaningful interaction states and transitions are part of the target.

## 4. Hard product constraints

- **Dark appearance only remains the HIOS product decision.** Fidelity is measured against the corresponding macOS Tahoe 26 dark-appearance state. Do not introduce a light theme or a user-facing light/dark switch unless the owner explicitly changes this decision.
- Preserve HIOS identity and native architecture. Do not present HIOS as Apple software or impersonate Apple account/login/security flows.
- Reproduce observable appearance and behavior in HIOS-owned code. Do not use Apple's private APIs or copy proprietary Apple source, fonts, icons, wallpapers, sounds or other assets without verified rights. Use original or properly licensed assets and document provenance.
- This legal boundary does not lower the fidelity target: create legally usable substitutes with matching visual dimensions, proportions, weight, alignment and behavior. Do not use "we made our own icon" as a reason to accept a visibly different result.
- Fidelity must never weaken seL4 isolation, least authority, capability checks, privacy, accessibility, legibility or user-visible security state.
- Performance constraints may require a different implementation technique, but not an unapproved visual redesign. Any measurable deviation must be recorded with evidence, cause, impact and a proposed path to parity. An opaque fallback is not automatically acceptable merely because it is cheaper.

## 5. Implementation and review rules

- Treat the macOS reference as a specification to measure, not a mood board.
- Before implementing a surface, inspect and document its reference geometry, visual tokens, state machine, input behavior and animation behavior.
- Prefer shared design tokens and reusable primitives only when they reproduce the reference consistently; abstraction must not erase surface-specific details.
- Do not invent new HIOS styling, decorative effects, iconography, layouts or interaction patterns merely to make the interface feel more original. HIOS-specific deviations require an explicit owner decision.
- Each graphics/UI PR must state the exact reference items addressed, list known deviations, attach before/after HIOS captures and reference comparisons, and provide relevant automated tests.
- A PR must not claim visual completion based solely on host unit tests, a passing build, or a single screenshot. Validate the actual UEFI/GOP-rendered desktop through the established OVMF path where the changed surface is part of that boot experience.
- Keep CPU/memory bounds, deterministic rendering, strict compiler checks and sanitizer coverage. Any rendering optimization must preserve measured output unless a documented deviation is owner-approved.

## 6. Acceptance gate

A UI surface or milestone is **FIDELITY-ACCEPTED** only when all applicable conditions are met:

1. Its reference matrix is complete and tied to a recorded macOS Tahoe 26 build and capture configuration.
2. Reference and HIOS captures are state-matched, resolution-matched and aligned.
3. Geometry, typography, color, opacity, blur, shadows, icon placement and animation have been measured and compared.
4. The comparison artifact includes side-by-side images, an overlay, a difference image and quantitative metrics.
5. No obvious visual mismatch remains in the reviewed states; all remaining differences are itemized, explained and explicitly owner-accepted.
6. Interaction/state-transition tests cover the relevant pointer and keyboard paths, including negative and dismissal paths.
7. Accessibility, reduced-motion, contrast and performance constraints remain satisfied.
8. Exact-head host tests and the relevant QEMU/OVMF visual/input checks pass; hardware claims are limited to hardware actually tested.

Use the following status labels consistently:

- **NOT STARTED** — no implementation or reference inventory.
- **REFERENCE CAPTURED** — source state and configuration recorded.
- **IMPLEMENTING** — work in progress; not yet fidelity-accepted.
- **MEASURED / DEVIATIONS OPEN** — comparison artifacts exist, but differences remain.
- **FIDELITY-ACCEPTED** — all applicable acceptance conditions passed and residual deviations were explicitly accepted.

Do not use "polished", "beautiful", "modern", "Apple-like" or "Liquid Glass enabled" as a completion status.

## 7. Current work mapping

The current graphics work (including the wallpaper, Dock/vector icons, streaming blur, menu bar, window surfaces, Control Center, Launcher and OVMF visual capture work) is implementation toward this requirement. The existence of those features does **not** by itself establish macOS-level fidelity.

Every active and future graphics PR should be assessed against this requirement. In particular, original artwork, rounded windows, soft shadows and translucent materials are implementation details; their acceptance depends on measured correspondence to the reference, not on whether they look attractive in isolation.

## 8. Legal and assurance boundary

This document is a product requirement for observable desktop fidelity. It does not authorize copying material without rights, changing the accepted kernel architecture, importing code without provenance/license/security review, weakening system security, or operating on physical hardware. Any imported source still follows the universal donor and security policy.

The target is visual and interaction fidelity of the desktop experience. Kernel internals, system calls, process model, filesystem semantics, security architecture and proprietary Apple services remain HIOS-native unless separately specified and approved.

## 9. Decision record

The owner has clarified on 2027-01-02 that the objective is **not an aesthetic resemblance to macOS; the objective is an experience that is indistinguishable from macOS**. This requirement controls future graphics/UI implementation and review. Any conflicting softer description of the desktop as merely "inspired by", "based on the visual language of", or "similar in aesthetic" is superseded by this requirement.

## 10. OVMF evidence audit — 2027-01-02

A manual inspection of the OVMF evidence artifact produced by the earlier integrated visual-stack run (PR #204, workflow run `53301331387`) found that `ovmf-control-center.png` and `ovmf-launcher.png` both showed the Files Manager surface rather than the named overlays. The existence of image files and a successful workflow conclusion therefore did not prove that Control Center or Launcher had opened. Those captures are not accepted as evidence of those states.

The follow-up OVMF path must start pointer movement from the actual initialized screen position, use the published Control Center hit target, wait for explicit pointer/keyboard state markers, and verify that the expected screen regions changed relative to the desktop baseline. Until that exact-head workflow passes and its resulting images are inspected, Control Center and Launcher OVMF visual validation remain **UNVERIFIED**.

