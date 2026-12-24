# HIOS GOP display-mode policy and bounded early framebuffer

Status: merged in PR #37 as main commit 0a535f74c92d9fff807d85d5e805dde08f548d93. Post-merge host, QEMU and UEFI/OVMF passed; ten EDID-preferred OVMF boots confirmed 1920×1080×32 and 495 mapped pages. Physical Target 001 GOP/1080p validation is still pending. This document does not select a final graphics architecture.

## Target facts

The sanitized Target 001 inventory records an HP EliteBook x360 1030 G4, Intel UHD Graphics 620, an internal eDP panel, and a 1920×1080 native mode as observed from Linux. That does not prove the system firmware exposes a 1920×1080 Graphics Output Protocol (GOP) mode to the HIOS boot chain.

The latest main-branch OVMF evidence is different: it reports GOP 1280×800×32 with a pitch of 5120 bytes. Treat each mode as a runtime handoff fact, not a hard-coded property of the panel.

## Mode selection policy

The GRUB Multiboot2 payload preference is:

1. 1920×1080×32, when exposed by the current firmware video driver;
2. 1280×800×32 as a known, tested fallback;
3. firmware auto fallback if neither explicit mode is offered.

GRUB's video payload interface accepts a mode or a list of candidate modes; the bootloader, not the post-handoff HIOS root task, must select a GOP mode before transferring control to the kernel. After handoff, HIOS validates and uses the actual Multiboot2 framebuffer address, width, height, pitch, bpp and type. It must never infer the selected mode from the requested GRUB string.

A successful boot at 1280×800 remains valid fallback behaviour; it must not be reported as a 1080p success.

## Early diagnostic surface

The diagnostic panel currently renders:

- 80 text columns × 16 rows;
- 5×7 glyphs enlarged 2×;
- 12×16-pixel cells;
- 960×256 pixels, with an 8-pixel top offset;
- total vertical coverage: 264 scanlines.

The early root task maps only the bytes touched by this diagnostic rectangle, including the real framebuffer pitch. It does not map the entire framebuffer and does not implement a desktop compositor or GPU driver.

| GOP mode | Pitch | Framebuffer size | Required diagnostic bytes | Page-aligned mapping | 4-KiB frames |
|---|---:|---:|---:|---:|---:|
| 1280×800 | 5,120 | 4,096,000 | 1,350,400 | 1,351,680 | 330 |
| 1600×900 | 6,400 | 5,760,000 | 1,687,040 | 1,687,552 | 412 |
| 1920×1080 | 7,680 | 8,294,400 | 2,023,680 | 2,027,520 | 495 |

The existing virtual mapping window is bounded to one 2-MiB page-table span (512 4-KiB frames). A larger mode such as 2560×1440 exceeds that bound for the current diagnostic rectangle and is rejected by the planner. The early path fails closed instead of mapping outside the reserved span.

## Implementation and validation

bootstrap/src/hios_framebuffer.c contains the shared bounded geometry routine; the same source is linked into the freestanding root task and compiled into a host C test with -Wall -Wextra -Werror. Test cases cover 1280×800, 1600×900, 1920×1080, an over-limit 2560×1440 mode, invalid pitch, unsupported pixel formats, unaligned bases, overflow and null arguments.

The UEFI/OVMF qualification keeps an unmodified default-mode run to check the 1280×800 fallback. Ten independent cold starts with a 1920×1080 EDID preference all showed the actual 1920×1080 BootInfo resolution, pitch 7680 and exact 495-page diagnostic mapping, followed by pixel readback and final idle loop. These results passed on PR #37 and post-merge main commit 0a535f74c92d9fff807d85d5e805dde08f548d93.

## Explicit limits

- QEMU EDID validation is emulator evidence, not proof of Target 001 firmware behaviour.
- The panel's Linux native mode and UEFI GOP mode list are not interchangeable facts.
- The early framebuffer remains a bounded boot diagnostic target, not a full display service.
- There is no Intel UHD 620 native acceleration driver, compositor, window manager, input integration or desktop here.
- Do not modify firmware, Secure Boot, EFI variables, internal storage or the owner's Kali installation to force a mode.
- Confirm the actual mode on physical Target 001 only during the separately approved external-media boot.
