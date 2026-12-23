# HIOS first-boot observations

## 2026-12-23 — First physical attempt reached the GRUB UEFI entry marker

**Evidence class:** owner-reported live-screen output from the first HIOS USB boot attempt on the target PC. The output has not yet been captured as a retained serial/video artifact.

Observed output, preserved verbatim:

```text
error: serial port 'com0' isn't found.
error: terminal 'serial' isn't found.
error: terminal 'serial' isn't found.
HIOS_GRUB_UEFI_ENTRY
```

### What this establishes

- The UEFI removable-media path reached the HIOS GRUB EFI configuration far enough to emit the custom `HIOS_GRUB_UEFI_ENTRY` marker.
- This is the first owner-reported physical-device observation in the boot sequence; it is distinct from the earlier 10/10 hosted OVMF cold-boot evidence.
- The GRUB serial-console diagnostics show that the configuration attempted to use `com0` / the `serial` terminal, but GRUB could not find that serial port/terminal on this machine. These diagnostics are not, by themselves, proof that the boot chain failed.

### What this does not establish

- It does **not** yet prove that GRUB handed off to Multiboot2, that seL4 started, that HIOS validated physical BootInfo, or that the framebuffer banner was rendered.
- It does **not** satisfy the first-boot acceptance marker `HIOS_PC_BOOTED`.
- It does not qualify the display, keyboard, storage, Secure Boot, TPM, recovery path or any other hardware subsystem.

### Next diagnostic gate

1. Preserve the next screen/output exactly, including any line after `HIOS_GRUB_UEFI_ENTRY`.
2. Determine whether GRUB continues to the kernel handoff or stops at its menu/configuration.
3. Inspect the generated `grub.cfg` and serial-terminal setup; make serial output optional with a working console fallback rather than treating a missing COM port as a required boot device.
4. Do not change firmware settings, Secure Boot, EFI NVRAM/BootOrder or the internal Kali disk as part of this diagnosis.

**Current result:** `UEFI → GRUB EFI entry` observed; `GRUB → Multiboot2 → seL4 → HIOS_PC_BOOTED` remains unverified.

## Follow-up — execution stopped after the entry marker

The owner confirmed that the display remained stuck on `HIOS_GRUB_UEFI_ENTRY`; no subsequent GRUB marker or kernel output was observed.

The exact GRUB script embedded by the candidate workflow prints that marker immediately before:
```grub
search --no-floppy --label --set=root HIOSBOOT
multiboot2 /boot/sel4kernel
module2 /boot/hios-rootserver
boot
```

Therefore, the visible output alone cannot distinguish a stall/failure in `search` from the following kernel-load step. The serial-console errors are emitted before the entry marker and are separately addressed by making serial optional.

A diagnostic candidate has been committed to `feature/persistent-supervisor-tcb-prototype` as `aec60e488e1ddfc6fee97bd2ff677cda01e3404e`. It:
- attempts COM0 only conditionally and retains the default console if serial is unavailable;
- emits separate markers around the volume search, Multiboot2 kernel load, root-task module load and final handoff;
- makes the OVMF workflow require the new stage markers.

Validation update: bootstrap/QEMU run [#233](https://github.com/alexalxandrov/HIOS/actions/runs/51375525428) passed native build and the existing disposable-QEMU checks. UEFI/OVMF run [#48](https://github.com/alexalxandrov/HIOS/actions/runs/51375525573) failed during image assembly because `grub-mkimage` was asked to include a nonexistent `exit.mod`; OVMF did not run. This is a build-script failure, not a hardware or GRUB runtime result. The correction is commit `75cc1c1af07028f0b900fd16d89721b289bf0f75`: replace the nonexistent module with the available `halt` module and run `grub-script-check` before image generation. Bootstrap/QEMU run #234 and UEFI/OVMF run #49 are in progress. No diagnostic candidate has been written to the USB.

**Current physical observation:** screen remains at `HIOS_GRUB_UEFI_ENTRY`; the next-stage failure location is not yet isolated.



## 2026-12-23 — Kali recovery after the physical HIOS stall

**Evidence class:** owner-reported outcome immediately after the first physical HIOS boot attempt.

After the display remained stuck at `HIOS_GRUB_UEFI_ENTRY`, the owner restarted/returned to the existing system and reported: **“Kali загрузилась.”** The existing Kali boot path was therefore available and successfully booted after the HIOS test.

### What this establishes

- The laptop successfully returned to a working Kali boot after the unsuccessful HIOS attempt.
- The external-media test did not leave the machine unable to boot its existing Kali installation.
- This is a useful recovery observation, separate from the GRUB-entry observation.

### What this does not establish

- It does not locate the HIOS stall beyond the last visible `HIOS_GRUB_UEFI_ENTRY` marker.
- It does not prove that GRUB loaded the Multiboot2 kernel/module, that seL4 entered, or that HIOS ran.
- It does not satisfy `HIOS_PC_BOOTED` or the complete first-boot acceptance criteria.
- It is not a substitute for a fresh read-only inventory and a separately documented recovery-path review before another physical attempt.

**Current physical result:** GRUB UEFI entry marker observed; HIOS then stalled at that visible stage; existing Kali successfully booted afterward. No physical HIOS kernel-entry or readiness marker has been reported.

## 2026-12-23 — Hosted GRUB diagnostics and second parser correction

**Evidence class:** GitHub Actions workflow logs for exact HIOS feature-branch commits; hosted QEMU/OVMF only, not physical hardware.

- Commit [75cc1c1](https://github.com/alexalxandrov/HIOS/commit/75cc1c1af07028f0b900fd16d89721b289bf0f75) fixed the missing GRUB `exit.mod` build dependency by using `halt`. Its bootstrap/QEMU run [#234](https://github.com/alexalxandrov/HIOS/actions/runs/51376084703) passed. UEFI/OVMF [#49](https://github.com/alexalxandrov/HIOS/actions/runs/51376084839) built the image but failed during GRUB execution: the embedded EFI image could not process the initial `#` comment lines and then entered rescue because `normal.mod` was not embedded.
- Commit [8d167bc](https://github.com/alexalxandrov/HIOS/commit/8d167bc1cc5857c2549e22feb354b2a4e8aa714d) removed those embedded comment lines. Bootstrap/QEMU [#235](https://github.com/alexalxandrov/HIOS/actions/runs/51376868641) passed. UEFI/OVMF [#50](https://github.com/alexalxandrov/HIOS/actions/runs/51376868735) then executed the script but logged `Unknown command 'if'`, `Unknown command 'else'` and `Unknown command 'fi'`. GRUB consequently executed both sides of the conditional blocks as ordinary commands; this made the serial selection and root-search marker sequence misleading. The OVMF test did not reach `HIOS_PC_BOOTED`.
- The next correction, commit [6279927](https://github.com/alexalxandrov/HIOS/commit/6279927eeab0db00948635311f4b7d8e2cbf9009), asserts that `normal.mod` exists and embeds the `normal` module in `BOOTX64.EFI`, so GRUB's script control-flow commands are available. Bootstrap/QEMU [#236](https://github.com/alexalxandrov/HIOS/actions/runs/51377622522) and UEFI/OVMF [#51](https://github.com/alexalxandrov/HIOS/actions/runs/51377622775) were started on the exact same commit and were still running at the time of this entry.

**Current gate:** no candidate from these diagnostic runs has been written to the Transcend USB. Do not perform another physical attempt until QEMU and OVMF both pass on the same commit, the new image/hash is inspected, and the physical-device safety gates are revisited.

## 2026-12-23 — Embedded GRUB configuration phase corrected

**Evidence class:** GNU GRUB manual plus hosted OVMF logs; no new physical boot has occurred.

The OVMF run [#51](https://github.com/alexalxandrov/HIOS/actions/runs/51377622775) on commit 6279927eeab0db00948635311f4b7d8e2cbf9009 still logged "Unknown command if", "Unknown command else" and "Unknown command fi". Embedding normal.mod in the core image did not make full scripting commands available while the -c embedded configuration itself was running. The embedded configuration is executed before GRUB transitions into normal mode; the full scripting parser is available only after that transition.

The GNU GRUB manual's documented flow is: the embedded configuration locates the filesystem and sets prefix; after it completes, GRUB loads normal, which reads $prefix/grub.cfg. The implementation now follows that division:

- grub-early.cfg, embedded with grub-mkimage -c, contains only filesystem search and set prefix=($root)/boot/grub.
- The full script, including serial fallback and stage-by-stage conditional checks, is written to the ESP at /boot/grub/grub.cfg.
- normal.mod is checked and embedded; the full normal-mode config is included in the image checksum manifest, and the workflow lists the created directory.

Implementation commits: 5a5bc89 introduced the split; 08c2246 corrected the early prefix expression and a workflow block; 0bc4680 removed redundant syntax checking and added an explicit /boot/grub ESP listing.

On exact commit 0bc468001df18cc713411c9b8877dccf3e678219, bootstrap/QEMU [#239](https://github.com/alexalxandrov/HIOS/actions/runs/51378466228) was in progress and UEFI/OVMF [#54](https://github.com/alexalxandrov/HIOS/actions/runs/51378466234) was in progress waiting for the successful same-SHA bootstrap artifact at the time this entry was written. No conclusion about this corrected path is claimed yet.

**Physical-media gate:** no candidate from runs #49–#54 has been written to the Transcend USB. The previous physical observation still ends at HIOS_GRUB_UEFI_ENTRY, and Kali was reported to boot successfully after that attempt. Do not repeat physical boot until the corrected QEMU and OVMF runs pass on the same SHA, the generated image and SHA-256 are inspected, and the independent target-inventory/recovery gates are refreshed.
