# Stage 2 execution ledger

- Status: IN PROGRESS — GF-1, bounded GF-2 geometry/material clipping, IN-1/IN-2 host decoders, Display control-plane TCB and GOP PTE audit are integrated into `main`.
- Started: 2026-12-26
- Base: Stage 1 accepted commit `8eedc1798b8f5acf6539a67def102f93e8b374b9`
- Integrated milestones: PR #98 (GF-1), #106 (Input Broker/HID), #109 (polygon/cubic paths), #111 (resident Display control plane), #112 (GOP PTE audit), #113 (rounded blur clipping), #115 (1–8-page child/service RX and debug profile).
- Scope: graphics foundation, input architecture, display/compositor, materials, desktop integration, sensors and qualification.
- Stage 2 is a set of incrementally merged work packages; this ledger tracks remaining work and acceptance gates.

## Operating rules

1. Preserve the accepted seL4 foundation and existing security boundaries.
2. Keep the bounded software renderer as a permanent fallback.
3. Evaluate donor code component-by-component: exact license, provenance, dependencies, runtime assumptions, and security boundary compatibility.
4. Keep host-testable pure code separate from hardware-specific services.
5. Do not claim hardware support based only on host or QEMU tests.
6. Stop for owner decisions on irreversible or conflicting architecture choices, and for physical tests when the next acceptance gate requires Target 001.

## Work packages

| Package | Scope | State / gate |
|---|---|---|
| GF-1 | Coverage masks, antialiasing primitives, A8 text foundation | **MERGED #98** — deterministic pixel tests, ASan/UBSan, 17/17 CTest |
| GF-2 | Path rasterization, clipping, transforms, gradients | **PARTIAL MERGED #109/#113** — bounded polygon and single-contour cubic path fill plus rounded-silhouette blur clipping; 132 assertions, ASan/UBSan, 17/17 CTest. Adaptive subdivision, multiple contours, transforms, strokes, gradients and golden images remain |
| GF-3 | Text raster pipeline and shaping adapter boundary | Font fixtures, Unicode, fallback and untrusted-font fuzz tests |
| GF-4 | HiDPI and color pipeline | Scale and color conversion tests |
| IN-1 | Input event ABI and Input Broker model | **MERGED #106** — ordering, capability, timestamp, overflow and malformed-event tests |
| IN-2 | Keyboard/mouse physical input | **PARTIAL — HOST + seL4/QEMU + UEFI/OVMF EVENT PATH VALIDATED** — Set-1 keyboard and PS/2 mouse decoders, i8042 polling, bounded A8/D4/F4 mouse enable with ACK/RESEND, key-byte preservation and Stage 1 pointer/shell bridge. Exact-head host ASan/UBSan + CMake/CTest PASS; QEMU boot and Supervisor rollback PASS; UEFI/OVMF serial proves AUX ACK, keyboard A make/break, pointer motion and left click down/up; ten fresh-variable cold boots pass. Physical Target 001 input remains unverified; Synaptics I2C-HID descriptor, usage/collection layout and signed/unsigned bitfield extraction are implemented and host-tested; physical LPSS/DesignWare bus, touchpad descriptor and multitouch normalization remain open, as do Wacom, xHCI, IRQ/DMA and isolated Input TCB. See [input bring-up plan](../target-001/INPUT-BRINGUP-PLAN.md) and [Synaptics I2C-HID plan](../target-001/I2C-HID-SYNA30A0-PLAN.md) |
| DS-1 | Display service isolation and buffer protocol | **PARTIAL MERGED #111** — resident Display TCB, separate CSpace/VSpace/ASID, private IPC page, response Notification, quotas and rollback. Zero GOP/framebuffer/device-memory caps; Bootstrap remains scanout writer |
| WX-1 | X64 W^X and GOP PTE policy | **PARTIAL MERGED #107/#112/#115** — child/service 1–8-page RX mapping, per-frame sealing, GOP Execute denial and effective leaf-PTE XD/UC readback; formal proof, X86-32 and arbitrary alias closure remain |
| WM-1 | Window manager and shell interaction | **PARTIAL — STAGE 1 INPUT BRIDGE** — pointer movement/left-click hit testing and keyboard navigation/Launcher query route into existing shell models; window manager, app lifecycle and full focus/input policy remain open |
| LG-1 | Liquid Glass materials and animation | **PARTIAL MERGED #113** — rounded backdrop blur is coverage-clipped; animation, golden-image and performance qualification remain |
| HW-1 | Physical Target 001 boot and sensors/power | **OWNER-REPORTED VISIBLE BOOT; QUALIFICATION OPEN** — monochrome/pixelated desktop reported; no working keyboard or mouse. Exact image identity, GOP mode, photograph and UART evidence still need capture. QEMU/OVMF 10/10 results remain separate from physical evidence. See [physical boot test](../target-001/PHYSICAL-BOOT-TEST.md) and [owner observation](../target-001/PHYSICAL-BOOT-OBSERVATION-20261226.md) |

## First implementation slice: GF-1

Add a bounded 8-bit coverage-mask primitive to the existing software graphics core without changing the existing 1-bpp glyph ABI. This is the first reusable foundation for antialiased glyphs and vector edges. It validates geometry, stride, buffer length, premultiplied color, and source/destination overlap before writing pixels.

The primitive is backend-neutral. Future FreeType or path-rasterizer adapters can feed coverage masks without coupling the core to a third-party library.

## Validation record

- Source changes are committed separately from Stage 1.
- Host compilation and tests must pass before hardware qualification.
- QEMU/OVMF validation does not prove physical input, color channel correctness, GPU acceleration, or sensor availability.

## Input foundation: IN-1

Added a portable, bounded, single-owner Input Broker core. It defines a versioned event ABI for device lifecycle, pointer motion/buttons/scroll, keyboard usage events, Unicode text, touch, pen, and system buttons. The queue assigns monotonic sequence numbers, validates device capabilities and timestamps, rejects malformed events, reports overflow without overwriting queued input, and preserves active-device state when a removal event cannot be queued.

This is a host-testable model only. It does not yet include xHCI, USB HID report parsing, I2C-HID, keyboard layout translation, Bluetooth, seL4 IPC transport, focus policy, or physical-device support. The owning service must serialize access to this single-owner core.


## Font donor decision

The donor review rejects upstream stb_truetype as an in-process parser for untrusted font files because its own header warns that offsets are not range-checked and malformed fonts can cause arbitrary memory reads. FreeType 2 + HarfBuzz are the preferred candidates for a separately isolated Font Service, pending exact module, license, dependency, memory-budget and fuzzing review. No third-party font code has been imported.

## USB HID boot report decoding

Added pure, host-testable USB HID boot-protocol keyboard and mouse report decoders. Keyboard reports produce modifier/key transitions and reject rollover, duplicate usages, reserved-byte corruption, and out-of-range usages without changing decoder state. Mouse reports produce relative pointer deltas, button transitions, and optional wheel deltas. Both decoders publish an entire report's events atomically through the broker; if the queue is full, the decoder state is not advanced and the caller must retain/retry the raw report.

This does not implement xHCI, USB enumeration, HID descriptor parsing, interrupt transfers, DMA, PS/2, I2C-HID, Bluetooth, touchpad gestures, or physical-device qualification.

## Vector rasterization foundation

Added a bounded even-odd polygon fill primitive using 16.16 fixed-point vertices, caller-supplied intersection workspace, scanline intersection sorting, and adaptive 2x2/4x4 supersampled coverage. The renderer clips to the destination surface, bounds coordinate range and work area, rejects overlapping buffers, and blends through the shared 8-bit coverage-mask path. This is a polygon rasterizer foundation; Bézier path commands, transforms, gradients, stroke joins/caps, multiple contours, and full path semantics remain future work.

## Cubic path command layer

Added a bounded single-contour path API with move, line, cubic Bézier, and close commands. Cubic segments are flattened into 16 fixed subdivisions using 16.16 fixed-point de Casteljau interpolation and rendered by the polygon coverage rasterizer. The path workspace is caller-owned and fixed-capacity. This provides smooth rounded-geometry primitives for future Dock, window and panel rendering. Adaptive curve subdivision, multiple contours/holes, affine transforms, strokes, joins/caps and gradients remain future work.

## Liquid Glass rounded-edge correction

The glass panel path now applies a 4x4 coverage mask to the blur itself, not only to tint and border. Pixels outside the rounded panel retain the original backdrop; edge pixels blend the blurred backdrop by fractional coverage. Tint, reflection and the one-pixel border use the same coverage model. This removes the previous hard pixel corner and avoids blurring the backdrop outside the panel's rounded silhouette.
