# Stage 1 — User Acceptance and Completion Record

**Status: PASSED — user-confirmed physical boot and visual acceptance**  
**Recorded: 2026-12-26**  
**Repository:** `alexalxandrov/HIOS`  
**Working branch:** `feature/tahoe-dark-design-tokens-20261225`  
**Pull request:** [#96 — HIOS Stage 1 boot graphics + Tahoe-inspired desktop shell](https://github.com/alexalxandrov/HIOS/pull/96)

## User acceptance

The project owner confirmed that the Stage 1 result is working correctly and explicitly declared Stage 1 passed.

The boot graphics are visible and the delivered image boots successfully on the user's target setup. The user accepts the current result as the Stage 1 milestone.

The remaining pixelated appearance — including the Dock and other desktop elements — is acknowledged and intentionally deferred to Stage 2. It is not a blocker for Stage 1 acceptance.

## Stage 1 deliverable

- UEFI/GOP boot path displays the HIOS desktop composition.
- The desktop shell includes the wallpaper, window chrome, menu bar, Dock, Control Center and related overlays.
- The erroneous X-shaped Control Center placeholder glyph was replaced with the three-slider glyph and covered by a 49-cell regression test.
- A bootable GPT/FAT32 UEFI image was produced and delivered as a ZIP containing a single 128 MiB IMG:
  - Archive: `HIOS-Stage1-UEFI-image.zip`
  - Image: `HIOS-Stage1.img`
  - SHA-256: `2b8742fdda55d844ee783f685b6bb53f2dbb85482b4ba6b03e71cfd443585fff`

## Automated validation evidence

The tested code tree was `ce4002fdfb22d208760d213594c34cef8b5b562e`. All four exact-head CI workflows passed:

- [Graphics Host Core](https://github.com/alexalxandrov/HIOS/actions/runs/51926805401): strict GCC regressions, ASan/UBSan, CMake/CTest 15/15; Menu Bar renderer 88 checks, including all 49 cells of the slider glyph.
- [Native bootstrap/QEMU](https://github.com/alexalxandrov/HIOS/actions/runs/51926805362): 10/10 cold boots; all four Supervisor timeout/rollback fault-injection scenarios passed.
- [UEFI/GRUB2/OVMF](https://github.com/alexalxandrov/HIOS/actions/runs/51926805383): GPT/FAT32 image built; 10/10 cold OVMF boots reached the Stage 1 desktop marker; 588 GOP banner pixels read back per run; desktop scanout readback checksum `0x80f680cb20342c11`.
- [Host-side Python tests](https://github.com/alexalxandrov/HIOS/actions/runs/51926805353): passed.

Documentation-only changes followed the tested code commit; the tested implementation was not changed by those documentation updates.

## Explicitly deferred to Stage 2

- Replace the current pixelated visual treatment with a higher-fidelity desktop presentation.
- Improve Dock and icon rendering, resolution/scale handling, typography, edge quality and visual consistency.
- Continue refinement toward the intended HIOS/Tahoe-inspired visual direction.

Stage 1 acceptance does **not** claim that Stage 2 visual refinement is complete, nor that the current boot profile already has physical keyboard/mouse interaction or fully validated color output. Those remain separate engineering work.

## Stage boundary

Stage 1 is closed as a user-accepted boot-graphics milestone. Stage 2 is **not started** by this record. No Stage 2 implementation work is authorized or implied here.
