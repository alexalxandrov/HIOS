# Owner authorization — parallel graphics work

- Date: 2026-12-31
- Status: **AUTHORIZED — PARALLEL UI/GRAPHICS TRACK**
- Scope authority: explicit project-owner instruction in the 2026-12-31 HIOS work session.
- Governing design: `docs/research/HIOS-APPLE-LIKE-DESKTOP-EXPERIENCE-TARGET.md`.
- Existing display boundary: ADR-0005, accepted only for Stage 1 GOP software display.

## Decision

Graphics and desktop UI work may proceed in parallel with filesystem phases FS-09 and FS-10. Filesystem completion is **not** a prerequisite for independent graphics work. This is a bounded work authorization, not a claim that the filesystem, desktop, compositor, or operating system is complete.

This authorization does not change filesystem phase status:
- FS-00 through FS-08: COMPLETE only for their documented bounded acceptance profiles.
- FS-09: PARTIAL; PM-3, PM-4 and PM-5 remain open.
- FS-10: OPEN; the AI-led review remains incomplete and is not independent assurance.
- FS-11: tracked separately; the source-built/terminal-first PR remains a draft until its own acceptance gates pass.

## Authorized work

Proceed with the following non-filesystem-dependent UI milestones:

1. **UI-0 — reference inventory:** create an annotated, original HIOS reference matrix for desktop surfaces, materials and interaction patterns.
2. **UI-1 — design/system contracts:** define dark-only design tokens, software surface/layer contracts, clipping and damage rules, z-order, focus, pointer/key event routing, window geometry and bounded animation policy.
3. **UI-2 — software-rendered shell prototype:** implement and host-test a static/limited-interaction HIOS desktop shell (desktop surface, menu/status bar, Dock, launcher and system panels), then run disposable QEMU/OVMF integration checks where the existing boot path permits.

Work may use the existing HIOS CPU renderer, software surfaces, A8 glyph/font interfaces, scene model and input abstractions. Coordinate with the open terminal-first PR #159: do not duplicate or rewrite its terminal implementation, and avoid conflicting edits to its active paths. Separate feature branches and small reviewable PRs are preferred.

## Mandatory boundaries

- Preserve HIOS's own identity and the owner-selected **dark-only** Tahoe-inspired visual direction. Create original HIOS assets. Do not copy Apple's source, private APIs, fonts, icons, wallpapers, sounds or proprietary assets.
- Keep software rendering as the baseline and fallback. Do not assume GPU acceleration or introduce i915/Mesa, GPU command submission, PCI, DMA, MMIO or IRQ authority under this authorization.
- Respect the currently validated GOP pixel-format contract. Do not guess channel masks or RGB/BGR order; any change to boot metadata or physical scanout format requires its own reviewed implementation and tests.
- No UI client receives raw framebuffer addresses, device capabilities or unrestricted physical-memory mappings. Keep scanout ownership at the already accepted bootstrap boundary until a separately reviewed display-service authority design is approved.
- Keep keyboard/pointer hardware bring-up separate. Host-synthetic input tests are allowed; physical USB/xHCI, I2C-HID, Wacom, touchpad, interrupt or DMA work is not authorized here.
- A File Manager may be prototyped only against a mock/test backend. Its production VFS integration, per-app VFS join/grant/revoke, lifecycle and rollback remain blocked on FS-09 PM-3/PM-4/PM-5 acceptance.
- Do not modify physical disks, EFI variables, firmware, Secure Boot keys or external media, and do not perform physical Target 001 tests under this authorization.

## Required evidence for each UI milestone

- Exact source commit and reproducible build/test commands.
- Host tests for bounds, integer overflow, clipping, surface dimensions/stride, malformed events and stale handles.
- Strict compiler diagnostics and ASan/UBSan where applicable.
- Disposable QEMU/OVMF checks for any boot-integrated changes, with exact-head results and retained logs.
- Explicit distinction between host/emulator evidence and physical hardware qualification.
- Update the relevant UI/graphics design notes and record residual security, performance and accessibility limitations.

## Exit and continuation

UI-0/1/2 may be implemented and reviewed independently of FS-09/FS-10. Do not mark a UI milestone complete until its own evidence is present. UI-3 File Manager/VFS integration remains gated by FS-09. UI-5 Target 001 display qualification remains a separate owner-authorized hardware operation.

No other architecture decision, donor import, filesystem waiver, security-audit waiver or hardware-operation permission is granted by this document.
