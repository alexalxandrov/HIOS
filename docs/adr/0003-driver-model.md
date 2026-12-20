# ADR-0003: Native driver architecture and donor ports

- Status: PROPOSED
- Date: 2026-12-20
- Decision owner: HIOS project owner

## Context

The target HP contains Intel UHD 620 graphics, Intel Cannon Point-LP xHCI, Intel AX200 Wi-Fi, SK hynix NVMe, Intel Titan Ridge Thunderbolt, Intel XMM7360 LTE, SOF audio, I2C input devices, a Wacom digitizer, a camera, and a USB fingerprint reader.

Linux currently drives many of these devices, but Linux drivers depend on Linux-specific kernel APIs and subsystems. Reusing a driver requires adapting its dependencies and hardware access model; copying a .ko file is not a port.

## Proposed driver model

- Drivers run as native HIOS components outside the kernel wherever practical.
- Each driver receives only the capabilities required for its device: MMIO ranges, interrupts, DMA mappings, PCI configuration access, and reset/power operations.
- Device discovery and ownership are mediated by a HIOS device manager.
- Driver IPC is defined by HIOS-native device class interfaces.
- A driver must not gain unrestricted access to all PCI devices, physical memory, or storage.
- Drivers must declare firmware dependencies, reset behaviour, power-management requirements, DMA behaviour, and interrupt handling.
- Failure recovery must not silently reassign hardware while DMA or interrupts may still be active.

## Donor strategy

Primary candidate source: Linux, because it has the broadest current support for this hardware. Additional candidates: FreeBSD, NetBSD, OpenBSD, and ReactOS for applicable subsystems or compatibility research.

Potential source-specific work:
- NVMe: Linux and BSD NVMe drivers/specification-derived implementation.
- USB xHCI: Linux xHCI and USB core as reference/donor candidates.
- Wi-Fi AX200: iwlwifi plus mac80211/cfg80211 dependency analysis and exact firmware provenance.
- Graphics UHD 620: Linux i915/DRM and Mesa interfaces; start with UEFI GOP/software rendering.
- Audio: HDA and SOF components, firmware/topology review.
- Input: HID, HID-over-I2C, Synaptics, Wacom, ACPI buttons.
- LTE: iosm driver and modem firmware/protocol requirements.
- Thunderbolt: defer hotplug and PCIe tunnelling until DMA and device authorization are mature.

Every code import requires a component record and license review under DONOR_POLICY.md.

## Decision

A native HIOS driver framework with narrow class APIs is proposed. No donor driver is yet approved or imported. Driver isolation is a design requirement, not a claim that all drivers can be safely ported with low effort.

## Initial driver priorities

1. PCI enumeration and safe device discovery.
2. UEFI GOP/framebuffer.
3. NVMe read-only access, then controlled read/write.
4. USB xHCI and basic keyboard/input.
5. I2C/HID touchpad and Wacom input.
6. Software-rendered desktop and display server.
7. Intel AX200 Wi-Fi.
8. Audio and camera.
9. Bluetooth and fingerprint reader.
10. Thunderbolt hotplug and LTE.

## Security consequences

A user-space driver can still compromise its own process and any resources it controls. DMA, shared memory, firmware loading, device reset, and interrupt assignment must be explicitly bounded. Device class services must not trust driver-provided metadata blindly.

## Licensing consequences

Linux kernel drivers are generally GPL-2.0-only; BSD-family components may use more permissive terms. ReactOS source requires file-level provenance and license review. No license compatibility conclusion is made for any particular driver until exact files and dependencies are selected.

## Reversal / migration

Driver class APIs may evolve while the driver ecosystem is small. Once multiple drivers depend on an API, changes require versioning and migration. Hardware-specific drivers must remain replaceable without redesigning the whole device manager.


## Additional ReactOS research findings — 2026-12-20

See [REPORT-D-REACTOS.md](../research/reports/REPORT-D-REACTOS.md) for the source and file-level sample audit.

- ReactOS is an NT 5.2-style layered Executive with Object Manager, I/O Manager, PnP/power managers, HAL and WDM/KMDF driver interfaces. Its current project documentation describes x86 and x64 support; latest stable 0.4.16 remains alpha.
- IRP/device-stack semantics are useful design references, but ReactOS's I/O Manager, PnP and Object Manager are not portable HIOS services. A WDM .sys driver depends on NT kernel ABI, IRQL, MDLs, DMA, interrupts, object handles, PnP/power IRPs and kernel synchronization.
- Do not add ReactOS kernel drivers to the HIOS primary donor shortlist. Continue to prioritize Linux/BSD protocol and device code adapted to HIOS APIs.
- uACPI has a separate MIT license in the ReactOS tree; evaluate upstream uACPI directly and constrain AML/OperationRegion host authority.
- FastFAT and Wine DDK sample files have unresolved exact file provenance/terms; hold until exact source ancestry, file notices and dependency closure are reviewed.
- Any later Win32 compatibility should be a separate, low-authority user-mode subsystem. Kernel-mode .sys support is not a v1 requirement.

ADR-0003 remains PROPOSED. No ReactOS code was imported.
