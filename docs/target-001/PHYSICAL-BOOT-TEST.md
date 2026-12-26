# HIOS Target 001 — physical UEFI boot test

## Current CI candidate (not yet tested on Target 001)

- Source commit: `78ae425016d8b854b9fd7cb4e2126aafa973a272`
- UEFI/OVMF workflow: [run #52008846857](https://github.com/alexalxandrov/HIOS/actions/runs/52008846857)
- Image: `hios-uefi-usb.img`, 128 MiB raw GPT/FAT32.
- SHA-256: `eb3e93de56afecc609224faf2cf9b74f37101ff277270ba77f21246b4db30359`
- Secure Boot: unsigned developer image, not Secure Boot qualified.
- QEMU/OVMF validation: keyboard and PS/2 mouse make/break, motion and left click pass; ten independent cold boots pass.
- Physical Target 001 boot: **not performed with this image**. This section does not authorize writing a USB or changing firmware settings.

This candidate includes the bounded i8042 AUX mouse enable path. The internal Synaptics touchpad remains I2C-HID and is not supported by the PS/2 driver. A separate host-side HID-over-I2C descriptor and scalar-field parser exists, but there is no physical I2C controller driver or touchpad access.

## Test image

- Artifact workflow: [HIOS UEFI GRUB2 / OVMF boot-chain prototype](https://github.com/alexalxandrov/HIOS/actions/runs/51991471724)
- Source commit: `d3dafd6c36220880038c635176dffe77b89fc3e0`
- Image: `hios-uefi-usb.img`, 128 MiB, raw GPT with one FAT32 EFI System Partition.
- SHA-256: `97d6e0913aaf6fde561ac36ec7f5b83a21b9bb802c017ccebb9b370e19c38aae`
- Secure Boot: **unsupported** for this unsigned developer image. Disable Secure Boot for this test; keep UEFI boot enabled and legacy/CSM disabled.

## Write the USB

The raw image overwrites the selected USB device. Verify the target device by model and capacity; never guess the device name and never write to a partition such as `/dev/sdX1`.

1. Inspect devices and mounts:

   ```sh
   lsblk -o NAME,SIZE,MODEL,TRAN,TYPE,MOUNTPOINTS
   ```

2. Unmount any mounted partitions belonging to the chosen USB device.
3. Write the complete image to the whole device (replace `/dev/sdX` with the verified USB device):

   ```sh
   sudo dd if=hios-uefi-usb.img of=/dev/sdX bs=4M status=progress conv=fsync
   sync
   ```

4. Safely remove and reconnect the USB device.

## Firmware and GRUB selection

- Use the firmware one-time boot menu and select the UEFI USB device.
- The image presents two GRUB profiles:
  - **HIOS - Standard UEFI / COM1 (OVMF)** — conventional COM1 debug port.
  - **HIOS - HP EliteBook x360 1030 G4 / KT UART 0x4060** — Target 001-specific KT redirection port.
- On the HP EliteBook x360 1030 G4 Target 001, select the second profile. The GRUB menu timeout is five seconds; use the arrow key immediately if needed.

This image is a developer boot image, not an installer. It has no Secure Boot signature. Do not enable disk-install or storage experiments as part of this test.

## Initial acceptance checks

Observe and record:

1. UEFI discovers and starts the removable device.
2. GRUB menu appears and the Target 001 profile can be selected.
3. seL4/HIOS reaches the GOP boot screen without reset, triple fault or hang.
4. Stage 1 desktop composition appears (wallpaper, window, menu bar and Dock).
5. The final idle-loop checkpoint is reached.

The expected serial/debug markers include:

- `HIOS_PC_BOOTED display=gop`
- `HIOS_DESKTOP_STAGE1_READY composition=wallpaper+window+menubar+dock`
- `HIOS_DIAG_STAGE final_idle_loop`
- `HIOS_GOP_PTE_AUDIT device=1 ... xd=1 ... pat_index=3 ... memory_type=UC`

The Target 001 profile uses the KT redirection address `0x4060`. If a compatible capture path is available, save the serial output from that port. Otherwise photograph the boot screen and record the last visible phase.

## Report the result

Record the device model, BIOS/UEFI version, Secure Boot state, selected GRUB entry, negotiated resolution, whether the desktop and idle-loop checkpoint appeared, and any error or reset. For an initial pass, perform one complete boot; after it succeeds, repeat at least two cold boots to catch firmware-state dependence.

The desktop is currently a visual bring-up checkpoint, not a fully interactive environment. Physical keyboard/mouse event routing, scanout ownership transfer to Display Service, Secure Boot, and full hardware qualification remain out of scope for this test.
