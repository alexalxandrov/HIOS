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


## 2026-12-23 — Corrected removable-media boot path passes hosted QEMU and OVMF

**Evidence class:** completed GitHub Actions logs and downloaded artifact for the exact implementation commit; hosted emulation only.

On exact feature-branch commit `0bc468001df18cc713411c9b8877dccf3e678219`:

- Bootstrap/QEMU [run #239](https://github.com/alexalxandrov/HIOS/actions/runs/51378466228) completed successfully. All **10/10 independent cold QEMU runs** passed the bootstrap, isolated-service, resident-supervisor, W^X and cleanup checks.
- UEFI/OVMF [run #54](https://github.com/alexalxandrov/HIOS/actions/runs/51378466234) completed successfully on the same SHA and exact QEMU evidence. All **10/10 independent cold OVMF runs** passed the removable-media path. Each serial log contains `HIOS_GRUB_UEFI_ENTRY`, `HIOS_BOOTSTRAP_READY` and `HIOS_PC_BOOTED`; each reports GOP output and successful 588-pixel banner readback.
- The resulting chain is explicitly reported by the workflow as `UEFI OVMF -> GRUB2 -> Multiboot2 -> seL4 -> HIOS`. The OVMF framebuffer report is 1280×800, 32 bpp; the HIOS banner geometry is 84×7.
- Artifact [17681942333](https://github.com/alexalxandrov/HIOS/actions/runs/51378466234/artifacts/17681942333), ZIP SHA-256 `e22dd9d09cd5d43da8ad5abc9c6fc35a6027006756fd5c10fd31185959ab6f57`, was downloaded and inspected. Its internal `SHA256SUMS` manifest validates `BOOTX64.EFI`, `kernel.elf`, `hios-rootserver`, both GRUB configs and the disk image. All ten retained cold-run serial logs contain the three boot markers above and no matching GRUB/parser/panic error keywords.
- Disk image `hios-uefi-usb.img` is 134,217,728 bytes (128 MiB), SHA-256 `a1c802725b7fed378e7d21dfb6c5dd5a179b9204a2f45666f83594a3882a35a4`. Independent inspection confirmed a valid GPT header and partition-entry CRC, one EFI System Partition named `HIOSBOOT`, and a FAT32 filesystem boot sector.

### Evidence boundary and next physical gate

This is a successful **hosted OVMF** result. It does not prove that the physical HP EliteBook has successfully booted HIOS, nor does it qualify its firmware, keyboard, storage, power management, TPM, Secure Boot or other hardware. The earlier physical attempt still only established the GRUB-entry marker and subsequent successful Kali recovery; it must not be rewritten as a HIOS physical boot.

The image is an **unsigned developer-mode test image**, not a Secure Boot installer. It must not be used to alter firmware settings, Secure Boot keys/settings, EFI NVRAM/BootOrder or the internal BC511/Kali disk.

Before another physical attempt, perform a fresh read-only Target 001 inventory on the actual HP laptop, review the recovery path, confirm the external USB identity and use only the one-time firmware Boot Menu. No new image has been written to the Transcend USB as part of this hosted verification.


## 2026-12-23 — Second physical attempt reaches GRUB boot handoff

**Evidence class:** owner-reported live-screen output from the physical HP EliteBook; no physical serial/debug capture is available.

Observed output, preserved verbatim:

```text
error: serial port 'com0' isn't found.
HIOS_GRUB_SERIAL_UNAVAILABLE_USING_CONSOLE
HIOS_GRUB_UEFI_ENTRY
HIOS_GRUB_SEARCH_BEGIN
HIOS_GRUB_ROOT_FOUND
HIOS_GRUB_KERNEL_LOAD_BEGIN
HIOS_GRUB_KERNEL_LOADED
HIOS_GRUB_MODULE_LOAD_BEGIN
HIOS_GRUB_MODULE_LOADED
HIOS_GRUB_BOOT_HANDOFF_BEGIN
```

The owner clarifies that the flash drive's activity LED merely went dark; the USB device was not reported as physically removed, reset or lost by the firmware/OS.

### What this establishes

- The GRUB serial probe failed, but the explicit console fallback ran. The COM-port warning is therefore not the stopping point.
- GRUB found the HIOS volume, loaded the Multiboot2 kernel, loaded the root-task module and reached the line immediately before `boot`.
- This is materially further than the first physical attempt, which stopped at `HIOS_GRUB_UEFI_ENTRY`.
- The physical evidence now localizes the unknown transition to **after GRUB's `boot` invocation begins**. It does not establish whether the seL4 kernel entered, whether it reached user space, or whether HIOS root-task execution completed.

### Critical observability limitation found in the current implementation

The exact tested feature commit `0bc468001df18cc713411c9b8877dccf3e678219` does not provide visible framebuffer progress immediately after handoff:

- Hosted OVMF serial logs show `HIOS_CPU_NX_READY` immediately after `HIOS_GRUB_BOOT_HANDOFF_BEGIN`, followed by seL4 boot diagnostics. The emulated OVMF machine has a serial capture path; the physical laptop reports no GRUB COM0 port.
- The seL4 boot log in hosted evidence reports `debug_port = 0x3f8`. HIOS `printf`/ `puts` progress is consequently not guaranteed to be visible on the laptop's internal display or through a usable physical serial connector.
- In `bootstrap/src/main.c`, `main()` validates the child ELF and BootInfo, then runs the retype and child-CSpace experiments. Only after those operations does it call `render_hios_boot_banner()`; the final framebuffer marker `HIOS_PC_BOOTED` is deliberately late.
- Early validation failures enter a permanent `seL4_Yield()` loop after emitting only serial output. A static screen ending at `HIOS_GRUB_BOOT_HANDOFF_BEGIN` therefore cannot distinguish a kernel-entry failure, an early root-task validation failure, a silent but progressing test sequence, or an unavailable framebuffer path.

### USB interpretation

The first-boot profile intentionally has no USB-storage, xHCI, keyboard, or other device driver/authority path. GRUB has already copied both the kernel and root-task module into memory before the `boot` handoff. HIOS does not need to read the flash drive after that point. The owner confirms only that its activity LED went dark; this is consistent with GRUB finishing disk reads and does not indicate a USB disconnect or kernel crash.

### Next engineering action — improve visibility before another physical test

1. Keep the current USB image and internal Kali disk unchanged; do not repeat the physical boot yet.
2. Add a bounded early framebuffer progress marker as soon as the root task has safely validated BootInfo/framebuffer metadata and obtained the required device-Untyped mapping. Use a distinct marker such as `HIOS_ROOT_TASK_ENTERED`, not the final acceptance marker.
3. Preserve the existing final `HIOS_PC_BOOTED` marker as the last-stage acceptance marker, after the required supervisor/service checks and framebuffer readback. Do not move the acceptance marker earlier.
4. Add intermediate progress checkpoints or a tiny visual stage code around root-task validation and the runtime experiments; retain serial logs for OVMF/QEMU.
5. Run the exact same-commit QEMU and 10× cold OVMF checks, including assertions that the early diagnostic is visible and the final marker remains late.
6. Only after those checks, refresh the read-only Target 001 hardware inventory and recovery review before considering another physical run.

**Current physical result:** GRUB-to-kernel handoff invoked; seL4 entry and HIOS root-task readiness remain unverified. The USB observation is not yet sufficiently specified to classify as a fault.


## Follow-up — USB activity LED clarification and early visual checkpoint implementation

The owner clarified that the flash drive's activity LED merely went dark. No device-removal notification, USB reset, or actual loss of USB enumeration was observed. This is an ordinary end-of-I/O observation and is not a separate hardware fault. The physical stop remains localized to the GRUB `boot` handoff / subsequent early kernel-root-task path.

A diagnostic change is now present on the feature branch, pending validation:

- Feature commits [327feba](https://github.com/alexalxandrov/HIOS/commit/327feba0e88f5257b96db89185e57406adc04e06), [d81c420](https://github.com/alexalxandrov/HIOS/commit/d81c420b45a0bcb237258df4acce03d536f81335) and [5c8d78b](https://github.com/alexalxandrov/HIOS/commit/5c8d78b751466a51b7638d8c7a5b6889491bc60a) add a separate `HIOS_ROOT_TASK` GOP framebuffer marker after BootInfo/framebuffer validation and before runtime experiments.
- The early marker is drawn/read back at virtual address `0x005a0000`, separate from `HIOS_EXEC_TEST_VADDR` (`0x00580000`).
- Framebuffer caps are allocated below the final 32-slot service block, preserving the service lifecycle experiment's required empty CSpace range; the final 12 slots within that block remain available to the child VSpace/execute tests.
- The final `HIOS_PC_BOOTED` marker remains after the runtime/supervisor checks and is not moved earlier.
- OVMF CI now requires the early marker in its primary run and all ten cold runs. Matching QEMU and OVMF validation for exact commit `5c8d78b751466a51b7638d8c7a5b6889491bc60a` has been queued; no result is claimed yet.

No new physical attempt or USB write has been made. Wait for both hosted workflows to pass on the same exact commit before considering any further physical test.


## 2026-12-23 — Early root-task GOP checkpoint passes on QEMU and OVMF

**Evidence class:** completed hosted CI logs and downloaded OVMF artifact for exact feature commit; no new physical boot has occurred.

Exact feature commit: `5c8d78b751466a51b7638d8c7a5b6889491bc60a`.

- Bootstrap/QEMU [run #51384843095](https://github.com/alexalxandrov/HIOS/actions/runs/51384843095): completed success; **10/10** independent cold QEMU runs passed the bootstrap, isolated-service, resident-supervisor, W^X and cleanup checks.
- UEFI/OVMF [run #51384843053](https://github.com/alexalxandrov/HIOS/actions/runs/51384843053): completed success on the exact same commit and exact successful QEMU evidence; **10/10** independent cold OVMF runs passed.
- Every retained OVMF serial log contains the ordered sequence `HIOS_GRUB_BOOT_HANDOFF_BEGIN` → `HIOS_ROOT_TASK_ENTERED display=gop stage=before_runtime_experiments` → `HIOS_PERSISTENT_SUPERVISOR_LOOP_READY` → `HIOS_PC_BOOTED display=gop`. All ten logs also confirm the final 84×7 banner readback, 200 white pixels and checksum `0xa274bbad52080b27`. The early marker's 84×7 readback has 192 white pixels and is distinct from the final acceptance marker.
- OVMF evidence artifact [17685442498](https://github.com/alexalxandrov/HIOS/actions/runs/51384843053/artifacts/17685442498), ZIP SHA-256 `a967a83a356890bf4c8eee8c02b4902db6e26a02c20f46462f8754824255bb4f`, was downloaded. Its `SHA256SUMS` validates `BOOTX64.EFI`, `kernel.elf`, `hios-rootserver`, both GRUB configs and the disk image.
- New diagnostic disk image: 134,217,728 bytes (128 MiB), SHA-256 `15ba4ba4a29bbf62fa860c314c5b0cc388f1f3b7cab6eefa1efd814ea52417c5`. Primary and backup GPT header CRCs and partition-array CRCs validate; one EFI System Partition named `HIOSBOOT` is present; its FAT32 boot sector and BPB geometry validate.

### Interpretation and next gate

The early GOP marker is now proven in hosted OVMF to render after BootInfo/framebuffer validation and before runtime experiments. This directly addresses the previous observability gap after GRUB handoff. It does not yet establish that the physical HP entered seL4 or HIOS; that remains an independent physical acceptance test.

The owner clarified that the Transcend activity LED merely went dark during the second attempt. No USB removal, reset or enumeration loss was observed; this is consistent with GRUB finishing the reads and is not evidence of a USB fault.

The newly generated diagnostic image has **not** been written to the Transcend. Before the next physical attempt: refresh read-only Target 001 inventory on the actual HP laptop; review the recovery path; re-identify the Transcend device by model/capacity and current block-device identity; then use only the one-time Boot Menu. This remains an unsigned developer-mode test image, not a Secure Boot installer. Do not modify the internal BC511/Kali disk, EFI NVRAM/BootOrder, Secure Boot settings/keys or firmware.
