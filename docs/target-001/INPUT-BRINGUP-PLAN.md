# Target 001 keyboard and pointer bring-up — bounded i8042 / PS/2 slice

Date: 2026-12-26  
Implementation branch: `feature/input-i8042-bringup-20261226`  
Status: **HOST + seL4/QEMU + UEFI/OVMF EVENT PATH VALIDATED; PHYSICAL INPUT UNVERIFIED**

## Scope

The first physical input attempt uses the legacy i8042-compatible controller path. The initial root task receives exact single-port capabilities for data port `0x60` and status/command port `0x64`. Capabilities stay in the initial root task and are not delegated to Display, Supervisor, child services, or applications.

The x86 seL4 I/O-port capability supports both input and output operations. HIOS uses `In8` to read controller status/data, and a deliberately narrow `Out8` path for the following AUX mouse initialization sequence only:

1. Write `0xA8` to `0x64` to enable the auxiliary port.
2. Write `0xD4` to `0x64` to route the next data byte to the auxiliary device.
3. Write `0xF4` to `0x60` to enable mouse data reporting.
4. Wait for the AUX response `0xFA` (ACK). Retry once only if the device explicitly responds `0xFE` (RESEND).

Every input-buffer wait and ACK wait is bounded to 4096 status reads. A timeout or missing ACK marks the mouse unavailable but does not prevent keyboard polling. If a keyboard byte is already waiting when the ACK is checked, the adapter retains it for normal keyboard decoding rather than consuming it as a mouse response.

No controller command-byte read/modify/write is performed. The keyboard is not reset or reconfigured and the implementation assumes the controller is already exposing translated Set-1 keyboard bytes. There is no DMA, PCI bus mastering, IRQ/interrupt-controller authority, or device-memory mapping in this slice.

This is a bootstrap-hosted bring-up path, **not** yet a dedicated isolated Input Service TCB. Polling is bounded to eight buffered bytes per pass, followed by the existing cooperative yield.

## Implemented components

- `services/input/src/hios_input_ps2.c`: Set-1 keyboard decoder, extended keys, modifier state, Pause handling, PS/2 3-byte mouse decoding and optional 4-byte wheel packets.
- `services/input/src/hios_input_i8042.c`: bounded status/data polling, explicit AUX enable with ACK/RESEND/timeout handling, keyboard-byte preservation, lazy device registration, and broker backpressure retry.
- `bootstrap/src/main.c`: exact port-cap issuance, read/write callbacks using seL4 I/O-port operations, TSC-derived timestamps, bounded polling, and normalized event delivery to the Stage 1 desktop bridge.
- `bootstrap/src/hios_desktop_boot.c`: software cursor, pointer clamping, left-button hit testing, existing shell menu/Control Center/Launcher routing, and basic keyboard navigation/US-ASCII Launcher query input.
- `tests/c/hios_input_ps2_test.c`: keyboard/mouse decoders, malformed packets, broker queue retry, mouse ACK, explicit RESEND retry, missing-ACK timeout, and preservation of a keyboard byte received during mouse initialization.

## Assumptions and limitations

1. Keyboard input assumes firmware left the controller in translated Set-1 mode. Russian layout, Unicode text services, key repeat, dead keys and general text fields remain unimplemented.
2. The AUX path uses standard 3-byte PS/2 mouse packets in bootstrap. IntelliMouse 4-byte packets are decoder-tested but the hardware initialization does not switch the device into wheel mode.
3. The Target 001 inventory identifies the internal Synaptics touchpad as I2C-HID. This i8042 path does not support it. Wacom pen/finger reports are also not implemented.
4. USB HID boot-report decoders are host-tested library code only. No xHCI enumeration, transfer rings, IRQ delivery or DMA driver is included; xHCI remains gated on the IOMMU/DMA/interrupt-remapping security design.
5. The Stage 1 desktop still uses the existing monochrome boot palette. This work does not change GOP color handling or the visual design.

## Validation

- HIOS Input Host Core [run #52008846860](https://github.com/alexalxandrov/HIOS/actions/runs/52008846860): **PASS** — broker, USB HID, PS/2/i8042, HID-over-I2C descriptor/field parser, Usage mapping and signed/unsigned bitfield extraction; strict compiler warnings, ASan/UBSan and CMake/CTest.
- Host-side Python tests [run #52008846871](https://github.com/alexalxandrov/HIOS/actions/runs/52008846871): **PASS**.
- seL4 17.0.0 X64 hosted refinement [run #52008846865](https://github.com/alexalxandrov/HIOS/actions/runs/52008846865): **PASS**.
- Bootstrap/QEMU [run #52008846867](https://github.com/alexalxandrov/HIOS/actions/runs/52008846867): **PASS** — exact-source root-task/kernel build, ELF evidence, QEMU boot marker, and Supervisor timeout/rollback fault-injection matrix.
- UEFI/OVMF [run #52008846857](https://github.com/alexalxandrov/HIOS/actions/runs/52008846857): **PASS** on source commit 78ae425016d8b854b9fd7cb4e2126aafa973a272. The main serial trace proves AUX ACK 0xFA, keyboard and pointer device registration, Set-1 A make/break, mouse relative motion, and left-button press/release. HMP selected QEMU PS/2 Mouse #2 from info mice.
- All ten independent cold UEFI runs (fresh OVMF variable stores) contain the mouse-reporting ACK marker, i8042 READY, and final idle-loop marker.
- UEFI image SHA-256: eb3e93de56afecc609224faf2cf9b74f37101ff277270ba77f21246b4db30359 (128 MiB raw GPT/FAT32 developer image, unsigned and not Secure Boot qualified). Evidence artifact: [run #52008846857](https://github.com/alexalxandrov/HIOS/actions/runs/52008846857).
- These results establish event delivery in QEMU/OVMF only. No physical keyboard press, mouse movement, AUX ACK, pointer click, Synaptics touchpad or pen has yet been observed on Target 001.

## Next acceptance gates

1. Pass exact-head seL4/QEMU build and the existing Supervisor timeout/rollback fault-injection matrix.
2. Pass the UEFI/OVMF event-injection test and all ten cold boots with AUX ACK markers.
3. On the next controlled physical boot, capture serial output for the keyboard and mouse capability/device markers; verify real press/release, pointer motion, left click, menu and Launcher navigation.
4. If the physical controller does not ACK AUX initialization, collect controller/topology evidence before changing the initialization sequence.
5. Implement Synaptics I2C-HID separately. Do not treat PS/2 or USB mouse support as touchpad support.
6. Only proceed with xHCI after PCI ownership, DMA mapping, IOMMU translation, interrupt delivery/remapping, reset/recovery and device teardown have an accepted design and tests.
