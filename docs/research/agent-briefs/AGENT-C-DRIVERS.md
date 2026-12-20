# Agent C — Target 001 driver and hardware porting survey

Status: OPEN RESEARCH TASK. Do not import or write drivers yet.

## Objective

For every major device in `docs/PLATFORM_TARGET_001.md`, identify upstream source implementations and estimate the real work to adapt them to HIOS-native interfaces and isolated user-space driver processes.

Target device list includes:
- Intel UHD 620 / Whiskey Lake GT2, PCI 8086:3ea0;
- Intel Cannon Point-LP xHCI, PCI 8086:9ded;
- SK hynix BC511 NVMe, PCI 1c5c:1339;
- Intel AX200 Wi-Fi, PCI 8086:2723;
- Intel AX200 Bluetooth USB function;
- Intel Titan Ridge Thunderbolt 3, PCI 8086:15ea/15eb/15ec;
- Intel XMM7360 LTE, PCI 8086:7360;
- Intel Cannon Point-LP audio, PCI 8086:9dc8, SOF HDA DSP;
- Synaptics I2C touchpad SYNA30A0:00 / 06CB:CD74;
- Wacom HID 056a:4898 pen/finger;
- HP internal UVC camera;
- Synaptics USB fingerprint reader 06cb:00b7;
- ACPI buttons, HP WMI hotkeys, Intel HID events.

## Donor scope

Investigate Linux, FreeBSD, NetBSD, OpenBSD, and selected ReactOS drivers where relevant. Use datasheets/specifications when available. No blanket copy permissions.

Genode is not a driver donor. It may be consulted to understand adapter patterns, but no Genode code or subsystem may be copied.

## Required analysis for each device

- PCI/USB/I2C identifiers and discovery path;
- upstream driver repository, exact source path, tag/commit, license;
- hardware firmware/blob dependency and redistribution terms;
- kernel subsystem dependencies and API calls;
- DMA, MMIO, IRQ, reset, power-management and hotplug requirements;
- whether the driver can realistically be ported outside its original kernel;
- whether rewriting from spec is simpler/safer;
- HIOS-native interface required;
- isolation boundary and recovery hazards;
- target-specific priority and estimated effort (low/medium/high/very high, with reasoning).

## Required output

Write `docs/research/reports/REPORT-C-DRIVERS.md`.

Include a per-device matrix and rank the first three practical drivers for an early native HIOS prototype. Do not infer that a driver exists because Linux currently binds it. Do not call a port "easy" without mapping dependencies. Do not perform hardware changes or privileged host commands.


## Additional mandatory seL4 device-isolation checks — 2026-12-20

ADR-0001 accepts standalone seL4 17.0.0 as the kernel baseline. Driver research must be evaluated against that exact release:
- its CAVEATS list VT-d tests only for Intel Q35 Express and Intel 5500; Target 001's Cannon Point-LP PCH is not in this test matrix;
- x86 IOMMU translation is outside the verified configuration set;
- this release does not implement VT-d interrupt remapping for MSI/MSI-X;
- DMA-capable drivers must be treated as trusted unless and until a restrictive IOMMU and interrupt-delivery boundary is demonstrated.

For each PCIe device, identify MSI/MSI-X/INTx usage, whether it can be forced to legacy mode, who controls the message address/data and masking, requester ID and ACS/P2P topology, and whether the selected kernel release can contain the interrupt source. Do not call an INTx fallback safe without source- and device-specific analysis.

Prioritize safety of xHCI, NVMe, AX200 and UHD 620 over feature completeness. If no defensible interrupt/DMA containment exists, recommend the device remain disabled or explicitly trusted; do not weaken the HIOS driver-isolation requirement merely to obtain a demo.

Reference: https://github.com/seL4/seL4/blob/17.0.0/CAVEATS.md
