# HIOS UEFI framebuffer metadata handoff

**Status:** implemented and tested in hosted OVMF, metadata-only.
**Pinned kernel:** seL4 17.0.0 X64, source commit `62e345c240a15671484530b4e6e069ce266c28d7`.
**Feature branch:** `feature/grub-uefi-ovmf-prototype`, PR #31.

## Verified chain

1. The seL4 Multiboot2 header now contains exactly one mandatory framebuffer request tag: type 5, flags 0, size 20, with width/height/depth set to zero (loader-selected mode).
2. The generated kernel ELF is checked by `tools/verify_multiboot2_framebuffer_header.py`. It validates the header checksum, length, tag alignment, the unique required request and the end tag.
3. GRUB2 EFI is built with `efi_gop` and `video_fb`; the UEFI configuration sets `gfxmode=auto` and `gfxpayload=keep`.
4. In OVMF, the pinned seL4 kernel reports `Got framebuffer info in multiboot2.` and parses the type-8 framebuffer information tag.
5. seL4 copies the common 22-byte framebuffer record into an extra BootInfo chunk with ID `SEL4_BOOTINFO_HEADER_X86_FRAMEBUFFER` (ID 4).
6. HIOS root task walks the extra BootInfo chunk sequence with bounds checks, validates the framebuffer record and reports `HIOS_FRAMEBUFFER_INFO_READY`.

The 22-byte payload layout in the pinned kernel is:

- `uint64_t addr` — physical framebuffer base;
- `uint32_t pitch`, `width`, `height`;
- `uint8_t bpp`, `type`.

The extra BootInfo sequence starts at `seL4_BootInfoFrameSize` after the base BootInfo frame. The root-task parser validates the complete extra-chunk boundaries before reading the framebuffer payload.

## Evidence

Bootstrap build and disposable QEMU:
- [Run #51350298505](https://github.com/alexalxandrov/HIOS/actions/runs/51350298505) — successful.
- Commit: `c0b18d07c5d172cec0f0d75e974f76082614b7fb`.

UEFI/OVMF:
- [Run #51350785047](https://github.com/alexalxandrov/HIOS/actions/runs/51350785047) — successful.
- Commit: `e5481a630e0e1f0b2995e1eac1c1ea2a797ffa33`.
- Kernel physical interval: `[0x100000, 0xa13000)`.
- Rootserver module interval: `[0x1992000, 0x23a5000)`; intervals do not overlap.
- Framebuffer reported by seL4: address `0x80000000`, pitch `5120`, resolution `1280x800`, `32 bpp`, type `1` (RGB), length `4096000` bytes.
- HIOS root task emitted `HIOS_FRAMEBUFFER_INFO_READY`; CI parsed it and emitted `HIOS_UEFI_FRAMEBUFFER_HANDOFF_READY`.

## Scope and limitations

This proves transfer and validation of framebuffer metadata in the disposable OVMF environment. It does **not** prove a physical GOP handoff on Target 001, establish the corresponding physical memory as safe to map, or perform any framebuffer memory access.

The current root task does not map or write the physical framebuffer. No display banner, pixel renderer or display service exists yet. The first-pixel gate must separately establish:

- which device Untyped capability (if any) safely covers the entire framebuffer range;
- exact page alignment, size and memory-type/cache attributes for mapping on x86_64;
- minimal read/write, non-executable authority retained by the trusted first task only;
- no framebuffer/device capability transfer into service CSpaces in the first-boot profile;
- a bounded black/white test pattern and visible `HIOS_PC_BOOTED` banner in QEMU/OVMF before considering physical hardware.

Do not infer RGB channel masks from this BootInfo record: the pinned seL4 type retains only the common 22-byte fields. A first diagnostic should use color-independent black/white values or obtain and validate richer pixel-format metadata before introducing a general renderer.

No physical hardware, internal disk, EFI NVRAM, BootOrder, firmware or Secure Boot state was modified by these tests.
