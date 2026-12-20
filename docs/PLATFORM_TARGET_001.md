# HIOS Platform Target 001 — HP EliteBook x360 1030 G4

Status: RESEARCHING. This is a sanitized engineering summary of the owner's two read-only reports collected from Kali Linux on 2026-12-20. It is not a complete hardware qualification and does not mean HIOS has booted on this machine.

## 1. Target identity

| Field | Observed value |
|---|---|
| System | HP EliteBook x360 1030 G4 |
| System product version | SBKPF |
| Board vendor / identifier | HP / 8637 |
| Board version string | KBC Version 68.38.00 |
| Firmware | HP R94 Ver. 01.32.00 |
| Firmware date string | 03/12/2025 (preserved exactly as reported; date format not inferred) |
| Current development OS | Kali GNU/Linux Rolling |
| Current kernel | 7.2.15+kali-amd64 |
| Machine architecture | x86_64 |
| Boot mode | UEFI |
| Secure Boot | Disabled at collection time |

Serial numbers, UUIDs, MAC addresses, IP addresses, usernames, hostnames, and mounted filesystem paths are intentionally excluded.

## 2. CPU and memory

| Field | Observed value |
|---|---|
| CPU | Intel Core i7-8665U |
| CPU family / model / stepping | 6 / 142 / 12 |
| Cores / threads | 4 / 8 |
| Linux lscpu frequency fields | CPU max MHz 1900; CPU min MHz 400 (as reported by the running kernel) |
| Intel published base / maximum turbo frequency | 1.90 GHz / up to 4.80 GHz |
| Physical / virtual address widths | 39 bits / 48 bits |
| Microcode revision reported by Linux | 0x100 |
| OS-visible memory | 15 GiB |
| Swap | 5.5 GiB |

Relevant CPU flags reported by Linux include VMX, EPT/VPID-related virtualization support, NX, AES-NI, AVX, AVX2, FMA, SMEP, SMAP, PCID, x2APIC, and TSC-deadline timer. These are CPUID/runtime observations from the current firmware and operating-system environment; HIOS must independently enumerate and validate the features it uses.

Intel's processor specification lists 1.90 GHz base frequency and up to 4.80 GHz maximum turbo frequency. The 1.90 GHz value shown by this Linux lscpu report must not be mistaken for the CPU's published maximum turbo frequency; actual sustained/turbo behaviour depends on firmware, power and thermal policy. Source: https://www.intel.com/content/www/us/en/products/sku/193563/intel-core-i78665u-processor-8m-cache-up-to-4-80-ghz/specifications.html

The target is suitable for early x86-64 kernel and native-service development. 15 GiB OS-visible RAM is adequate for bring-up and moderate builds, but concurrent large builds should be bounded. The collected report does not establish the installed memory technology or exact DIMM/package configuration; do not infer it from CPU capabilities.

## 3. PCI devices

The following device identities and currently bound Linux drivers were reported:

| PCI address | Device | PCI ID | Current Linux driver |
|---|---|---|---|
| 00:00.0 | Intel Coffee Lake host/DRAM bridge | 8086:3e34 | skl_uncore |
| 00:02.0 | Intel Whiskey Lake-U GT2 / UHD Graphics 620 | 8086:3ea0 | i915 |
| 00:04.0 | Intel processor thermal subsystem | 8086:1903 | proc_thermal |
| 00:12.0 | Intel Cannon Point-LP thermal controller | 8086:9df9 | intel_pch_thermal |
| 00:13.0 | Intel Integrated Sensor Hub | 8086:9dfc | intel_ish_ipc |
| 00:14.0 | Intel Cannon Point-LP USB 3.1 xHCI | 8086:9ded | xhci_hcd |
| 00:14.2 | Intel shared SRAM | 8086:9def | — |
| 00:15.0 / 00:15.1 | Intel Serial IO I2C controllers | 8086:9de8 / 8086:9de9 | intel-lpss |
| 00:16.0 | Intel MEI controller | 8086:9de0 | mei_me |
| 00:16.3 | Intel KT redirection controller | 8086:9de3 | serial |
| 00:1c.0 / .4 | Intel PCIe root ports | 8086:9dba / 8086:9dbc | pcieport |
| 00:1d.0 / .4 | Intel PCIe root ports | 8086:9db0 / 8086:9db4 | pcieport |
| 00:1f.0 | Intel LPC controller | 8086:9d84 | — |
| 00:1f.3 | Intel Cannon Point-LP HD Audio | 8086:9dc8 | sof-audio-pci-intel-cnl |
| 00:1f.4 | Intel SMBus controller | 8086:9da3 | i801_smbus |
| 00:1f.5 | Intel SPI controller | 8086:9da4 | — |
| 01:00.0 | Intel XMM7360 LTE modem | 8086:7360 | iosm |
| 03:00.0 / 04:00.0 / 04:01.0 / 04:02.0 / 04:04.0 | Intel JHL7540 Titan Ridge Thunderbolt bridges | 8086:15ea | pcieport |
| 05:00.0 | Intel JHL7540 Thunderbolt NHI | 8086:15eb | thunderbolt |
| 39:00.0 | Intel JHL7540 Thunderbolt USB controller | 8086:15ec | xhci_hcd |
| 6e:00.0 | Intel Wi-Fi 6 AX200 | 8086:2723 | iwlwifi |
| 6f:00.0 | SK hynix BC511 NVMe controller | 1c5c:1339 | nvme |

PCI identities are the most useful initial basis for driver research. A Linux driver being bound does not imply that the driver can be copied or run unchanged in HIOS.

## 4. Storage

| Field | Observed value |
|---|---|
| Device | SK hynix BC511 |
| Model string | HFM512GDJTNI-82A0A |
| Interface | NVMe |
| Reported capacity | 476.9 GB |
| Current partitioning | EFI + ext4 + LVM |
| Free space at collection time | 57 GB on / and 318 GB on /home |

The free-space values describe the Kali installation at collection time, not a reserved HIOS build allocation. No partitioning or bootloader changes are authorized by this document.

## 5. Graphics and display

| Field | Observed value |
|---|---|
| GPU | Intel UHD Graphics 620 (Whiskey Lake-U GT2) |
| PCI ID | 8086:3ea0 |
| Current driver | i915 |
| DRM nodes | card0 and renderD128 |
| Internal panel | eDP-1 connected |
| Reported native mode | 1920×1080 |

The diagnostic collector did not find glxinfo, so OpenGL/Vulkan runtime capabilities were not established. HIOS bring-up should begin with UEFI framebuffer output and a simple software-rendered display path. GPU acceleration is a later, separately scoped project.

## 6. USB, input, camera, and peripherals

Observed USB topology includes two Intel xHCI controllers, internal HP camera interfaces using uvcvideo, Intel AX200 Bluetooth using btusb, and a Synaptics USB fingerprint reader (USB ID 06cb:00b7) for which the USB tree showed no bound driver.

Input devices reported by Linux include:
- AT-compatible keyboard;
- Synaptics I2C touchpad, identifier SYNA30A0:00 / 06CB:CD74;
- Wacom HID device 056a:4898 exposing pen and finger input interfaces;
- ACPI sleep, lid, and power buttons;
- Intel HID hotkey/event devices;
- HP WMI hotkeys.

The report supports the presence of a Wacom pen/finger input device and a Synaptics touchpad. It does not independently establish every touchscreen mode or all convertible hinge/orientation behaviour; validate these physically before claiming full tablet-mode support.

## 7. Network and audio

| Device | Identity | Current Linux support observed |
|---|---|---|
| Wi-Fi | Intel AX200, 8086:2723 | iwlwifi |
| Bluetooth | Intel AX200 Bluetooth USB function | btusb |
| LTE | Intel XMM7360, 8086:7360 | iosm |
| Audio | Intel Cannon Point-LP HDA, 8086:9dc8 | SOF HDA DSP stack |

The iwlwifi module metadata lists many firmware filenames, but the report does not identify the exact firmware image loaded by this AX200 at runtime. Do not assume every listed firmware file is relevant to this device.

## 8. TPM, UEFI, and DMA remapping

| Feature | Observation |
|---|---|
| UEFI | Present |
| Secure Boot | Disabled in Kali at collection time |
| TPM sysfs device | tpm0 present |
| TPM major version | 2 |
| IOMMU groups | 23 groups observed (numbered 0–22) |
| Kernel DMAR log | DMAR units detected; queued invalidation enabled |
| Interrupt remapping | Enabled in x2APIC mode |
| Linux default IOMMU domain | Translated |

The first diagnostic script could not read the DMAR table at /sys/firmware/acpi/tables/DMAR. However, the second report contains Linux kernel DMAR initialization messages, including two DMAR units, enabled interrupt remapping, translated default DMA domains, and Intel VT-d identification. Therefore the correct conclusion is: **Linux detected and initialized VT-d/IOMMU on this boot; the ACPI table was not exposed at the queried sysfs path.**

### IOMMU group topology observed

| Group | PCI functions |
|---:|---|
| 0 | 00:02.0 |
| 1 | 00:00.0 |
| 2 | 00:04.0 |
| 3 | 00:12.0 |
| 4 | 00:13.0 |
| 5 | 00:14.0, 00:14.2 |
| 6 | 00:15.0, 00:15.1 |
| 7 | 00:16.0, 00:16.3 |
| 8 | 00:1c.0 |
| 9 | 00:1c.4 |
| 10 | 00:1d.0 |
| 11 | 00:1d.4 |
| 12 | 00:1f.0, 00:1f.3, 00:1f.4, 00:1f.5 |
| 13 | 01:00.0 |
| 14 | 03:00.0 |
| 15 | 04:00.0 |
| 16 | 04:01.0 |
| 17 | 04:02.0 |
| 18 | 04:04.0 |
| 19 | 05:00.0 |
| 20 | 39:00.0 |
| 21 | 6e:00.0 |
| 22 | 6f:00.0 |

Functions in the same IOMMU group must not be treated as independently isolated merely because they have distinct PCI addresses. The group 5 xHCI controller shares a group with the SRAM function; group 12 contains LPC, audio, SMBus, and SPI functions.

This Linux topology is useful evidence, not proof that HIOS can safely assign each device. HIOS must independently discover ACPI DMAR structures, establish device scopes and IOMMU contexts, configure DMA mappings, handle interrupt remapping, and test reset/recovery paths.

## 9. Initial driver priority

| Priority | Component | Reason |
|---:|---|---|
| P0 | UEFI boot, CPU, memory, ACPI, APIC, timer | Required for any native boot |
| P0 | PCI enumeration and IOMMU discovery | Required for safe device ownership |
| P1 | UEFI GOP/framebuffer | Basic visible output without GPU-driver dependency |
| P1 | NVMe read-only then read/write block device | Needed for persistent system storage |
| P1 | USB xHCI and keyboard/input path | Basic interactive use and removable media |
| P2 | Synaptics I2C touchpad and Wacom input | Native laptop/tablet usability |
| P2 | Display server and software compositor | First graphical environment |
| P2 | Intel AX200 Wi-Fi | Network functionality; complex firmware/stack dependency |
| P3 | Audio and camera | Multimedia |
| P3 | Bluetooth and fingerprint reader | Additional peripherals and authentication |
| P4 | Thunderbolt hotplug / PCIe tunnelling | High complexity and DMA/security implications |
| P4 | XMM7360 LTE | Specialized modem integration |

Priority is a project planning proposal, not a statement that a driver is already available or safe.

## 10. seL4-specific qualification notes

Official seL4 documentation lists PC99-style 64-bit x86 platforms and a proof configuration named X64. The verified-configuration documentation explicitly says the x64 proof configuration excludes VT-x and VT-d. It also states that current verified configurations do not account for device address translation through an IOMMU.

The seL4 x86 configuration exposes a KernelIOMMU option for VT-d, but enabling that option must not be represented as part of the verified x64 configuration. The hardware capability of this HP and the verification scope of an HIOS kernel build are separate facts.

The seL4 x86 microarchitecture choices documented at the time of this record are generic, nehalem, westmere, sandy, ivy, haswell, broadwell, and skylake. Whiskey Lake is not a named option. Do not silently equate Whiskey Lake with Skylake. Evaluate the generic configuration first, inspect generated configuration, and test on hardware before selecting an optimized target.

Official references:
- seL4 supported platforms: https://docs.sel4.systems/Hardware/
- seL4 verified configurations: https://docs.sel4.systems/projects/sel4/verified-configurations.html
- seL4 x86 configuration options: https://docs.sel4.systems/projects/sel4/configurations.html
- seL4 hardware FAQ: https://docs.sel4.systems/projects/sel4/frequently-asked-questions.html

## 11. Validation still required

- Confirm exact BIOS setup options for VT-d, VT-x, Secure Boot, Thunderbolt security level, and device boot policy without changing them.
- Read ACPI tables with a separate read-only method and identify DMAR, MCFG, MADT, FADT, and relevant I2C/serial-bus descriptions.
- Confirm CPU feature flags directly with CPUID in a future HIOS boot path.
- Identify the exact AX200 firmware image loaded by Linux.
- Identify panel EDID, touch digitizer modes, rotation/orientation sensors, and hinge events.
- Confirm NVMe namespace and queue capabilities from read-only Identify data.
- Determine whether the fingerprint reader has a documented protocol/usable open driver.
- Establish a recovery method before any native bootloader or firmware changes.
- Record exact toolchain versions and available build dependencies separately.

## 12. Evidence and limitations

Source: owner-provided read-only Kali reports collected 2026-12-20. The raw reports are not committed here; this summary preserves only engineering-relevant fields. The current Linux kernel's device names and driver bindings are observations, not guaranteed descriptions of HIOS hardware behaviour.

No HIOS boot, driver port, IOMMU assignment, Secure Boot enrollment, or firmware validation has yet been performed on the physical target.
