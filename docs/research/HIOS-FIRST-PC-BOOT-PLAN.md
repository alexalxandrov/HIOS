# HIOS first physical PC boot — Target 001 plan

**Status:** OWNER-CONFIRMED PHYSICAL BOOT — pre-ledger main image, enlarged 2× GOP panel and FINAL IDLE LOOP behaved as expected on Target 001 (2026-12-23). Current ledger image awaits physical retest; full platform qualification remains incomplete  
**Target 001:** HP EliteBook x360 1030 G4, based on the sanitized read-only report collected 2026-12-20  
**First media:** external USB flash drive or external SSD only; no internal installation  
**Runtime scope:** single-core x86_64 seL4 17.0.0-derived kernel, HIOS supervisor, minimal log/health services, UEFI framebuffer/serial output only

## 1. What counts as the first successful PC boot

**Owner-confirmed result (2026-12-23):** the pre-ledger main-branch image on physical Target 001 behaved as expected, including the enlarged 2× GOP diagnostics panel and final idle-loop checkpoint. The newer ledger image is main commit `bd9ec4d585512bd7b1286796c0d88052de210e07`; it passed QEMU and 10/10 UEFI/OVMF boots, but has not yet been physically booted. The earlier physical result does not complete the acceptance checklist below: exact image identity/hash mapped to the physical attempt, captured serial evidence, fresh target inventory, controlled physical failure testing, repeat physical cold boots and clean recovery to Kali remain outstanding.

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

### Build artifact and integrity verification

The UEFI/OVMF evidence artifact contains the raw `hios-uefi-usb.img`, component files, `SHA256SUMS`, `BUILD-MANIFEST.json`, and `BUILD-MANIFEST.sha256`. The manifest binds:
- the exact commit checked out by the UEFI image-builder workflow;
- the separate commit of the successful bootstrap/QEMU input artifact;
- the workflow run/attempt and bootstrap run identity;
- the raw image size and SHA-256;
- the component hashes, tool-version evidence, and GPT/ESP/FAT32 verification result.

After downloading and extracting the artifact, verify it before any physical-media operation:

```sh
sha256sum --check SHA256SUMS
sha256sum --check BUILD-MANIFEST.sha256
python3 tools/verify_uefi_image.py hios-uefi-usb.img
python3 - <<'PY'
import hashlib
import json
from pathlib import Path

manifest = json.loads(Path("BUILD-MANIFEST.json").read_text(encoding="utf-8"))
image = Path(manifest["image"]["filename"])
assert image.stat().st_size == manifest["image"]["bytes"]
assert hashlib.sha256(image.read_bytes()).hexdigest() == manifest["image"]["sha256"]
print("HIOS image manifest verified:", manifest["source"]["workflow_commit"])
print("Bootstrap input commit:", manifest["source"]["bootstrap_commit"])
print("Image SHA-256:", manifest["image"]["sha256"])
PY
```

`BUILD-MANIFEST.sha256` detects accidental manifest corruption; it is **not a digital signature** and does not authenticate the artifact against a trusted signing key. The current developer image remains unsigned and is not Secure Boot qualified. Never treat the manifest as a substitute for future signature verification.


## 4. Boot-chain qualification

GRUB2 UEFI + Multiboot remains a candidate, not a selected or qualified production boot chain. The official seL4 PC99 64-bit documentation describes the x86 image as Multiboot-compliant. Hosted OVMF CI [run #51356117694](https://github.com/alexalxandrov/HIOS/actions/runs/51356117694) demonstrates one successful developer-mode path: OVMF → removable GPT/FAT32 disk → GRUB2 EFI → Multiboot2 → seL4 17.0.0 → HIOS prototype-9 root task. ACPI RSDT/MADT were parsed, NX was enabled, and kernel/module placement was non-overlapping. The kernel reported GOP framebuffer metadata `0x80000000`, `1280x800`, `32 bpp`, pitch `5120`, type `1`; the initial task found a covering device-Untyped capability, mapped eight 4-KiB device frames RW/NX with x86 UC attributes, and wrote the `HIOS_PC_BOOTED` 5×7 banner. [Run #51358132361](https://github.com/alexalxandrov/HIOS/actions/runs/51358132361) additionally read back all 588 banner pixels and matched the expected pattern (200 white pixels, checksum `0xa274bbad52080b27`). Ten independent cold OVMF repeats now pass in [run #51360920186](https://github.com/alexalxandrov/HIOS/actions/runs/51360920186); each run starts with fresh OVMF variables and reproduces the banner pixel checksum. The run is unsigned and does not test Secure Boot, shim-lock, TPM measured boot, anti-rollback, Target 001 firmware or physical hardware.

The first observed kernel physical reservation was `[0x100000, 0xa13000)`; the rootserver module was `[0x1992000, 0x23a5000)`. The packaging step adds trailing zero padding after the unchanged rootserver ELF payload/program headers so the GRUB module allocator cannot place the module in a PT_LOAD gap inside seL4's contiguous kernel-image reservation. The workflow asserts `module.start >= kernel.end`.

The emulated qualification must use QEMU + OVMF and test:
- UEFI removable-media path (`EFI/BOOT/BOOTX64.EFI`) and the exact GRUB build/modules;
- whether the `multiboot` command is available and permitted in the selected UEFI/lockdown mode;
- valid signatures for the EFI loader, kernel, root task, modules and configuration;
- deliberate signature/hash corruption and wrong-key rejection before kernel handoff;
- immutable/embedded configuration and resistance to GRUB console/configuration bypass;
- [x] Multiboot2, ACPI and framebuffer metadata handoff into seL4/HIOS in OVMF (runs #51350298505 and #51350785047). The owner now also reports a physical Target 001 GOP display with HIOS_PC_BOOTED and the bootstrap/supervisor diagnostics through FINAL IDLE LOOP (2026-12-23); the exact image hash and serial capture are still outstanding.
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

The first physical Target 001 boot was owner-reported on 2026-12-23. Any subsequent physical-media write or boot remains a separate, explicitly approved operation; this document does not authorize another destructive write.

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

- [ ] Current read-only Target 001 inventory reviewed and attached to this exact boot attempt.
- [ ] Reproducible kernel/root-task/supervisor build and artifact hashes retained.
- [x] QEMU + OVMF UEFI boot succeeds across ten cold runs (emulator qualification only).
- [ ] Preserve the exact image/build SHA-256 and map it to the physical boot attempt.
- [ ] Positive and negative signature/manifest tests pass; invalid artifacts fail before kernel handoff.
- [x] ACPI RSDT/MADT and Multiboot2 GOP framebuffer handoff validated in hosted OVMF; device-Untyped coverage found and the first RW/NX/UC banner mapping completed [run #51356117694](https://github.com/alexalxandrov/HIOS/actions/runs/51356117694).
- [x] Verify all 588 banner pixels by readback in OVMF [run #51358132361](https://github.com/alexalxandrov/HIOS/actions/runs/51358132361).
- [ ] Complete explicit memory-map range sanity checks and perform independent Target 001 read-only firmware/GOP inventory before any physical-media operation.
- [ ] Supervisor and log/health services pass their lifecycle and fault tests.
- [ ] No device/IRQ/DMA/IO-port/MMIO caps are delegated; no storage service is started.
- [ ] Recovery path tested in QEMU and a separate physical recovery medium is available.
- [x] Owner confirmed the first physical Target 001 boot attempt (2026-12-23); exact media identity and image hash still need attaching to the evidence bundle.
- [x] Owner reports that the first physical boot showed HIOS_PC_BOOTED, supervisor/service PASS checkpoints and FINAL IDLE LOOP; exact image SHA-256 and captured serial evidence remain outstanding.
- [ ] Three subsequent cold external-media boots reproduce the same readiness and evidence.
- [ ] External media removal returns the machine to the existing Kali installation without internal-disk repair.

## 8. Explicit boundaries

- No partitioning or writes to internal storage.
- No installation of a bootloader on the internal EFI System Partition.
- No EFI NVRAM/BootOrder changes.
- No Secure Boot database or firmware setting changes.
- No package installation or modifications to Kali.
- No device, IRQ, DMA or IOMMU use in the first boot.
- No subsequent physical boot or destructive external-media write without explicit approval for the identified medium and operation.
- Passing the first boot does not qualify the display/GPU, keyboard, touch, NVMe, Wi-Fi, IOMMU, SMP or any other untested hardware path.
