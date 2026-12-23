# HIOS UEFI framebuffer metadata handoff

**Status:** UEFI metadata handoff, device-Untyped coverage audit, bounded framebuffer banner write, and pixel-by-pixel readback passed in ten cold hosted OVMF runs; hardware qualification remains open.
**Pinned kernel:** seL4 17.0.0 X64, source commit `62e345c240a15671484530b4e6e069ce266c28d7`.
**Feature branch:** `feature/grub-uefi-ovmf-prototype`, PR #31.

## Verified chain

1. The seL4 Multiboot2 header now contains exactly one mandatory framebuffer request tag: type 5, flags 0, size 20, with width/height/depth set to zero (loader-selected mode).
2. The generated kernel ELF is checked by `tools/verify_multiboot2_framebuffer_header.py`. It validates the header checksum, length, tag alignment, the unique required request and the end tag.
3. GRUB2 EFI is built with `efi_gop` and `video_fb`; the UEFI configuration sets `gfxmode=auto` and `gfxpayload=keep`.
4. In OVMF, the pinned seL4 kernel reports `Got framebuffer info in multiboot2.` and parses the type-8 framebuffer information tag.
5. seL4 copies the common 22-byte framebuffer record into an extra BootInfo chunk with ID `SEL4_BOOTINFO_HEADER_X86_FRAMEBUFFER` (ID 4).
6. HIOS root task walks the extra BootInfo chunk sequence with bounds checks, validates the framebuffer record and reports `HIOS_FRAMEBUFFER_INFO_READY`.
7. The root task audits the BootInfo Untyped descriptors without modifying them and identifies a device-Untyped covering the full page-rounded framebuffer range.
8. The initial task retypes eight 4-KiB device frames, maps them at virtual `0x580000` with RW/NX rights and the x86 UC memory attribute, and writes the `HIOS_PC_BOOTED` 5×7 banner. The device cap is not transferred to a service CSpace.

The 22-byte payload layout in the pinned kernel is:

- `uint64_t addr` — physical framebuffer base;
- `uint32_t pitch`, `width`, `height`;
- `uint8_t bpp`, `type`.

The extra BootInfo sequence starts at `seL4_BootInfoFrameSize` after the base BootInfo frame. The root-task parser validates the complete extra-chunk boundaries before reading the framebuffer payload.

## Evidence

Bootstrap build and disposable QEMU:
- [Run #51350298505](https://github.com/alexalxandrov/HIOS/actions/runs/51350298505) — successful.
- Commit: `c0b18d07c5d172cec0f0d75e974f76082614b7fb`.

UEFI/OVMF metadata and first-banner write:
- [Run #51356117694](https://github.com/alexalxandrov/HIOS/actions/runs/51356117694) — successful.
- Workflow commit: `17a6eab79f86140fb593f963882d858142b423e7`; bootstrap artifact source commit: `50ac5f63a54f2ede6d9ebf7ea1f4ec4e9895ca3d`.
- Kernel physical interval: `[0x100000, 0xa13000)`.
- Rootserver module interval: `[0x1992000, 0x23a5000)`; intervals do not overlap.
- Framebuffer reported by seL4: address `0x80000000`, pitch `5120`, resolution `1280x800`, `32 bpp`, type `1`, length `4096000` bytes.
- Device-Untyped cap slot `366` covers `[0x80000000, 0xc0000000)`, size bits `30`.
- The initial task mapped eight 4-KiB pages at virtual `0x580000`, rights RW/NX, memory type UC, no capability delegation.
- The root task read all 588 pixels back, compared every pixel against the expected monochrome 5×7 glyph matrix, and emitted `HIOS_FRAMEBUFFER_PIXELS_READY width=84 height=7 white_pixels=200 checksum=0xa274bbad52080b27`.
- [UEFI workflow run #51360920186](https://github.com/alexalxandrov/HIOS/actions/runs/51360920186) passed 10/10 independent cold boots, each with a fresh OVMF variables copy and identical pixel checksum.
- `HIOS_PC_BOOTED` is emitted only after the readback succeeds.
- The framebuffer is mapped only for the first banner; no display service, compositor, input service or general renderer exists.

## Scope and limitations

This proves transfer and validation of framebuffer metadata, device-Untyped coverage, a bounded frame mapping, banner writes, and pixel-by-pixel readback in the disposable OVMF environment. It does **not** prove a physical GOP handoff or physical display output on Target 001. Ten independent cold OVMF runs passed in workflow run #51360920186.

Current mapping contract:
- only eight 4-KiB device frames (32 KiB) are retyped for the first banner;
- the entire page-rounded range is first checked against BootInfo device-Untyped descriptors;
- mapping is in the initial task's VSpace only, with RW/NX rights and x86 Uncacheable (UC) memory type;
- the device-Untyped and derived frame capabilities are not copied into a service CSpace;
- the banner write occurs after the finite service/fault/restart bootstrap experiment.

The mapping is not a display driver or a general framebuffer allocator. No display service, compositor, input service or graphics acceleration exists. Do not infer RGB channel masks from the BootInfo record: the pinned seL4 type retains only the common 22-byte fields. The 5×7 banner is restricted to the RGB 32-bpp mode currently selected by OVMF.

Do not infer RGB channel masks from this BootInfo record: the pinned seL4 type retains only the common 22-byte fields. A first diagnostic should use color-independent black/white values or obtain and validate richer pixel-format metadata before introducing a general renderer.

No physical hardware, internal disk, EFI NVRAM, BootOrder, firmware or Secure Boot state was modified by these tests.
