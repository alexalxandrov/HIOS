# HIOS Target 001 — owner-reported boot observation (2026-12-26)

Status: **BOOT REPORTED; visual and input qualification remain open.**

## Observation received

The project owner reports that the current HIOS test image starts and reaches visible graphical output on the target machine. The reported screen state is:

- desktop output is monochrome;
- the rendered interface appears visibly pixelated/coarse;
- no usable keyboard input is available;
- no usable mouse/pointer input is available.

This is an owner report, not an independently captured hardware test record. The exact image SHA-256, source commit used for the boot, selected GRUB entry, negotiated GOP resolution/stride, photograph, and UART log were not included with the observation. Do not attribute this result to a particular image artifact until those identifiers are compared.

## What the current source explains

### Monochrome output is intentional

`bootstrap/src/hios_desktop_boot.c` unconditionally calls `grayscale_surface()` before direct scanout. The current seL4 17.0.0 framebuffer BootInfo payload contains only the common 22-byte fields and does not preserve GOP RGB channel masks. The implementation therefore uses equal R/G/B channels and clears the reserved byte rather than guessing RGB/BGR channel order.

This is expected Stage 1 behavior, not evidence of a failed color renderer. Do not remove the grayscale conversion until the boot contract transports and validates the actual GOP pixel format/channel masks and scanout readback covers each supported format.

### Keyboard and pointer input are not connected yet

`services/input` currently contains a bounded host-testable event broker and USB HID boot-report decoders. It does not provide a physical xHCI controller driver, PCI discovery/configuration, DMA/interrupt delivery, USB device enumeration, HID interface discovery, or desktop event routing. Stage 1 is a static visual preview and explicitly labels input as not active.

The Target 001 inventory also lists distinct device paths: an AT-compatible keyboard, Synaptics I2C touchpad, Wacom HID pen/finger interface, and Intel xHCI controller. They must be qualified separately; a USB HID report decoder alone cannot make these physical devices work.

### Pixelation is not yet root-caused

The Stage 1 boot preview uses a built-in 5×7 bitmap glyph table and one-pixel text drawing for several labels. This explains coarse text and icon edges, but does not by itself prove why the entire screen looks pixelated. The renderer creates a surface at the negotiated GOP width and height; actual mode, pitch, panel scaling, and the photographed output must be checked before changing rasterization or scaling code.

## Next engineering gates

1. Preserve this bootable baseline. Record the exact image SHA-256 and source commit, selected GRUB profile, and actual GOP width, height, and pitch from the boot log.
2. Capture one full-screen photograph. Compare the photo with the reported GOP mode before changing surface geometry, scaling, or rasterization.
3. Implement a versioned framebuffer BootInfo extension that carries the real GOP pixel format/channel masks. Validate RGBX/BGRX (and any other explicitly supported format) with host tests and independent scanout readback; only then enable color.
4. Continue text-quality work through the existing A8 coverage path and the reviewed font-service direction. Keep the tiny built-in fallback and validate output with deterministic golden images.
5. Implement physical input as a separate workstream: establish the target's actual keyboard path first, then xHCI/USB HID with the required PCI, DMA and interrupt contracts; separately handle I2C-HID touchpad and Wacom interfaces. Finally route broker events through focus, hit testing, pointer and keyboard handling in the desktop.

## Qualification boundary

A visible boot desktop confirms progress beyond the diagnostic-only framebuffer stage. It does not qualify color correctness, display scaling, the input stack, a window manager, or a complete interactive desktop. Host tests and QEMU/OVMF results must remain distinct from physical-device evidence.
