# Target 001 input bring-up — passive i8042 / PS/2 first slice

Date: 2026-12-26  
Implementation branch: `feature/input-i8042-bringup-20261226`  
Status: **HOST + QEMU + UEFI/OVMF VALIDATED PROTOTYPE; PHYSICAL INPUT UNVERIFIED**

## Scope of this slice

The first physical input attempt is deliberately limited to the legacy i8042-compatible controller path. It does not attempt to initialize, reset, enable, or reconfigure the controller or attached devices.

The bootstrap requests two exact x86 I/O-port capabilities for ports `0x60` (data) and `0x64` (status), then polls only already-buffered bytes. The capabilities are retained by the initial root task and are not delegated to the Display TCB, Supervisor, child services, or applications. seL4's I/O-port capability is not direction-specific: the issued capability type can authorize port input and output. This implementation calls only `seL4_X86_IOPort_In8`; it does not call an output/write API. No DMA, PCI bus mastering, IRQ, interrupt controller, or device-memory authority is added.

This is a bootstrap-hosted bring-up path, **not** yet an isolated Input Service TCB. Polling is bounded to eight bytes per pass, followed by the existing cooperative yield.

## Implemented components

- `services/input/src/hios_input_ps2.c`: translated Set-1 keyboard scancode decoder, extended-key handling, modifier state, Pause handling, PS/2 mouse packet decoding, button transitions, relative movement, and optional 4-byte wheel packets.
- `services/input/src/hios_input_i8042.c`: passive status/data polling, keyboard/AUX source selection, lazy device registration, bounded reads, controller error accounting, and retry handling under broker queue backpressure.
- `bootstrap/src/main.c`: exact port-cap issuance, TSC-derived monotonic timestamps, bounded polling in the root idle loop, and event delivery to the Stage 1 desktop bridge.
- `bootstrap/src/hios_desktop_boot.c`: software pointer rendering, pointer position clamping, left-button hit testing, shell menu/control-center/launcher routing, and basic keyboard navigation/US-ASCII Launcher query input.
- `tests/c/hios_input_ps2_test.c`: Set-1/extended/Pause decoding, mouse motion/buttons/wheel, i8042 source dispatch, malformed packet handling, and queue-backpressure retry tests.

## Assumptions and current limitations

1. The keyboard path assumes the controller is already exposing translated Set-1 bytes. This code does not program the controller's command byte or change keyboard scan-set configuration.
2. The pointer path recognizes the i8042 AUX status bit and standard 3-byte PS/2 mouse packets in the boot configuration. It does not issue commands to enable a PS/2 mouse or switch an IntelliMouse device into wheel mode.
3. The target inventory lists an AT-compatible keyboard, but this does not yet prove that the physical keyboard is reachable through ports `0x60/0x64` after UEFI handoff. Firmware and hardware behavior must be observed on Target 001.
4. The Target 001 inventory identifies the internal Synaptics touchpad as I2C-HID. This slice does not support that device. Wacom pen/finger reports are also not implemented.
5. USB HID boot-report decoders remain host-tested library code only. There is no xHCI enumeration, transfer-ring, interrupt, or DMA driver in this slice. xHCI work remains gated on the documented IOMMU/DMA/interrupt-remapping safety review.
6. Keyboard text translation is currently a bounded US-ASCII mapping for the Stage 1 Launcher query. Russian layout selection, Unicode text services, general text fields, key repeat, dead keys, and accessibility behavior remain future work.
7. The Stage 1 desktop renderer still uses the current monochrome boot palette. Cursor pixels are chosen to satisfy the existing scanout color invariant; this work does not enable GOP color or change the visual design target.

## Validation

- HIOS Input Host Core run [#52000534253](https://github.com/alexalxandrov/HIOS/actions/runs/52000534253): **PASS**. Broker, USB HID decoders, PS/2/i8042 decoders and adapter tests passed with strict compiler warnings, ASan/UBSan, and CMake/CTest.
- Bootstrap/QEMU run [#52000605041](https://github.com/alexalxandrov/HIOS/actions/runs/52000605041): **PASS**. Exact-head root-task configuration, ELF checks, disposable QEMU boot marker, and Supervisor timeout/rollback fault-injection matrix all passed. This QEMU profile reports `HIOS_DESKTOP_STAGE1_SKIPPED reason=unsupported_or_unmapped_gop`; it validates build/bootstrap/rollback, not the i8042 runtime path.
- UEFI/OVMF run [#52000605017](https://github.com/alexalxandrov/HIOS/actions/runs/52000605017): **PASS**, including ten independent cold boots with fresh OVMF variable stores. The main serial trace and all ten cold-run serial traces contain `HIOS_INPUT_I8042_READY ports=0x60,0x64 access=passive`. This confirms exact I/O-port capability issuance and polling initialization in OVMF; no keyboard or mouse reports were injected, so device discovery and event delivery were not exercised.
- Reproducible UEFI image: 128 MiB raw GPT/FAT32, SHA-256 `cf24c50122df522aeb018267d87d2519f92e005dde03d8e93764f12cfc14e11b`. It is unsigned and not Secure Boot qualified. Artifact is retained by [UEFI/OVMF run #52000605017](https://github.com/alexalxandrov/HIOS/actions/runs/52000605017).
- No physical keyboard, pointer, USB, touchpad, pen, or Target 001 input test has been performed by this change. In particular, no `HIOS_INPUT_DEVICE_ADDED` event has yet been observed on physical Target 001.

## Next acceptance gates

1. Pass exact-head native bootstrap/QEMU and UEFI/OVMF builds without changing the existing Stage 1 visual path.
2. On the next controlled physical boot, inspect the serial markers for port-cap issuance and discovered input devices. Confirm whether keyboard bytes arrive and whether the AUX channel supplies mouse packets.
3. Verify actual key press/release, pointer movement, left click, menu opening, and Launcher navigation on Target 001. Keep the internal NVMe, firmware settings, Secure Boot, and EFI variables untouched.
4. If no keyboard bytes arrive, collect the physical controller/topology evidence before considering a controller-write initialization path.
5. Implement Synaptics I2C-HID separately. Do not label the touchpad supported merely because the PS/2 or USB mouse decoder passes host tests.
6. Only proceed with xHCI after PCI ownership, DMA buffer mapping, IOMMU translation, interrupt delivery/remapping, reset/recovery, and device teardown have an accepted security design and tests.
