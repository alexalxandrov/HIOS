# ADR-0005: Graphics and input bring-up

- Status: PROPOSED
- Date: 2026-12-20
- Decision owner: HIOS project owner

## Context

The target contains Intel UHD Graphics 620 (PCI ID 8086:3ea0), currently using Linux i915. The internal eDP panel is connected and reports 1920x1080. Linux exposes DRM card0 and renderD128. The graphics collector did not establish OpenGL/Vulkan runtime capability because glxinfo was unavailable.

The target also exposes:
- Synaptics I2C touchpad SYNA30A0:00 / 06CB:CD74;
- Wacom HID device 056a:4898 with pen and finger input interfaces;
- AT keyboard and ACPI buttons;
- internal HP camera using UVC;
- Intel AX200 Bluetooth over USB.

## Proposed bring-up order

1. Use UEFI GOP or another documented firmware framebuffer path for initial visible output.
2. Build a minimal HIOS framebuffer/display service with strict ownership of the scanout memory.
3. Define HIOS display surfaces, input events, keyboard layouts, pointer, touch, pen, and window contracts.
4. Implement a small native compositor/window manager and software rendering first.
5. Add display mode discovery and EDID handling.
6. Research Intel i915/DRM and Mesa as selective donor sources for UHD 620 acceleration.
7. Port only the required graphics components through HIOS-native interfaces; do not import the whole Linux graphics stack by default.
8. Add I2C/HID touchpad and Wacom pen/finger support as isolated services.
9. Validate orientation, hinge, touch, stylus pressure, and multi-touch on the physical convertible.

## Decision

A framebuffer-first, own-graphics architecture is proposed. No GPU driver, compositor, toolkit, or desktop shell has been selected.

## Security consequences

Display services process untrusted surface metadata and pixel buffers. Clients must not be able to map arbitrary physical memory, alter kernel-controlled scanout state, or bypass input focus and permission policy. GPU command submission will be treated as a high-risk interface if acceleration is added.

## Licensing consequences

UEFI GOP use is an interface dependency, not permission to import firmware code. Any Linux DRM, i915, Mesa, HID, or other donor code requires exact source and license review.

## Reversal / migration

The software renderer remains a supported fallback even after hardware acceleration is implemented. GPU-specific backends should be replaceable without changing the application-facing display ABI.


## Updated research findings — graphics and input

UEFI GOP is the correct first display interface for Target 001. The UEFI specification exposes supported modes and linear framebuffer metadata so the OS loader can draw before a high-performance graphics driver is loaded. Capture mode, pixel format, stride, framebuffer base/size before ExitBootServices; reserve and map the framebuffer correctly. Do not call boot-services GOP methods after the firmware transition.

The first HIOS desktop should use a HIOS-owned display service and software compositor. Clients receive bounded shared-memory surface capabilities, never raw physical framebuffer access. The compositor owns scanout, validates dimensions/stride/format and clipping, and enforces focus/input routing. Keep a serial/headless recovery console.

Intel UHD 620 hardware acceleration is a separate, high-cost stage. i915 includes GPU memory management, command submission/synchronization, reset/recovery and Gen9+ firmware components (GuC/HuC/DMC). FreeBSD DRM is a Linux DRM port using linuxkpi and matching FreeBSD kernel sources; this is not a small standalone donor. Intel lists UHD 620 in the 7th–10th Gen driver family and has moved 6th–10th Gen graphics to legacy support (critical fixes/security vulnerabilities only). This is a maintenance concern, not a proof of incompatibility.

Component-OS references: L4Re fb-drv and Mag provide framebuffer/multiplexing ideas; Mag explicitly is not a complete window manager. Redox Orbital provides a display server/window manager/compositor and a VESA driver reference, but no Target 001 UHD 620 acceleration is established. HelenOS framebuffer graphics are useful architecture references, not a modern GPU solution.

Input support must be decomposed: AT-compatible keyboard path (controller not yet confirmed), ACPI buttons, I2C-HID Synaptics touchpad, separate Wacom pen/HID reports, USB HID via xHCI, and orientation/hinge sensors. Do not treat them as one generic HID problem.

**Proposed order:** GOP + serial, software compositor, basic input broker, USB HID after xHCI/DMA safety, then I2C-HID/Wacom, and only later i915/UHD 620 acceleration. This remains a proposal; no compositor, GPU driver or toolkit is selected.


## Owner decision — 2026-12-25

**Status: ACCEPTED — STAGE 1 GOP SOFTWARE DISPLAY.** The project owner explicitly accepted this bounded first-stage implementation on 2026-12-25.

### Accepted scope

1. Capture and validate the UEFI GOP framebuffer metadata already handed through the pinned seL4/Multiboot2 path. Map only the exact page-rounded framebuffer span covered by a validated device-Untyped descriptor, with checked geometry, pitch, arithmetic, page count, CSpace slots and page-table hierarchy.
2. Use a HIOS-owned software staging surface and software renderer. For this bootstrap increment, the initial root task hosts the Display Service logic and is the sole writer of the scanout mapping. No scanout frame or device capability is delegated to child services or applications. This is a bootstrap-hosted display owner, not yet an independently isolated Display TCB.
3. Compose the HIOS dark desktop on CPU: original HIOS wallpaper, menu bar, Dock, Control Center model, application popovers and Launcher model. The first boot is a static desktop preview; there is no physical keyboard/pointer broker or application process launcher in this increment.
4. Restrict the first staging mode to at most 1920×1080 ARGB8888 pixels, at most 2,073,600 pixels, 32-bpp GOP and a full framebuffer mapping within the existing 4,096-page ceiling. Unsupported or larger modes fail closed to the existing diagnostic framebuffer path; they do not expand authority or attempt a partial surface presentation.
5. The current seL4 BootInfo framebuffer record contains only the common 22-byte fields and omits GOP channel masks. Therefore Stage 1 converts the rendered surface to equal-channel grayscale before scanout; RGB/BGR byte order is immaterial. Do not guess channel masks or present colored pixels until a later boot-information change carries and validates the actual GOP pixel format.
6. Retain a serial/headless recovery path. No GPU, PCI, IRQ, DMA, MMIO, NVMe, USB input, Secure Boot change, EFI-variable change, internal-disk write or firmware operation is authorized by this ADR.

### Security and limitations

The root task retains the device-Untyped/framebuffer authority already used by the validated GOP bootstrap path. The desktop renderer receives only the bounded software surface and borrowed component models; no component receives a physical address or seL4 capability. The framebuffer mapping retains the accepted seL4 X64 executable-mapping residual recorded in the GOP execute-policy decision; this ADR does not extend that decision beyond the validated scanout range. Stage 1 is a visible, static shell preview, not a general-purpose interactive desktop and not a production display-service isolation boundary.

### Next gates

- Host geometry and graphics tests, including exact mode limits and scanout conversion.
- Exact-head native bootstrap/QEMU regression and UEFI/OVMF removable-media boot.
- Verify a desktop-composed scanout marker and sampled framebuffer pixel readback before emitting `HIOS_PC_BOOTED`.
- Keep physical USB writing and Target 001 boot as a separate operation requiring a separately identified external medium and explicit approval for that exact write. The internal NVMe remains untouched.
