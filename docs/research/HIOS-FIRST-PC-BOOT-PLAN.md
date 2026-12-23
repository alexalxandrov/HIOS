# HIOS first physical PC boot — Target 001 plan

## 0. Current hosted qualification result — 2026-12-23

**Hosted first-boot path: PASS in QEMU/OVMF. First physical attempt: reached the GRUB UEFI entry marker only; HIOS first-boot acceptance remains NOT PASSED.**

Owner-reported physical attempt on 2026-12-23:
```text
error: serial port 'com0' isn't found.
error: terminal 'serial' isn't found.
error: terminal 'serial' isn't found.
HIOS_GRUB_UEFI_ENTRY
```
This confirms the UEFI → GRUB EFI entry stage only. The missing COM0/serial-terminal messages are GRUB console diagnostics; they do not prove a fatal boot failure, but the observation also does not prove Multiboot2 handoff, seL4 entry, physical BootInfo validation or `HIOS_PC_BOOTED`. Retained details and the next diagnostic gate are in [HIOS-FIRST-BOOT-OBSERVATIONS.md](HIOS-FIRST-BOOT-OBSERVATIONS.md).

The owner reports that the screen remains stuck at `HIOS_GRUB_UEFI_ENTRY`. In the current embedded script, the next command is `search --no-floppy --label --set=root HIOSBOOT`; the following commands load the Multiboot2 kernel and root-task module. A diagnostic candidate adds stage markers and makes serial optional. It is under hosted QEMU/OVMF validation and is not yet a replacement USB image.

Candidate revision: `feature/persistent-supervisor-tcb-prototype` commit `fb77ccc450cb8dc8e46c44d81ade5d0a79c6d62e`.

| Gate | Result | Evidence / boundary |
|---|---|---|
| Native build, exact kernel/root-task evidence, freestanding child ELF and BootInfo configuration | PASS | Included in bootstrap/QEMU [run #51367425945](https://github.com/alexalxandrov/HIOS/actions/runs/51367425945). |
| Isolated child and service test path, W^X/NX, guard fault, cleanup/ASID release, supervisor TCB/loop | PASS, 10/10 cold QEMU boots | Same run; evidence artifact [17677177078](https://github.com/alexalxandrov/HIOS/actions/runs/51367425945/artifacts/17677177078). This is a hosted prototype, not physical validation or a frozen ABI. |
| UEFI removable-media path through GRUB2/Multiboot2, seL4 and HIOS | PASS, 10/10 cold OVMF boots | [Run #51367425903](https://github.com/alexalxandrov/HIOS/actions/runs/51367425903), exact same commit and bootstrap artifact; evidence artifact [17677597719](https://github.com/alexalxandrov/HIOS/actions/runs/51367425903/artifacts/17677597719). |
| GOP/framebuffer mapping and visible banner readback | PASS in OVMF | Virtual mode 1280×800×32; HIOS verified the 84×7 banner pixel readback and emitted `HIOS_PC_BOOTED`. This does not qualify the HP panel/GOP mode. |
| Resident supervisor task | PASS as a limited prototype | Separate TCB/CSpace/VSpace/ASID; endpoint-only delegated caps; five request/reply events and resident receive loop. Bootstrap still owns service construction/lifecycle; this is not yet the final service manager. |
| Final first-boot logging and system-control/health services | OPEN | The current server/client test workloads are not the final named first-boot services. Implement and validate those roles and a fail-closed boot-health contract before physical boot. |
| Signed boot, Secure Boot, TPM measurement, anti-rollback and recovery | OPEN | Current image is unsigned developer-mode OVMF media. Do not change firmware settings or keys to make it pass. |
| Fresh Target 001 inventory and first-boot acceptance | OPEN / NOT PASSED | The hardware report is from 2026-12-20 and must be refreshed read-only. The first reported attempt reached the GRUB UEFI entry marker only; no seL4/HIOS readiness evidence exists yet. The external Transcend USB was written with the test image; no internal-disk or firmware change has been reported, and this must be verified during the fresh inventory. |

### Candidate removable image

The workflow produced `hios-uefi-usb.img`, 128 MiB, SHA-256:

`f8af50c1d37304060db355fa72ad7ae7213474dca896f8b2acac5f31484d659f`.

It is a hosted-test candidate, not an installer or an authorization to write a USB device. Its OVMF success is scoped to the tested virtual hardware. Writing it to an external medium is a separate destructive operation requiring explicit approval for the exact identified device. The internal BC511/Kali disk, EFI NVRAM/BootOrder, Secure Boot state and firmware must remain untouched.

**Status:** PREPARATION PLAN — no physical boot is authorized  
**Target 001:** HP EliteBook x360 1030 G4, based on the sanitized read-only report collected 2026-12-20  
**First media:** external USB flash drive or external SSD only; no internal installation  
**Runtime scope:** single-core x86_64 seL4 17.0.0-derived kernel, HIOS supervisor, minimal log/health services, UEFI framebuffer/serial output only

## 1. What counts as the first successful PC boot

The first physical boot is deliberately smaller than a usable desktop. It is complete only when the target laptop, started from external media, has:

1. Entered the pinned HIOS seL4 kernel and validated its real BootInfo/physical memory map.
2. Started the dedicated HIOS supervisor and at least two isolated services: logging and system-control/health.
3. Validated service identities, generations, endpoint badges and memory/capability boundaries.
4. Rendered a visible HIOS boot banner on the internal display through a validated UEFI GOP/framebuffer handoff; serial output is retained where a usable serial path exists.
5. Emitted `HIOS_PC_BOOTED` only after the supervisor and required services report healthy.
6. Demonstrated a controlled failure marker and fail-closed behaviour if a required boot invariant is broken.
7. Completed a clean recovery test: remove the external boot media and boot the existing Kali installation without repairing or modifying the internal disk.

This milestone is **not** a desktop, an NVMe filesystem, Wi-Fi, USB input support, GPU acceleration, a hardware-qualified release or a claim of whole-system formal verification.

## 2. Target 001 facts and items requiring refresh

The repository inventory records an HP EliteBook x360 1030 G4, Intel Core i7-8665U, Intel UHD Graphics 620, 15 GiB OS-visible RAM, UEFI, TPM 2.0 and an SK hynix BC511 internal NVMe. The same report observed Secure Boot disabled at collection time (2026-12-20), but that is a historical observation, not a guarantee of the current firmware setting.

Before any physical attempt, obtain a fresh, read-only inventory and review:
- current UEFI boot mode, Secure Boot state, firmware version and boot menu options;
- CPU features and topology as currently exposed;
- ACPI RSDP, MADT, FADT and memory map;
- GOP framebuffer mode and handoff data;
- timer and interrupt-controller configuration;
- PCI/IOMMU topology, with all device access still disabled for this first boot;
- exact external-media identity and a tested recovery route.

Do not infer target qualification from Linux driver bindings or from the fact that Kali currently boots.

## 3. Boot artifact and external media

The candidate artifact is a removable UEFI boot medium with:
- a dedicated EFI System Partition (FAT32);
- a pinned x86_64 UEFI loader;
- the exact pinned seL4 kernel image;
- the HIOS root task and supervisor/service payloads;
- an immutable boot manifest containing build IDs and SHA-256 hashes;
- detached signatures and an embedded/pinned verification key;
- a fixed, reviewed boot configuration and a recovery entry.

The bootloader must load the kernel and root task into RAM before seL4 takes control. HIOS does not need an NVMe driver or a USB storage driver for the initial running system: firmware/bootloader performs the load, and no block-device service is started after handoff.

The first test medium must not contain an installer and must not write to the internal BC511 NVMe.

## 4. Boot-chain qualification

GRUB2 UEFI + Multiboot remains a candidate, not a selected or qualified boot chain. The official seL4 PC99 64-bit documentation describes the x86 image as Multiboot-compliant and supplies a GRUB2 stanza using `multiboot` for the kernel and `module` for the rootserver. It also notes that real-hardware console output is normally serial. This validates the existence of a documented GRUB/Multiboot path, but does not alone prove UEFI + Secure Boot compatibility on Target 001.

The emulated qualification must use QEMU + OVMF and test:
- UEFI removable-media path (`EFI/BOOT/BOOTX64.EFI`) and the exact GRUB build/modules;
- whether the `multiboot` command is available and permitted in the selected UEFI/lockdown mode;
- valid signatures for the EFI loader, kernel, root task, modules and configuration;
- deliberate signature/hash corruption and wrong-key rejection before kernel handoff;
- immutable/embedded configuration and resistance to GRUB console/configuration bypass;
- Multiboot memory-map, ACPI and framebuffer handoff into seL4/HIOS;
- TPM event log/PCR measurements only where a TPM module is loaded early enough and measurement failures are configured to fail closed;
- recovery entry and rollback/anti-rollback behaviour;
- artifact hashes and exact serial/debug logs.

The GRUB manual documents shim-lock/lockdown and signature checking for kernels and modules; it also warns that an unprotected GRUB console can disable signature enforcement. It describes TPM event measurements and notes that GRUB does not measure its own core image and makes no measurements until the TPM module is loaded. The chosen image therefore needs an explicit, tested verifier and measurement policy; a successful GRUB launch is not sufficient.

Do not change Secure Boot state, enroll/delete keys or modify firmware to make a test pass. If the image cannot load under the current firmware policy, stop and fix the boot chain in QEMU or prepare a separately reviewed plan. Do not bypass the policy.

## 5. First-boot hardware contract

The first physical system deliberately uses a no-device-authority profile:
- one CPU node / one core for the initial seL4 configuration;
- no PCI driver, NVMe, xHCI, Wi-Fi, audio, Bluetooth, camera or Thunderbolt service;
- no device Untyped, IRQ, I/O-port, MMIO or DMA capability delegated to the supervisor or services;
- no IOMMU setup claim; DMA-capable devices remain unused;
- no internal storage enumeration or mount by HIOS;
- output only through the firmware-provided framebuffer after its handoff is validated, plus serial/debug output where available;
- no persistent filesystem or internal disk write.

The initial task must explicitly keep device Untyped capabilities outside all supervisor/service CSpaces. Merely not starting a driver is not a sufficient authority proof; the CSpace/capability audit must show that device and IRQ authority was not delegated.

This restricted profile is intentional. Storage, USB input, network, ACPI-driven power management and additional hardware are separate driver/authority gates after first boot.

## 6. Physical execution and recovery procedure

A limited first physical attempt was reported on 2026-12-23 and reached only the GRUB UEFI entry marker; it did not satisfy first-boot acceptance. Do not treat this observation as qualification or as permission to skip any gate below. This document does not authorize additional physical boot attempts.

Before that operation:
1. Complete Gate 0–3 in `docs/ROADMAP.md`, including persistent supervisor, QEMU/OVMF boot chain, signature negatives and recovery.
2. Refresh Target 001 inventory read-only and review the actual current firmware state.
3. Identify the external test medium by model/capacity and verify it contains no needed data.
4. Prepare and verify the external medium as a destructive write operation only after explicit approval for that exact device.
5. Preserve a separate known-good recovery path and retain the Kali/internal NVMe untouched.
6. Use the firmware's one-time boot menu to select the external device. Do not add an EFI NVRAM entry or change BootOrder.
7. Boot the HIOS image, record output and hashes, perform no installation/update to any disk, then power down.
8. Remove the external medium and verify that the existing Kali boot path still works.

Stop immediately on any unexpected disk selection, EFI-variable prompt, Secure Boot/key prompt, firmware change request, storage write request, DMA/device-authority request or unexplained hardware fault.

## 7. Acceptance checklist

A first physical PC boot is accepted only when all items below are evidenced:

- [ ] Current read-only Target 001 inventory reviewed.
- [ ] Reproducible kernel/root-task/supervisor build and artifact hashes retained.
- [ ] QEMU + OVMF UEFI boot succeeds across ten cold runs.
- [ ] Positive and negative signature/manifest tests pass; invalid artifacts fail before kernel handoff.
- [ ] ACPI/memory-map/GOP handoff validators pass against captured QEMU firmware data.
- [ ] Supervisor and log/health services pass their lifecycle and fault tests.
- [ ] No device/IRQ/DMA/IO-port/MMIO caps are delegated; no storage service is started.
- [ ] Recovery path tested in QEMU and a separate physical recovery medium is available.
- [ ] Owner explicitly approves writing the identified external medium and making the first physical boot attempt.
- [ ] First physical boot shows `HIOS_PC_BOOTED` and the required healthy-service state.
- [ ] Three subsequent cold external-media boots reproduce the same readiness and evidence.
- [ ] External media removal returns the machine to the existing Kali installation without internal-disk repair.

## 8. Explicit boundaries

- No partitioning or writes to internal storage.
- No installation of a bootloader on the internal EFI System Partition.
- No EFI NVRAM/BootOrder changes.
- No Secure Boot database or firmware setting changes.
- No package installation or modifications to Kali.
- No device, IRQ, DMA or IOMMU use in the first boot.
- No physical boot without explicit approval for the identified external medium and operation.
- Passing the first boot does not qualify the display/GPU, keyboard, touch, NVMe, Wi-Fi, IOMMU, SMP or any other untested hardware path.
