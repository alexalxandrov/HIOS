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

## Follow-up — execution stopped after the entry marker

The owner confirmed that the display remained stuck on `HIOS_GRUB_UEFI_ENTRY`; no subsequent GRUB marker or kernel output was observed.

The exact GRUB script embedded by the candidate workflow prints that marker immediately before:
```grub
search --no-floppy --label --set=root HIOSBOOT
multiboot2 /boot/sel4kernel
module2 /boot/hios-rootserver
boot
```

Therefore, the visible output alone cannot distinguish a stall/failure in `search` from the following kernel-load step. The serial-console errors are emitted before the entry marker and are separately addressed by making serial optional.

A diagnostic candidate has been committed to `feature/persistent-supervisor-tcb-prototype` as `aec60e488e1ddfc6fee97bd2ff677cda01e3404e`. It:
- attempts COM0 only conditionally and retains the default console if serial is unavailable;
- emits separate markers around the volume search, Multiboot2 kernel load, root-task module load and final handoff;
- makes the OVMF workflow require the new stage markers.

Validation update: bootstrap/QEMU run [#233](https://github.com/alexalxandrov/HIOS/actions/runs/51375525428) passed native build and the existing disposable-QEMU checks. UEFI/OVMF run [#48](https://github.com/alexalxandrov/HIOS/actions/runs/51375525573) failed during image assembly because `grub-mkimage` was asked to include a nonexistent `exit.mod`; OVMF did not run. This is a build-script failure, not a hardware or GRUB runtime result. The correction is commit `75cc1c1af07028f0b900fd16d89721b289bf0f75`: replace the nonexistent module with the available `halt` module and run `grub-script-check` before image generation. Bootstrap/QEMU run #234 and UEFI/OVMF run #49 are in progress. No diagnostic candidate has been written to the USB.

**Current physical observation:** screen remains at `HIOS_GRUB_UEFI_ENTRY`; the next-stage failure location is not yet isolated.

