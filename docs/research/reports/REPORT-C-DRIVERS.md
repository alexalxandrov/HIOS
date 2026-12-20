# Report C — Target 001 drivers and hardware porting survey

Status: **INITIAL RESEARCH SYNTHESIS — PARTIAL**. This is not an independent-agent report and does not authorize code import or implementation. Checked: 2026-12-20.

## 1. Executive conclusions

1. **Do not port whole Linux kernel drivers into HIOS.** Use HIOS-owned device, DMA, interrupt, lifecycle, and class interfaces; adapt only the hardware-specific logic that survives dependency review.
2. The strongest initial code-donor candidates found are FreeBSD's native **NVMe** and **xHCI** implementations. Representative files are BSD-2-Clause, but the complete dependency closure and every imported file still require review.
3. The target SK hynix BC511 (PCI 1c5c:1339) is a conventional NVMe controller. FreeBSD's NVMe driver is a good reference/donor candidate for controller initialization, admin/I/O queues, PRP handling, namespace discovery, and reset logic.
4. The target Intel Cannon Point-LP xHCI controller (8086:9ded) has a native FreeBSD controller implementation. A minimal HID-only path is a better first USB milestone than immediately enabling mass storage, camera, Bluetooth, and every other USB class.
5. The target Intel AX200 (8086:2723) is explicitly supported by FreeBSD's native `iwx` driver. This is a useful alternative to Linux `iwlwifi`, but it needs a separate firmware blob, a substantial 802.11 stack, and a file-by-file license audit. FreeBSD documents that this `iwx` driver does **not** implement 802.11ax features or hardware crypto offload.
6. FreeBSD's separate `iwlwifi` driver also supports 22000-series devices, but it depends on LinuxKPI compatibility layers. Prefer studying the native `iwx` path first for HIOS rather than importing a Linux compatibility framework.
7. Target 001's observed IOMMU topology places NVMe and AX200 in their own groups, but the built-in xHCI controller shares a group with Intel shared SRAM. HIOS must preserve that group boundary unless it independently establishes a stronger isolation mechanism.
8. UEFI GOP is the right initial display path. It avoids making Intel i915/DRM a boot dependency; GPU acceleration should remain deferred.
9. Audio/SOF, Thunderbolt, LTE, fingerprint, and full tablet-mode support are not first-prototype requirements. They carry high integration cost or unresolved hardware/protocol questions.
10. The AX200 firmware license is separate from driver-source licensing. HIOS currently has no top-level repository license file; do not assume that redistribution or patent terms for Intel firmware are cleared until HIOS's distribution license and the firmware terms are reviewed.

## 2. Scope, method, and evidence level

This report uses the sanitized profile in `docs/PLATFORM_TARGET_001.md`, public upstream source, device manuals, and official project documentation. It does not run code on the owner's machine, change Kali, test firmware, read NVMe user data, or perform physical device operations.

Source snapshots inspected:

- FreeBSD source `main`: commit `94bcf1042404f95d0ac6571e3713f37170cd9724` (2026-12-20).
- Linux source `master`: commit `1e61db4fe7c354e8414e0ea90424301678ab0d41` (2026-12-20).
- OpenBSD source `master`: commit `cd3fc380738f1f9dc04a4539ec319e685d90e1ab` (2026-12-20).

**Evidence labels:** “Observed” means the owner-provided inventory or an upstream source explicitly says so. “Candidate” means technically relevant source, not a proven port. “Unknown” means the inventory/source inspected does not establish the fact.

## 3. Target-specific device matrix

| Target device | Target identity / current observation | Candidate implementation | Initial HIOS priority | Porting estimate |
|---|---|---|---:|---|
| UEFI display | UEFI; Intel UHD 620, PCI 8086:3ea0; 1920×1080 eDP panel | UEFI GOP framebuffer for bring-up; later evaluate i915/DRM | P0/P1 | GOP: low; accelerated GPU: very high |
| NVMe storage | SK hynix BC511, 6f:00.0, PCI 1c5c:1339; Linux `nvme` bound | FreeBSD `sys/dev/nvme`; NVMe specification | P1 | Medium–high |
| USB host | Intel Cannon Point-LP xHCI, 00:14.0, PCI 8086:9ded; Linux `xhci_hcd` bound | FreeBSD `sys/dev/usb/controller/xhci*`; xHCI specification | P1/P2 | High–very high |
| Wi-Fi | Intel AX200, 6e:00.0, PCI 8086:2723; Linux `iwlwifi` bound | FreeBSD native `sys/dev/iwx`; Linux `iwlwifi` as secondary reference | P2 | High–very high |
| Bluetooth | AX200 USB function; Linux `btusb` observed | FreeBSD/Linux Bluetooth HCI stack and USB transport | P3 | High |
| I2C touchpad | Synaptics SYNA30A0:00 / 06CB:CD74; Intel Serial IO I2C controllers 8086:9de8/9de9 | Linux I2C-HID / HID-multitouch as reference; ACPI device-resource parsing | P2 | High |
| Pen/finger digitizer | Wacom HID 056a:4898 observed | USB HID and Wacom report-descriptor handling | P2 | Medium–high |
| Audio | Intel Cannon Point-LP HDA 8086:9dc8; SOF HDA DSP stack bound in Linux | HDA controller, SOF firmware/topology and DSP stack | P3 | Very high |
| Camera | Internal UVC camera interfaces observed | UVC class over the USB service | P3 | Medium–high after xHCI |
| Fingerprint reader | Synaptics USB 06cb:00b7; no bound driver shown by collected USB tree | No validated donor selected; investigate protocol and libfprint/device support separately | P4 | Unknown / high |
| Thunderbolt | Intel Titan Ridge JHL7540; PCI 8086:15ea/15eb/15ec | Linux/FreeBSD Thunderbolt stack as research references | P4 | Very high |
| LTE modem | Intel XMM7360, PCI 8086:7360; Linux `iosm` bound | Linux `iosm` and modem protocol/firmware analysis | P4 | Very high |
| ACPI / hotkeys | ACPI sleep/lid/power buttons; Intel HID events; HP WMI hotkeys | ACPI event path, WMI and HID event services | P2/P3 | Medium–high |
| Thermal / power | Intel processor thermal and PCH thermal devices observed | ACPI thermal zones, Intel PCH/CPU monitoring | P2 | Medium–high |

The Linux driver names in the table show what the current Kali kernel bound on the collected boot. They are not proof that the implementation can be moved unchanged, or that HIOS can safely control the device.

## 4. Three most practical early hardware paths

### 4.1 UEFI GOP framebuffer — first visible output

Use the framebuffer and mode information obtained through UEFI Graphics Output Protocol. The UEFI specification explicitly positions GOP as a way for OS startup software to access a hardware framebuffer before a high-performance graphics driver is available.

This gives HIOS a simple visible console without depending on i915, Mesa, a GPU scheduler, or display acceleration. Retain the framebuffer memory range correctly after exiting boot services. Do not assume that GOP provides a complete native graphics stack or GPU acceleration.

**Recommendation:** GOP + serial/debug logging first; software-rendered terminal and basic 2D compositor next. Defer i915/DRM until the rest of the system is stable.

### 4.2 NVMe — first persistent-storage device

The FreeBSD NVMe implementation is split into controller, PCI attachment, queue-pair, namespace, and command files. The inspected `nvme_pci.c`, `nvme_ctrlr.c`, `nvme_qpair.c`, and `nvme_ns.c` carry BSD-2-Clause headers. This is a stronger initial donor candidate than the Linux PCI driver, whose inspected `drivers/nvme/host/pci.c` is GPL-2.0.

The FreeBSD code is still a kernel driver. It depends on FreeBSD device, memory, interrupt, and bus-DMA abstractions. A HIOS port must replace those interfaces rather than importing the FreeBSD kernel framework.

**Safe sequence:**
1. Parse PCI configuration and identify the NVMe controller without enabling bus mastering.
2. Give a dedicated driver domain only the required BAR, interrupt, and DMA capabilities.
3. Validate IOMMU translation and invalid-DMA containment before sending DMA commands.
4. Start with Identify Controller / Identify Namespace and read-only status/log commands.
5. Only then consider limited read-only block I/O against a disposable test target; do not read personal data or write to the owner's Kali system disk.
6. Enable write tests only on a disposable device/image after a recovery path exists.

The existing NVMe device is the system's active storage. A test must not overwrite, repartition, format, or issue write/format/sanitize commands against it.

### 4.3 xHCI + HID-only USB path

FreeBSD's native xHCI implementation has a BSD-2-Clause license header in the inspected PCI glue, controller core, and register header. Its PCI glue attaches the controller; the controller core depends on FreeBSD USB-core structures, DMA routines, task/process machinery, locks, and timing facilities. The driver is not a self-contained userspace binary.

A minimal HIOS milestone should enumerate the controller and USB topology, then support a small HID subset. Do not activate the entire USB surface in the first test. In particular, USB mass storage should be exposed as untrusted removable media and passed through quarantine/inspection policy; UVC, Bluetooth, and other class drivers can follow independently.

The target's built-in keyboard was reported as AT-compatible, but the exact controller/driver path must still be confirmed. Do not assume that this removes the need for xHCI support for external input or removable devices.

## 5. AX200 Wi-Fi — strong later candidate, not a first-boot dependency

### Device and driver evidence

The target is Intel AX200, PCI 8086:2723. FreeBSD 15.2's `iwx(4)` manual explicitly lists Intel Wi-Fi 6 AX200. The FreeBSD source tree has a native driver under `sys/dev/iwx/`; its device table contains PCI product 0x2723 as AX200. The driver originated from the OpenBSD `iwx` work and was extended in FreeBSD.

The FreeBSD `iwx(4)` caveats state that this driver does not support 802.11ax features and does not support hardware encryption offload. Therefore, “AX200 supported” means a usable subset of the device is supported, not complete Wi-Fi 6 feature parity.

FreeBSD also ships an `iwlwifi(4)` driver based on Linux iwlwifi and bridged through `linuxkpi` / `linuxkpi_wlan`. The FreeBSD manual describes that compatibility framework explicitly. It is evidence of a working integration strategy, but it is not a reason to adopt LinuxKPI wholesale in HIOS.

### Firmware dependency

The FreeBSD `if_iwxvar.h` source names the AX200 firmware image `iwlwifi-cc-a0-77.ucode`. The firmware is a separate binary asset, not automatically covered by the driver-source license. The FreeBSD ports recipe identifies `LICENCE.iwlwifi_firmware` as its license file; the upstream firmware repository's `WHENCE` tracks the AX200 image and firmware version.

Intel's firmware terms permit redistribution of the binary only without modification and with the required notice/disclaimer; they prohibit reverse engineering, decompilation, and disassembly. The patent grant is expressly conditioned on use with an OS licensed under an OSI-approved open-source license. HIOS currently has no top-level `LICENSE` file, so do not assume its future distribution terms satisfy this condition. Resolve HIOS licensing and firmware redistribution before bundling this blob.

**Recommendation:** preserve the firmware filename, version, hash, origin, license text, and load event in HIOS's component/provenance registry. Do not modify firmware or treat a firmware signature/hash as proof of its safety.

## 6. DMA, IOMMU groups, and service boundaries

The collected Linux boot reported 23 IOMMU groups (0–22). Relevant observations:

| Device | Observed group | Consequence for HIOS |
|---|---:|---|
| Intel UHD 620 (00:02.0) | 0 | Do not assume GPU access is isolated from every other platform function; evaluate the actual graphics DMA model. |
| Intel xHCI (00:14.0) | 5, shared with 00:14.2 Intel shared SRAM | Treat this pair as one isolation unit unless HIOS independently proves a narrower safe scope. |
| Intel AX200 (6e:00.0) | 21 | Candidate for a dedicated network-driver DMA domain. |
| SK hynix NVMe (6f:00.0) | 22 | Candidate for a dedicated storage-driver DMA domain. |
| HDA audio / LPC / SMBus / SPI | 12 | Do not claim per-function isolation for these devices based on the collected topology. |

These are Linux observations, not HIOS verification. Firmware, kernel settings, topology, or BIOS changes can alter grouping.

A HIOS device manager should grant a driver only the device's resources and the corresponding DMA domain. The driver must not control global IOMMU tables, arbitrary physical memory, or all PCI configuration space. Driver restart must not occur until the device is quiesced, outstanding DMA is drained or contained, mappings are invalidated, and interrupts are masked/cleared.

The seL4 proof caveat remains material: the official verified-configuration documentation says current verified configurations do not account for device address translation through an IOMMU. A working `KernelIOMMU` path is not the same as a formally verified IOMMU-enabled configuration. This is an architecture-level assurance gap for any DMA-capable driver, not a reason to silently disable the IOMMU.

## 7. Donor source and license samples

### FreeBSD NVMe

Pinned source snapshot: [FreeBSD source at 94bcf104](https://github.com/freebsd/freebsd-src/tree/94bcf1042404f95d0ac6571e3713f37170cd9724).

Representative files inspected:

- [nvme_pci.c](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/nvme/nvme_pci.c) — BSD-style 2-clause notice.
- [nvme_ctrlr.c](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/nvme/nvme_ctrlr.c) — SPDX BSD-2-Clause.
- [nvme_qpair.c](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/nvme/nvme_qpair.c) — SPDX BSD-2-Clause.
- [nvme_ns.c](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/nvme/nvme_ns.c) — SPDX BSD-2-Clause.

This is a representative license sample, not a completed audit of every file or transitive dependency in the NVMe subsystem.

### FreeBSD xHCI

Pinned source snapshot: same FreeBSD commit.

- [xhci_pci.c](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/usb/controller/xhci_pci.c) — SPDX BSD-2-Clause.
- [xhci.c](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/usb/controller/xhci.c) — SPDX BSD-2-Clause.
- [xhcireg.h](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/usb/controller/xhcireg.h) — SPDX BSD-2-Clause.

The wider USB stack and any class drivers remain subject to their own file-level audit.

### FreeBSD / OpenBSD iwx

Pinned source snapshot: FreeBSD commit `94bcf1042404f95d0ac6571e3713f37170cd9724`.

- [if_iwx.c](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/iwx/if_iwx.c) — SPDX `(GPL-2.0-only OR BSD-3-Clause) AND ISC`.
- [if_iwxvar.h](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/iwx/if_iwxvar.h) — same combined expression.
- [if_iwxreg.h](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/iwx/if_iwxreg.h) — SPDX `GPL-2.0-only OR BSD-3-Clause`.
- [if_iwx_debug.c](https://github.com/freebsd/freebsd-src/blob/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/iwx/if_iwx_debug.c) — SPDX BSD-2-Clause.

The `OR BSD-3-Clause` choice may permit reuse of the dual-licensed portions under BSD terms, but the `AND ISC` condition and all notices must be preserved. Do not summarize the whole driver as simply “BSD licensed”; audit every imported file and dependency.

For comparison, the inspected Linux `iwlwifi/pcie/drv.c` and `iwlwifi/mvm/mac80211.c` files are dual-licensed `GPL-2.0 OR BSD-3-Clause`, but the complete mac80211/cfg80211 and kernel dependency tree is not thereby made a permissive, portable HIOS component.

## 8. HIOS-native integration shape (proposal only)

Do not reproduce FreeBSD's `device_t`, `bus_dma`, USB core, or network stack interfaces as HIOS's global ABI. Define a narrow platform contract with the following pieces:

- **PCI/device broker:** enumerates functions, owns configuration-space access, BARs, reset and power operations; issues per-device capabilities.
- **DMA/IOMMU manager:** allocates and maps DMA buffers, enforces the device's IOMMU domain, supports invalidation and revocation, and records faults. Ordinary drivers do not program global translation tables.
- **Interrupt service:** allocates, masks, acknowledges, and revokes device interrupt endpoints.
- **Driver lifecycle manager:** does not restart or reassign a device until DMA and interrupts are demonstrably quiescent.
- **Class interfaces:** block-device requests for NVMe; HID events and USB topology for xHCI; bounded packet queues for AX200. These interfaces are HIOS-owned and versioned.
- **Firmware service:** provides only declared, integrity-checked firmware objects and records the exact blob/hash/license. The driver cannot search arbitrary filesystem paths for firmware.

Initial process separation proposal:

1. NVMe driver domain owns only the NVMe controller and its IOMMU context; exposes a block interface to a storage service.
2. xHCI domain owns the integrated controller's observed isolation group; individual HID, mass-storage, UVC, and Bluetooth class parsers stay outside the kernel and should be separated from one another.
3. AX200 domain owns only the AX200 function and its DMA context; a network service owns IP and policy, not the hardware driver.

This is a service-topology proposal, not an accepted ADR or a claim that the current kernel candidate already enforces it.

## 9. Validation sequence and safety gates

1. Emulator-only boot: validate loader, kernel entry, memory map, GOP handoff, console, and ACPI parser. Emulation remains a development test environment, not part of HIOS's architecture.
2. Hardware read-only inventory: enumerate PCI devices and ACPI tables without enabling bus mastering or changing device state.
3. IOMMU gate: demonstrate device scopes, per-group assignment, restrictive mappings, interrupt remapping, unmapped-DMA faults, invalidation, and reset/restart behaviour.
4. NVMe gate: issue Identify/log commands only after the IOMMU gate. Do not read owner data or write to the current system disk.
5. xHCI gate: use a disposable test keyboard/device; initially enable HID only. Test malformed descriptors, disconnect/reconnect, DMA teardown, and service crash.
6. Wi-Fi gate: verify the exact AX200 firmware requirement and license; test only after network-service and DMA isolation paths exist.
7. Add tests for timeout, firmware failure, device reset, malformed responses, stale DMA, interrupt storms, and service restart.

No physical test is authorized by this report. Follow `AGENTS.md`: no privileged commands, firmware changes, repartitioning, bootloader writes, or host modifications without explicit owner approval.

## 10. Unknowns requiring follow-up

- Exact loaded AX200 firmware filename/version on the owner's current Kali boot; the hardware report did not establish it.
- Whether the internal keyboard is exposed through an i8042/AT path or another controller; “AT-compatible” alone is not enough to select a driver.
- Exact ACPI tables and device resources for I2C HID, Wacom, camera, and sensor/hinge devices.
- Exact NVMe namespace count, Identify data, queue capabilities, and power-management behaviour. Do not collect these from the current system disk until a read-only HIOS test plan is approved.
- Whether the target's BIOS settings and device grouping remain unchanged on a future HIOS boot.
- Full file-level license and dependency audit for every proposed import, especially the iwx implementation and Intel firmware.
- A HIOS distribution license decision, required before firmware redistribution is treated as solved.
- The first kernel/driver execution model, especially whether its IOMMU implementation is verified or merely operational.

## 11. Primary sources

### Target inventory
- [HIOS Target 001 hardware profile](../../PLATFORM_TARGET_001.md)

### NVMe and xHCI
- [FreeBSD NVMe driver source, pinned](https://github.com/freebsd/freebsd-src/tree/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/nvme)
- [FreeBSD NVMe manual, 15.2](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+15.2-STABLE&query=nvme&sektion=4)
- [FreeBSD xHCI source, pinned](https://github.com/freebsd/freebsd-src/tree/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/usb/controller)
- [Linux xHCI PCI source, pinned](https://github.com/torvalds/linux/blob/1e61db4fe7c354e8414e0ea90424301678ab0d41/drivers/usb/host/xhci-pci.c)

### AX200
- [FreeBSD iwx source, pinned](https://github.com/freebsd/freebsd-src/tree/94bcf1042404f95d0ac6571e3713f37170cd9724/sys/dev/iwx)
- [FreeBSD iwx(4), 15.2](https://man.freebsd.org/cgi/man.cgi?apropos=0&manpath=FreeBSD+15.2-RELEASE+and+Ports&query=iwx&sektion=4)
- [FreeBSD iwlwifi(4), stable/15](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD-STABLE&query=iwlwifi&sektion=4)
- [FreeBSD wireless update: iwx origin and integration](https://www.freebsd.org/status/report-2025-01-2025-03/wireless-iwx/)
- [FreeBSD firmware port recipe](https://cgit.freebsd.org/ports/tree/net/wifi-firmware-iwlwifi-kmod/Makefile)
- [Linux firmware WHENCE](https://kernel.googlesource.com/pub/scm/linux/kernel/git/firmware/linux-firmware/%2B/refs/heads/main/WHENCE)
- [Intel iwlwifi firmware license](https://gitlab.com/kernel-firmware/linux-firmware/-/blob/20240410/LICENCE.iwlwifi_firmware)

### Graphics / boot
- [UEFI Specification — Graphics Output Protocol](https://uefi.org/specs/UEFI/2.10/12_Protocols_Console_Support.html#graphics-output-protocol)
- [Linux i915 firmware loader source](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/%2B/refs/heads/master/drivers/gpu/drm/i915/gt/uc/intel_uc_fw.c)

---

**Current recommendation:** keep the kernel undecided. Use GOP for the first visible boot; evaluate FreeBSD NVMe and xHCI as the primary early code-donor candidates; keep AX200 as the first serious network-driver candidate after the native packet/network service and firmware licensing are resolved. No source code has been imported.


## 12. L4Re driver/service ecosystem findings — checked 2026-12-20

L4Re itself provides a useful comparator for the target's service architecture and should be evaluated alongside BSD donor drivers:

### NVMe server

The public `kernkonzept/nvme-driver` repository contains a native L4Re NVMe server. The inspected package commit is `4019a0a9333eb8de397176c3669ebee5468a6f2f` (2026-11-30); its package SPDX manifest declares MIT. Its README describes an NVMe driver/server that makes devices available to L4Re applications (and optional virtualization use) through a block-device service. Its `Control` manifest declares dependencies on `libblock-device`, `libio-vbus`, standard libraries and `drivers-frst`.

This is an important service-architecture and code candidate. Do not assume it is a ready HIOS driver: map each dependency, DMA/IRQ path, controller reset lifecycle and license before reuse. HIOS can define its own native block IPC; it does not need to use VMs or adopt Virtio as a product architecture. The report's FreeBSD NVMe driver remains a strong alternate source for controller mechanics and permissive source terms.

### USB

The inspected L4Re USB package README describes OHCI host-controller support and HID keyboard/pointing devices. It does not document a ready xHCI controller driver for Target 001's Intel Cannon Point-LP xHCI. Thus L4Re provides a useful HID service and class-driver architecture reference, but **does not close the target xHCI gap**. The FreeBSD xHCI implementation remains the current code-donor candidate for the controller path.

### Networking

The inspected L4Re Ixl userspace driver collection lists e1000, I350/82576, I225, X520 and X540 NICs. It does not list Intel AX200. Its README notes that advanced offloads and SR-IOV are missing. Therefore, no native L4Re AX200 driver has been identified; FreeBSD native `iwx` remains the stronger target-specific candidate for later evaluation, with firmware and license review.

### Consequence for the initial driver shortlist

- Keep UEFI GOP first for visible output.
- Evaluate L4Re NVMe server as a first-class native service candidate and compare it with FreeBSD's NVMe driver sources.
- Use FreeBSD xHCI as the primary xHCI driver donor candidate; L4Re USB package is currently OHCI/HID, not xHCI.
- Keep AX200 after core IOMMU, packet, networking and firmware-policy work; neither L4Re Ixl nor the L4Re USB package solves it.
- Do not import any of these components until exact file-level license and dependency audits are complete.


## 13. Graphics and input path — Target 001

### Early display: UEFI GOP, not legacy VESA

UEFI GOP exposes supported modes, pixel-format information, framebuffer base and size. The UEFI specification explicitly describes it as an early-boot interface for software to access a linear framebuffer before a high-performance graphics driver is loaded. It is not a full GPU driver or accelerated desktop API.

HIOS should capture the GOP mode and framebuffer metadata before ExitBootServices, reserve the framebuffer range in its physical-memory map, map it with the correct device-memory/cache attributes, and retain exclusive compositor ownership. After the boot-services transition, HIOS must not assume it can continue calling UEFI GOP methods; it should use the captured framebuffer directly until a native display driver takes over.

### First desktop: software compositor and own display contract

The first HIOS graphical milestone should consist of:
- a compositor/display server that owns the scanout framebuffer and mode metadata;
- shared-memory surface objects with explicit client write rights, dimensions, stride, format and revocation/lifetime rules;
- compositor-side validation of surface bounds and clipping (never trust client-provided pointers or dimensions);
- software composition and damage tracking;
- separate input event service and focus broker;
- a headless/serial fallback for recovery.

Applications must not receive raw physical framebuffer addresses or arbitrary scanout controls. The compositor is a security boundary because it consumes untrusted pixel buffers, geometry, damage regions and input focus requests.

### Intel UHD 620 acceleration is a separate large project

The target GPU is Intel UHD Graphics 620 (8086:3ea0). Intel documentation lists UHD 620 in its 7th–10th Generation graphics driver family and classifies 6th–10th Generation graphics as legacy support with critical fixes/security vulnerabilities only. That vendor support status is a long-term maintenance risk, not a statement that the Linux i915 source cannot run or that HIOS has a driver.

Intel's Gen9+ graphics stack includes microcontrollers such as GuC, HuC and DMC; Linux i915 documentation describes firmware loading, GPU workload scheduling, command submission and media offload. A complete accelerated driver therefore entails far more than setting a display mode: GPU memory management, command submission, synchronization/fences, reset and fault recovery, firmware provenance/loading, display engine, power states and a userspace graphics API.

FreeBSD's drm-kmod is a port of Linux DRM drivers using linuxkpi and is built against a matching FreeBSD kernel source version. This is evidence that even FreeBSD chose a compatibility layer to keep a relatively small delta from Linux DRM; it is not a portable, standalone HIOS graphics driver. HIOS should not copy drm-kmod plus LinuxKPI wholesale into its initial kernel.

### Existing component OS graphics references

- L4Re provides fb-drv and Mag. fb-drv provides low-level graphics access and has VESA BIOS calls on Intel x86; Mag multiplexes graphics and input among applications/windowing environments but explicitly is not a full window manager. Do not assume legacy VESA support is available when the target boots through UEFI without CSM; prefer GOP.
- Redox provides Orbital (display server, window manager and compositor) plus VESA and input services. This is a useful full desktop architecture reference, but the current published driver list does not establish Intel UHD 620 acceleration for Target 001.
- HelenOS documents framebuffer-based display output and no general runtime mode setting on its listed real display paths; its graphics stack is an architectural reference, not a target GPU solution.

### Input is not one HID driver

Target 001 input devices require distinct discovery/transport paths:
- AT-compatible internal keyboard and ACPI buttons: the actual controller/interrupt path remains to be confirmed; do not assume a PS/2 controller just from the inventory label.
- Synaptics touchpad: I2C-HID path through Intel Serial IO controller and ACPI-described resources; requires I2C controller, HID-over-I2C, report descriptor and multitouch semantics.
- Wacom pen/finger device: separate HID report parsing and stylus pressure/buttons/coordinates; must be tested independently.
- External USB keyboard/mouse: xHCI plus USB HID class; depends on the xHCI/IOMMU gate.
- Touch orientation/hinge: likely needs ACPI sensor/platform events and screen-orientation policy; exact device/resource mapping is unknown.

Do not make the desktop input service responsible for raw device access. Device services should produce normalized event streams; a policy-aware input broker routes them to the focused session/application.

### Initial graphics/input ordering

1. UEFI GOP snapshot + serial console, then a reserved software framebuffer.
2. HIOS display service and software compositor with bounded client surfaces.
3. Input broker; first available safe keyboard path, then USB HID after xHCI is safe.
4. I2C-HID touchpad and Wacom pen as separate drivers/services.
5. Display mode/EDID and power-management research.
6. Intel UHD 620 native acceleration only after service ABI, DMA, GPU memory management and firmware provenance are in place.

No GPU code was imported or target graphics hardware tested by this report.

Primary sources:
- UEFI GOP: https://uefi.org/specs/UEFI/2.10/12_Protocols_Console_Support.html
- Intel graphics support policy: https://www.intel.com/content/www/us/en/support/articles/000091662/graphics.html
- Intel Gen9+ i915 architecture/firmware: https://github.com/torvalds/linux/blob/master/Documentation/gpu/i915.rst
- FreeBSD DRM porting: https://github.com/freebsd/drm-kmod
- FreeBSD 2026 DRM update: https://www.freebsd.org/status/report-2026-04-2026-06/drm-drivers/
- L4Re servers: https://l4re.org/doc/l4re_servers.html
- L4Re Mag: https://l4re.org/doc/l4re_servers_mag.html
- Redox drivers: https://github.com/redox-os/drivers
- Redox Orbital: https://github.com/redox-os/orbital
- HelenOS hardware support: https://www.helenos.org/wiki/HardwareSupport

**Updated recommendation:** use GOP and a HIOS-owned software compositor for the first desktop. Treat UHD 620 acceleration as a later, high-effort optional backend. Keep I2C-HID touchpad, Wacom pen and USB HID as separate driver milestones.

## 14. L4Re NVMe server protocol and security controls — clarification

The official L4Re NVMe server documentation makes the client boundary more explicit than the repository README alone:

- The server has a hardware-driver half that communicates with the PCIe NVMe controller and handles interrupts, plus a virtual block-device half that translates client requests into NVMe requests.
- It exports namespaces or partitions to clients through a Virtio block interface. Virtio here is a message/device protocol used between native services; it does not require HIOS to run a guest VM or to adopt VM-based OS composition.
- Clients can be configured statically at server startup or connected/disconnected dynamically at runtime.
- The client interface exposes a read-only option for a session. The server can also be configured with an allow-list of trusted dataspace capabilities; when that list is supplied, communication through unregistered dataspaces is disabled.
- The server requires a vbus capability to discover NVMe controllers and a capability-based client/session interface.

**HIOS implication:** this is a useful reference for per-client block sessions, read-only exports and dataspace allow-listing. It is not yet a direct HIOS block service: adapt or replace the Virtio-block client contract with the native HIOS block IPC and check the driver’s DMA/interrupt/reset dependencies. A read-only setting is session policy, not a substitute for kernel-enforced storage write authority or safe NVMe controller ownership.

Primary source: https://www.l4re.org/doc/l4re_servers_nvme_driver.html
