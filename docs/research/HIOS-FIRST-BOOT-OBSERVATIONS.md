# HIOS first-boot observations

## 2026-12-23 — First physical attempt reached the GRUB UEFI entry marker

**Evidence class:** owner-reported live-screen output from the first HIOS USB boot attempt on the target PC. The output has not yet been captured as a retained serial/video artifact.

Observed output, preserved verbatim:

```text
error: serial port 'com0' isn't found.
error: terminal 'serial' isn't found.
error: terminal 'serial' isn't found.
HIOS_GRUB_UEFI_ENTRY
```

### What this establishes

- The UEFI removable-media path reached the HIOS GRUB EFI configuration far enough to emit the custom `HIOS_GRUB_UEFI_ENTRY` marker.
- This is the first owner-reported physical-device observation in the boot sequence; it is distinct from the earlier 10/10 hosted OVMF cold-boot evidence.
- The GRUB serial-console diagnostics show that the configuration attempted to use `com0` / the `serial` terminal, but GRUB could not find that serial port/terminal on this machine. These diagnostics are not, by themselves, proof that the boot chain failed.

### What this does not establish

- It does **not** yet prove that GRUB handed off to Multiboot2, that seL4 started, that HIOS validated physical BootInfo, or that the framebuffer banner was rendered.
- It does **not** satisfy the first-boot acceptance marker `HIOS_PC_BOOTED`.
- It does not qualify the display, keyboard, storage, Secure Boot, TPM, recovery path or any other hardware subsystem.

### Next diagnostic gate

1. Preserve the next screen/output exactly, including any line after `HIOS_GRUB_UEFI_ENTRY`.
2. Determine whether GRUB continues to the kernel handoff or stops at its menu/configuration.
3. Inspect the generated `grub.cfg` and serial-terminal setup; make serial output optional with a working console fallback rather than treating a missing COM port as a required boot device.
4. Do not change firmware settings, Secure Boot, EFI NVRAM/BootOrder or the internal Kali disk as part of this diagnosis.

**Current result:** `UEFI → GRUB EFI entry` observed; `GRUB → Multiboot2 → seL4 → HIOS_PC_BOOTED` remains unverified.
