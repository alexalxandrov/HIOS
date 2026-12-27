# Target 001 — Synaptics I2C-HID touchpad bring-up plan

Date: 2026-12-26
Branch: feature/input-i8042-bringup-20261226
Status: HOST-TESTED HID-OVER-I2C DESCRIPTOR/FRAMING FOUNDATION; TARGET TOPOLOGY UNRESOLVED; NO PHYSICAL I2C ACCESS

## 1. Target facts and the unresolved link

The owner-provided Linux hardware inventory for HP EliteBook x360 1030 G4 Target 001 reports:

- Internal Synaptics I2C touchpad: Linux input identity SYNA30A0:00, reported identifier 06CB:CD74.
- Intel Serial IO I2C controllers: PCI functions 00:15.0 and 00:15.1, PCI IDs 8086:9de8 and 8086:9de9, Linux driver intel-lpss.
- Both I2C controller functions are in the same reported IOMMU group (group 6).

This inventory proves that Linux enumerated the touchpad and two Intel LPSS I2C functions on that boot. It does not yet prove which controller and bus address serve the touchpad, whether the ACPI node exposes PNP0C50 as a compatible ID, its HID descriptor register, interrupt GPIO/polarity/trigger, power-resource sequence, or the exact report descriptor. Do not guess any of these values.

The device name SYNA30A0:00 is not itself enough to prove that the ACPI HID/CID matches the standard I2C-HID ACPI driver. The actual ACPI _HID, _CID, _UID, _ADR, _CRS, relevant _DSM, _STA, and parent controller path must be read from Target 001.

## 2. Source audit

The following upstream Linux files were inspected as an implementation reference at commit a79543c10b2022bbe6bc557a4c2f945f3b959e9e (2026-12-24). This is a behavioural reference, not code copied into HIOS.

- Intel LPSS PCI driver: https://github.com/torvalds/linux/blob/a79543c10b2022bbe6bc557a4c2f945f3b959e9e/drivers/mfd/intel-lpss-pci.c maps Intel PCI IDs 8086:9de8 and 8086:9de9 to Cannon Lake LPSS I2C platform data. Its normal Linux path enables PCI bus mastering and supports the LPSS iDMA child. HIOS must not copy that broad authority automatically.
- Intel LPSS MFD implementation: https://github.com/torvalds/linux/blob/a79543c10b2022bbe6bc557a4c2f945f3b959e9e/drivers/mfd/intel-lpss.c creates the I2C child device and performs LPSS-specific clock, reset, private-register and context handling. A DesignWare I2C register block alone is not the whole controller bring-up contract.
- DesignWare I2C platform driver: https://github.com/torvalds/linux/blob/a79543c10b2022bbe6bc557a4c2f945f3b959e9e/drivers/i2c/busses/i2c-designware-platdrv.c handles platform resources, clock/reset controls, timing configuration and polling/interrupt capability.
- I2C-HID ACPI glue: https://github.com/torvalds/linux/blob/a79543c10b2022bbe6bc557a4c2f945f3b959e9e/drivers/hid/i2c-hid/i2c-hid-acpi.c matches ACPI IDs ACPI0C50 and PNP0C50, reads the HID descriptor address through the HID-over-I2C ACPI _DSM helper, and provides ACPI power/restore hooks.
- The Linux ACPI HID-over-I2C helper: https://github.com/torvalds/linux/blob/a79543c10b2022bbe6bc557a4c2f945f3b959e9e/drivers/hid/i2c-hid/i2c-hid-acpi.h calls the _DSM GUID 3CDFF6F7-4267-4555-AD05-B30A3D8938DE, revision 1, function 1, to obtain the HID descriptor register address. HIOS must evaluate this only after an ACPI namespace implementation exists and the target node has been positively identified.
- HID-over-I2C protocol structure: https://github.com/torvalds/linux/blob/a79543c10b2022bbe6bc557a4c2f945f3b959e9e/include/linux/hid-over-i2c.h defines the fixed 30-byte device descriptor and command/report framing.
- I2C-HID core: https://github.com/torvalds/linux/blob/a79543c10b2022bbe6bc557a4c2f945f3b959e9e/drivers/hid/i2c-hid/i2c-hid-core.c validates the HID descriptor's 30-byte length and BCD version 1.00, fetches the HID report descriptor, validates its length, performs the device reset/ready sequence, and hands the report descriptor to the HID parser. Input packets begin with a 16-bit length; zero indicates reset completion, and a normal packet's length includes this two-byte prefix.
- Linux HID multitouch handling: https://github.com/torvalds/linux/blob/a79543c10b2022bbe6bc557a4c2f945f3b959e9e/drivers/hid/hid-multitouch.c provides a reference for mapping generic HID multitouch usages and contact collections. The target's reported product ID must be matched against the actual report descriptor; do not assume a particular Synaptics quirk table entry.

## 3. HIOS security and architecture boundary

The first HIOS implementation must not enable PCI bus mastering or iDMA. The initial controller prototype should use bounded programmed-I/O (PIO) transactions against the verified LPSS/DesignWare MMIO register window, with no DMA buffers and no xHCI-style DMA authority. If the target requires controller DMA for reliable operation, stop and design the DMA/IOMMU and shared IOMMU-group policy before enabling it.

Do not treat PCI functions 00:15.0 and 00:15.1 as independently DMA-isolated: the owner's inventory places both in the same IOMMU group. The initial PIO-only phase still requires an explicit PCI ownership, MMIO mapping, reset, clock and interrupt policy, but does not require enabling bus mastering.

The device may be signalled through an ACPI-described GPIO interrupt. Do not guess an IRQ number or polarity, and do not replace an unknown interrupt route with an unbounded polling loop. A later polling fallback must have a strict interval, total work budget and an explicit power/latency rationale.

Controller MMIO and ACPI-derived resources must be owned by the root hardware authority and passed to an isolated Input Service only through the narrow capabilities needed for its role. The current i8042 implementation is still bootstrap-hosted; that architectural limitation should not be silently repeated when I2C support is added.

## 4. Implementation stages

### I2C-0 — read-only Target 001 topology capture

Collect the ACPI node identity and resource template, the parent I2C controller, the I2C bus number/address, the controller's BAR0/MMIO range, interrupt route, clocks, reset and power resources. Do not probe every I2C address, run i2cdetect, issue arbitrary register writes, or change BIOS/UEFI settings.

### I2C-1 — PCI/LPSS controller ownership

Implement only after I2C-0 establishes the exact function and resources. Add PCI function ownership, checked BAR mapping and a narrowly scoped LPSS clock/reset path. No bus mastering or iDMA in the first pass. Confirm that the required private-register, clock and reset sequence is sourced from a primary reference and bounded.

### I2C-2 — DesignWare PIO transaction engine

Implement bounded I2C START/STOP, address, read and write transactions using the confirmed controller clock and timing. Handle FIFO service, NACK, arbitration loss, bus error, timeout and stuck-bus conditions. Test the transaction engine with a host register model before any physical use.

### I2C-3 — HID-over-I2C transport

Read the 30-byte HID descriptor from the ACPI-supplied descriptor register; require length 30 and BCD version 1.00. Validate all register/length bounds before allocation or transfer. Retrieve the report descriptor using its declared register and length. Implement command framing, reset/ready handling, length-prefixed input reports, and bounded recovery. Record the descriptor and report-descriptor hashes in diagnostics, not raw input data.

### I2C-4 — generic HID report parsing

Implement a bounded HID report-descriptor parser with explicit limits for item length, collection nesting, global PUSH/POP stack, report size/count, report IDs and total input bits. Reject truncation, arithmetic overflow, impossible report lengths and unknown constructs that affect report layout. Do not add a Synaptics-specific fixed byte layout before the live descriptor has been captured and understood.

### I2C-5 — multitouch normalization

Map the actual report fields to contact ID, tip/in-range state, X/Y, pressure, contact count, scan time and button usages where present. Emit HIOS_INPUT_EVENT_TOUCH events with stable contact identity and down/move/up/cancel semantics. Add one-finger pointer emulation as a separate desktop policy; preserve multi-contact events for gestures and future tablet-mode use.

### I2C-6 — physical qualification

Only after host tests and QEMU/controller-model tests pass, perform an explicitly controlled Target 001 boot. Verify no stuck bus, no repeated interrupt storm, bounded idle CPU use, correct touch coordinates, contact transitions, palm rejection behaviour and resume/suspend recovery. No physical touchpad support claim before this gate.

## 5. Read-only evidence collection on Target 001

The following commands inspect the current Linux enumeration and ACPI tables. They do not scan I2C addresses or write device registers.

    printf '\n=== Synaptics ACPI node ===\n'
    for f in hid modalias path uid adr sta; do
      p="/sys/bus/acpi/devices/SYNA30A0:00/$f"
      [ -r "$p" ] && { printf '%s: ' "$f"; cat "$p"; }
    done
    printf '\n=== Physical ACPI device / parent path ===\n'
    readlink -f /sys/bus/acpi/devices/SYNA30A0:00/physical_node || true
    printf '\n=== LPSS I2C PCI resources ===\n'
    for b in 0000:00:15.0 0000:00:15.1; do
      echo "--- $b ---"
      sudo lspci -nnk -s "$(echo "$b" | cut -d: -f2-)"
      sudo lspci -vv -s "$(echo "$b" | cut -d: -f2-)"
      cat "/sys/bus/pci/devices/$b/resource"
    done
    printf '\n=== I2C adapters and device symlinks ===\n'
    for p in /sys/bus/i2c/devices/i2c-* /sys/bus/i2c/devices/*-*; do
      [ -e "$p" ] || continue
      printf '%s -> ' "$p"
      readlink -f "$p"
    done
    printf '\n=== ACPI table dump ===\n'
    sudo acpidump -o target001-acpi.dat

The ACPI dump can be disassembled with ACPICA's iasl on a separate copy. Preserve DSDT/SSDT tables and identify the touchpad's parent scope, _HID/_CID, _CRS, _DSM, _STA, power resources and GPIO interrupt descriptor. Redact serials/UUIDs and unrelated private identifiers before committing any report.

Do not run i2cdetect, generic address scans, i2cset, i2cget, controller reset tools, or arbitrary ACPI method calls as an initial discovery method.

Run the checked-in read-only collector from the HIOS repository root with:

    bash tools/target001_i2c_inventory.sh

It reports the ACPI node, the two known LPSS PCI functions and their resource BARs, existing I2C adapters and already-enumerated I2C client nodes. It does not probe bus addresses or issue device commands. If ACPI table contents are needed after reviewing this first output, capture them separately with ACPICA tooling and review/redact them before sharing.

## 6. Current acceptance boundary

- The PS/2 keyboard and mouse path is QEMU/OVMF-tested at the event level; this does not qualify the internal Synaptics touchpad.
- No I2C device transaction has been issued by HIOS.
- The actual touchpad-to-controller mapping, bus address, HID descriptor register, interrupt pin, timing and ACPI power sequence remain unknown.
- No Intel LPSS bus mastering, iDMA, DMA mapping, or device reset has been enabled by HIOS.

## 7. Implemented host-side foundation

The HIOS input core now contains a bounded, host-testable HID-over-I2C descriptor and packet parser:

- services/input/include/hios_input_i2c_hid.h
- services/input/src/hios_input_i2c_hid.c
- tests/c/hios_input_i2c_hid_test.c

Implemented checks:
- Exact 30-byte device descriptor length, BCD version 1.00, bounded report descriptor/input/output lengths, and required nonzero registers.
- Short and long item framing for HID report descriptors; bounds on Report Size, Report Count, Report ID, global PUSH/POP depth (8) and collection nesting (16).
- Input report bit accumulation with overflow protection; per-Report-ID payload sizes and descriptor wMaxInputLength consistency.
- Input field metadata: explicit usages and usage ranges, usage page, logical bounds, parent Collection context, report ID, bit offset, report size and count.
- Bounded scalar extraction from validated packets, including little-endian bit packing, Report ID prefix handling, signed sign-extension and unaligned 12-bit fields.
- Length-prefixed input packet validation, reset-complete marker, spurious-interrupt marker, known Report ID and exact payload size.

This is deliberately a structural parser, not a complete HID usage interpreter. It now extracts bounded HID Usage Page/Usage metadata, Collection context, bit offsets, field widths/counts, logical bounds, and signed/unsigned scalar values from validated input packets. It does not yet map the target's live descriptor to multitouch contact semantics or normalize contacts, perform I2C transfers, evaluate ACPI, or drive an LPSS controller. No real target descriptor has been read and no device register has been accessed.

Validation:
- HIOS Input Host Core [run #52008846860](https://github.com/alexalxandrov/HIOS/actions/runs/52008846860): **PASS** — broker, USB HID, PS/2/i8042 and HID-over-I2C parser tests; strict compiler warnings; ASan/UBSan; CMake/CTest.

