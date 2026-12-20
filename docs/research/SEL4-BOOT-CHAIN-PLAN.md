# seL4 UEFI boot-chain qualification plan

Status: **RESEARCH / DESIGN GATE — NO BOOTLOADER SELECTED**. The accepted kernel foundation is standalone seL4 (ADR-0001). This document evaluates the boot chain as a separate trusted computing base (TCB). It does not authorize firmware changes, EFI-variable writes, bootloader installation, disk/USB writes or physical boot.

## 1. Scope

Target: HP EliteBook x360 1030 G4, UEFI x86_64, Target 001.

Required outcome:
- boot the pinned seL4 kernel and HIOS initial task from UEFI;
- authenticate every executable/configuration/module that can change boot behaviour;
- measure the boot sequence into TPM PCRs and retain a verifiable event log;
- pass only explicitly reviewed boot data into seL4;
- provide a recoverable update/rollback path;
- avoid a large, unaudited or mutable pre-kernel trust chain.

The kernel proof does not cover kernel startup, bootloader, firmware or initial-task loading. The loader and bootstrap must therefore be reviewed and tested separately.

## 2. What upstream seL4 documents

The official PC99 64-bit page says the x86 build produces a **Multiboot-compliant image** and gives a GRUB2 stanza using:
- `multiboot /boot/sel4kernel`;
- `module /boot/sel4rootserver`.

It also documents PXE/SYSLINUX alternatives. It does **not** document a complete UEFI Secure Boot configuration for HIOS or claim the HP laptop's UEFI implementation is validated.

The x86 boot discussion in the seL4 community explains that x86 boots directly via Multiboot; the kernel boot code processes boot information, loads the initial task ELF from a module and initializes additional cores. This means the GRUB/Multiboot handoff, memory map, module placement, ACPI information and kernel entry assumptions are security-critical. Validate them against the exact seL4 17.0.0 source rather than relying on an older discussion.

## 3. Candidate chain A — UEFI + GRUB2 EFI + Multiboot

Working hypothesis for the first emulated UEFI prototype:

1. UEFI firmware verifies and launches a signed x86_64 GRUB EFI application using the owner's Secure Boot trust policy.
2. GRUB enters lockdown when Secure Boot/shim policy requires it.
3. GRUB loads only a fixed, authenticated configuration and required built-in/individually signed GRUB modules.
4. GRUB authenticates the seL4 kernel ELF, the HIOS initial-task/rootserver ELF, any boot modules and all command-line/configuration data.
5. GRUB invokes the Multiboot/Multiboot2 path accepted by the exact seL4 build and supplies the required boot-information structures.
6. seL4 initializes its early x86 platform state, starts the initial task and publishes BootInfo/capabilities.
7. The HIOS bootstrap validates all boot information and performs an explicit authority handoff according to the HIOS system-construction design.

This is the lowest-risk starting candidate because seL4's own PC99 documentation includes a GRUB2 Multiboot stanza. However, its UEFI + Secure Boot viability for a signed ELF kernel and rootserver module is **not yet proven**.

### Required GRUB Secure Boot checks

The GNU GRUB manual describes:
- UEFI Secure Boot/shim integration through the `shim_lock` verifier and lockdown;
- signature validation for OS kernels, GRUB modules and other loaded data;
- GPG-style detached-signature enforcement via `check_signatures=enforce` and a public key embedded in GRUB's core image;
- the need to protect the GRUB command line, because an operator at the console may otherwise disable signature checking;
- measured boot of executed commands (PCR 8), kernel/module command lines (PCR 8) and files read by GRUB (PCR 9);
- the fact that GRUB does not measure its own core image, which is expected to be measured by firmware, and that no measurements are made until the TPM module is loaded. The manual recommends embedding the TPM module in core.img to avoid this measurement gap.

These mechanisms are not interchangeable:
- Secure Boot authenticates allowed EFI images against firmware trust databases.
- GRUB's own signature policy can authenticate non-PE kernel/module/configuration files, but must be configured and tested explicitly.
- TPM measurement records what ran; it does not by itself block an untrusted image.
- PCR values are meaningful only together with the event log and a policy that interprets them.

### Blocking validation questions for candidate A

- Does the exact GRUB `x86_64-efi` build include the `multiboot` or `multiboot2` loader command, and is that command permitted under the actual Secure Boot lockdown mode?
- Does the selected verifier authenticate the non-PE seL4 kernel ELF and the HIOS rootserver module? Check signatures and negative cases. Do not infer from the fact that the signed GRUB EFI binary boots successfully.
- Are GRUB configuration files, environment blocks, dynamically loaded modules, font/theme files, command-line arguments and auxiliary modules authenticated or embedded immutably?
- Can a user at the GRUB console edit commands, disable signature checking, alter the memory map, substitute a kernel/rootserver or change the Multiboot module list? Lockdown and console-authentication policy must make each bypass impossible or owner-authorized and measured.
- Does GRUB pass the ACPI RSDP, full memory map and framebuffer metadata required by seL4/HIOS? Which structures are firmware-owned, copied or modified?
- Are all required TPM modules built into core.img early enough to close the measurement gap? Does a TPM measurement failure stop boot (`tpm_fail_fatal`) or only log an error?
- Does GRUB's own EFI image get measured by platform firmware? Verify PCRs and event log on the exact firmware implementation.
- How are image generations revoked (for example, SBAT for applicable EFI images) and how is rollback prevented for kernel, initial task, config and GRUB modules?

Do not assume the Linux Secure Boot chain installed on Kali provides a template that automatically applies to HIOS. In particular, the Linux kernel's EFI-stub/PE signing model is not automatically the same as seL4's Multiboot ELF model.

## 4. Candidate chain B — owner-controlled minimal UEFI loader

A second option is a HIOS-owned, minimal UEFI application that:
- is a PE/COFF EFI application authenticated directly by firmware;
- verifies signed HIOS release metadata and the kernel/rootserver artifacts with a small, pinned cryptographic implementation;
- loads the seL4 Multiboot kernel and constructs the exact Multiboot information/boot-module handoff required by seL4 x86;
- records measurements before control transfer;
- preserves the UEFI memory map and ACPI RSDP and exits Boot Services correctly;
- transfers control to the unmodified upstream seL4 entry path.

Advantages:
- a smaller, purpose-built policy and configuration surface may be possible;
- HIOS can bind the kernel, initial task, policy, command line and release metadata into one signed boot manifest;
- fewer dynamic modules and console commands than a general-purpose bootloader.

Costs and risks:
- it becomes new security-critical HIOS TCB code;
- accurately implementing Multiboot2, memory-map ownership, module placement, ACPI, framebuffer handoff, CPU topology/AP startup assumptions and ExitBootServices is non-trivial;
- mistakes can corrupt memory, omit reserved regions, or create boot-time authority errors;
- HIOS must implement signature verification, revocation, anti-rollback, TPM event logging and a recoverable update path;
- using a custom loader does not make the kernel's unverified SMP/IOMMU/interrupt paths safe.

Candidate B is not the default merely because it is smaller in concept. It must be compared against a pinned, configured GRUB2 build and independently reviewed. Do not fork or modify the seL4 kernel just to fit an unvalidated loader contract.

## 5. Boot-time authority boundary

The kernel starts the initial user-level task with authority over remaining physical resources, including RAM untyped, device-untyped, x86 I/O resources and interrupts according to the exact configuration. This is a major security boundary.

The HIOS initial task must:
- validate boot-information structures, bounds, alignment and overlaps before using them;
- identify reserved firmware, kernel, module, ACPI, framebuffer and device regions;
- distinguish RAM untyped from device-untyped;
- not treat bootloader-supplied names or paths as authority;
- record the provenance/hash of the kernel, rootserver and policy image;
- partition capabilities into explicitly tracked service roles;
- keep DMA-capable device authority away from ordinary applications and untrusted drivers;
- handle missing, malformed or contradictory boot data by failing closed.

The bootloader must not grant HIOS authority merely because a file exists or a filename matches an expected value. The bootstrap must independently verify the authenticated release manifest and its relationship to loaded artifacts where required by the design.

## 6. Measured boot and TPM

For a GRUB-based route, the GRUB manual identifies PCR 8 for executed commands and kernel/module command lines, and PCR 9 for files read by GRUB. It states that GRUB does not measure its own core image and expects firmware to do so; measurements also do not start until the TPM module is loaded.

HIOS should define:
- which firmware/boot components are expected in firmware PCRs;
- whether GRUB itself, its embedded configuration, kernel, rootserver and policy are represented in a trustworthy event log;
- how event-log entries are replayed and checked against PCR values;
- which PCR banks and algorithms are required;
- how a quote is bound to a fresh nonce and interpreted by HIOS policy;
- what happens when TPM is absent, unprovisioned, unavailable or returns inconsistent measurements;
- how offline recovery and key rotation work.

TPM presence is not evidence of provisioning or attestation. Measured boot does not block a changed component; it makes the change observable to a verifier. Sealing secrets to PCRs is a separate policy and recovery decision.

## 7. Minimum emulated qualification test matrix

Run only after the seL4 source/toolchain lock has been reviewed and a native non-Docker build environment has been approved. Use disposable QEMU + OVMF images and fresh test keys. Do not use the active Kali disk or host EFI variables.

| ID | Test | Required result |
|---|---|---|
| BOOT-01 | UEFI firmware launches the exact GRUB EFI binary | Boot succeeds only with the expected trust key and permitted revocation state |
| BOOT-02 | Unsigned or modified GRUB EFI binary | Firmware refuses execution |
| BOOT-03 | Unsigned/modified GRUB module | GRUB refuses to load it under the enforced policy |
| BOOT-04 | Unsigned/modified seL4 kernel ELF | GRUB refuses before Multiboot handoff |
| BOOT-05 | Unsigned/modified initial-task/rootserver ELF | GRUB refuses before module handoff |
| BOOT-06 | Modified GRUB config, environment or command line | Cannot weaken signature checking or substitute boot inputs |
| BOOT-07 | Missing TPM, failed measurement or corrupt event log | Explicit fail-closed/degraded policy; no silent claim of measured boot |
| BOOT-08 | PCR/event-log replay | Replayed measurements agree with the exact executed commands, kernel/module files and firmware-measured loader |
| BOOT-09 | Malformed Multiboot tags, truncated memory map or overlapping modules | seL4/HIOS bootstrap rejects the boot state without using untrusted ranges |
| BOOT-10 | Memory map includes reserved and device regions | No reserved/firmware/device range is retyped as ordinary RAM |
| BOOT-11 | Replace kernel but retain old rootserver/policy | Version/hash compatibility check rejects inconsistent set |
| BOOT-12 | Downgrade to revoked boot generation | Rollback policy refuses boot or requires documented recovery procedure |

Passing these tests is emulator evidence only. It is not physical UEFI qualification or a proof of the boot chain.

## 8. Current recommendation

- Keep **GRUB2 UEFI + Multiboot** as the first emulated candidate because the seL4 PC99 documentation itself provides a GRUB2 Multiboot path.
- Do not mark it selected until signed UEFI launch, signature enforcement of both the non-PE kernel and rootserver, lockdown behaviour, TPM measurements and recovery are demonstrated.
- Keep a small HIOS UEFI loader as a competing design only if the GRUB path cannot meet the required authentication or attack-surface constraints.
- Do not introduce shim by default; decide whether to use an owner-controlled firmware db key directly or a separately reviewed shim chain, with explicit trust and revocation implications.
- Do not write EFI variables, change Secure Boot state/keys, flash firmware, install GRUB, write a USB image or boot physical hardware under this plan.

## 9. Primary references

- seL4 PC99 x86-64 build and GRUB2 Multiboot example: https://docs.sel4.systems/Hardware/X64.html
- seL4 initial task, BootInfo and initial capabilities: https://docs.sel4.systems/Tutorials/libraries-1.html
- seL4 root task authority model: https://docs.sel4.systems/projects/sel4/frequently-asked-questions.html
- seL4 x86 Multiboot boot path discussion: https://sel4.discourse.group/t/boot-elf-loading-and-initial-task/199
- seL4 x86 Multiboot options: https://docs.sel4.systems/projects/sel4/configurations.html
- GNU GRUB manual 2.12, Security chapter: https://www.gnu.org/software/grub/manual/grub/grub.html#Security
- GRUB Secure Boot/shim verifier implementation: https://github.com/rhboot/grub2/blob/master/grub-core/commands/efi/shim_lock.c
- UEFI Secure Boot background: https://uefi.org/specs/UEFI/2.10/32_Secure_Boot_and_Driver_Signing.html
- TPM client firmware integrity measurement specification: https://trustedcomputinggroup.org/resource/pc-client-firmware-integrity-measurement-specification/
- seL4 verified configuration scope: https://docs.sel4.systems/projects/sel4/verified-configurations.html

Checked: 2026-12-20.
